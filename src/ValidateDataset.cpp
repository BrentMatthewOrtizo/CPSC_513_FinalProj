#include "StorageManager.h"

#include <exception>
#include <iostream>

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: pokedb_validate_dataset DATASET_ROOT\n";
        return 2;
    }
    try {
        const auto dataset = pokedb::StorageManager::load(argv[1]);
        std::cout << "Validated " << dataset.pokemon.size() << " Pokémon, " << dataset.media.size()
                  << " media records, " << dataset.image_embeddings.size() / dataset.image.dimension
                  << " image vectors, and " << dataset.audio_embeddings.size() / dataset.audio.dimension
                  << " audio vectors.\n";
    } catch (const std::exception& error) {
        std::cerr << "Invalid processed dataset: " << error.what() << '\n';
        return 1;
    }
}
