#include "StorageManager.h"

#include <algorithm>
#include <array>
#include <type_traits>
#include <bit>
#include <cmath>
#include <fstream>
#include <limits>
#include <memory>
#include <openssl/evp.h>
#include <random>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace pokedb {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::uint32_t schema_version = 1;
constexpr std::string_view binary_format = "float32-le";
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
static_assert(std::endian::native == std::endian::little || std::endian::native == std::endian::big);

[[noreturn]] void invalid(const std::string& reason) {
    throw std::runtime_error(reason);
}

template<class T>
T integer(const json& value, std::string_view field) {
    if (value.is_number_unsigned()) {
        const auto number = value.get<std::uint64_t>();
        if (std::in_range<T>(number)) {
            return static_cast<T>(number);
        }
    } else if (value.is_number_integer()) {
        const auto number = value.get<std::int64_t>();
        if (std::in_range<T>(number)) {
            return static_cast<T>(number);
        }
    }
    invalid("Invalid integer field: " + std::string(field));
}

template<class T>
T field(const json& object, std::string_view key) {
    if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool>) {
        return integer<T>(object.at(key), key);
    } else {
        const auto& value = object.at(key);
        if constexpr (std::is_floating_point_v<T>) {
            if (!value.is_number()) {
                invalid("Invalid numeric field: " + std::string(key));
            }
        }
        return value.get<T>();
    }
}

PokemonType read_type(const json& value) {
    const auto type = pokemon_type_from_name(value.get<std::string>());
    if (!type) {
        invalid("Unknown Pokémon type: " + value.dump());
    }
    return *type;
}

PokemonMetadata read_pokemon(const json& row) {
    PokemonMetadata result{
        .pokemon_id = field<std::uint32_t>(row, "pokemon_id"),
        .name = field<std::string>(row, "name"),
        .generation = field<std::uint8_t>(row, "generation"),
        .primary_type = read_type(row.at("primary_type")),
        .secondary_type = std::nullopt,
        .is_legendary = field<bool>(row, "is_legendary"),
        .is_mythical = field<bool>(row, "is_mythical"),
        .height_dm = field<std::uint32_t>(row, "height_dm"),
        .weight_hg = field<std::uint32_t>(row, "weight_hg"),
        .hp = field<std::uint16_t>(row, "hp"),
        .attack = field<std::uint16_t>(row, "attack"),
        .defense = field<std::uint16_t>(row, "defense"),
        .special_attack = field<std::uint16_t>(row, "special_attack"),
        .special_defense = field<std::uint16_t>(row, "special_defense"),
        .speed = field<std::uint16_t>(row, "speed"),
    };
    const auto secondary = row.find("secondary_type");
    if (secondary != row.end() && !secondary->is_null()) {
        result.secondary_type = read_type(*secondary);
    }
    return result;
}

json write_pokemon(const PokemonMetadata& row) {
    return {
        {"pokemon_id", row.pokemon_id}, {"name", row.name}, {"generation", row.generation},
        {"primary_type", pokemon_type_name(row.primary_type)},
        {"secondary_type", row.secondary_type ? json(pokemon_type_name(*row.secondary_type)) : json(nullptr)},
        {"is_legendary", row.is_legendary}, {"is_mythical", row.is_mythical},
        {"height_dm", row.height_dm}, {"weight_hg", row.weight_hg}, {"hp", row.hp},
        {"attack", row.attack}, {"defense", row.defense}, {"special_attack", row.special_attack},
        {"special_defense", row.special_defense}, {"speed", row.speed}
    };
}

