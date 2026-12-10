#pragma once

#include "QueryPlanner.h"
#include "StorageManager.h"
#include "VectorIndex.h"

namespace pokedb {

struct QueryMatch {
    std::uint64_t object_id;
    std::optional<double> similarity;
};

struct FindResult {
    FindPlan plan;
    std::vector<QueryMatch> matches;
    bool approximate = false;
    bool used_exact_fallback = false;
};

struct DeleteResult { bool deleted; };

struct EngineStatistics {
    CatalogStatistics catalog;
    PlannerIndexes indexes;
};

using QueryResult = std::variant<FindResult, std::optional<MediaRecord>, DeleteResult,
                                 ExplainPlan, EngineStatistics, AdministrativeCommand>;

class QueryEngine {
public:
    explicit QueryEngine(const std::filesystem::path& dataset_root, bool enable_ann = true);
    [[nodiscard]] QueryResult execute(const Query& query);

private:
    friend class BenchmarkAccess;
    struct AnnWork {
        std::size_t rounds = 0;
        std::size_t candidates = 0;
    };
    mutable AnnWork* benchmark_ann_work_ = nullptr;
    struct Reference {
        MediaType modality;
        std::optional<std::uint64_t> object_id;
        std::vector<float> external_vector;
    };

    QueryEngine(std::filesystem::path root, StoredDataset dataset, bool enable_ann);
    [[nodiscard]] const VectorIndex& vectors(MediaType modality) const;
    [[nodiscard]] PlannerIndexes available_indexes() const;
    [[nodiscard]] Reference resolve_reference(const FindQuery& query) const;
    [[nodiscard]] std::vector<std::uint64_t> candidates(const FindQuery& query, const FindPlan& plan) const;
    [[nodiscard]] FindResult find(const FindQuery& query) const;

    std::filesystem::path root_;
    MetadataCatalog catalog_;
    VectorIndex image_;
    VectorIndex audio_;
    BPlusTree base_stats_;
    bool ann_enabled_;
    // An empty value marks a path shared by multiple catalog objects.
    std::unordered_map<std::filesystem::path, std::optional<std::uint64_t>> paths_;
};

} // namespace pokedb
