#include "QueryPlanner.h"

#include <algorithm>
#include <stdexcept>

namespace pokedb {
namespace {

std::string ascii_lower(std::string value) {
    for (char& character : value) {
        if (character >= 'A' && character <= 'Z') {
            character += 'a' - 'A';
        }
    }
    return value;
}

std::optional<std::uint64_t> unsigned_key(const MetadataValue& value) {
    if (const auto* key = std::get_if<std::uint64_t>(&value)) {
        return *key;
    }
    if (const auto* key = std::get_if<std::int64_t>(&value); key && *key >= 0) {
        return static_cast<std::uint64_t>(*key);
    }
    return std::nullopt;
}

std::optional<MetadataIndexAccess> index_access(
    const MetadataPredicate& predicate, std::size_t position) {
    const auto key = unsigned_key(predicate.value);
    if (!key) {
        return std::nullopt;
    }
    const BPlusTree::Bound inclusive{*key};
    const BPlusTree::Bound exclusive{*key, false};
    switch (predicate.operation) {
    case MetadataOperator::Equal: return MetadataIndexAccess{position, inclusive, inclusive};
    case MetadataOperator::Less: return MetadataIndexAccess{position, std::nullopt, exclusive};
    case MetadataOperator::LessEqual: return MetadataIndexAccess{position, std::nullopt, inclusive};
    case MetadataOperator::Greater: return MetadataIndexAccess{position, exclusive, std::nullopt};
    case MetadataOperator::GreaterEqual: return MetadataIndexAccess{position, inclusive, std::nullopt};
    default: return std::nullopt;
    }
}

QueryStrategy select_strategy(QueryStrategy requested, bool similarity, bool filtered,
                              bool indexed, bool ann, std::size_t limit,
                              std::size_t population, std::size_t candidates) {
    switch (requested) {
    case QueryStrategy::Auto:
        if (!similarity) {
            return indexed ? QueryStrategy::Index : QueryStrategy::Scan;
        }
        if (!filtered) {
            return ann && limit < population && limit != 0 ? QueryStrategy::Ann : QueryStrategy::Exact;
        }
        // A selective conjunction or a large requested result set favors exact work.
        if (ann && limit != 0 && limit < candidates && candidates > population / 4) {
            return QueryStrategy::VectorFirst;
        }
        return QueryStrategy::FilterFirst;
    case QueryStrategy::Scan:
        if (!similarity) return requested;
        throw std::invalid_argument("SCAN requires a metadata-only query");
    case QueryStrategy::Index:
        if (!similarity && indexed) return requested;
        throw std::invalid_argument("INDEX requires a metadata-only query with an indexable predicate");
    case QueryStrategy::Exact:
        if (similarity && !filtered) return requested;
        throw std::invalid_argument("EXACT requires similarity without metadata predicates");
    case QueryStrategy::Ann:
        if (similarity && !filtered && ann) return requested;
        throw std::invalid_argument("ANN requires unfiltered similarity and an available ANN index");
    case QueryStrategy::FilterFirst:
        if (similarity && filtered) return requested;
        throw std::invalid_argument("FILTER_FIRST requires similarity and metadata predicates");
    case QueryStrategy::VectorFirst:
        if (similarity && filtered && ann) return requested;
        throw std::invalid_argument("VECTOR_FIRST requires similarity, metadata predicates, and an available ANN index");
    }
    throw std::invalid_argument("Unknown query strategy");
}

} // namespace

FindPlan QueryPlanner::plan(const FindQuery& query, const CatalogStatistics& stats,
                            const PlannerIndexes& indexes, std::optional<MediaType> reference_modality) {
    auto modality = query.modality;
    auto limit = query.limit;
    if (query.similarity) {
        if (modality && reference_modality && modality != reference_modality) {
            throw std::invalid_argument("Similarity reference and query must use the same modality");
        }
        if (!modality) {
            modality = reference_modality;
        }
        if (!modality) {
            throw std::invalid_argument("Similarity planning requires an image or audio modality");
        }
        limit = limit.value_or(10);
    }

    const auto population = !modality ? stats.images + stats.audio
        : *modality == MediaType::Image ? stats.images : stats.audio;
    std::size_t candidates = population;
    std::optional<MetadataIndexAccess> access;
    for (std::size_t i = 0; i < query.predicates.size(); ++i) {
        const auto& predicate = query.predicates[i];
        validate_metadata_predicate(predicate);
        const auto name = ascii_lower(predicate.attribute);
        if (predicate.operation == MetadataOperator::Equal) {
            if (name == "object_id") {
                candidates = std::min(candidates, std::size_t{1});
            } else if (name == "primary_type") {
                const auto type = pokemon_type_from_name(ascii_lower(std::get<std::string>(predicate.value)));
                candidates = std::min(candidates, stats.active_objects_by_primary_type.at(
                    static_cast<std::size_t>(*type)));
            }
        }
        // Prefer the first usable equality, then the first usable range.
        if (access && access->lower && access->upper) {
            continue;
        }
        if (std::ranges::find(indexes.metadata, name) != indexes.metadata.end()) {
            const auto next = index_access(predicate, i);
            if (next && (!access || predicate.operation == MetadataOperator::Equal)) {
                access = next;
            }
        }
    }

    const bool ann = modality == MediaType::Image ? indexes.image_ann
        : modality == MediaType::Audio && indexes.audio_ann;
    const auto strategy = select_strategy(query.strategy, query.similarity.has_value(),
        !query.predicates.empty(), access.has_value(), ann, limit.value_or(0), population, candidates);
    if (strategy != QueryStrategy::Index && strategy != QueryStrategy::FilterFirst) {
        access.reset();
    }
    return {strategy, modality, limit, access, population, candidates};
}

PointLookupPlan QueryPlanner::plan(const GetQuery& query) noexcept {
    return {query.object_id};
}

ExplainPlan QueryPlanner::plan(const ExplainQuery& query, const CatalogStatistics& stats,
                               const PlannerIndexes& indexes, std::optional<MediaType> reference_modality) {
    if (const auto* find = std::get_if<FindQuery>(&query.query)) {
        return plan(*find, stats, indexes, reference_modality);
    }
    return plan(std::get<GetQuery>(query.query));
}

} // namespace pokedb
