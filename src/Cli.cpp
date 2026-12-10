#include "Cli.h"

#include "QueryEngine.h"
#include "QueryParser.h"

#include <exception>
#include <iomanip>
#include <istream>
#include <ostream>
#include <string>
#include <string_view>

namespace pokedb {
namespace {

constexpr std::string_view usage = "Usage: pokedb [--data-dir DATASET_ROOT]\n"
    "       pokedb --help\n"
    "The dataset root defaults to data. Enter one query per line.\n";

constexpr std::string_view commands =
    "FIND IMAGE|AUDIO|OBJECT [WHERE predicates] [SIMILAR TO reference]\n"
    "    [LIMIT k] [USING strategy]\n"
    "Strategies: AUTO, SCAN, INDEX, EXACT, ANN, FILTER_FIRST, VECTOR_FIRST\n"
    "GET object_id\n"
    "DELETE object_id (persists a logical deletion)\n"
    "EXPLAIN FIND ... | EXPLAIN GET object_id\n"
    "STATS\n"
    "HELP\n"
    "EXIT (end of input also exits)\n";

std::string_view strategy_name(QueryStrategy strategy) {
    switch (strategy) {
    case QueryStrategy::Auto: return "AUTO";
    case QueryStrategy::Scan: return "SCAN";
    case QueryStrategy::Index: return "INDEX";
    case QueryStrategy::Exact: return "EXACT";
    case QueryStrategy::Ann: return "ANN";
    case QueryStrategy::FilterFirst: return "FILTER_FIRST";
    case QueryStrategy::VectorFirst: return "VECTOR_FIRST";
    }
    return "UNKNOWN";
}

std::string_view media_name(std::optional<MediaType> modality) {
    if (!modality) {
        return "OBJECT";
    }
    return *modality == MediaType::Image ? "IMAGE" : "AUDIO";
}

void print_bound(std::ostream& output, std::string_view label, const std::optional<BPlusTree::Bound>& bound) {
    if (bound) {
        output << ' ' << label << '=' << bound->value << (bound->inclusive ? " (inclusive)" : " (exclusive)");
    }
}

void print_result(std::ostream& output, const FindResult& result) {
    output << "Results: " << result.matches.size() << " ["
           << strategy_name(result.plan.strategy);
    if (result.approximate) {
        output << ", approximate";
    }
    if (result.used_exact_fallback) {
        output << ", exact fallback";
    }
    output << "]\n";
    for (const auto& match : result.matches) {
        output << "object_id=" << match.object_id;
        if (match.similarity) {
            output << " similarity=" << std::setprecision(9) << *match.similarity;
        }
        output << '\n';
    }
}

void print_result(std::ostream& output, const std::optional<MediaRecord>& record) {
    if (!record) {
        output << "No live object found.\n";
        return;
    }
    output << "object_id=" << record->object_id << " pokemon_id=" << record->pokemon_id
           << " modality=" << media_name(record->media_type())
           << " size_bytes=" << record->size_bytes << " path=" << std::quoted(record->physical_location) << '\n';
}

void print_result(std::ostream& output, DeleteResult result) {
    output << (result.deleted ? "Object logically deleted.\n" : "No live object found.\n");
}

void print_result(std::ostream& output, const ExplainPlan& plan) {
    if (const auto* find = std::get_if<FindPlan>(&plan)) {
        output << "Plan: " << strategy_name(find->strategy)
               << " modality=" << media_name(find->modality) << " limit=";
        if (find->limit) {
            output << *find->limit;
        } else {
            output << "unbounded";
        }
        output << " population=" << find->population << " candidate_upper_bound=" << find->candidate_upper_bound;
        if (const auto& access = find->index_access) {
            output << " index_predicate=" << access->predicate_index + 1;
            print_bound(output, "lower", access->lower);
            print_bound(output, "upper", access->upper);
        }
        output << '\n';
    } else {
        output << "Plan: POINT_LOOKUP object_id=" << std::get<PointLookupPlan>(plan).object_id << '\n';
    }
}

void print_result(std::ostream& output, const EngineStatistics& stats) {
    const auto& catalog = stats.catalog;
    output << "Pokémon: " << catalog.pokemon << "\nLive images: " << catalog.images
           << "\nLive audio: " << catalog.audio << "\nDeleted objects: " << catalog.deleted_objects
           << "\nMetadata indexes:";
    for (const auto field : stats.indexes.metadata) {
        output << ' ' << field;
    }
    output << "\nImage ANN: " << (stats.indexes.image_ann ? "ready" : "disabled")
           << "\nAudio ANN: " << (stats.indexes.audio_ann ? "ready" : "disabled") << '\n';
}

void print_result(std::ostream& output, AdministrativeCommand command) {
    if (command == AdministrativeCommand::Help) {
        output << commands;
    }
}

int run_session(QueryEngine& engine, std::istream& input, std::ostream& output,
                std::ostream& errors, bool interactive) {
    bool query_failed = false;
    std::string line;
    for (;;) {
        if (interactive) {
            output << "pokedb> " << std::flush;
        }
        if (!std::getline(input, line)) {
            break;
        }
        if (line.find_first_not_of(" \t\r\n\v\f") == std::string::npos) {
            continue;
        }
        try {
            const auto result = engine.execute(QueryParser::parse(line));
            if (const auto* admin = std::get_if<AdministrativeCommand>(&result);
                admin && *admin == AdministrativeCommand::Exit) {
                return !interactive && query_failed ? 1 : 0;
            }
            std::visit([&](const auto& value) { print_result(output, value); }, result);
        } catch (const std::exception& error) {
            errors << "Query error: " << error.what() << '\n';
            query_failed = true;
        }
    }
    if (!input.eof() || input.bad()) {
        errors << "Unable to read query input.\n";
        return 1;
    }
    return !interactive && query_failed ? 1 : 0;
}

} // namespace

int run_cli(int argc, char* argv[], std::istream& input, std::ostream& output,
            std::ostream& errors, bool interactive) {
    std::filesystem::path dataset_root = "data";
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        output << usage << '\n' << commands;
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--data-dir" && *argv[2]) {
        dataset_root = argv[2];
    } else if (argc != 1) {
        errors << usage;
        return 2;
    }

    try {
        QueryEngine engine(dataset_root);
        return run_session(engine, input, output, errors, interactive);
    } catch (const std::exception& error) {
        errors << "PokéDB error for dataset " << std::quoted(dataset_root.string()) << ": " << error.what() << '\n';
        return 1;
    }
}

} // namespace pokedb
