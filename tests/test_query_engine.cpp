#include "DatasetFixture.h"
#include "QueryEngine.h"
#include "QueryParser.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <fstream>
#include <stdexcept>

using namespace pokedb;

namespace {

void save_fixture(const std::filesystem::path& root) {
    auto dataset = test::sample_dataset();
    dataset.media.front().physical_location = "raw/Reference.png";
    dataset.media.front().checksum = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    dataset.media.back().physical_location = "raw/Deleted.png";
    auto image = dataset.media.front();
    image.physical_location.clear();
    // The fire objects rank behind the grass objects until the search overfetches.
    for (const auto id : {23U, 11U, 17U, 13U}) {
        image.object_id = id;
        image.pokemon_id = id == 11 || id == 17 ? 4 : 1;
        image.embedding_offset = dataset.image_embeddings.size() * sizeof(float);
        const auto start = dataset.image_embeddings.size();
        dataset.image_embeddings.resize(start + dataset.image.dimension);
        dataset.image_embeddings[start + (image.pokemon_id == 4 ? 1 : 0)] = 1;
        dataset.media.push_back(image);
    }
    std::filesystem::create_directories(root / "raw");
    std::ofstream(root / "raw/Reference.png", std::ios::binary);
    StorageManager::save(root, dataset);
}

QueryResult execute(QueryEngine& engine, std::string_view text) {
    return engine.execute(QueryParser::parse(text));
}

FindResult find(QueryEngine& engine, std::string_view text) {
    return std::get<FindResult>(execute(engine, text));
}

std::vector<std::uint64_t> ids(const FindResult& result) {
    std::vector<std::uint64_t> values;
    for (const auto& row : result.matches) {
        values.push_back(row.object_id);
    }
    return values;
}

void write_vector(const std::filesystem::path& path, std::size_t dimension, bool nonzero) {
    std::ofstream out(path, std::ios::binary);
    // Little-endian float32 encoding of 1.0.
    const char one[] = {0, 0, static_cast<char>(0x80), 0x3f};
    const char zero[] = {0, 0, 0, 0};
    for (std::size_t i = 0; i < dimension; ++i) {
        out.write(i == 0 && nonzero ? one : zero, sizeof(zero));
    }
}

} // namespace

TEST_CASE("Engine applies residual predicates and limits after indexed access", "[engine]") {
    const test::DatasetFixture fixture;
    save_fixture(fixture.root);
    QueryEngine engine(fixture.root);

    const auto scan = find(engine, "FIND IMAGE WHERE base_stat_total >= 300 AND hp > 40 LIMIT 2 USING SCAN");
    const auto index = find(engine, "FIND IMAGE WHERE base_stat_total >= 300 AND hp > 40 LIMIT 2 USING INDEX");
    CHECK(scan.plan.strategy == QueryStrategy::Scan);
    CHECK(index.plan.strategy == QueryStrategy::Index);
    CHECK(ids(scan) == std::vector<std::uint64_t>{1, 13});
    CHECK(ids(index) == ids(scan));
    REQUIRE(index.matches.size() == 2);
    CHECK_FALSE(index.matches.front().similarity);
    CHECK(ids(find(engine, "FIND OBJECT")) == std::vector<std::uint64_t>{1, 2, 11, 13, 17, 23});
    CHECK(find(engine, "FIND IMAGE WHERE base_stat_total >= 300 LIMIT 0 USING INDEX").matches.empty());
}

TEST_CASE("Engine resolves object IDs, media paths, and standalone vector files", "[engine]") {
    const test::DatasetFixture fixture;
    save_fixture(fixture.root);
    write_vector(fixture.root / "image.bin", 512, true);
    write_vector(fixture.root / "zero.bin", 512, false);
    write_vector(fixture.root / "wrong.bin", 3, true);
    QueryEngine engine(fixture.root);

    const auto exact = find(engine, "FIND IMAGE SIMILAR TO 1 LIMIT 4 USING EXACT");
    CHECK(ids(exact) == std::vector<std::uint64_t>{13, 23, 11, 17});
    REQUIRE(exact.matches.size() == 4);
    CHECK(exact.matches[0].similarity == 1.0);
    CHECK(exact.matches[2].similarity == 0.0);
    CHECK_FALSE(exact.approximate);
    const auto ann = find(engine, "FIND IMAGE SIMILAR TO 1 LIMIT 2 USING ANN");
    CHECK(ids(ann) == std::vector<std::uint64_t>{13, 23});
    CHECK(ann.approximate);
    CHECK(ids(find(engine, "FIND OBJECT SIMILAR TO 'raw/Reference.png' LIMIT 4 USING EXACT")) == ids(exact));
    CHECK(ids(find(engine, "FIND OBJECT SIMILAR TO 'image.bin' LIMIT 2 USING EXACT")) ==
          std::vector<std::uint64_t>{1, 13});
    CHECK(find(engine, "FIND AUDIO SIMILAR TO 2 USING ANN").matches.empty());
    CHECK(find(engine, "FIND IMAGE SIMILAR TO 1 LIMIT 0 USING EXACT").matches.empty());

    for (const auto* query : {"FIND IMAGE SIMILAR TO 2", "FIND IMAGE SIMILAR TO 7",
                              "FIND IMAGE SIMILAR TO 999", "FIND IMAGE SIMILAR TO 'raw/Deleted.png'",
                              "FIND IMAGE SIMILAR TO 'raw/reference.png'", "FIND AUDIO SIMILAR TO 'image.bin'",
                              "FIND IMAGE SIMILAR TO 'wrong.bin'", "FIND IMAGE SIMILAR TO 'zero.bin'"}) {
        INFO(query);
        CHECK_THROWS_AS(execute(engine, query), std::invalid_argument);
    }

    QueryEngine exact_only(fixture.root, false);
    CHECK(find(exact_only, "FIND IMAGE SIMILAR TO 1 LIMIT 1").plan.strategy == QueryStrategy::Exact);
    CHECK_THROWS_AS(execute(exact_only, "FIND IMAGE SIMILAR TO 1 USING ANN"), std::invalid_argument);
}