MediaRecord read_media(const json& row) {
    MediaRecord result{
        .object_id = field<std::uint64_t>(row, "object_id"),
        .pokemon_id = field<std::uint32_t>(row, "pokemon_id"),
        .physical_location = field<std::string>(row, "physical_location"),
        .size_bytes = field<std::uint64_t>(row, "size_bytes"),
        .timestamp = field<std::int64_t>(row, "timestamp"),
        .embedding_offset = field<std::uint64_t>(row, "embedding_offset"),
        .embedding_dimension = field<std::uint32_t>(row, "embedding_dimension"),
        .source_url = field<std::string>(row, "source_url"),
        .checksum = field<std::string>(row, "checksum"),
        .is_deleted = field<bool>(row, "is_deleted"),
        .metadata = ImageMetadata{},
    };
    const auto modality = field<std::string>(row, "media_type");
    const auto channels = field<std::uint8_t>(row, "channels");
    const auto format = field<std::string>(row, "format");
    if (modality == "image") {
        if (row.contains("duration_seconds") || row.contains("sample_rate_hz")) {
            invalid("Image record contains audio metadata");
        }
        result.metadata = ImageMetadata{field<std::uint32_t>(row, "width_px"),
                                        field<std::uint32_t>(row, "height_px"), channels, format};
    } else if (modality == "audio") {
        if (row.contains("width_px") || row.contains("height_px")) {
            invalid("Audio record contains image metadata");
        }
        result.metadata = AudioMetadata{field<double>(row, "duration_seconds"),
                                        field<std::uint32_t>(row, "sample_rate_hz"), channels, format};
    } else {
        invalid("Unknown media type: " + modality);
    }
    return result;
}

json write_media(const MediaRecord& row) {
    json result{
        {"object_id", row.object_id}, {"pokemon_id", row.pokemon_id},
        {"physical_location", row.physical_location}, {"size_bytes", row.size_bytes},
        {"timestamp", row.timestamp}, {"embedding_offset", row.embedding_offset},
        {"embedding_dimension", row.embedding_dimension}, {"source_url", row.source_url},
        {"checksum", row.checksum}, {"is_deleted", row.is_deleted}
    };
    if (const auto* image = std::get_if<ImageMetadata>(&row.metadata)) {
        result.update(json{{"media_type", "image"}, {"width_px", image->width_px}, {"height_px", image->height_px},
                           {"channels", image->channels}, {"format", image->format}});
    } else {
        const auto& audio = std::get<AudioMetadata>(row.metadata);
        result.update(json{{"media_type", "audio"}, {"duration_seconds", audio.duration_seconds},
                           {"sample_rate_hz", audio.sample_rate_hz}, {"channels", audio.channels},
                           {"format", audio.format}});
    }
    return result;
}

json read_json(const fs::path& path) {
    std::ifstream input(path);
    if (!input) {
        invalid("Cannot open " + path.string());
    }
    try {
        return json::parse(input);
    } catch (const json::exception& error) {
        invalid(path.string() + ": " + error.what());
    }
}

template<class Reader>
auto read_records(const fs::path& path, Reader reader) {
    const auto rows = read_json(path);
    if (!rows.is_array()) {
        invalid("Expected array in " + path.string());
    }
    std::vector<decltype(reader(rows.front()))> records;
    records.reserve(rows.size());
    for (std::size_t index = 0; index < rows.size(); ++index) {
        try {
            records.push_back(reader(rows[index]));
        } catch (const std::exception& error) {
            invalid(path.string() + " row " + std::to_string(index) + ": " + error.what());
        }
    }
    return records;
}

template<class Record, class Writer>
json encode_records(const std::vector<Record>& records, Writer writer) {
    json rows = json::array();
    for (const auto& record : records) {
        rows.push_back(writer(record));
    }
    return rows;
}

EmbeddingSettings read_settings(const json& value) {
    return {field<std::uint32_t>(value, "dimension"), value.at("generation")};
}

std::size_t image_count(const StoredDataset& dataset) {
    return std::ranges::count_if(dataset.media, [](const auto& row) { return row.media_type() == MediaType::Image; });
}

json encode_manifest(const StoredDataset& dataset) {
    const auto images = image_count(dataset);
    return {
        {"schema_version", schema_version},
        {"dataset_version", dataset.dataset_version},
        {"dataset_kind", dataset.kind == DatasetKind::Real ? "real" : "synthetic"},
        {"record_counts", {{"pokemon", dataset.pokemon.size()}, {"images", images},
                           {"audio", dataset.media.size() - images}}},
        {"embeddings", {{"format", binary_format},
                        {"image", {{"dimension", dataset.image.dimension}, {"generation", dataset.image.generation}}},
                        {"audio", {{"dimension", dataset.audio.dimension}, {"generation", dataset.audio.generation}}}}}
    };
}

[[maybe_unused]] std::uint32_t swap_bytes(std::uint32_t n) {
    return ((n & 0x000000ffU) << 24) | ((n & 0x0000ff00U) << 8)
        | ((n & 0x00ff0000U) >> 8) | ((n & 0xff000000U) >> 24);
}

