#include "DatasetFixture.h"
#include "QueryParser.h"
#include "QueryPlanner.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

using namespace pokedb;

namespace {

constexpr std::array indexed_fields{std::string_view{"base_stat_total"}, std::string_view{"object_id"}};
const PlannerIndexes indexes{indexed_fields, true, false};

FindQuery parse_find(std::string_view text) {
    return std::get<FindQuery>(QueryParser::parse(text));
}

MetadataCatalog catalog_fixture() {
    auto dataset = test::sample_dataset();
    auto image = dataset.media.front();
    for (std::uint64_t id = 10; id < 17; ++id) {
        image.object_id = id;
        image.pokemon_id = id == 10 ? 4 : 1;
        dataset.media.push_back(image);
    }
    return MetadataCatalog(std::move(dataset.pokemon), std::move(dataset.media));
}

} // namespace

TEST_CASE("Planner selects live-modality scans and indexed metadata access", "[planner]") {
    const auto catalog = catalog_fixture();
    const auto& stats = catalog.statistics();
    const auto scan = QueryPlanner::plan(parse_find("FIND OBJECT"), stats, indexes);
    CHECK(scan.strategy == QueryStrategy::Scan);
    CHECK_FALSE(scan.limit);
    CHECK_FALSE(scan.modality);
    CHECK(scan.population == 9);

    const auto query = parse_find("FIND IMAGE WHERE BASE_STAT_TOTAL >= 315 AND hp > 40 LIMIT 0");
    CHECK(QueryPlanner::plan(query, stats).strategy == QueryStrategy::Scan);
    const auto plan = QueryPlanner::plan(query, stats, indexes);
    CHECK(plan.strategy == QueryStrategy::Index);
    CHECK(plan.limit == 0);
    CHECK(plan.population == 8);
    REQUIRE(plan.index_access);
    CHECK(plan.index_access->predicate_index == 0);
    REQUIRE(plan.index_access->lower);
    CHECK(plan.index_access->lower->value == 315);
    CHECK(plan.index_access->lower->inclusive);
    CHECK_FALSE(plan.index_access->upper);

    BPlusTree tree;
    for (const auto* object : catalog.search()) {
        REQUIRE(tree.insert(catalog.find_pokemon(object->pokemon_id)->base_stat_total(), object->object_id));
    }
    const auto indexed = tree.range(plan.index_access->lower, plan.index_access->upper);
    for (const auto* match : catalog.search(query.predicates, query.modality)) {
        CHECK(std::ranges::find(indexed, match->object_id) != indexed.end());
    }
}

TEST_CASE("Planner preserves unsigned index boundaries and prefers equality", "[planner]") {
    const auto plan = QueryPlanner::plan(parse_find(
        "FIND OBJECT WHERE base_stat_total > 3 AND object_id = 18446744073709551615"), {}, indexes);
    REQUIRE(plan.index_access);
    CHECK(plan.index_access->predicate_index == 1);
    REQUIRE(plan.index_access->lower);
    REQUIRE(plan.index_access->upper);
    CHECK(plan.index_access->lower->value == std::numeric_limits<std::uint64_t>::max());
    CHECK(plan.index_access->upper->value == std::numeric_limits<std::uint64_t>::max());
    CHECK(plan.index_access->upper->inclusive);

    const auto upper = QueryPlanner::plan(parse_find("FIND OBJECT WHERE base_stat_total < 315"), {}, indexes);
    REQUIRE(upper.index_access);
    REQUIRE(upper.index_access->upper);
    CHECK_FALSE(upper.index_access->lower);
    CHECK(upper.index_access->upper->value == 315);
    CHECK_FALSE(upper.index_access->upper->inclusive);

    for (const auto* predicate : {"base_stat_total > -1", "base_stat_total < 315.5",
                                  "base_stat_total != 315", "base_stat_total IS NULL"}) {
        const auto query = parse_find(std::string("FIND OBJECT WHERE ") + predicate);
        CHECK(QueryPlanner::plan(query, {}, indexes).strategy == QueryStrategy::Scan);
    }
}

TEST_CASE("Planner uses ANN availability, selectivity, and requested limit", "[planner]") {
    const auto catalog = catalog_fixture();
    const auto& stats = catalog.statistics();
    const auto plan = [&](std::string_view command) {
        return QueryPlanner::plan(parse_find(command), stats, indexes);
    };
    CHECK(plan("FIND IMAGE SIMILAR TO 1 LIMIT 1").strategy == QueryStrategy::Ann);
    CHECK(plan("FIND AUDIO SIMILAR TO 'sample.ogg' LIMIT 1").strategy == QueryStrategy::Exact);
    CHECK(plan("FIND IMAGE SIMILAR TO 1 LIMIT 0").strategy == QueryStrategy::Exact);
    CHECK(plan("FIND IMAGE SIMILAR TO 1 LIMIT 8").strategy == QueryStrategy::Exact);
    CHECK(plan("FIND IMAGE SIMILAR TO 1").limit == 10);

    const auto narrow = plan("FIND IMAGE WHERE PRIMARY_TYPE = 'FIRE' SIMILAR TO 1 LIMIT 1");
    CHECK(narrow.strategy == QueryStrategy::FilterFirst);
    CHECK(narrow.candidate_upper_bound == 1);
    const auto broad = plan("FIND IMAGE WHERE primary_type = 'grass' SIMILAR TO 1 LIMIT 1");
    CHECK(broad.strategy == QueryStrategy::VectorFirst);
    CHECK(broad.candidate_upper_bound == 8);
    CHECK(plan("FIND IMAGE WHERE primary_type = 'water' SIMILAR TO 1 LIMIT 1")
              .candidate_upper_bound == 0);
    CHECK(plan("FIND IMAGE WHERE object_id = 10 SIMILAR TO 1 LIMIT 1").candidate_upper_bound == 1);
    CHECK(plan("FIND IMAGE WHERE hp > 1 SIMILAR TO 1 LIMIT 8").strategy == QueryStrategy::FilterFirst);
    CHECK(plan("FIND AUDIO WHERE hp > 1 SIMILAR TO 2 LIMIT 1").strategy == QueryStrategy::FilterFirst);

    auto boundary = stats;
    boundary.active_objects_by_primary_type[static_cast<std::size_t>(PokemonType::Fire)] = 2;
    const auto query = parse_find("FIND IMAGE WHERE primary_type = 'fire' SIMILAR TO 1 LIMIT 1");
    CHECK(QueryPlanner::plan(query, boundary, indexes).strategy == QueryStrategy::FilterFirst);
    ++boundary.active_objects_by_primary_type[static_cast<std::size_t>(PokemonType::Fire)];
    CHECK(QueryPlanner::plan(query, boundary, indexes).strategy == QueryStrategy::VectorFirst);
    CHECK(QueryPlanner::plan(query, {}, indexes).strategy == QueryStrategy::FilterFirst);
}

