#include "BPlusTree.h"
#include "DatasetFixture.h"
#include "MetadataCatalog.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

using pokedb::BPlusTree;

TEST_CASE("B+ tree handles empty lookups and rejects invalid order", "[bplus]") {
    CHECK_THROWS_AS(BPlusTree(2), std::invalid_argument);
    BPlusTree tree(3);
    CHECK(tree.validate_invariants());
    CHECK(tree.lookup(7).empty());
    CHECK(tree.range().empty());
    CHECK(tree.height() == 1);
}

TEST_CASE("B+ tree keeps duplicate attributes across leaves and respects bounds", "[bplus]") {
    BPlusTree tree(3);
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    for (std::uint64_t id = 20; id > 0; --id) {
        REQUIRE(tree.insert(7, id));
        REQUIRE(tree.validate_invariants());
    }
    REQUIRE(tree.insert(0, 0));
    REQUIRE(tree.insert(maximum, maximum));
    CHECK_FALSE(tree.insert(7, 20));
    CHECK(tree.size() == 22);
    CHECK(tree.height() > 2);

    std::vector<std::uint64_t> expected(20);
    std::iota(expected.begin(), expected.end(), 1);
    CHECK(tree.lookup(7) == expected);
    CHECK(tree.range(BPlusTree::Bound{0, false}, BPlusTree::Bound{maximum, false}) == expected);
    CHECK(tree.range(BPlusTree::Bound{7, false}, BPlusTree::Bound{maximum}) ==
          std::vector<std::uint64_t>{maximum});
    CHECK(tree.range(BPlusTree::Bound{maximum, false}).empty());
    CHECK(tree.range(BPlusTree::Bound{8}, BPlusTree::Bound{7}).empty());
    CHECK(tree.validate_invariants());
}

TEST_CASE("B+ tree matches ordered reference results across node orders", "[bplus]") {
    for (const auto order : {3U, 4U, 5U, 16U, 32U, 64U}) {
        CAPTURE(order);
        BPlusTree tree(order);
        std::vector<std::uint64_t> ids(1024);
        std::iota(ids.begin(), ids.end(), 0);
        std::mt19937 generator(42);
        std::shuffle(ids.begin(), ids.end(), generator);
        std::set<std::pair<std::uint64_t, std::uint64_t>> reference;
        for (const auto id : ids) {
            const auto attribute = id % 61;
            REQUIRE(tree.insert(attribute, id) == reference.emplace(attribute, id).second);
            REQUIRE(tree.validate_invariants());
        }

        for (std::uint64_t value = 0; value <= 61; ++value) {
            std::vector<std::uint64_t> expected;
            for (const auto& [attribute, id] : reference) {
                if (attribute == value) {
                    expected.push_back(id);
                }
            }
            CHECK(tree.lookup(value) == expected);
        }

        std::vector<std::uint64_t> expected;
        for (const auto& [attribute, id] : reference) {
            if (attribute >= 11 && attribute < 45) {
                expected.push_back(id);
            }
        }
        CHECK(tree.range(BPlusTree::Bound{11}, BPlusTree::Bound{45, false}) == expected);
    }
}

TEST_CASE("A catalog index matches a metadata scan and skips tombstones", "[bplus]") {
    auto dataset = pokedb::test::sample_dataset();
    const pokedb::MetadataCatalog catalog(std::move(dataset.pokemon), std::move(dataset.media));
    BPlusTree index(3);

    for (const auto* object : catalog.search()) {
        const auto* pokemon = catalog.find_pokemon(object->pokemon_id);
        REQUIRE(pokemon);
        REQUIRE(index.insert(pokemon->base_stat_total(), object->object_id));
    }

    const std::array filters{pokedb::MetadataPredicate{
        "base_stat_total", pokedb::MetadataOperator::GreaterEqual, std::uint64_t{315}}};
    std::vector<std::uint64_t> expected;
    for (const auto* object : catalog.search(filters)) {
        expected.push_back(object->object_id);
    }
    REQUIRE(expected == std::vector<std::uint64_t>{1, 2});
    CHECK(index.range(BPlusTree::Bound{315}) == expected);
    CHECK(index.validate_invariants());
}