float convert_endian(float value) {
    if constexpr (std::endian::native == std::endian::big) {
        return std::bit_cast<float>(swap_bytes(std::bit_cast<std::uint32_t>(value)));
    }
    return value;
}

std::vector<float> read_vectors(const fs::path& path, std::uint32_t dimension, bool single_vector = false) {
    if (dimension == 0) {
        invalid("Embedding dimension is zero");
    }
    const auto size = fs::file_size(path);
    const auto stride = std::uint64_t{dimension} * sizeof(float);
    if (size % stride != 0 || (single_vector && size != stride) ||
        size > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max()) ||
        size / sizeof(float) > std::vector<float>{}.max_size()) {
        invalid("Invalid embedding file length: " + path.string());
    }
    std::ifstream input(path, std::ios::binary);
    std::vector<float> vectors(size / sizeof(float));
    if (!input || (size && !input.read(reinterpret_cast<char*>(vectors.data()), static_cast<std::streamsize>(size)))) {
        invalid("Unable to read embedding file: " + path.string());
    }
    if constexpr (std::endian::native == std::endian::big) {
        for (auto& value : vectors) {
            value = convert_endian(value);
        }
    }
    return vectors;
}

std::ofstream output_file(const fs::path& path) {
    std::ofstream output;
    output.exceptions(std::ios::badbit | std::ios::failbit);
    output.open(path, std::ios::binary);
    return output;
}

void write_json(const fs::path& path, const json& value) {
    auto output = output_file(path);
    output << value.dump(2) << '\n';
    output.close();
}

void write_vectors(const fs::path& path, const std::vector<float>& vectors) {
    auto output = output_file(path);
    if constexpr (std::endian::native == std::endian::little) {
        if (!vectors.empty()) {
            output.write(reinterpret_cast<const char*>(vectors.data()),
                         static_cast<std::streamsize>(vectors.size() * sizeof(float)));
        }
    } else {
        for (auto value : vectors) {
            const float encoded = convert_endian(value);
            output.write(reinterpret_cast<const char*>(&encoded), sizeof(encoded));
        }
    }
    output.close();
}

std::string sha256(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        invalid("Cannot read media file " + path.string());
    }
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!context || EVP_DigestInit_ex(context.get(), EVP_sha256(), nullptr) != 1) {
        invalid("Cannot initialize SHA-256");
    }
    std::array<char, 16384> block;
    while (input.read(block.data(), block.size()) || input.gcount() > 0) {
        if (EVP_DigestUpdate(context.get(), block.data(), static_cast<std::size_t>(input.gcount())) != 1) {
            invalid("Cannot hash media file " + path.string());
        }
    }
    if (input.bad() || !input.eof()) {
        invalid("Cannot read media file " + path.string());
    }
    std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
    unsigned count = 0;
    if (EVP_DigestFinal_ex(context.get(), digest.data(), &count) != 1 || count != 32) {
        invalid("Cannot finalize SHA-256");
    }
    constexpr std::string_view hex = "0123456789abcdef";
    std::string result;
    result.reserve(count * 2);
    for (unsigned i = 0; i < count; ++i) {
        result += hex[digest[i] >> 4];
        result += hex[digest[i] & 15];
    }
    return result;
}

void validate_payload(const fs::path& root, const MediaRecord& media, DatasetKind kind) {
    const fs::path relative(media.physical_location);
    if (relative.empty()) {
        if (kind == DatasetKind::Synthetic) {
            return;
        }
        invalid("Missing media path for object " + std::to_string(media.object_id));
    }
    if (relative.is_absolute() || media.physical_location.find('\0') != std::string::npos ||
        std::ranges::find(relative, fs::path("..")) != relative.end()) {
        invalid("Media path must stay inside dataset root: " + relative.string());
    }
    const auto full = fs::weakly_canonical(root / relative);
    const auto inside = full.lexically_relative(root);
    if (inside.empty() || *inside.begin() == "..") {
        invalid("Media path escapes dataset root: " + relative.string());
    }
    if (kind == DatasetKind::Synthetic && !fs::exists(full)) {
        return;
    }
    if (!fs::is_regular_file(full) || fs::file_size(full) != media.size_bytes) {
        invalid("Missing file or media size mismatch: " + full.string());
    }
    auto checksum = media.checksum;
    for (auto& digit : checksum) {
        if (digit >= 'A' && digit <= 'F') {
            digit += 'a' - 'A';
        }
    }
    if (sha256(full) != checksum) {
        invalid("Media SHA-256 mismatch: " + full.string());
    }
}

