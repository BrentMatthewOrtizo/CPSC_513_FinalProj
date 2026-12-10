#include "MetadataCatalog.h"

#include <algorithm>
#include <cmath>
#include <compare>
#include <limits>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace pokedb {
namespace {

enum class Field {
    ObjectId, PokemonId, Name, Generation, PrimaryType, SecondaryType, Type, HeightDm, HeightM, WeightHg,
    WeightKg, Hp, Attack, Defense, SpecialAttack, SpecialDefense, Speed, BaseStatTotal, Legendary, Mythical,
    MediaType, SizeBytes, Timestamp, Format, Channels, WidthPx, HeightPx, DurationSeconds, SampleRateHz
};

enum class Kind { Number, Text, Name, PokemonType, EitherType, Modality, Boolean };

struct FieldDefinition {
    std::string_view name;
    Field field;
    Kind kind;
};

constexpr FieldDefinition fields[]{
    {"object_id", Field::ObjectId, Kind::Number},
    {"pokemon_id", Field::PokemonId, Kind::Number},
    {"name", Field::Name, Kind::Name},
    {"generation", Field::Generation, Kind::Number},
    {"primary_type", Field::PrimaryType, Kind::PokemonType},
    {"secondary_type", Field::SecondaryType, Kind::PokemonType},
    {"type", Field::Type, Kind::EitherType},
    {"height_dm", Field::HeightDm, Kind::Number},
    {"height_m", Field::HeightM, Kind::Number},
    {"weight_hg", Field::WeightHg, Kind::Number},
    {"weight_kg", Field::WeightKg, Kind::Number},
    {"hp", Field::Hp, Kind::Number},
    {"attack", Field::Attack, Kind::Number},
    {"defense", Field::Defense, Kind::Number},
    {"special_attack", Field::SpecialAttack, Kind::Number},
    {"special_defense", Field::SpecialDefense, Kind::Number},
    {"speed", Field::Speed, Kind::Number},
    {"base_stat_total", Field::BaseStatTotal, Kind::Number},
    {"is_legendary", Field::Legendary, Kind::Boolean},
    {"is_mythical", Field::Mythical, Kind::Boolean},
    {"media_type", Field::MediaType, Kind::Modality},
    {"size_bytes", Field::SizeBytes, Kind::Number},
    {"timestamp", Field::Timestamp, Kind::Number},
    {"format", Field::Format, Kind::Text},
    {"channels", Field::Channels, Kind::Number},
    {"width_px", Field::WidthPx, Kind::Number},
    {"height_px", Field::HeightPx, Kind::Number},
    {"duration_seconds", Field::DurationSeconds, Kind::Number},
    {"sample_rate_hz", Field::SampleRateHz, Kind::Number},
};

struct PreparedPredicate {
    Field field;
    MetadataOperator operation;
    MetadataValue value;
};

std::string ascii_lower(std::string_view value) {
    std::string result(value);
    for (char& character : result) {
        if (character >= 'A' && character <= 'Z') {
            character += 'a' - 'A';
        }
    }
    return result;
}

bool is_number(const MetadataValue& value) {
    return std::holds_alternative<std::uint64_t>(value) || std::holds_alternative<std::int64_t>(value)
        || std::holds_alternative<double>(value);
}

PreparedPredicate prepare(const MetadataPredicate& predicate) {
    const auto name = ascii_lower(predicate.attribute);
    const auto field = std::ranges::find(fields, name, &FieldDefinition::name);
    if (field == std::end(fields)) {
        throw std::invalid_argument("Unknown metadata attribute: " + predicate.attribute);
    }

    auto value = predicate.value;
    auto* text = std::get_if<std::string>(&value);
    switch (predicate.operation) {
    case MetadataOperator::IsNull:
    case MetadataOperator::IsNotNull:
        if (!std::holds_alternative<std::monostate>(value) || field->kind == Kind::EitherType) {
            throw std::invalid_argument("Invalid null predicate for " + name);
        }
        break;
    case MetadataOperator::Contains:
        if (field->kind != Kind::EitherType || !text || !pokemon_type_from_name(ascii_lower(*text))) {
            throw std::invalid_argument("CONTAINS requires type and a valid Pokémon type");
        }
        *text = ascii_lower(*text);
        break;
    case MetadataOperator::Equal:
    case MetadataOperator::NotEqual:
    case MetadataOperator::Less:
    case MetadataOperator::LessEqual:
    case MetadataOperator::Greater:
    case MetadataOperator::GreaterEqual:
        if (field->kind == Kind::Number) {
            if (!is_number(value) || (std::holds_alternative<double>(value) && !std::isfinite(std::get<double>(value)))) {
                throw std::invalid_argument("Expected a finite number for " + name);
            }
        } else if (field->kind == Kind::Boolean) {
            if (!std::holds_alternative<bool>(value)) {
                throw std::invalid_argument("Expected a boolean for " + name);
            }
        } else {
            if (!text || field->kind == Kind::EitherType) {
                throw std::invalid_argument("Invalid text comparison for " + name);
            }
            if (field->kind != Kind::Text) {
                *text = ascii_lower(*text);
            }
            if (field->kind == Kind::PokemonType && !pokemon_type_from_name(*text)) {
                throw std::invalid_argument("Unknown Pokémon type: " + *text);
            }
            if (field->kind == Kind::Modality && *text != "image" && *text != "audio") {
                throw std::invalid_argument("Unknown media type: " + *text);
            }
        }
        break;
    default:
        throw std::invalid_argument("Unknown metadata operator");
    }
    return {field->field, predicate.operation, std::move(value)};
}

MetadataValue read_attribute(Field field, const PokemonMetadata& pokemon, const MediaRecord& media) {
    const auto* image = std::get_if<ImageMetadata>(&media.metadata);
    const auto* audio = std::get_if<AudioMetadata>(&media.metadata);
    switch (field) {
    case Field::ObjectId: return media.object_id;
    case Field::PokemonId: return std::uint64_t{pokemon.pokemon_id};
    case Field::Name: return ascii_lower(pokemon.name);
    case Field::Generation: return std::uint64_t{pokemon.generation};
    case Field::PrimaryType: return std::string(pokemon_type_name(pokemon.primary_type));
    case Field::SecondaryType:
        if (pokemon.secondary_type) {
            return std::string(pokemon_type_name(*pokemon.secondary_type));
        }
        return {};
    case Field::HeightDm: return std::uint64_t{pokemon.height_dm};
    case Field::HeightM: return pokemon.height_dm / 10.0;
    case Field::WeightHg: return std::uint64_t{pokemon.weight_hg};
    case Field::WeightKg: return pokemon.weight_hg / 10.0;
    case Field::Hp: return std::uint64_t{pokemon.hp};
    case Field::Attack: return std::uint64_t{pokemon.attack};
    case Field::Defense: return std::uint64_t{pokemon.defense};
    case Field::SpecialAttack: return std::uint64_t{pokemon.special_attack};
    case Field::SpecialDefense: return std::uint64_t{pokemon.special_defense};
    case Field::Speed: return std::uint64_t{pokemon.speed};
    case Field::BaseStatTotal: return std::uint64_t{pokemon.base_stat_total()};
    case Field::Legendary: return pokemon.is_legendary;
    case Field::Mythical: return pokemon.is_mythical;
    case Field::MediaType: return std::string(image ? "image" : "audio");
    case Field::SizeBytes: return media.size_bytes;
    case Field::Timestamp: return media.timestamp;
    case Field::Format: return image ? image->format : audio->format;
    case Field::Channels: return std::uint64_t{image ? image->channels : audio->channels};
    case Field::WidthPx: return image ? MetadataValue(std::uint64_t{image->width_px}) : MetadataValue{};
    case Field::HeightPx: return image ? MetadataValue(std::uint64_t{image->height_px}) : MetadataValue{};
    case Field::DurationSeconds: return audio ? MetadataValue(audio->duration_seconds) : MetadataValue{};
    case Field::SampleRateHz: return audio ? MetadataValue(std::uint64_t{audio->sample_rate_hz}) : MetadataValue{};
    case Field::Type: break;
    }
    throw std::logic_error("Invalid metadata projection");
}

template<class Integer>
std::partial_ordering integer_vs_real(Integer integer, double real) {
    // Converting the integer to double would lose precision for large object IDs.
    const double upper = std::ldexp(1.0, std::numeric_limits<Integer>::digits);
    const double lower = std::is_signed_v<Integer> ? -upper : 0;
    if (std::isnan(real)) {
        return std::partial_ordering::unordered;
    }
    if (real < lower) {
        return std::partial_ordering::greater;
    }
    if (real >= upper) {
        return std::partial_ordering::less;
    }
    const auto whole = static_cast<Integer>(real);
    if (integer != whole) {
        return integer <=> whole;
    }
    return std::trunc(real) <=> real;
}

std::partial_ordering compare(const MetadataValue& left, const MetadataValue& right) {
    return std::visit([](const auto& lhs, const auto& rhs) -> std::partial_ordering {
        using Left = std::decay_t<decltype(lhs)>;
        using Right = std::decay_t<decltype(rhs)>;
        constexpr bool left_integer = std::is_integral_v<Left> && !std::is_same_v<Left, bool>;
        constexpr bool right_integer = std::is_integral_v<Right> && !std::is_same_v<Right, bool>;
        if constexpr (left_integer && right_integer) {
            if (std::cmp_less(lhs, rhs)) {
                return std::partial_ordering::less;
            }
            if (std::cmp_greater(lhs, rhs)) {
                return std::partial_ordering::greater;
            }
            return std::partial_ordering::equivalent;
        } else if constexpr (left_integer && std::is_same_v<Right, double>) {
            return integer_vs_real(lhs, rhs);
        } else if constexpr (std::is_same_v<Left, double> && right_integer) {
            return 0 <=> integer_vs_real(rhs, lhs);
        } else if constexpr (std::is_same_v<Left, Right> && !std::is_same_v<Left, std::monostate>) {
            return lhs <=> rhs;
        } else {
            throw std::logic_error("Mismatched predicate types");
        }
    }, left, right);
}

bool matches(const PreparedPredicate& predicate, const PokemonMetadata& pokemon, const MediaRecord& media) {
    if (predicate.operation == MetadataOperator::Contains) {
        const auto type = *pokemon_type_from_name(std::get<std::string>(predicate.value));
        return pokemon.primary_type == type || pokemon.secondary_type == type;
    }
    const auto value = read_attribute(predicate.field, pokemon, media);
    const bool null = std::holds_alternative<std::monostate>(value);
    if (predicate.operation == MetadataOperator::IsNull) {
        return null;
    }
    if (predicate.operation == MetadataOperator::IsNotNull) {
        return !null;
    }
    if (null) {
        return false;
    }

    const auto order = compare(value, predicate.value);
    if (order == std::partial_ordering::unordered) {
        return false;
    }
    switch (predicate.operation) {
    case MetadataOperator::Equal: return order == 0;
    case MetadataOperator::NotEqual: return order != 0;
    case MetadataOperator::Less: return order < 0;
    case MetadataOperator::LessEqual: return order <= 0;
    case MetadataOperator::Greater: return order > 0;
    case MetadataOperator::GreaterEqual: return order >= 0;
    default: throw std::logic_error("Invalid comparison operator");
    }
}

} // namespace

