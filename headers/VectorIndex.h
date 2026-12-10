#pragma once

#include "MediaRecord.h"

#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace pokedb {

struct StoredDataset;

struct Neighbor {
    std::uint64_t object_id;
    double similarity;
};

struct HnswSettings {
    std::size_t m = 16;
    std::size_t ef_construction = 200;
    std::size_t ef_search = 50;
    std::size_t seed = 42;
};

class VectorIndex {
public:
    // Copies the live vectors for a single modality from a stored dataset.
    VectorIndex(const StoredDataset& dataset, MediaType modality);
    ~VectorIndex();

    [[nodiscard]] MediaType modality() const noexcept { return modality_; }
    [[nodiscard]] std::size_t dimension() const noexcept { return dimension_; }
    [[nodiscard]] std::size_t size() const noexcept { return object_ids_.size(); }

    // A supplied candidate list limits exact comparisons to its distinct live IDs.
    [[nodiscard]] std::vector<Neighbor> search_exact(
        std::span<const float> query, std::size_t k,
        std::optional<std::uint64_t> exclude = std::nullopt,
        std::optional<std::span<const std::uint64_t>> candidates = std::nullopt) const;

    // Build separately so exact scans and ANN index construction can be measured independently.
    void build_ann(HnswSettings settings = {});

    [[nodiscard]] std::vector<Neighbor> search_ann(
        std::span<const float> query, std::size_t k,
        std::optional<std::uint64_t> exclude = std::nullopt) const;

private:
    friend class QueryEngine;
    friend class BenchmarkAccess;
    void set_benchmark_search_breadth(std::size_t breadth);
    [[nodiscard]] std::size_t benchmark_serialized_size() const;
    struct AnnState;

    [[nodiscard]] std::span<const float> vector_at(std::size_t position) const noexcept;

    MediaType modality_;
    std::size_t dimension_;
    std::vector<std::uint64_t> object_ids_;
    std::vector<float> vectors_;
    std::unordered_map<std::uint64_t, std::size_t> positions_;
    std::unique_ptr<AnnState> ann_;
};

} // namespace pokedb
