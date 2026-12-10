#include "QueryEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace pokedb {
namespace {

namespace fs = std::filesystem;
constexpr std::array index_fields{std::string_view{"base_stat_total"}};

std::vector<std::uint64_t> object_ids(const std::vector<const MediaRecord*>& rows) {
    std::vector<std::uint64_t> ids;
    ids.reserve(rows.size());
    std::ranges::transform(rows, std::back_inserter(ids), &MediaRecord::object_id);
    return ids;
}

} // namespace

QueryEngine::QueryEngine(const fs::path& dataset_root, bool enable_ann)
    : QueryEngine(fs::canonical(dataset_root), StorageManager::load(dataset_root), enable_ann) {}

QueryEngine::QueryEngine(fs::path root, StoredDataset dataset, bool enable_ann)
    : root_(std::move(root)), catalog_(std::move(dataset.pokemon), dataset.media),
      image_(dataset, MediaType::Image), audio_(dataset, MediaType::Audio), ann_enabled_(enable_ann) {
    for (const auto& media : dataset.media) {
        if (!media.physical_location.empty()) {
            const auto path = fs::weakly_canonical(root_ / media.physical_location);
            const auto [entry, inserted] = paths_.try_emplace(path, media.object_id);
            if (!inserted) {
                entry->second.reset();
            }
        }
        if (!media.is_deleted) {
            base_stats_.insert(catalog_.find_pokemon(media.pokemon_id)->base_stat_total(), media.object_id);
        }
    }
    if (ann_enabled_) {
        image_.build_ann();
        audio_.build_ann();
    }
}

const VectorIndex& QueryEngine::vectors(MediaType modality) const {
    return modality == MediaType::Image ? image_ : audio_;
}

PlannerIndexes QueryEngine::available_indexes() const {
    return {index_fields, ann_enabled_, ann_enabled_};
}

QueryEngine::Reference QueryEngine::resolve_reference(const FindQuery& query) const {
    const auto stored_reference = [&](std::uint64_t id) -> Reference {
        const auto* row = catalog_.find_media(id);
        if (!row) {
            throw std::invalid_argument("Similarity reference is missing or deleted: " + std::to_string(id));
        }
        return {row->media_type(), id, {}};
    };

    if (const auto* id = std::get_if<std::uint64_t>(&*query.similarity)) {
        return stored_reference(*id);
    }
    const auto& text = std::get<std::string>(*query.similarity);
    if (text.empty() || text.find('\0') != std::string::npos) {
        throw std::invalid_argument("Invalid similarity reference path");
    }

    const fs::path path(text);
    const auto dataset_path = fs::weakly_canonical(root_ / path);
    const auto local_path = fs::weakly_canonical(fs::absolute(path));
    auto entry = paths_.find(dataset_path);
    if (entry == paths_.end()) {
        entry = paths_.find(local_path);
    }
    if (entry != paths_.end()) {
        if (!entry->second) {
            throw std::invalid_argument("Similarity path identifies multiple catalog objects: " + text);
        }
        return stored_reference(*entry->second);
    }

    const auto vector_path = fs::is_regular_file(dataset_path) ? dataset_path : local_path;
    if (!fs::is_regular_file(vector_path)) {
        throw std::invalid_argument("Similarity reference file was not found: " + text);
    }
    const auto bytes = fs::file_size(vector_path);
    const bool image_size = bytes == image_.dimension() * sizeof(float);
    const bool audio_size = bytes == audio_.dimension() * sizeof(float);
    auto modality = query.modality;
    if (!modality && image_size != audio_size) {
        modality = image_size ? MediaType::Image : MediaType::Audio;
    }
    if (!modality || (*modality == MediaType::Image ? !image_size : !audio_size)) {
        throw std::invalid_argument("Similarity vector dimension does not identify the requested modality: " + text);
    }
    auto values = StorageManager::read_query_vector(vector_path,
        static_cast<std::uint32_t>(vectors(*modality).dimension()));
    if (!std::ranges::all_of(values, [](float value) { return std::isfinite(value); }) ||
        std::ranges::none_of(values, [](float value) { return value != 0; })) {
        throw std::invalid_argument("Similarity vector must be finite and nonzero: " + text);
    }
    return {*modality, std::nullopt, std::move(values)};
}

std::vector<std::uint64_t> QueryEngine::candidates(const FindQuery& query, const FindPlan& plan) const {
    if (!plan.index_access) {
        return object_ids(catalog_.search(query.predicates, plan.modality));
    }
    const auto& access = *plan.index_access;
    const auto ids = base_stats_.range(access.lower, access.upper);
    return object_ids(catalog_.search(query.predicates, plan.modality, std::span<const std::uint64_t>(ids)));
}

