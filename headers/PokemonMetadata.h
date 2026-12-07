#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace pokedb {

enum class PokemonType : std::uint8_t {
    Normal, Fire, Water, Electric, Grass, Ice, Fighting, Poison, Ground,
    Flying, Psychic, Bug, Rock, Ghost, Dragon, Dark, Steel, Fairy
};

struct PokemonMetadata {
    std::uint32_t pokemon_id{};
    std::string name;
    std::uint8_t generation{};
    PokemonType primary_type{};
    std::optional<PokemonType> secondary_type;
    bool is_legendary{};
    bool is_mythical{};
    std::uint32_t height_dm{};
    std::uint32_t weight_hg{};
    std::uint16_t hp{};
    std::uint16_t attack{};
    std::uint16_t defense{};
    std::uint16_t special_attack{};
    std::uint16_t special_defense{};
    std::uint16_t speed{};

    [[nodiscard]] constexpr std::uint32_t base_stat_total() const noexcept {
        return std::uint32_t{hp} + attack + defense + special_attack + special_defense + speed;
    }
};

} // namespace pokedb