void validate_metadata_predicate(const MetadataPredicate& predicate) {
    static_cast<void>(prepare(predicate));
}

MetadataCatalog::MetadataCatalog(std::vector<PokemonMetadata> pokemon, std::vector<MediaRecord> media)
    : pokemon_(std::move(pokemon)), media_(std::move(media)) {
    pokemon_index_.reserve(pokemon_.size());
    media_index_.reserve(media_.size());
    for (std::size_t index = 0; index < pokemon_.size(); ++index) {
        if (!pokemon_index_.emplace(pokemon_[index].pokemon_id, index).second) {
            throw std::invalid_argument("Duplicate Pokémon ID in catalog");
        }
    }
    statistics_.pokemon = pokemon_.size();
    for (std::size_t index = 0; index < media_.size(); ++index) {
        const auto& record = media_[index];
        const auto* pokemon_record = find_pokemon(record.pokemon_id);
        if (!pokemon_record) {
            throw std::invalid_argument("Media references an unknown Pokémon ID");
        }
        if (!media_index_.emplace(record.object_id, index).second) {
            throw std::invalid_argument("Duplicate media object ID in catalog");
        }
        if (record.is_deleted) {
            ++statistics_.deleted_objects;
            continue;
        }
        if (record.media_type() == MediaType::Image) {
            ++statistics_.images;
        } else {
            ++statistics_.audio;
        }
        ++statistics_.active_objects_by_primary_type.at(static_cast<std::size_t>(pokemon_record->primary_type));
    }
}

