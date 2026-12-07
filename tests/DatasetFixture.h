#pragma once

#include "StorageManager.h"

#include <filesystem>
#include <random>

namespace pokedb::test {

class DatasetFixture {
public:
    DatasetFixture() {
        std::random_device random;
        do {
            root = std::filesystem::temp_directory_path() / ("pokedb-test-" + std::to_string(random()));
        } while (!std::filesystem::create_directory(root));
    }

    DatasetFixture(const DatasetFixture&) = delete;
    DatasetFixture& operator=(const DatasetFixture&) = delete;

    ~DatasetFixture() {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    std::filesystem::path root;
};

inline StoredDataset sample_dataset() {
    StoredDataset dataset;
    dataset.dataset_version = "fixture-1";
    dataset.kind = DatasetKind::Synthetic;
    dataset.image.generation = {{"model", "fixture"}};
    dataset.pokemon = {
        {.pokemon_id = 1, .name = "bulbasaur", .generation = 1, .primary_type = PokemonType::Grass,
         .secondary_type = PokemonType::Poison, .height_dm = 7, .weight_hg = 69,
         .hp = 45, .attack = 49, .defense = 49, .special_attack = 65, .special_defense = 65, .speed = 45},
        {.pokemon_id = 4, .name = "charmander", .generation = 1, .primary_type = PokemonType::Fire,
         .secondary_type = std::nullopt, .height_dm = 6, .weight_hg = 85,
         .hp = 39, .attack = 52, .defense = 43, .special_attack = 60, .special_defense = 50, .speed = 65}
    };
    dataset.image_embeddings.resize(2 * 512);
    dataset.image_embeddings[0] = 1;
    dataset.image_embeddings[512 + 1] = 1;
    dataset.audio_embeddings.resize(80);
    dataset.audio_embeddings[0] = 1;

    MediaRecord image;
    image.object_id = 1;
    image.pokemon_id = 1;
    image.embedding_dimension = 512;
    image.metadata = ImageMetadata{4, 2, 3, "png"};

    MediaRecord audio;
    audio.object_id = 2;
    audio.pokemon_id = 1;
    audio.embedding_dimension = 80;
    audio.metadata = AudioMetadata{0.5, 8000, 1, "ogg"};

    MediaRecord deleted = image;
    deleted.object_id = 7;
    deleted.pokemon_id = 4;
    deleted.embedding_offset = 512 * sizeof(float);
    deleted.is_deleted = true;
    dataset.media = {image, audio, deleted};
    return dataset;
}

} // namespace pokedb::test