FindResult QueryEngine::find(const FindQuery& query) const {
    const auto reference = query.similarity ? std::optional{resolve_reference(query)} : std::nullopt;
    const auto plan = QueryPlanner::plan(query, catalog_.statistics(), available_indexes(),
                                        reference ? std::optional{reference->modality} : std::nullopt);
    FindResult result{plan, {}};
    if (plan.limit == 0) {
        return result;
    }
    if (!reference) {
        auto ids = candidates(query, plan);
        std::ranges::sort(ids);
        if (plan.limit && *plan.limit < ids.size()) {
            ids.resize(*plan.limit);
        }
        for (const auto id : ids) {
            result.matches.push_back({id, std::nullopt});
        }
        return result;
    }

    const auto& index = vectors(reference->modality);
    const auto embedding = reference->object_id
        ? index.vector_at(index.positions_.at(*reference->object_id))
        : std::span<const float>(reference->external_vector);
    const auto limit = *plan.limit;
    const auto exact = [&] {
        if (query.predicates.empty() && index.size() == plan.population) {
            return index.search_exact(embedding, limit, reference->object_id);
        }
        const auto ids = candidates(query, plan);
        return index.search_exact(embedding, limit, reference->object_id, std::span<const std::uint64_t>(ids));
    };
    std::vector<Neighbor> matches;
    if (plan.strategy == QueryStrategy::Ann || plan.strategy == QueryStrategy::VectorFirst) {
        const auto available = index.size() - static_cast<std::size_t>(reference->object_id.has_value());
        auto requested = std::min(limit, available);
        for (;;) {
            matches = index.search_ann(embedding, requested, reference->object_id);
            if (benchmark_ann_work_) {
                ++benchmark_ann_work_->rounds;
                benchmark_ann_work_->candidates += matches.size();
            }
            std::vector<std::uint64_t> ids;
            ids.reserve(matches.size());
            std::ranges::transform(matches, std::back_inserter(ids), &Neighbor::object_id);
            const auto eligible = catalog_.search(query.predicates, plan.modality, std::span<const std::uint64_t>(ids));
            // Catalog candidate filtering preserves ANN score order.
            auto accepted = eligible.begin();
            std::erase_if(matches, [&](const Neighbor& match) {
                if (accepted != eligible.end() && (*accepted)->object_id == match.object_id) {
                    ++accepted;
                    return false;
                }
                return true;
            });
            if (matches.size() >= limit || requested == available) {
                break;
            }
            requested += std::min(requested, available - requested);
        }
        if (plan.strategy == QueryStrategy::VectorFirst && matches.size() < limit) {
            matches = exact();
            result.used_exact_fallback = true;
        } else {
            result.approximate = true;
        }
        if (matches.size() > limit) {
            matches.resize(limit);
        }
    } else {
        matches = exact();
    }
    for (const auto& match : matches) {
        result.matches.push_back({match.object_id, match.similarity});
    }
    return result;
}

QueryResult QueryEngine::execute(const Query& query) {
    return std::visit([&](const auto& command) -> QueryResult {
        using Command = std::decay_t<decltype(command)>;
        if constexpr (std::is_same_v<Command, FindQuery>) {
            return find(command);
        } else if constexpr (std::is_same_v<Command, GetQuery>) {
            const auto* row = catalog_.find_media(QueryPlanner::plan(command).object_id);
            return row ? std::optional{*row} : std::optional<MediaRecord>{};
        } else if constexpr (std::is_same_v<Command, DeleteQuery>) {
            const bool deleted = catalog_.find_media(command.object_id) &&
                                 StorageManager::mark_deleted(root_, command.object_id);
            if (deleted) {
                catalog_.mark_deleted(command.object_id);
            }
            return DeleteResult{deleted};
        } else if constexpr (std::is_same_v<Command, ExplainQuery>) {
            std::optional<MediaType> modality;
            if (const auto* find_query = std::get_if<FindQuery>(&command.query); find_query && find_query->similarity) {
                modality = resolve_reference(*find_query).modality;
            }
            return QueryPlanner::plan(command, catalog_.statistics(), available_indexes(), modality);
        } else {
            if (command == AdministrativeCommand::Stats) {
                return EngineStatistics{catalog_.statistics(), available_indexes()};
            }
            return command;
        }
    }, query);
}

} // namespace pokedb
