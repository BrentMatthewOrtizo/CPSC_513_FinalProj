#include "DatasetFixture.h"
#include "VectorIndex.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

using pokedb::MediaType;
using pokedb::VectorIndex;

namespace {
pokedb::StoredDataset directions(std::size_t count) {
    pokedb::StoredDataset dataset;
    dataset.image.dimension = 3;
    for (std::size_t i = 0; i < count; ++i) {
        const double angle = 2 * std::numbers::pi * i / count;
        pokedb::MediaRecord record;
        record.object_id = (std::uint64_t{1} << 53) + i;
        record.embedding_offset = dataset.image_embeddings.size() * sizeof(float);
        record.embedding_dimension = dataset.image.dimension;
        dataset.media.push_back(record);
        dataset.image_embeddings.insert(dataset.image_embeddings.end(), {
            static_cast<float>(3 * std::cos(angle)), static_cast<float>(3 * std::sin(angle)),
            static_cast<float>(0.3 * std::sin(3 * angle))});
    }
    return dataset;
}
} // namespace

TEST_CASE("Exact cosine top-k matches a full-sort reference", "[vector]") {
    const auto dataset = directions(80);
    const VectorIndex index(dataset, MediaType::Image);
    const std::array query{1.0F, 2.0F, -0.4F};
    std::vector<pokedb::Neighbor> reference;
    for (const auto& record : dataset.media) {
        const auto offset = record.embedding_offset / sizeof(float);
        double dot = 0, norm = 0, query_norm = 0;
        for (std::size_t i = 0; i < query.size(); ++i) {
            const double value = dataset.image_embeddings[offset + i];
            dot += value * query[i];
            norm += value * value;
            query_norm += static_cast<double>(query[i]) * query[i];
        }
        reference.push_back({record.object_id, dot / std::sqrt(norm * query_norm)});
    }
    std::ranges::sort(reference, [](auto lhs, auto rhs) { return lhs.similarity > rhs.similarity; });
    const auto actual = index.search_exact(query, 12);
    REQUIRE(actual.size() == 12);
    for (std::size_t i = 0; i < actual.size(); ++i) {
        CHECK(actual[i].object_id == reference[i].object_id);
        CHECK(actual[i].similarity == Catch::Approx(reference[i].similarity).margin(1e-7));
    }
}

TEST_CASE("Exact and ANN searches isolate modalities, omit deleted records, and respect self-exclusion", "[vector]") {
    auto dataset = pokedb::test::sample_dataset();
    auto tied = dataset.media.front();
    tied.object_id = 0;
    dataset.media.push_back(tied);
    const VectorIndex images(dataset, MediaType::Image);
    VectorIndex audio(dataset, MediaType::Audio);

    CHECK(images.size() == 2);
    CHECK(audio.size() == 1);
    const auto query = std::span(dataset.image_embeddings).first(512);
    const auto all = images.search_exact(query, 10);
    REQUIRE(all.size() == 2);
    CHECK(all[0].object_id == 0);
    CHECK(all[1].object_id == 1);
    CHECK(all[0].similarity == 1.0);
    REQUIRE(images.search_exact(query, 1, 0).size() == 1);
    CHECK(images.search_exact(query, 1, 0)[0].object_id == 1);
    CHECK(images.search_exact(query, 0).empty());
    const std::array candidates{std::uint64_t{1}, std::uint64_t{1}, std::uint64_t{2}, std::uint64_t{7}};
    const auto filtered = images.search_exact(query, 10, std::nullopt, std::span<const std::uint64_t>(candidates));
    REQUIRE(filtered.size() == 1);
    CHECK(filtered.front().object_id == 1);
    CHECK(images.search_exact(query, 10, std::nullopt, std::span<const std::uint64_t>{}).empty());

    const auto audio_query = std::span(dataset.audio_embeddings);
    CHECK_THROWS_AS(audio.search_ann(audio_query, 1), std::logic_error);
    audio.build_ann();
    CHECK(audio.search_ann(audio_query, 10, 2).empty());
    const auto ann = audio.search_ann(audio_query, 10);
    REQUIRE(ann.size() == 1);
    CHECK(ann.front().object_id == 2);
}

TEST_CASE("HNSW has high Recall@k on deterministic vectors", "[vector]") {
    const auto dataset = directions(120);
    VectorIndex index(dataset, MediaType::Image);
    index.build_ann({.m = 8, .ef_construction = 80, .ef_search = 48, .seed = 42});
    std::size_t hits = 0;
    constexpr std::size_t k = 10;
    constexpr std::size_t queries = 12;
    for (std::size_t i = 0; i < queries; ++i) {
        const auto query = std::span(dataset.image_embeddings).subspan(i * 30, 3);
        const auto id = dataset.media[i * 10].object_id;
        const auto exact = index.search_exact(query, k, id);
        const auto ann = index.search_ann(query, k, id);
        REQUIRE(ann.size() == k);
        for (std::size_t j = 0; j < ann.size(); ++j) {
            CHECK(ann[j].object_id != id);
            if (j != 0) {
                CHECK((ann[j - 1].similarity > ann[j].similarity ||
                       (ann[j - 1].similarity == ann[j].similarity && ann[j - 1].object_id < ann[j].object_id)));
            }
            hits += std::ranges::find(exact, ann[j].object_id, &pokedb::Neighbor::object_id) != exact.end();
        }
    }
    CHECK(static_cast<double>(hits) / (queries * k) >= 0.95);
}

TEST_CASE("Vector index handles empty data and rejects invalid vectors", "[vector]") {
    VectorIndex empty(pokedb::StoredDataset{}, MediaType::Audio);
    std::array<float, 80> query{};
    CHECK_THROWS_AS(empty.search_exact(query, 1), std::invalid_argument);
    query[0] = std::numeric_limits<float>::infinity();
    CHECK_THROWS_AS(empty.search_exact(query, 1), std::invalid_argument);
    query[0] = 1;
    CHECK_THROWS_AS(empty.search_exact(std::span(query).first(2), 1), std::invalid_argument);
    CHECK_THROWS_AS(empty.build_ann({.m = 1}), std::invalid_argument);
    empty.build_ann();
    CHECK(empty.search_ann(query, 2).empty());
    auto bad = directions(1);
    bad.media.front().embedding_offset = 4;
    CHECK_THROWS_AS(VectorIndex(bad, MediaType::Image), std::invalid_argument);
}