TEST_CASE("Planner honors every compatible override and rejects incompatible requests", "[planner]") {
    const auto catalog = catalog_fixture();
    const auto& stats = catalog.statistics();
    const std::array cases{
        std::pair{"FIND IMAGE WHERE base_stat_total >= 315 USING SCAN", QueryStrategy::Scan},
        std::pair{"FIND IMAGE WHERE base_stat_total >= 315 USING INDEX", QueryStrategy::Index},
        std::pair{"FIND IMAGE SIMILAR TO 1 LIMIT 1 USING EXACT", QueryStrategy::Exact},
        std::pair{"FIND IMAGE SIMILAR TO 1 LIMIT 20 USING ANN", QueryStrategy::Ann},
        std::pair{"FIND IMAGE WHERE base_stat_total >= 315 SIMILAR TO 1 LIMIT 1 USING FILTER_FIRST",
                  QueryStrategy::FilterFirst},
        std::pair{"FIND IMAGE WHERE primary_type = 'fire' SIMILAR TO 1 LIMIT 1 USING VECTOR_FIRST",
                  QueryStrategy::VectorFirst}
    };
    for (const auto& [command, strategy] : cases) {
        INFO(command);
        const auto plan = QueryPlanner::plan(parse_find(command), stats, indexes);
        CHECK(plan.strategy == strategy);
        CHECK(plan.index_access.has_value() == (strategy == QueryStrategy::Index ||
                                                strategy == QueryStrategy::FilterFirst));
    }

    for (const auto* command : {"FIND IMAGE USING INDEX", "FIND IMAGE USING EXACT",
                                "FIND IMAGE SIMILAR TO 1 USING SCAN", "FIND IMAGE SIMILAR TO 1 USING INDEX",
                                "FIND AUDIO SIMILAR TO 2 USING ANN", "FIND IMAGE SIMILAR TO 1 USING FILTER_FIRST",
                                "FIND AUDIO WHERE hp > 1 SIMILAR TO 2 USING VECTOR_FIRST",
                                "FIND IMAGE WHERE hp > 1 SIMILAR TO 1 USING EXACT",
                                "FIND IMAGE WHERE hp > 1 SIMILAR TO 1 USING ANN"}) {
        INFO(command);
        CHECK_THROWS_AS(QueryPlanner::plan(parse_find(command), stats, indexes), std::invalid_argument);
    }
    CHECK_THROWS_AS(QueryPlanner::plan(parse_find("FIND IMAGE WHERE base_stat_total > 0 USING INDEX"), stats),
                    std::invalid_argument);
}

TEST_CASE("Planner uses one vector space and shares planning with EXPLAIN", "[planner]") {
    const auto catalog = catalog_fixture();
    const auto& stats = catalog.statistics();
    const auto query = parse_find("FIND OBJECT SIMILAR TO 'CaseSensitive.ogg'");
    CHECK_THROWS_AS(QueryPlanner::plan(query, stats, indexes), std::invalid_argument);
    const auto inferred = QueryPlanner::plan(query, stats, indexes, MediaType::Audio);
    CHECK(inferred.modality == MediaType::Audio);
    CHECK(inferred.strategy == QueryStrategy::Exact);
    CHECK(std::get<std::string>(*query.similarity) == "CaseSensitive.ogg");
    CHECK_THROWS_AS(QueryPlanner::plan(parse_find("FIND IMAGE SIMILAR TO 2"), stats, indexes, MediaType::Audio),
                    std::invalid_argument);

    const auto explain = std::get<ExplainQuery>(QueryParser::parse("EXPLAIN FIND IMAGE SIMILAR TO 1 LIMIT 1"));
    CHECK(std::get<FindPlan>(QueryPlanner::plan(explain, stats, indexes)).strategy == QueryStrategy::Ann);
    const auto get = std::get<GetQuery>(QueryParser::parse("GET 42"));
    CHECK(QueryPlanner::plan(get).object_id == 42);
    const auto explain_get = std::get<ExplainQuery>(QueryParser::parse("EXPLAIN GET 42"));
    CHECK(std::get<PointLookupPlan>(QueryPlanner::plan(explain_get, stats)).object_id == 42);

    auto invalid = parse_find("FIND IMAGE WHERE hp > 1");
    invalid.predicates.front().attribute = "embedding_offset";
    CHECK_THROWS_AS(QueryPlanner::plan(invalid, {}), std::invalid_argument);
}
