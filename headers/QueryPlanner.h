#pragma once

#include "BPlusTree.h"
#include "Query.h"

#include <string_view>

namespace pokedb {

struct PlannerIndexes {
    // Canonical catalog names of unsigned attributes with a B+ tree.
    std::span<const std::string_view> metadata;
    bool image_ann = false;
    bool audio_ann = false;
};

struct MetadataIndexAccess {
    std::size_t predicate_index;
    std::optional<BPlusTree::Bound> lower;
    std::optional<BPlusTree::Bound> upper;
};

struct FindPlan {
    QueryStrategy strategy;
    std::optional<MediaType> modality;
    std::optional<std::size_t> limit;
    // The executor still applies every catalog predicate and excludes tombstones.
    std::optional<MetadataIndexAccess> index_access;
    std::size_t population;
    std::size_t candidate_upper_bound;
};

struct PointLookupPlan {
    std::uint64_t object_id;
};

using ExplainPlan = std::variant<FindPlan, PointLookupPlan>;

class QueryPlanner {
public:
    // Supply the reference modality when already known. FIND OBJECT similarity
    // needs it to choose a single vector space.
    [[nodiscard]] static FindPlan plan(
        const FindQuery& query, const CatalogStatistics& stats, const PlannerIndexes& indexes = {},
        std::optional<MediaType> reference_modality = std::nullopt);

    [[nodiscard]] static PointLookupPlan plan(const GetQuery& query) noexcept;
    [[nodiscard]] static ExplainPlan plan(
        const ExplainQuery& query, const CatalogStatistics& stats, const PlannerIndexes& indexes = {},
        std::optional<MediaType> reference_modality = std::nullopt);
};

} // namespace pokedb
