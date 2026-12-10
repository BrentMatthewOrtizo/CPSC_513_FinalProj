#include "QueryEngine.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#ifdef __linux__
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace pokedb {

class BenchmarkAccess {
public:
    static void search_breadth(VectorIndex& index, std::size_t breadth) {
        index.set_benchmark_search_breadth(breadth);
    }

    static std::size_t serialized_size(const VectorIndex& index) {
        return index.benchmark_serialized_size();
    }

    static auto measure_work(QueryEngine& engine, const FindQuery& query) {
        QueryEngine::AnnWork work;
        engine.benchmark_ann_work_ = &work;
        try {
            auto result = std::get<FindResult>(engine.execute(query));
            engine.benchmark_ann_work_ = nullptr;
            return std::pair{std::move(result), work};
        } catch (...) {
            engine.benchmark_ann_work_ = nullptr;
            throw;
        }
    }
};

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Id = std::uint64_t;
constexpr unsigned seed = 42;
constexpr std::array top_k{1U, 5U, 10U, 20U};
constexpr std::array selectivity_targets{1U, 5U, 10U, 25U, 50U, 100U};

struct Controls {
    unsigned warmups = 20;
    unsigned queries = 100;
    unsigned repetitions = 10;
    unsigned builds = 3;
};

struct Config {
    std::string_view workload;
    std::string_view strategy;
    std::string_view modality = "all";
    unsigned k = 0;
    unsigned target = 0;
    unsigned order = 0;
    unsigned m = 0;
    unsigned ef_construction = 0;
    unsigned ef_search = 0;
};

struct Metrics {
    std::string_view actual{};
    std::optional<double> selectivity{};
    std::optional<double> recall{};
    std::optional<double> completeness{};
    std::optional<std::size_t> candidates{};
    std::optional<std::size_t> rounds{};
    std::optional<bool> fallback{};
    std::optional<std::size_t> index_bytes{};
    std::optional<std::size_t> rss_bytes{};
    std::string_view size_kind{};
};

std::string_view strategy_name(QueryStrategy strategy) {
    switch (strategy) {
    case QueryStrategy::Scan: return "SCAN";
    case QueryStrategy::Index: return "INDEX";
    case QueryStrategy::Exact: return "EXACT";
    case QueryStrategy::Ann: return "ANN";
    case QueryStrategy::FilterFirst: return "FILTER_FIRST";
    case QueryStrategy::VectorFirst: return "VECTOR_FIRST";
    case QueryStrategy::Auto: return "AUTO";
    }
    throw std::logic_error("Unknown strategy");
}

void require(bool condition, std::string_view description) {
    if (!condition) {
        throw std::runtime_error(std::string(description));
    }
}

double elapsed_us(Clock::time_point start) {
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

std::optional<std::size_t> rss_bytes() {
#ifdef __linux__
    std::ifstream statm("/proc/self/statm");
    std::size_t total, resident;
    const auto page_size = sysconf(_SC_PAGESIZE);
    if (statm >> total >> resident && page_size > 0) {
        return resident * static_cast<std::size_t>(page_size);
    }
#endif
    return std::nullopt;
}

class Samples {
public:
    Samples(const fs::path& path, Controls controls)
        : output_(path), controls_(controls) {
        output_.exceptions(std::ios::failbit | std::ios::badbit);
        output_ << std::setprecision(12)
            << "workload,strategy,modality,k,target_pct,tree_order,m,ef_construction,ef_search,query,repeat,"
               "latency_us,actual_strategy,selectivity,recall,completeness,candidates,ann_rounds,"
               "exact_fallback,index_bytes,process_rss_bytes,index_size_kind\n";
    }

    void write(Config config, std::size_t query, unsigned repeat, double time, const Metrics& metrics = {}) {
        output_ << config.workload << ',' << config.strategy << ',' << config.modality << ',' << config.k
                << ',' << config.target << ',' << config.order << ',' << config.m << ',' << config.ef_construction
                << ',' << config.ef_search << ',' << query << ',' << repeat << ',' << time << ',' << metrics.actual;
        append(metrics.selectivity);
        append(metrics.recall);
        append(metrics.completeness);
        append(metrics.candidates);
        append(metrics.rounds);
        append(metrics.fallback);
        append(metrics.index_bytes);
        append(metrics.rss_bytes);
        output_ << ',' << metrics.size_kind << '\n';
    }

    template<typename Operation>
    void queries(Config config, const std::vector<Metrics>& metrics, Operation operation) {
        std::vector<std::size_t> order(metrics.size());
        std::iota(order.begin(), order.end(), 0);
        std::mt19937 rng(seed);
        std::shuffle(order.begin(), order.end(), rng);
        for (unsigned i = 0; i < controls_.warmups; ++i) {
            expected_nonempty_ += operation(order[i % order.size()]);
        }
        for (unsigned repeat = 0; repeat < controls_.repetitions; ++repeat) {
            std::shuffle(order.begin(), order.end(), rng);
            for (const auto query : order) {
                const auto start = Clock::now();
                auto result = operation(query);
                const auto time = elapsed_us(start);
                expected_nonempty_ += result;
                write(config, query, repeat, time, metrics[query]);
            }
        }
    }

    void close() { output_.close(); }
    [[nodiscard]] Controls controls() const { return controls_; }
    [[nodiscard]] std::size_t result_rows() const { return expected_nonempty_; }

private:
    template<typename T>
    void append(std::optional<T> value) {
        output_ << ',';
        if (value) {
            output_ << *value;
        }
    }
    std::ofstream output_;
    Controls controls_;
    std::size_t expected_nonempty_ = 0;
};

std::vector<const MediaRecord*> sample_rows(std::vector<const MediaRecord*> rows, unsigned limit) {
    std::ranges::sort(rows, {}, &MediaRecord::object_id);
    std::mt19937 rng(seed);
    std::shuffle(rows.begin(), rows.end(), rng);
    rows.resize(std::min<std::size_t>(rows.size(), limit));
    return rows;
}

template<typename Range>
std::vector<Id> ids(const Range& matches) {
    std::vector<Id> result;
    result.reserve(matches.size());
    for (const auto& match : matches) {
        result.push_back(match.object_id);
    }
    return result;
}

std::optional<double> recall(const std::vector<Id>& truth, const std::vector<Id>& retrieved) {
    if (truth.empty()) {
        require(retrieved.empty(), "Unexpected results for an empty ground truth");
        return std::nullopt;
    }
    return static_cast<double>(std::ranges::count_if(truth, [&](Id id) {
        return std::ranges::find(retrieved, id) != retrieved.end();
    })) / truth.size();
}

std::unique_ptr<BPlusTree> make_tree(const std::vector<const MediaRecord*>& rows,
                                    const MetadataCatalog& catalog, unsigned order, bool point) {
    auto tree = std::make_unique<BPlusTree>(order);
    for (const auto* row : rows) {
        const auto key = point ? row->object_id : catalog.find_pokemon(row->pokemon_id)->base_stat_total();
        tree->insert(key, row->object_id);
    }
    return tree;
}

void benchmark_metadata(Samples& samples, QueryEngine& engine, const MetadataCatalog& catalog,
                        const std::vector<const MediaRecord*>& rows, bool parameter_sweeps) {
    const auto chosen = sample_rows(rows, samples.controls().queries);
    const auto lookup_scan = [&](std::size_t i) {
        return std::ranges::find(rows, chosen[i]->object_id, &MediaRecord::object_id);
    };
    std::vector<Metrics> scan_metrics, point_metrics(chosen.size(), Metrics{.candidates = 1});
    for (std::size_t i = 0; i < chosen.size(); ++i) {
        scan_metrics.push_back(Metrics{.candidates = static_cast<std::size_t>(lookup_scan(i) - rows.begin()) + 1});
    }
    samples.queries({"W1", "SCAN"}, scan_metrics, [&](auto i) { return lookup_scan(i) != rows.end(); });
    const auto point_tree = make_tree(rows, catalog, 32, true);
    for (const auto* row : chosen) {
        require(point_tree->lookup(row->object_id) == std::vector<Id>{row->object_id}, "W1 point lookup mismatch");
    }
    samples.queries({"W1", "BPLUS", "all", 0, 0, 32}, point_metrics,
                    [&](auto i) { return point_tree->lookup(chosen[i]->object_id).size(); });

    std::vector<std::uint64_t> keys;
    for (const auto* row : rows) {
        keys.push_back(catalog.find_pokemon(row->pokemon_id)->base_stat_total());
    }
    std::ranges::sort(keys);

    for (const auto target : selectivity_targets) {
        const auto width = std::max<std::size_t>(1, (keys.size() * target + 99) / 100);
        std::vector<FindQuery> queries;
        std::vector<Metrics> index_metrics, metadata_scan_metrics;
        std::vector<std::vector<Id>> expected;
        std::optional<std::pair<std::uint64_t, std::uint64_t>> previous;
        for (unsigned i = 0; i < samples.controls().queries; ++i) {
            const auto denominator = std::max(1U, samples.controls().queries - 1);
            const auto start = (keys.size() - width) * i / denominator;
            const std::pair bounds{keys[start], keys[start + width - 1]};
            if (bounds == previous) {
                continue;
            }
            previous = bounds;
            FindQuery query;
            query.predicates = {{"base_stat_total", MetadataOperator::GreaterEqual, bounds.first},
                                {"base_stat_total", MetadataOperator::LessEqual, bounds.second}};
            query.strategy = QueryStrategy::Scan;
            const auto scan = std::get<FindResult>(engine.execute(query));
            query.strategy = QueryStrategy::Index;
            const auto index = std::get<FindResult>(engine.execute(query));
            require(ids(scan.matches) == ids(index.matches), "W2 indexed output differs from scan");
            const auto fraction = static_cast<double>(scan.matches.size()) / rows.size();
            const auto entries = keys.end() - std::ranges::lower_bound(keys, bounds.first);
            metadata_scan_metrics.push_back(Metrics{.selectivity = fraction, .candidates = rows.size()});
            index_metrics.push_back(Metrics{.selectivity = fraction, .candidates = static_cast<std::size_t>(entries)});
            queries.push_back(std::move(query));
            expected.push_back(ids(scan.matches));
        }
        for (const auto strategy : {QueryStrategy::Scan, QueryStrategy::Index}) {
            for (auto& query : queries) {
                query.strategy = strategy;
            }
            auto& metrics = strategy == QueryStrategy::Scan ? metadata_scan_metrics : index_metrics;
            samples.queries({"W2", strategy_name(strategy), "all", 0, target}, metrics, [&](auto i) {
                return std::get<FindResult>(engine.execute(queries[i])).matches.size();
            });
        }
        if (parameter_sweeps && target == 10) {
            for (auto order : {5U, 16U, 32U, 64U}) {
                const auto tree = make_tree(rows, catalog, order, false);
                const auto point = make_tree(rows, catalog, order, true);
                const auto range = [&](std::size_t i) {
                    return tree->range(BPlusTree::Bound{std::get<std::uint64_t>(queries[i].predicates[0].value)},
                                       BPlusTree::Bound{std::get<std::uint64_t>(queries[i].predicates[1].value)});
                };
                for (std::size_t i = 0; i < queries.size(); ++i) {
                    auto actual = range(i);
                    std::ranges::sort(actual);
                    require(actual == expected[i], "W6 tree range differs from scan");
                    index_metrics[i].candidates = actual.size();
                }
                samples.queries({"W6", "RANGE", "all", 0, target, order}, index_metrics,
                                [&](auto i) { return range(i).size(); });
                samples.queries({"W6", "POINT", "all", 0, 0, order}, point_metrics,
                                [&](auto i) { return point->lookup(chosen[i]->object_id).size(); });
            }
        }
    }

    for (auto order : {5U, 16U, 32U, 64U}) {
        for (unsigned repeat = 0; repeat < samples.controls().builds; ++repeat) {
            const auto start = Clock::now();
            const auto tree = make_tree(rows, catalog, order, false);
            const auto time = elapsed_us(start);
            samples.write({"W8", "BPLUS_BUILD", "all", 0, 0, order}, 0, repeat, time,
                Metrics{.index_bytes = tree->size() * 2 * sizeof(Id), .rss_bytes = rss_bytes(),
                        .size_kind = "leaf_key_payload_lower_bound"});
        }
    }
}

std::span<const float> embedding(const StoredDataset& dataset, const MediaRecord& row) {
    const std::span<const float> storage = row.media_type() == MediaType::Image
        ? dataset.image_embeddings : dataset.audio_embeddings;
    return storage.subspan(row.embedding_offset / sizeof(float), row.embedding_dimension);
}

void benchmark_vectors(Samples& samples, const StoredDataset& dataset, MediaType modality,
                       const std::vector<const MediaRecord*>& chosen, bool parameter_sweeps) {
    const auto name = modality == MediaType::Image ? "image" : "audio";
    VectorIndex index(dataset, modality);
    std::vector<std::vector<Id>> truth;
    for (const auto* row : chosen) {
        truth.push_back(ids(index.search_exact(embedding(dataset, *row), top_k.back(), row->object_id)));
    }
    for (const auto k : top_k) {
        const std::vector<Metrics> metrics(chosen.size(), Metrics{.candidates = index.size() - 1});
        samples.queries({"W3", "EXACT", name, k}, metrics, [&](auto i) {
            return index.search_exact(embedding(dataset, *chosen[i]), k, chosen[i]->object_id).size();
        });
    }

    std::vector<HnswSettings> settings{{}};
    if (parameter_sweeps) {
        for (auto m : {8U, 16U, 32U}) {
            for (auto ef : {100U, 200U}) {
                if (m != 16 || ef != 200) {
                    settings.push_back({m, ef, 50, seed});
                }
            }
        }
    }
    for (const auto& setting : settings) {
        const auto m = static_cast<unsigned>(setting.m);
        const auto ef_c = static_cast<unsigned>(setting.ef_construction);
        for (unsigned repeat = 0; repeat < samples.controls().builds; ++repeat) {
            // Destroy the previous graph before timing a fresh build.
            const auto prepare_start = Clock::now();
            VectorIndex fresh(dataset, modality);
            const auto preparation = elapsed_us(prepare_start);
            if (m == 16 && ef_c == 200) {
                samples.write({"W8", "VECTOR_PREP", name}, 0, repeat, preparation,
                              Metrics{.index_bytes = fresh.size() * fresh.dimension() * sizeof(float),
                                      .rss_bytes = rss_bytes(), .size_kind = "normalized_vector_payload"});
            }
            const auto start = Clock::now();
            fresh.build_ann(setting);
            const auto time = elapsed_us(start);
            samples.write({"W8", "HNSW_BUILD", name, 0, 0, 0, m, ef_c}, 0, repeat, time,
                          Metrics{.index_bytes = BenchmarkAccess::serialized_size(fresh), .rss_bytes = rss_bytes(),
                                  .size_kind = "serialized_graph"});
            if (repeat + 1 != samples.controls().builds) {
                continue;
            }
            const auto measure = [&](unsigned k, unsigned ef) {
                BenchmarkAccess::search_breadth(fresh, ef);
                std::vector<Metrics> metrics;
                for (std::size_t i = 0; i < chosen.size(); ++i) {
                    const auto expected = std::min<std::size_t>(truth[i].size(), k);
                    const auto actual = ids(fresh.search_ann(embedding(dataset, *chosen[i]), k, chosen[i]->object_id));
                    require(std::ranges::find(actual, chosen[i]->object_id) == actual.end(), "ANN returned self-match");
                    metrics.push_back(Metrics{.recall = recall({truth[i].begin(), truth[i].begin() + expected}, actual),
                                              .candidates = actual.size()});
                }
                samples.queries({"W4", "ANN", name, k, 0, 0, m, ef_c, ef}, metrics, [&](auto i) {
                    return fresh.search_ann(embedding(dataset, *chosen[i]), k, chosen[i]->object_id).size();
                });
            };
            if (m == 16 && ef_c == 200) {
                for (auto k : top_k) {
                    measure(k, 50);
                }
                for (auto ef : {10U, 25U, 100U, 200U}) {
                    measure(10, ef);
                }
            } else {
                measure(10, 50);
            }
        }
    }
}

void benchmark_hybrid(Samples& samples, QueryEngine& engine, MediaType modality,
                      const MetadataCatalog& catalog, const std::vector<const MediaRecord*>& all,
                      const std::vector<const MediaRecord*>& chosen) {
    constexpr unsigned k = 10;
    const auto name = modality == MediaType::Image ? "image" : "audio";
    std::vector<std::uint64_t> keys;
    std::unordered_map<Id, std::uint64_t> object_keys;
    for (const auto* row : all) {
        const auto key = catalog.find_pokemon(row->pokemon_id)->base_stat_total();
        keys.push_back(key);
        object_keys.emplace(row->object_id, key);
    }
    std::ranges::sort(keys);
    for (const auto target : selectivity_targets) {
        const auto count = std::max<std::size_t>(1, (keys.size() * target + 99) / 100);
        const auto threshold = keys[keys.size() - count];
        const auto eligible = static_cast<std::size_t>(keys.end() - std::ranges::lower_bound(keys, threshold));
        const auto fraction = static_cast<double>(eligible) / all.size();
        std::vector<FindQuery> queries;
        std::vector<std::vector<Id>> truth;
        for (const auto* row : chosen) {
            FindQuery query{modality, {{"base_stat_total", MetadataOperator::GreaterEqual, threshold}},
                            SimilarityReference{row->object_id}, k, QueryStrategy::FilterFirst};
            auto exact = ids(std::get<FindResult>(engine.execute(query)).matches);
            const auto eligible_except_self = eligible - (object_keys.at(row->object_id) >= threshold);
            require(exact.size() == std::min<std::size_t>(k, eligible_except_self), "Filtered exact is incomplete");
            truth.push_back(std::move(exact));
            queries.push_back(std::move(query));
        }
        for (const auto strategy : {QueryStrategy::FilterFirst, QueryStrategy::VectorFirst, QueryStrategy::Auto}) {
            std::vector<Metrics> metrics;
            for (std::size_t i = 0; i < queries.size(); ++i) {
                auto& query = queries[i];
                query.strategy = strategy;
                const auto [result, work] = BenchmarkAccess::measure_work(engine, query);
                const auto actual = ids(result.matches);
                require(std::ranges::all_of(actual, [&](auto id) {
                    return id != chosen[i]->object_id && object_keys.at(id) >= threshold;
                }), "Hybrid query returned a nonmatching object");
                require(actual.size() == truth[i].size(), "Hybrid query is incomplete");
                if (!result.approximate) {
                    require(actual == truth[i], "Hybrid exact results differ from filtered ground truth");
                }
                const auto eligible_except_self = eligible - (object_keys.at(chosen[i]->object_id) >= threshold);
                metrics.push_back(Metrics{
                    .actual = strategy_name(result.plan.strategy), .selectivity = fraction,
                    .recall = recall(truth[i], actual),
                    .completeness = truth[i].empty() ? std::nullopt
                        : std::optional{static_cast<double>(actual.size()) / truth[i].size()},
                    .candidates = work.rounds ? work.candidates : eligible_except_self,
                    .rounds = work.rounds, .fallback = result.used_exact_fallback});
            }
            samples.queries({strategy == QueryStrategy::Auto ? "W7" : "W5", strategy_name(strategy),
                            name, k, target}, metrics, [&](auto i) {
                return std::get<FindResult>(engine.execute(queries[i])).matches.size();
            });
        }
    }
}

std::uintmax_t storage_bytes(const fs::path& root) {
    std::uintmax_t size = 0;
    if (!fs::exists(root)) {
        return size;
    }
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (entry.is_regular_file()) {
            size += entry.file_size();
        }
    }
    return size;
}

void check_deletion(Samples& samples, const StoredDataset& dataset, const fs::path& output) {
    const auto root = output / "correctness-fixture";
    auto fixture = dataset;
    fixture.kind = DatasetKind::Synthetic;
    for (auto& row : fixture.media) {
        row.physical_location.clear();
    }
    StorageManager::save(root, fixture);
    const auto found = std::ranges::find_if(fixture.media, [](const auto& row) { return !row.is_deleted; });
    const auto id = found->object_id;
    const auto alternate = std::ranges::find_if(fixture.media, [&](const auto& row) {
        return !row.is_deleted && row.media_type() == found->media_type() && row.object_id != id;
    });
    require(alternate != fixture.media.end(), "Deletion check requires two live objects in one modality");
    const auto modality = found->media_type();
    const auto check_absent = [&](QueryEngine& engine) {
        require(!std::get<std::optional<MediaRecord>>(engine.execute(GetQuery{id})), "Deleted object still live");
        FindQuery metadata{modality, {{"object_id", MetadataOperator::Equal, id}}, {}, {}, QueryStrategy::Scan};
        require(std::get<FindResult>(engine.execute(metadata)).matches.empty(), "Deleted object in metadata results");
        const FindQuery indexed{modality, {{"base_stat_total", MetadataOperator::GreaterEqual, Id{0}}},
                                {}, {}, QueryStrategy::Index};
        const auto index_result = std::get<FindResult>(engine.execute(indexed));
        require(std::ranges::find(index_result.matches, id, &QueryMatch::object_id) == index_result.matches.end(),
                "Deleted object in indexed results");
        for (const auto strategy : {QueryStrategy::Exact, QueryStrategy::Ann}) {
            const FindQuery find{modality, {}, SimilarityReference{alternate->object_id},
                                 fixture.media.size(), strategy};
            const auto result = std::get<FindResult>(engine.execute(find));
            require(std::ranges::find(result.matches, id, &QueryMatch::object_id) == result.matches.end(),
                    "Deleted object in vector results");
        }
        try {
            static_cast<void>(engine.execute(FindQuery{modality, {}, SimilarityReference{id}, 1, QueryStrategy::Exact}));
            throw std::runtime_error("Deleted object resolved as a similarity reference");
        } catch (const std::invalid_argument&) {
            // A tombstone cannot resolve as a similarity reference.
        }
    };
    {
        QueryEngine engine(root);
        require(std::get<std::optional<MediaRecord>>(engine.execute(GetQuery{id})).has_value(), "Fixture lacks live object");
        require(std::get<DeleteResult>(engine.execute(DeleteQuery{id})).deleted, "Logical deletion failed");
        check_absent(engine);
        samples.write({"W10", "PASS"}, 0, 0, 0);
    }
    QueryEngine reopened(root);
    require(std::get<std::optional<MediaRecord>>(reopened.execute(GetQuery{alternate->object_id})).has_value(),
            "Surviving object missing after restart");
    check_absent(reopened);
    samples.write({"W11", "PASS"}, 0, 0, 0);
}

nlohmann::json runtime_environment() {
    nlohmann::json info{{"build", POKEDB_BENCH_BUILD}, {"compiler", POKEDB_BENCH_COMPILER},
                        {"hnswlib", "0.8.0"}, {"nlohmann_json", "3.12.0"}};
#ifdef __linux__
    utsname system{};
    if (uname(&system) == 0) {
        info["os"] = system.sysname;
        info["kernel"] = system.release;
        info["architecture"] = system.machine;
    }
    std::ifstream cpu("/proc/cpuinfo");
    std::string line;
    while (std::getline(cpu, line)) {
        if (line.starts_with("model name")) {
            info["cpu"] = line.substr(line.find(':') + 2);
            break;
        }
    }
    std::ifstream memory("/proc/meminfo");
    std::getline(memory, line);
    info["memory"] = line;
#endif
    return info;
}

void run(const fs::path& root, const fs::path& output, bool smoke, bool parameter_sweeps, bool correctness) {
    const auto dataset = StorageManager::load(root);
    const MetadataCatalog catalog(dataset.pokemon, dataset.media);
    const auto rows = catalog.search();
    const auto images = catalog.search({}, MediaType::Image);
    const auto audio = catalog.search({}, MediaType::Audio);
    require(!images.empty() && !audio.empty(), "Benchmarks require live objects in both modalities");
    require(!fs::exists(output) && !fs::is_symlink(output), "Benchmark output directory already exists");
    fs::create_directories(output);
    const auto controls = smoke ? Controls{1, 3, 1, 1} : Controls{};
    Samples samples(output / "samples.csv", controls);
    {
        // Metadata-only benchmarking does not pay HNSW build costs in the timed operations.
        QueryEngine engine(root, false);
        benchmark_metadata(samples, engine, catalog, rows, parameter_sweeps);
    }
    const auto image_queries = sample_rows(images, controls.queries);
    const auto audio_queries = sample_rows(audio, controls.queries);
    benchmark_vectors(samples, dataset, MediaType::Image, image_queries, parameter_sweeps);
    benchmark_vectors(samples, dataset, MediaType::Audio, audio_queries, parameter_sweeps);
    {
        QueryEngine engine(root);
        benchmark_hybrid(samples, engine, MediaType::Image, catalog, images, image_queries);
        benchmark_hybrid(samples, engine, MediaType::Audio, catalog, audio, audio_queries);
    }
    if (correctness) {
        check_deletion(samples, dataset, output);
    }
    samples.close();
    std::ifstream source_manifest(root / "processed/manifest.json");
    const auto manifest = nlohmann::json::parse(source_manifest);
    std::unordered_set<fs::path> payloads;
    std::uintmax_t payload_bytes = 0;
    for (const auto& row : dataset.media) {
        if (!row.physical_location.empty()) {
            const auto path = fs::weakly_canonical(root / row.physical_location);
            if (payloads.insert(path).second && fs::is_regular_file(path)) {
                payload_bytes += fs::file_size(path);
            }
        }
    }
    auto run_info = runtime_environment();
    run_info.update(nlohmann::json{
        {"dataset", manifest}, {"seed", seed}, {"smoke", smoke}, {"parameter_sweeps", parameter_sweeps},
        {"correctness", correctness}, {"warmups", controls.warmups}, {"distinct_queries_max", controls.queries},
        {"repetitions", controls.repetitions}, {"build_repetitions", controls.builds}, {"threads", 1},
        {"processed_bytes", storage_bytes(root / "processed")}, {"raw_payload_bytes", payload_bytes},
        {"observed_result_rows", samples.result_rows()}
    });
    std::ofstream metadata(output / "run.json");
    metadata.exceptions(std::ios::failbit | std::ios::badbit);
    metadata << run_info.dump(2) << '\n';
    metadata.close();
}

void self_test() {
    require(recall({1, 2}, {2, 3}) == 0.5, "Recall must count exact IDs recovered");
    require(!recall({}, {}), "Empty ground truth must be excluded from recall");
    require(recall({1}, {}) == 0.0, "Empty retrieval must score zero against nonempty truth");
}

} // namespace
} // namespace pokedb

int main(int argc, char* argv[]) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--self-test") {
            pokedb::self_test();
            return 0;
        }
        if (argc < 3) {
            std::cerr << "Usage: pokedb_benchmark DATASET_ROOT OUTPUT_DIR [--smoke] [--parameter-sweeps] [--correctness]\n";
            return 2;
        }
        bool smoke = false, parameter_sweeps = false, correctness = false;
        for (int i = 3; i < argc; ++i) {
            const std::string_view option(argv[i]);
            if (option == "--smoke") {
                smoke = true;
            } else if (option == "--parameter-sweeps") {
                parameter_sweeps = true;
            } else if (option == "--correctness") {
                correctness = true;
            } else {
                throw std::invalid_argument("Unknown option: " + std::string(option));
            }
        }
        pokedb::run(argv[1], argv[2], smoke, parameter_sweeps, correctness);
        std::cout << "Wrote benchmark results to " << argv[2] << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Benchmark failed: " << error.what() << '\n';
        return 1;
    }
}
