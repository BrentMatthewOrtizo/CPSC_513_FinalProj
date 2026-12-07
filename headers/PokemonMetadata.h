#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace pokedb {

enum class PokemonType : std::uint8_t {
    Normal, Fire, Water, Electric, Grass, Ice, Fighting, Poison, Ground,
    Flying, Psychic, Bug, Rock, Ghost, Dragon, Dark, Steel, Fairy
};

inline constexpr std::array<std::string_view, 18> pokemon_type_names{
    "normal", "fire", "water", "electric", "grass", "ice", "fighting", "poison", "ground",
    "flying", "psychic", "bug", "rock", "ghost", "dragon", "dark", "steel", "fairy"
};

[[nodiscard]] constexpr std::string_view pokemon_type_name(PokemonType type) {
    return pokemon_type_names.at(static_cast<std::size_t>(type));
}

[[nodiscard]] constexpr std::optional<PokemonType> pokemon_type_from_name(std::string_view name) {
    for (std::size_t index = 0; index < pokemon_type_names.size(); ++index) {
        if (pokemon_type_names[index] == name) {
            return static_cast<PokemonType>(index);
        }
    }
    return std::nullopt;
}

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
