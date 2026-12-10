#include "VectorIndex.h"

#include "StorageManager.h"

#include <algorithm>
#include <cmath>
#include <hnswlib/hnswlib.h>
#include <queue>
#include <stdexcept>
#include <unordered_set>

namespace pokedb {
namespace {

std::vector<float> normalized(std::span<const float> values, std::size_t dimension) {
    if (values.size() != dimension) {
        throw std::invalid_argument("Vector dimension does not match the index modality");
    }
    double squared_norm = 0;
    for (const double value : values) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Vector components must be finite");
        }
        squared_norm += value * value;
    }
    if (squared_norm == 0) {
        throw std::invalid_argument("Cosine similarity requires a nonzero vector");
    }
    const double norm = std::sqrt(squared_norm);
    std::vector<float> result;
    result.reserve(dimension);
    for (const float value : values) {
        result.push_back(static_cast<float>(value / norm));
    }
    return result;
}

double similarity(std::span<const float> lhs, std::span<const float> rhs) {
    double result = 0;
    for (std::size_t i = 0; i < lhs.size(); ++i) {
        result += static_cast<double>(lhs[i]) * rhs[i];
    }
    return std::clamp(result, -1.0, 1.0);
}

bool better(const Neighbor& lhs, const Neighbor& rhs) {
    if (lhs.similarity != rhs.similarity) {
        return lhs.similarity > rhs.similarity;
    }
    return lhs.object_id < rhs.object_id;
}

struct ExcludeLabel final : hnswlib::BaseFilterFunctor {
    explicit ExcludeLabel(hnswlib::labeltype excluded_label) : label(excluded_label) {}

    bool operator()(hnswlib::labeltype candidate) override {
        return candidate != label;
    }

    hnswlib::labeltype label;
};

} // namespace

struct VectorIndex::AnnState {
    explicit AnnState(std::size_t dimension) : space(dimension) {}

    hnswlib::InnerProductSpace space;
    std::unique_ptr<hnswlib::HierarchicalNSW<float>> graph;
};

VectorIndex::VectorIndex(const StoredDataset& dataset, MediaType modality)
    : modality_(modality), dimension_(modality == MediaType::Image ? dataset.image.dimension : dataset.audio.dimension) {
    if ((modality != MediaType::Image && modality != MediaType::Audio) || dimension_ == 0) {
        throw std::invalid_argument("Vector index requires an image or audio space with a positive dimension");
    }
    const std::span<const float> source = modality == MediaType::Image ? dataset.image_embeddings : dataset.audio_embeddings;
    const auto stride = static_cast<std::uint64_t>(dimension_) * sizeof(float);
    for (const auto& media : dataset.media) {
        if (media.is_deleted || media.media_type() != modality_) {
            continue;
        }
        const auto offset = media.embedding_offset / sizeof(float);
        if (media.embedding_dimension != dimension_ || media.embedding_offset % stride != 0 ||
            offset > source.size() || dimension_ > source.size() - offset) {
            throw std::invalid_argument("Invalid embedding reference for object " + std::to_string(media.object_id));
        }
        if (!positions_.emplace(media.object_id, object_ids_.size()).second) {
            throw std::invalid_argument("Duplicate object ID in vector index");
        }
        const auto vector = normalized(source.subspan(static_cast<std::size_t>(offset), dimension_), dimension_);
        vectors_.insert(vectors_.end(), vector.begin(), vector.end());
        object_ids_.push_back(media.object_id);
    }
}

VectorIndex::~VectorIndex() = default;

std::span<const float> VectorIndex::vector_at(std::size_t position) const noexcept {
    return std::span<const float>(vectors_).subspan(position * dimension_, dimension_);
}

std::vector<Neighbor> VectorIndex::search_exact(
    std::span<const float> query, std::size_t k, std::optional<std::uint64_t> exclude,
    std::optional<std::span<const std::uint64_t>> candidates) const {
    const auto query_vector = normalized(query, dimension_);
    if (k == 0) {
        return {};
    }
    std::priority_queue<Neighbor, std::vector<Neighbor>, decltype(&better)> best(&better);
    const auto consider = [&](std::size_t position) {
        const auto id = object_ids_[position];
        if (exclude == id) {
            return;
        }
        const Neighbor match{id, similarity(query_vector, vector_at(position))};
        if (best.size() < k) {
            best.push(match);
        } else if (better(match, best.top())) {
            best.pop();
            best.push(match);
        }
    };

    if (candidates) {
        std::unordered_set<std::uint64_t> visited;
        for (const auto id : *candidates) {
            const auto position = positions_.find(id);
            if (position != positions_.end() && visited.insert(id).second) {
                consider(position->second);
            }
        }
    } else {
        for (std::size_t position = 0; position < size(); ++position) {
            consider(position);
        }
    }
    std::vector<Neighbor> results(best.size());
    for (auto it = results.rbegin(); it != results.rend(); ++it) {
        *it = best.top();
        best.pop();
    }
    return results;
}

void VectorIndex::build_ann(HnswSettings settings) {
    if (settings.m < 2 || settings.m > 10000 || settings.ef_construction < settings.m || settings.ef_search == 0) {
        throw std::invalid_argument("Invalid HNSW settings: require 2 <= M <= 10000, ef_construction >= M, and ef_search > 0");
    }
    auto state = std::make_unique<AnnState>(dimension_);
    if (size() != 0) {
        state->graph = std::make_unique<hnswlib::HierarchicalNSW<float>>(
            &state->space, size(), settings.m, settings.ef_construction, settings.seed);
        state->graph->setEf(settings.ef_search);
        std::vector<std::size_t> insertion_order(size());
        for (std::size_t i = 0; i < size(); ++i) {
            insertion_order[i] = i;
        }
        std::ranges::sort(insertion_order, {}, [&](auto position) { return object_ids_[position]; });
        for (const auto position : insertion_order) {
            state->graph->addPoint(vector_at(position).data(), position);
        }
    }
    ann_ = std::move(state);
}

void VectorIndex::set_benchmark_search_breadth(std::size_t breadth) {
    if (ann_->graph) {
        ann_->graph->setEf(breadth);
    }
}

std::size_t VectorIndex::benchmark_serialized_size() const {
    return ann_->graph ? ann_->graph->indexFileSize() : 0;
}

std::vector<Neighbor> VectorIndex::search_ann(
    std::span<const float> query, std::size_t k, std::optional<std::uint64_t> exclude) const {
    if (!ann_) {
        throw std::logic_error("Build the HNSW index before requesting ANN search");
    }
    const auto query_vector = normalized(query, dimension_);
    const auto excluded = exclude ? positions_.find(*exclude) : positions_.end();
    const bool suppress = excluded != positions_.end();
    k = std::min(k, size() - static_cast<std::size_t>(suppress));
    if (k == 0) {
        return {};
    }
    ExcludeLabel filter(suppress ? excluded->second : 0);
    auto queue = ann_->graph->searchKnn(query_vector.data(), k, suppress ? &filter : nullptr);
    std::vector<Neighbor> results;
    results.reserve(queue.size());
    while (!queue.empty()) {
        const auto position = queue.top().second;
        results.push_back({object_ids_[position], similarity(query_vector, vector_at(position))});
        queue.pop();
    }
    std::ranges::sort(results, better);
    return results;
}

} // namespace pokedb