const PokemonMetadata* MetadataCatalog::find_pokemon(std::uint32_t pokemon_id) const {
    const auto entry = pokemon_index_.find(pokemon_id);
    return entry == pokemon_index_.end() ? nullptr : &pokemon_[entry->second];
}

const MediaRecord* MetadataCatalog::find_media(std::uint64_t object_id) const {
    const auto entry = media_index_.find(object_id);
    if (entry == media_index_.end() || media_[entry->second].is_deleted) {
        return nullptr;
    }
    return &media_[entry->second];
}

std::vector<const MediaRecord*> MetadataCatalog::search(
    std::span<const MetadataPredicate> predicates, std::optional<MediaType> modality) const {
    return search(predicates, modality, std::nullopt);
}

std::vector<const MediaRecord*> MetadataCatalog::search(
    std::span<const MetadataPredicate> predicates, std::optional<MediaType> modality,
    std::optional<std::span<const std::uint64_t>> candidates) const {
    std::vector<PreparedPredicate> prepared;
    prepared.reserve(predicates.size());
    std::ranges::transform(predicates, std::back_inserter(prepared), prepare);

    std::vector<const MediaRecord*> results;
    const auto consider = [&](const MediaRecord& media) {
        if (media.is_deleted || (modality && media.media_type() != *modality)) {
            return;
        }
        const auto& pokemon = *find_pokemon(media.pokemon_id);
        if (std::ranges::all_of(prepared, [&](const auto& predicate) { return matches(predicate, pokemon, media); })) {
            results.push_back(&media);
        }
    };
    if (candidates) {
        for (const auto id : *candidates) {
            if (const auto* media = find_media(id)) {
                consider(*media);
            }
        }
    } else {
        for (const auto& media : media_) {
            consider(media);
        }
    }
    return results;
}

void MetadataCatalog::mark_deleted(std::uint64_t object_id) {
    auto& media = media_.at(media_index_.at(object_id));
    if (media.is_deleted) {
        return;
    }
    media.is_deleted = true;
    ++statistics_.deleted_objects;
    auto& count = media.media_type() == MediaType::Image ? statistics_.images : statistics_.audio;
    --count;
    const auto type = find_pokemon(media.pokemon_id)->primary_type;
    --statistics_.active_objects_by_primary_type.at(static_cast<std::size_t>(type));
}

} // namespace pokedb
