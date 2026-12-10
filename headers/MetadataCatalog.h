#pragma once

#include "MediaRecord.h"
#include "PokemonMetadata.h"

#include <array>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace pokedb {

enum class MetadataOperator {
    Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual, Contains, IsNull, IsNotNull
};

using MetadataValue = std::variant<std::monostate, std::int64_t, std::uint64_t, double, bool, std::string>;

struct MetadataPredicate {
    std::string attribute;
    MetadataOperator operation;
    MetadataValue value{};
};

// Validate a predicate with the same rules used by catalog search.
void validate_metadata_predicate(const MetadataPredicate& predicate);

struct CatalogStatistics {
    std::size_t pokemon{};
    std::size_t images{};
    std::size_t audio{};
    std::size_t deleted_objects{};
    std::array<std::size_t, pokemon_type_names.size()> active_objects_by_primary_type{};
};

class MetadataCatalog {
public:
    MetadataCatalog(std::vector<PokemonMetadata> pokemon, std::vector<MediaRecord> media);

    [[nodiscard]] const PokemonMetadata* find_pokemon(std::uint32_t pokemon_id) const;
    [[nodiscard]] const MediaRecord* find_media(std::uint64_t object_id) const;
    [[nodiscard]] std::vector<const MediaRecord*> search(
        std::span<const MetadataPredicate> predicates = {}, std::optional<MediaType> modality = std::nullopt) const;
    [[nodiscard]] const CatalogStatistics& statistics() const noexcept { return statistics_; }

private:
    friend class QueryEngine;
    [[nodiscard]] std::vector<const MediaRecord*> search(
        std::span<const MetadataPredicate> predicates, std::optional<MediaType> modality,
        std::optional<std::span<const std::uint64_t>> candidates) const;
    void mark_deleted(std::uint64_t object_id);
    std::vector<PokemonMetadata> pokemon_;
    std::vector<MediaRecord> media_;
    std::unordered_map<std::uint32_t, std::size_t> pokemon_index_;
    std::unordered_map<std::uint64_t, std::size_t> media_index_;
    CatalogStatistics statistics_;
};

} // namespace pokedb