void validate_vectors(const std::vector<float>& values, std::uint32_t dimension) {
    if (values.size() % dimension != 0 ||
        values.size() > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max()) / sizeof(float)) {
        invalid("Invalid embedding file length");
    }
    for (std::size_t start = 0; start < values.size(); start += dimension) {
        double squared_norm = 0;
        for (std::size_t index = start; index < start + dimension; ++index) {
            const double value = values[index];
            if (!std::isfinite(value)) {
                invalid("Nonfinite embedding component");
            }
            squared_norm += value * value;
        }
        if (std::abs(std::sqrt(squared_norm) - 1.0) > 1e-4) {
            invalid("Embedding is not L2-normalized");
        }
    }
}

void validate(const fs::path& root, const StoredDataset& dataset) {
    if (dataset.dataset_version.empty() || dataset.image.dimension != 512 || dataset.audio.dimension != 80 ||
        !dataset.image.generation.is_object() || !dataset.audio.generation.is_object()) {
        invalid("Invalid dataset version or embedding settings");
    }
    validate_vectors(dataset.image_embeddings, dataset.image.dimension);
    validate_vectors(dataset.audio_embeddings, dataset.audio.dimension);
    std::unordered_set<std::uint32_t> pokemon_ids;
    for (const auto& pokemon : dataset.pokemon) {
        if (!pokemon_ids.insert(pokemon.pokemon_id).second) {
            invalid("Duplicate Pokémon ID: " + std::to_string(pokemon.pokemon_id));
        }
        if (!pokemon.pokemon_id || pokemon.name.empty() || !pokemon.generation || !pokemon.height_dm ||
            !pokemon.weight_hg || pokemon.secondary_type == pokemon.primary_type) {
            invalid("Invalid Pokémon record: " + std::to_string(pokemon.pokemon_id));
        }
    }

    std::unordered_set<std::uint64_t> object_ids;
    const auto canonical_root = fs::weakly_canonical(root);
    for (const auto& media : dataset.media) {
        if (!object_ids.insert(media.object_id).second) {
            invalid("Duplicate object ID: " + std::to_string(media.object_id));
        }
        if (!pokemon_ids.contains(media.pokemon_id)) {
            invalid("Unknown Pokémon ID for object " + std::to_string(media.object_id));
        }
        if (const auto* image = std::get_if<ImageMetadata>(&media.metadata)) {
            if (!image->width_px || !image->height_px || !image->channels || image->format.empty()) {
                invalid("Invalid image metadata");
            }
        } else {
            const auto& audio = std::get<AudioMetadata>(media.metadata);
            if (!std::isfinite(audio.duration_seconds) || audio.duration_seconds <= 0 ||
                !audio.sample_rate_hz || !audio.channels || audio.format.empty()) {
                invalid("Invalid audio metadata");
            }
        }

        const bool image = media.media_type() == MediaType::Image;
        const auto& values = image ? dataset.image_embeddings : dataset.audio_embeddings;
        const auto dimension = image ? dataset.image.dimension : dataset.audio.dimension;
        const std::uint64_t stride = std::uint64_t{dimension} * sizeof(float);
        const std::uint64_t bytes = values.size() * sizeof(float);
        if (media.embedding_dimension != dimension || media.embedding_offset % stride != 0 ||
            media.embedding_offset > bytes || stride > bytes - media.embedding_offset) {
            invalid("Invalid embedding reference for object " + std::to_string(media.object_id));
        }
        validate_payload(canonical_root, media, dataset.kind);
    }
}

class StagingDirectory {
public:
    explicit StagingDirectory(const fs::path& parent) {
        std::random_device random;
        do {
            path = parent / (".pokedb-stage-" + std::to_string(random()));
        } while (!fs::create_directory(path));
    }

    StagingDirectory(const StagingDirectory&) = delete;
    StagingDirectory& operator=(const StagingDirectory&) = delete;

    ~StagingDirectory() {
        if (!path.empty()) {
            std::error_code error;
            fs::remove_all(path, error);
        }
    }

    fs::path path;
};

} // namespace

