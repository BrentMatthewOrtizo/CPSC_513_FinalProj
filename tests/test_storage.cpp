#include "DatasetFixture.h"

#include <catch2/catch_test_macros.hpp>
#include <array>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace fs = std::filesystem;
using pokedb::StorageManager;
using pokedb::test::DatasetFixture;
using pokedb::test::sample_dataset;

TEST_CASE("Processed storage round-trips approved records and little-endian vectors", "[storage]") {
    DatasetFixture fixture;
    const auto dataset = sample_dataset();
    fs::create_directory(fixture.root / "processed");
    std::ofstream(fixture.root / "processed/.gitkeep").close();
    StorageManager::save(fixture.root, dataset);
    CHECK(fs::exists(fixture.root / "processed/.gitkeep"));

    const auto loaded = StorageManager::load(fixture.root);
    REQUIRE(loaded.pokemon.size() == 2);
    CHECK(loaded.pokemon[0].base_stat_total() == 318);
    CHECK_FALSE(loaded.pokemon[1].secondary_type);
    REQUIRE(loaded.media.size() == 3);
    CHECK(loaded.media[1].media_type() == pokedb::MediaType::Audio);
    CHECK(loaded.media[2].is_deleted);
    CHECK(loaded.image_embeddings == dataset.image_embeddings);
    CHECK(loaded.audio_embeddings == dataset.audio_embeddings);
    CHECK(loaded.image.generation == dataset.image.generation);

    std::ifstream binary(fixture.root / "processed/embeddings/image_embeddings.bin", std::ios::binary);
    std::array<unsigned char, 4> prefix{};
    REQUIRE(binary.read(reinterpret_cast<char*>(prefix.data()), prefix.size()));
    CHECK(prefix == std::array<unsigned char, 4>{0, 0, 128, 63});
    CHECK_THROWS_AS(StorageManager::save(fixture.root, dataset), std::runtime_error);
}

TEST_CASE("Storage persists logical deletion across reloads", "[storage]") {
    DatasetFixture fixture;
    StorageManager::save(fixture.root, sample_dataset());

    CHECK(StorageManager::mark_deleted(fixture.root, 1));
    CHECK_FALSE(StorageManager::mark_deleted(fixture.root, 1));
    CHECK_FALSE(StorageManager::mark_deleted(fixture.root, 300));
    CHECK(StorageManager::load(fixture.root).media.front().is_deleted);
}

TEST_CASE("Storage rejects invalid data before publishing a manifest", "[storage]") {
    DatasetFixture fixture;
    auto dataset = sample_dataset();
    SECTION("duplicate Pokémon ID") { dataset.pokemon[1].pokemon_id = 1; }
    SECTION("duplicate media ID") { dataset.media[1].object_id = 1; }
    SECTION("unknown Pokémon reference") { dataset.media[1].pokemon_id = 999; }
    SECTION("misaligned vector offset") { dataset.media[0].embedding_offset = 1; }
    SECTION("out-of-range vector offset") { dataset.media[0].embedding_offset = 2 * 512 * sizeof(float); }
    SECTION("invalid dimension") { dataset.media[0].embedding_dimension = 80; }
    SECTION("nonfinite vector") { dataset.image_embeddings[0] = std::numeric_limits<float>::quiet_NaN(); }
    SECTION("zero vector") { dataset.image_embeddings[0] = 0; }
    SECTION("escaping path") { dataset.media[0].physical_location = "../outside.png"; }
    CHECK_THROWS_AS(StorageManager::save(fixture.root, dataset), std::runtime_error);
    CHECK_FALSE(fs::exists(fixture.root / "processed/manifest.json"));
}

TEST_CASE("Storage validates real payload size and SHA-256", "[storage]") {
    DatasetFixture fixture;
    auto dataset = sample_dataset();
    dataset.kind = pokedb::DatasetKind::Real;
    dataset.media.resize(1);
    auto& media = dataset.media.front();
    media.physical_location = "raw/sample.png";
    media.size_bytes = 3;
    media.checksum = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    fs::create_directory(fixture.root / "raw");
    const auto path = fixture.root / media.physical_location;
    std::ofstream(path, std::ios::binary) << "abc";
    StorageManager::save(fixture.root, dataset);
    REQUIRE(StorageManager::load(fixture.root).media.size() == 1);
    SECTION("changed size") { std::ofstream(path, std::ios::binary) << "ab"; }
    SECTION("changed checksum at equal size") { std::ofstream(path, std::ios::binary) << "abd"; }
    CHECK_THROWS_AS(StorageManager::load(fixture.root), std::runtime_error);
}

TEST_CASE("Storage rejects corrupt processed files on reload", "[storage]") {
    DatasetFixture fixture;
    StorageManager::save(fixture.root, sample_dataset());
    const auto processed = fixture.root / "processed";
    SECTION("truncated vectors") { fs::resize_file(processed / "embeddings/audio_embeddings.bin", 319); }
    SECTION("manifest count mismatch") {
        nlohmann::json manifest;
        std::ifstream(processed / "manifest.json") >> manifest;
        manifest["record_counts"]["images"] = 99;
        std::ofstream(processed / "manifest.json") << manifest;
    }
    SECTION("mixed modality fields") {
        nlohmann::json media;
        std::ifstream(processed / "catalog.json") >> media;
        media[0]["sample_rate_hz"] = 8000;
        std::ofstream(processed / "catalog.json") << media;
    }
    SECTION("out-of-range integer") {
        nlohmann::json pokemon;
        std::ifstream(processed / "pokemon.json") >> pokemon;
        pokemon[0]["hp"] = 65536;
        std::ofstream(processed / "pokemon.json") << pokemon;
    }
    CHECK_THROWS_AS(StorageManager::load(fixture.root), std::runtime_error);
}
