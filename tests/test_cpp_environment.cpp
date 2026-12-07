#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <hnswlib/hnswlib.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <string>

TEST_CASE("JSON metadata parses and round-trips", "[environment][json]") {
    using nlohmann::json;

    const auto record = json::parse(R"({"pokemon_id":25,"name":"pikachu"})");

    CHECK(record.at("pokemon_id").get<int>() == 25);
    CHECK(record.at("name").get<std::string>() == "pikachu");
    CHECK(json::parse(record.dump()) == record);
}

TEST_CASE("HNSW finds the nearest normalized vector", "[environment][hnsw]") {
    const std::array<std::array<float, 2>, 3> vectors{{
        {1.0F, 0.0F},
        {0.0F, 1.0F},
        {-1.0F, 0.0F},
    }};
    const std::array<float, 2> query{0.8F, 0.6F};

    hnswlib::InnerProductSpace space(query.size());
    hnswlib::HierarchicalNSW<float> index(&space, vectors.size(), 4, 16, 42);
    for (std::size_t label = 0; label < vectors.size(); ++label) {
        index.addPoint(vectors[label].data(), label);
    }
    index.setEf(vectors.size());

    const auto matches = index.searchKnn(query.data(), 1);

    REQUIRE(matches.size() == 1);
    CHECK(matches.top().second == 0);
    CHECK(matches.top().first == Catch::Approx(0.2F));
}