StoredDataset StorageManager::load(const fs::path& dataset_root) {
    const auto processed = dataset_root / "processed";
    const auto manifest = read_json(processed / "manifest.json");
    if (field<std::uint32_t>(manifest, "schema_version") != schema_version) {
        invalid("Unsupported dataset schema version");
    }
    const auto kind = field<std::string>(manifest, "dataset_kind");
    if (kind != "real" && kind != "synthetic") {
        invalid("Unknown dataset kind: " + kind);
    }
    const auto& embeddings = manifest.at("embeddings");
    if (field<std::string>(embeddings, "format") != binary_format) {
        invalid("Unsupported embedding format");
    }

    StoredDataset dataset;
    dataset.dataset_version = field<std::string>(manifest, "dataset_version");
    dataset.kind = kind == "real" ? DatasetKind::Real : DatasetKind::Synthetic;
    dataset.image = read_settings(embeddings.at("image"));
    dataset.audio = read_settings(embeddings.at("audio"));
    if (dataset.image.dimension != 512 || dataset.audio.dimension != 80) {
        invalid("Unsupported embedding dimensions");
    }
    dataset.pokemon = read_records(processed / "pokemon.json", read_pokemon);
    dataset.media = read_records(processed / "catalog.json", read_media);
    const auto& counts = manifest.at("record_counts");
    const auto images = image_count(dataset);
    if (field<std::uint64_t>(counts, "pokemon") != dataset.pokemon.size() ||
        field<std::uint64_t>(counts, "images") != images ||
        field<std::uint64_t>(counts, "audio") != dataset.media.size() - images) {
        invalid("Manifest record counts do not match dataset");
    }
    dataset.image_embeddings = read_vectors(processed / "embeddings/image_embeddings.bin", dataset.image.dimension);
    dataset.audio_embeddings = read_vectors(processed / "embeddings/audio_embeddings.bin", dataset.audio.dimension);
    validate(dataset_root, dataset);
    return dataset;
}

void StorageManager::save(const fs::path& dataset_root, const StoredDataset& dataset) {
    const auto processed = dataset_root / "processed";
    // The repository keeps a placeholder in otherwise empty processed directories.
    if (fs::exists(processed)) {
        for (const auto& entry : fs::directory_iterator(processed)) {
            if (entry.path().filename() != ".gitkeep") {
                invalid("A processed snapshot already exists in " + processed.string());
            }
        }
    }
    validate(dataset_root, dataset);
    fs::create_directories(dataset_root);
    StagingDirectory staging(dataset_root);
    fs::create_directory(staging.path / "embeddings");
    write_json(staging.path / "pokemon.json", encode_records(dataset.pokemon, write_pokemon));
    write_json(staging.path / "catalog.json", encode_records(dataset.media, write_media));
    write_json(staging.path / "manifest.json", encode_manifest(dataset));
    write_vectors(staging.path / "embeddings/image_embeddings.bin", dataset.image_embeddings);
    write_vectors(staging.path / "embeddings/audio_embeddings.bin", dataset.audio_embeddings);

    if (fs::is_regular_file(processed / ".gitkeep")) {
        // With a repository placeholder present, publish the manifest last as the snapshot marker.
        constexpr std::array files{"embeddings", "pokemon.json", "catalog.json", "manifest.json"};
        std::size_t published = 0;
        try {
            for (const auto* name : files) {
                fs::rename(staging.path / name, processed / name);
                ++published;
            }
        } catch (...) {
            std::error_code error;
            while (published != 0) {
                fs::remove_all(processed / files[--published], error);
            }
            throw;
        }
    } else {
        fs::rename(staging.path, processed);
        staging.path.clear();
    }
}

std::vector<float> StorageManager::read_query_vector(const fs::path& path, std::uint32_t dimension) {
    return read_vectors(path, dimension, true);
}

bool StorageManager::mark_deleted(const fs::path& dataset_root, std::uint64_t object_id) {
    auto dataset = load(dataset_root);
    const auto match = std::ranges::find(dataset.media, object_id, &MediaRecord::object_id);
    if (match == dataset.media.end() || match->is_deleted) {
        return false;
    }
    match->is_deleted = true;
    const auto processed = dataset_root / "processed";
    StagingDirectory staging(processed);
    const auto catalog = staging.path / "catalog.json";
    write_json(catalog, encode_records(dataset.media, write_media));
    fs::rename(catalog, processed / "catalog.json");
    return true;
}

} // namespace pokedb
