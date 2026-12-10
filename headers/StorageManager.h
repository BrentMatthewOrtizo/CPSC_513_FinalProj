#pragma once

#include "MediaRecord.h"
#include "PokemonMetadata.h"

#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace pokedb {

enum class DatasetKind { Real, Synthetic };

struct EmbeddingSettings {
    std::uint32_t dimension;
    nlohmann::json generation = nlohmann::json::object();
};

struct StoredDataset {
    std::string dataset_version;
    DatasetKind kind{DatasetKind::Real};
    EmbeddingSettings image{512};
    EmbeddingSettings audio{80};
    std::vector<PokemonMetadata> pokemon;
    std::vector<MediaRecord> media;
    std::vector<float> image_embeddings;
    std::vector<float> audio_embeddings;
};

class StorageManager {
public:
    [[nodiscard]] static StoredDataset load(const std::filesystem::path& dataset_root);
    // Publish a new processed snapshot. Existing snapshots are preserved.
    static void save(const std::filesystem::path& dataset_root, const StoredDataset& dataset);
    // Persist the tombstone. Return false if the object is absent or already deleted.
    static bool mark_deleted(const std::filesystem::path& dataset_root, std::uint64_t object_id);
private:
    friend class QueryEngine;
    [[nodiscard]] static std::vector<float> read_query_vector(
        const std::filesystem::path& path, std::uint32_t dimension);
};

} // namespace pokedb