TEST_CASE("Engine overfetches for vector-first and falls back to filtered exact", "[engine]") {
    const test::DatasetFixture fixture;
    save_fixture(fixture.root);
    QueryEngine engine(fixture.root);

    const auto filtered = find(engine,
        "FIND IMAGE WHERE base_stat_total < 318 AND primary_type = 'fire' SIMILAR TO 1 LIMIT 2 USING FILTER_FIRST");
    REQUIRE(filtered.plan.index_access);
    CHECK(ids(filtered) == std::vector<std::uint64_t>{11, 17});
    CHECK_FALSE(filtered.approximate);

    const auto expanded = find(engine,
        "FIND IMAGE WHERE base_stat_total < 318 AND primary_type = 'fire' SIMILAR TO 1 LIMIT 2 USING VECTOR_FIRST");
    CHECK(ids(expanded) == ids(filtered));
    CHECK(expanded.approximate);
    CHECK_FALSE(expanded.used_exact_fallback);

    const auto fallback = find(engine,
        "FIND IMAGE WHERE primary_type = 'fire' SIMILAR TO 1 LIMIT 3 USING VECTOR_FIRST");
    CHECK(ids(fallback) == ids(filtered));
    CHECK(fallback.used_exact_fallback);
    CHECK_FALSE(fallback.approximate);
    const auto none = find(engine,
        "FIND IMAGE WHERE primary_type = 'water' SIMILAR TO 1 LIMIT 2 USING VECTOR_FIRST");
    CHECK(none.matches.empty());
    CHECK(none.used_exact_fallback);
}

TEST_CASE("Engine persists deletes and excludes them from every access path", "[engine]") {
    const test::DatasetFixture fixture;
    save_fixture(fixture.root);
    QueryEngine engine(fixture.root);

    REQUIRE(std::get<std::optional<MediaRecord>>(execute(engine, "GET 13")));
    CHECK(std::get<DeleteResult>(execute(engine, "DELETE 13")).deleted);
    CHECK_FALSE(std::get<DeleteResult>(execute(engine, "DELETE 13")).deleted);
    CHECK_FALSE(std::get<DeleteResult>(execute(engine, "DELETE 999")).deleted);
    CHECK_FALSE(std::get<std::optional<MediaRecord>>(execute(engine, "GET 13")));
    CHECK(ids(find(engine, "FIND IMAGE WHERE base_stat_total >= 318 USING INDEX")) ==
          std::vector<std::uint64_t>{1, 23});
    CHECK(ids(find(engine, "FIND IMAGE SIMILAR TO 1 LIMIT 4 USING EXACT")) ==
          std::vector<std::uint64_t>{23, 11, 17});
    CHECK(ids(find(engine, "FIND IMAGE SIMILAR TO 1 LIMIT 4 USING ANN")) ==
          std::vector<std::uint64_t>{23, 11, 17});
    CHECK_THROWS_AS(execute(engine, "FIND IMAGE SIMILAR TO 13"), std::invalid_argument);

    const auto stats = std::get<EngineStatistics>(execute(engine, "STATS"));
    CHECK(stats.catalog.images == 4);
    CHECK(stats.catalog.deleted_objects == 2);
    CHECK(stats.catalog.active_objects_by_primary_type.at(static_cast<std::size_t>(PokemonType::Grass)) == 3);
    QueryEngine reopened(fixture.root);
    CHECK_FALSE(std::get<std::optional<MediaRecord>>(execute(reopened, "GET 13")));
    CHECK(ids(find(reopened, "FIND IMAGE SIMILAR TO 1 LIMIT 4 USING EXACT")) ==
          std::vector<std::uint64_t>{23, 11, 17});
}

TEST_CASE("Engine explains resolved plans and returns administrative commands", "[engine]") {
    const test::DatasetFixture fixture;
    save_fixture(fixture.root);
    QueryEngine engine(fixture.root);
    const auto explained = std::get<ExplainPlan>(execute(engine,
        "EXPLAIN FIND OBJECT SIMILAR TO 'raw/Reference.png' LIMIT 1 USING ANN"));
    const auto& plan = std::get<FindPlan>(explained);
    CHECK(plan.strategy == QueryStrategy::Ann);
    CHECK(plan.modality == MediaType::Image);
    const auto point = std::get<ExplainPlan>(execute(engine, "EXPLAIN GET 42"));
    CHECK(std::get<PointLookupPlan>(point).object_id == 42);
    CHECK_THROWS_AS(execute(engine, "EXPLAIN FIND AUDIO SIMILAR TO 1"), std::invalid_argument);
    CHECK(std::get<AdministrativeCommand>(execute(engine, "HELP")) == AdministrativeCommand::Help);
    CHECK(std::get<AdministrativeCommand>(execute(engine, "EXIT")) == AdministrativeCommand::Exit);
}
