#pragma once

#include "MetadataCatalog.h"

#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace pokedb {

enum class QueryStrategy { Auto, Scan, Index, Exact, Ann, FilterFirst, VectorFirst };

using SimilarityReference = std::variant<std::uint64_t, std::string>;

struct FindQuery {
    std::optional<MediaType> modality; // Missing for FIND OBJECT.
    std::vector<MetadataPredicate> predicates;
    std::optional<SimilarityReference> similarity;
    std::optional<std::size_t> limit;
    QueryStrategy strategy = QueryStrategy::Auto;
};

struct GetQuery { std::uint64_t object_id; };
struct DeleteQuery { std::uint64_t object_id; };
struct ExplainQuery { std::variant<FindQuery, GetQuery> query; };
enum class AdministrativeCommand { Help, Stats, Exit };

using Query = std::variant<FindQuery, GetQuery, DeleteQuery, ExplainQuery, AdministrativeCommand>;

} // namespace pokedb
