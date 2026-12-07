#include "MediaRecord.h"
#include "PokemonMetadata.h"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <limits>
#include <variant>

TEST_CASE("Pokémon metadata supports one or two types and derives its stat total", "[data-model]") {
    pokedb::PokemonMetadata pokemon;
    pokemon.primary_type = pokedb::PokemonType::Grass;
    CHECK_FALSE(pokemon.secondary_type.has_value());

    pokemon.secondary_type = pokedb::PokemonType::Poison;
    CHECK(pokemon.secondary_type == pokedb::PokemonType::Poison);

    pokemon.hp = 45;
    pokemon.attack = 49;
    pokemon.defense = 49;
    pokemon.special_attack = 65;
    pokemon.special_defense = 65;
    pokemon.speed = 45;
    CHECK(pokemon.base_stat_total() == 318);
}

TEST_CASE("The base stat total preserves the full range of individual stats", "[data-model]") {
    constexpr auto maximum = std::numeric_limits<std::uint16_t>::max();
    pokedb::PokemonMetadata pokemon;
    pokemon.hp = maximum;
    pokemon.attack = maximum;
    pokemon.defense = maximum;
    pokemon.special_attack = maximum;
    pokemon.special_defense = maximum;
    pokemon.speed = maximum;
    CHECK(pokemon.base_stat_total() == 6 * std::uint32_t{maximum});
}

TEST_CASE("Media records derive their modality from the stored metadata", "[data-model]") {
    pokedb::MediaRecord media;
    media.object_id = std::uint64_t{1} << 32;
    media.pokemon_id = 25;
    media.metadata = pokedb::ImageMetadata{96, 96, 4, "png"};

    CHECK(media.media_type() == pokedb::MediaType::Image);
    CHECK(std::get<pokedb::ImageMetadata>(media.metadata).channels == 4);

    media.metadata = pokedb::AudioMetadata{0.25, 22050, 1, "ogg"};
    media.is_deleted = true;
    CHECK(media.media_type() == pokedb::MediaType::Audio);
    CHECK(std::get<pokedb::AudioMetadata>(media.metadata).sample_rate_hz == 22050);
    CHECK(media.object_id == (std::uint64_t{1} << 32));
    CHECK(media.pokemon_id == 25);
    CHECK(media.is_deleted);
}
