#include "DatasetFixture.h"
#include "MetadataCatalog.h"

#include <catch2/catch_test_macros.hpp>
#include <array>
#include <stdexcept>
#include <utility>

using pokedb::MetadataCatalog;
using pokedb::MetadataOperator;
using pokedb::MetadataPredicate;
using pokedb::test::sample_dataset;

TEST_CASE("Catalog links stored records and excludes tombstones", "[catalog]") {
    pokedb::test::DatasetFixture fixture;
    pokedb::StorageManager::save(fixture.root, sample_dataset());
    auto loaded = pokedb::StorageManager::load(fixture.root);
    const MetadataCatalog catalog(std::move(loaded.pokemon), std::move(loaded.media));

    REQUIRE(catalog.find_pokemon(1));
    CHECK(catalog.find_pokemon(1)->name == "bulbasaur");
    REQUIRE(catalog.find_media(2));
    CHECK(catalog.find_media(2)->pokemon_id == 1);
    CHECK(catalog.find_media(7) == nullptr);
    CHECK(catalog.find_media(999) == nullptr);
    CHECK(catalog.search().size() == 2);
    CHECK(catalog.search({}, pokedb::MediaType::Image).size() == 1);

    const auto& stats = catalog.statistics();
    CHECK(stats.pokemon == 2);
    CHECK(stats.images == 1);
    CHECK(stats.audio == 1);
    CHECK(stats.deleted_objects == 1);
    CHECK(stats.active_objects_by_primary_type.at(static_cast<std::size_t>(pokedb::PokemonType::Grass)) == 2);
    CHECK(stats.active_objects_by_primary_type.at(static_cast<std::size_t>(pokedb::PokemonType::Fire)) == 0);
}

TEST_CASE("Catalog combines typed predicates and handles missing attributes", "[catalog]") {
    auto dataset = sample_dataset();
    dataset.media.back().is_deleted = false;
    const MetadataCatalog catalog(std::move(dataset.pokemon), std::move(dataset.media));

    const std::array filters{
        MetadataPredicate{"NAME", MetadataOperator::Equal, std::string("Bulbasaur")},
        MetadataPredicate{"type", MetadataOperator::Contains, std::string("POISON")},
        MetadataPredicate{"base_stat_total", MetadataOperator::GreaterEqual, std::uint64_t{318}},
        MetadataPredicate{"height_m", MetadataOperator::Less, 0.71},
        MetadataPredicate{"is_legendary", MetadataOperator::Equal, false},
    };
    CHECK(catalog.search(filters).size() == 2);

    const std::array secondary_null{MetadataPredicate{"secondary_type", MetadataOperator::IsNull}};
    const auto single_type = catalog.search(secondary_null);
    REQUIRE(single_type.size() == 1);
    CHECK(single_type.front()->object_id == 7);

    const std::array width_null{MetadataPredicate{"width_px", MetadataOperator::IsNull}};
    CHECK(catalog.search(width_null).size() == 1);
    const std::array width_defined{MetadataPredicate{"width_px", MetadataOperator::IsNotNull}};
    CHECK(catalog.search(width_defined).size() == 2);
    const std::array not_poison{
        MetadataPredicate{"secondary_type", MetadataOperator::NotEqual, std::string("poison")}
    };
    CHECK(catalog.search(not_poison).empty());
}

TEST_CASE("Catalog compares signed and large unsigned values precisely", "[catalog]") {
    auto dataset = sample_dataset();
    const auto id = (std::uint64_t{1} << 53) + 1;
    dataset.media[0].object_id = id;
    dataset.media[0].timestamp = -1;
    const MetadataCatalog catalog(std::move(dataset.pokemon), std::move(dataset.media));

    const std::array filters{
        MetadataPredicate{"object_id", MetadataOperator::Greater, static_cast<double>(id - 1)},
        MetadataPredicate{"object_id", MetadataOperator::Equal, id},
        MetadataPredicate{"timestamp", MetadataOperator::Less, std::uint64_t{0}},
        MetadataPredicate{"hp", MetadataOperator::Greater, 44.5},
    };
    const auto rows = catalog.search(filters);
    REQUIRE(rows.size() == 1);
    CHECK(rows.front()->object_id == id);
}

TEST_CASE("Catalog rejects invalid predicates even without live objects", "[catalog]") {
    const MetadataCatalog empty({}, {});
    const std::array unknown{MetadataPredicate{"embedding_offset", MetadataOperator::IsNull}};
    CHECK_THROWS_AS(empty.search(unknown), std::invalid_argument);

    const std::array bad_number{MetadataPredicate{"hp", MetadataOperator::Equal, std::string("45")}};
    CHECK_THROWS_AS(empty.search(bad_number), std::invalid_argument);

    const std::array bad_type{MetadataPredicate{"type", MetadataOperator::Contains, std::string("wood")}};
    CHECK_THROWS_AS(empty.search(bad_type), std::invalid_argument);
}

TEST_CASE("Catalog rejects duplicate IDs and broken references", "[catalog]") {
    auto dataset = sample_dataset();
    SECTION("duplicate Pokémon ID") { dataset.pokemon[1].pokemon_id = 1; }
    SECTION("duplicate object ID") { dataset.media[1].object_id = 1; }
    SECTION("missing Pokémon") { dataset.media[2].pokemon_id = 999; }
    CHECK_THROWS_AS(MetadataCatalog(dataset.pokemon, dataset.media), std::invalid_argument);
}
