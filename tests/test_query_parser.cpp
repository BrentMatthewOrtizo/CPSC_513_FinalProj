#include "DatasetFixture.h"
#include "QueryParser.h"
#include "VectorIndex.h"

#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <string_view>
#include <vector>

using pokedb::FindQuery;
using pokedb::QueryParser;

TEST_CASE("Parser preserves typed predicates, similarity references, and overrides", "[parser]") {
    const auto parsed = QueryParser::parse(
        R"(fInD IMAGE WhErE PRIMARY_TYPE = 'Fire' AND base_stat_total >= 450 AND height_m < 1.5
           AND secondary_type IS NOT NULL SIMILAR TO "raw/images/Charizard.PNG" LIMIT 7 USING FILTER_FIRST;)");
    const auto& query = std::get<FindQuery>(parsed);
    CHECK(query.modality == pokedb::MediaType::Image);
    REQUIRE(query.predicates.size() == 4);
    CHECK(query.predicates[0].attribute == "PRIMARY_TYPE");
    CHECK(std::get<std::string>(query.predicates[0].value) == "Fire");
    CHECK(std::get<std::uint64_t>(query.predicates[1].value) == 450);
    CHECK(std::get<double>(query.predicates[2].value) == 1.5);
    CHECK(query.predicates[3].operation == pokedb::MetadataOperator::IsNotNull);
    REQUIRE(query.similarity);
    CHECK(std::get<std::string>(*query.similarity) == "raw/images/Charizard.PNG");
    CHECK(query.limit == 7);
    CHECK(query.strategy == pokedb::QueryStrategy::FilterFirst);
}

TEST_CASE("Parser preserves numeric boundaries and query defaults", "[parser]") {
    const auto query = std::get<FindQuery>(QueryParser::parse(
        "find object WHERE timestamp >= -9223372036854775808 AND is_legendary = FALSE"));
    CHECK_FALSE(query.modality);
    CHECK_FALSE(query.limit);
    CHECK(query.strategy == pokedb::QueryStrategy::Auto);
    REQUIRE(query.predicates.size() == 2);
    CHECK(std::get<std::int64_t>(query.predicates[0].value) == std::numeric_limits<std::int64_t>::min());
    CHECK_FALSE(std::get<bool>(query.predicates[1].value));

    const auto similarity = std::get<FindQuery>(QueryParser::parse(
        "FIND AUDIO SIMILAR TO 18446744073709551615 USING ANN"));
    REQUIRE(similarity.similarity);
    CHECK(std::get<std::uint64_t>(*similarity.similarity) == std::numeric_limits<std::uint64_t>::max());
    CHECK(similarity.limit == 10);
    CHECK(similarity.strategy == pokedb::QueryStrategy::Ann);

    CHECK(std::get<FindQuery>(QueryParser::parse("FIND OBJECT LIMIT 0")).limit == 0);
    const auto contains = std::get<FindQuery>(QueryParser::parse(
        "FIND IMAGE WHERE type CONTAINS 'flying' AND secondary_type IS NULL"));
    REQUIRE(contains.predicates.size() == 2);
    CHECK(contains.predicates[0].operation == pokedb::MetadataOperator::Contains);
    CHECK(contains.predicates[1].operation == pokedb::MetadataOperator::IsNull);
}

TEST_CASE("Parser recognizes administrative commands and explainable queries", "[parser]") {
    CHECK(std::get<pokedb::GetQuery>(QueryParser::parse("gEt 49;")).object_id == 49);
    CHECK(std::get<pokedb::DeleteQuery>(QueryParser::parse("DELETE 21")).object_id == 21);
    CHECK(std::get<pokedb::AdministrativeCommand>(QueryParser::parse("HELP")) == pokedb::AdministrativeCommand::Help);
    CHECK(std::get<pokedb::AdministrativeCommand>(QueryParser::parse("stats")) == pokedb::AdministrativeCommand::Stats);
    CHECK(std::get<pokedb::AdministrativeCommand>(QueryParser::parse("EXIT")) == pokedb::AdministrativeCommand::Exit);
    const auto get_plan = std::get<pokedb::ExplainQuery>(QueryParser::parse("EXPLAIN GET 49"));
    CHECK(std::get<pokedb::GetQuery>(get_plan.query).object_id == 49);
    const auto find_plan = std::get<pokedb::ExplainQuery>(QueryParser::parse("EXPLAIN FIND IMAGE USING INDEX"));
    CHECK(std::get<FindQuery>(find_plan.query).strategy == pokedb::QueryStrategy::Index);
}

TEST_CASE("Parser rejects malformed and unsupported queries with byte offsets", "[parser]") {
    for (const auto* text : {
             "", "FIND VIDEO", "GET -1", "DELETE 1.5", "EXPLAIN DELETE 1", "HELP; EXIT",
             "FIND OBJECT WHERE embedding_offset = 0", "FIND IMAGE WHERE hp = '45'",
             "FIND IMAGE WHERE name = 'Pikachu", "FIND IMAGE WHERE hp >= 1e", "FIND IMAGE WHERE hp >= 1e999",
             "FIND IMAGE WHERE type CONTAINS 'wood'", "FIND IMAGE WHERE hp = 45 AND",
             "FIND IMAGE SIMILAR TO ''", "FIND IMAGE USING AUTOMATIC", "FIND IMAGE LIMIT -1",
             "FIND IMAGE LIMIT 5 WHERE hp = 45", "GET 18446744073709551616", "FIND IMAGE LIMIT 3.5",
         }) {
        CAPTURE(text);
        CHECK_THROWS_AS(QueryParser::parse(text), pokedb::QueryParseError);
    }

    try {
        static_cast<void>(QueryParser::parse("FIND VIDEO"));
        FAIL("expected parse error");
    } catch (const pokedb::QueryParseError& error) {
        CHECK(error.offset() == 5);
        CHECK(std::string_view(error.what()).find("expected IMAGE, AUDIO, or OBJECT") != std::string_view::npos);
    }
}

TEST_CASE("Parsed predicates and limits feed catalog-filtered exact retrieval", "[parser][vector]") {
    const auto dataset = pokedb::test::sample_dataset();
    const pokedb::MetadataCatalog catalog(dataset.pokemon, dataset.media);
    const pokedb::VectorIndex index(dataset, pokedb::MediaType::Image);
    const auto query = std::get<FindQuery>(QueryParser::parse(
        "FIND IMAGE WHERE primary_type = 'GRASS' SIMILAR TO 'example.png' LIMIT 1 USING FILTER_FIRST"));

    std::vector<std::uint64_t> candidates;
    for (const auto* match : catalog.search(query.predicates, query.modality)) {
        candidates.push_back(match->object_id);
    }
    const auto query_vector = std::span(dataset.image_embeddings).first(index.dimension());
    const auto results = index.search_exact(query_vector, *query.limit, std::nullopt,
                                            std::span<const std::uint64_t>(candidates));
    REQUIRE(results.size() == 1);
    CHECK(results.front().object_id == 1);
}
