#include "Cli.h"
#include "DatasetFixture.h"

#include <catch2/catch_test_macros.hpp>

#include <sstream>

namespace {

bool contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

struct Session {
    int status;
    std::string output;
    std::string errors;
};

Session run(std::vector<std::string> args, std::string_view script = {}, bool interactive = false) {
    std::vector<char*> argv;
    argv.reserve(args.size());
    for (auto& arg : args) {
        argv.push_back(arg.data());
    }
    std::istringstream input{std::string(script)};
    std::ostringstream output;
    std::ostringstream errors;
    const auto status = pokedb::run_cli(static_cast<int>(argv.size()), argv.data(), input, output, errors, interactive);
    return {status, output.str(), errors.str()};
}

void save_fixture(const std::filesystem::path& root) {
    auto data = pokedb::test::sample_dataset();
    data.media.front().physical_location = "raw/images/Bulbasaur.png";
    data.media.back().is_deleted = false;
    pokedb::StorageManager::save(root, data);
}

} // namespace

TEST_CASE("CLI displays help and reports invalid arguments and dataset failures", "[cli]") {
    const auto help = run({"pokedb", "--help"});
    CHECK(help.status == 0);
    CHECK(contains(help.output, "Usage: pokedb [--data-dir DATASET_ROOT]"));
    CHECK(contains(help.output, "DELETE object_id"));
    CHECK(help.errors.empty());

    const auto invalid = run({"pokedb", "--data-dir"});
    CHECK(invalid.status == 2);
    CHECK(invalid.output.empty());
    CHECK(contains(invalid.errors, "Usage: pokedb"));

    const pokedb::test::DatasetFixture fixture;
    const auto missing = run({"pokedb", "--data-dir", fixture.root.string()});
    CHECK(missing.status == 1);
    CHECK(missing.output.empty());
    CHECK(contains(missing.errors, "PokéDB error for dataset"));
}

TEST_CASE("CLI reports results, plans, and statistics without prompts in batch mode", "[cli]") {
    const pokedb::test::DatasetFixture fixture;
    save_fixture(fixture.root);
    const auto session = run({"pokedb", "--data-dir", fixture.root.string()},
        " \t\r\n"
        "HELP\r\n"
        "GET 1\n"
        "FIND IMAGE WHERE base_stat_total >= 315 USING INDEX;\n"
        "EXPLAIN FIND IMAGE WHERE base_stat_total > 300 LIMIT 0 USING INDEX\n"
        "EXPLAIN GET 2\n"
        "FIND IMAGE SIMILAR TO 1 LIMIT 1 USING ANN\n"
        "FIND IMAGE WHERE primary_type = 'water' SIMILAR TO 1 LIMIT 2 USING VECTOR_FIRST\n"
        "STATS\n"
        "EXIT\n"
        "DELETE 1\n");
    CHECK(session.status == 0);
    CHECK(session.errors.empty());
    CHECK_FALSE(contains(session.output, "pokedb>"));
    CHECK(contains(session.output, "EXPLAIN FIND ..."));
    CHECK(contains(session.output, "object_id=1 pokemon_id=1 modality=IMAGE size_bytes=0 path=\"raw/images/Bulbasaur.png\""));
    CHECK(contains(session.output, "Results: 1 [INDEX]\nobject_id=1\n"));
    CHECK(contains(session.output, "Plan: INDEX modality=IMAGE limit=0"));
    CHECK(contains(session.output, "index_predicate=1 lower=300 (exclusive)"));
    CHECK(contains(session.output, "Plan: POINT_LOOKUP object_id=2"));
    CHECK(contains(session.output, "Results: 1 [ANN, approximate]\nobject_id=7 similarity=0"));
    CHECK(contains(session.output, "Results: 0 [VECTOR_FIRST, exact fallback]"));
    CHECK(contains(session.output, "Live images: 2"));
    CHECK(contains(session.output, "Metadata indexes: base_stat_total"));
    CHECK(contains(session.output, "Audio ANN: ready"));
    CHECK_FALSE(pokedb::StorageManager::load(fixture.root).media.front().is_deleted);
}

TEST_CASE("CLI continues after bad queries and persists deletes before EOF", "[cli]") {
    const pokedb::test::DatasetFixture fixture;
    save_fixture(fixture.root);
    const auto session = run({"pokedb", "--data-dir", fixture.root.string()},
        "FIND\nFIND IMAGE SIMILAR TO 999\nDELETE 1\nGET 1");
    CHECK(session.status == 1);
    CHECK(contains(session.errors, "Query error: At byte"));
    CHECK(contains(session.errors, "Similarity reference is missing or deleted: 999"));
    CHECK(session.output == "Object logically deleted.\nNo live object found.\n");
    CHECK(pokedb::StorageManager::load(fixture.root).media.front().is_deleted);

    const auto interactive = run({"pokedb", "--data-dir", fixture.root.string()}, "FIND\nEXIT\n", true);
    CHECK(interactive.status == 0);
    CHECK(interactive.output == "pokedb> pokedb> ");
    CHECK(contains(interactive.errors, "Query error:"));
}
