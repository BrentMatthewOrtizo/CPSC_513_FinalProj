#pragma once

#include <cstdint>
#include <string>
#include <variant>

namespace pokedb {

enum class MediaType : std::uint8_t { Image, Audio };

struct ImageMetadata {
    std::uint32_t width_px{};
    std::uint32_t height_px{};
    std::uint8_t channels{};
    std::string format;
};

struct AudioMetadata {
    double duration_seconds{};
    std::uint32_t sample_rate_hz{};
    std::uint8_t channels{};
    std::string format;
};

struct MediaRecord {
    std::uint64_t object_id{};
    std::uint32_t pokemon_id{};
    std::string physical_location;
    std::uint64_t size_bytes{};
    std::int64_t timestamp{};
    std::uint64_t embedding_offset{};
    std::uint32_t embedding_dimension{};
    std::string source_url;
    std::string checksum;
    bool is_deleted{};
    std::variant<ImageMetadata, AudioMetadata> metadata;

    [[nodiscard]] MediaType media_type() const noexcept {
        return std::holds_alternative<ImageMetadata>(metadata) ? MediaType::Image : MediaType::Audio;
    }
};

} // namespace pokedb
