# CPSC 513 - Multimodal Database Engine
# PokéDB

A multimodal database engine for Pokémon metadata, images, and audio retrieval.

**Course:** CPSC 513 — Database System Implementation  
**Instructor:** Professor Erik Linstead  
**Institution:** Chapman University  
**Semester:** Fall 2026

## Authors

| Name | Email |
|---|---|
| Brent Matthew Ortizo | ortizo@chapman.edu |
| Manuel Pangelinan | mpangelinan@chapman.edu |

## Overview

PokéDB is a multimodal database engine designed to support structured metadata retrieval, vector similarity search, and hybrid queries using Generation I Pokémon data.

The project investigates the performance, accuracy, and scalability of traditional database indexing and modern vector retrieval techniques.

## Planned Features

- Pokémon metadata, artwork, and audio storage.
- Self-implemented B+ tree indexing.
- ResNet-18 image embeddings and MFCC audio embeddings.
- Exact vector similarity search.
- HNSW approximate nearest-neighbor search.
- Filter-first and vector-first hybrid retrieval.
- Custom SQL-like query language.
- Selectivity-aware query optimization.
- Performance benchmarking and correctness testing.

## Technologies

| Technology | Purpose |
|---|---|
| C++20 | Core database engine |
| Python | Data preprocessing and experimental analysis |
| CMake | Build system |
| PokéAPI | Pokémon data acquisition |
| PyTorch and Torchvision | Image embedding generation |
| Librosa | Audio feature extraction |
| hnswlib | Approximate nearest-neighbor indexing |
| nlohmann/json | JSON serialization |
| Catch2 | Unit and integration testing |
| Matplotlib | Experimental visualization |

## Repository Structure

```text
PokéDB/
├── headers/          # C++ headers
├── src/              # C++ implementation
├── scripts/          # Python preprocessing and analysis
├── tests/            # Correctness tests
├── docs/             # Technical documentation
├── data/             # Datasets and experimental results
├── CMakeLists.txt    # C++ build configuration
├── requirements.txt # Python dependencies
└── README.md
```

## Example Query

```sql
FIND IMAGE
WHERE primary_type = 'fire'
AND base_stat_total >= 450
SIMILAR TO 'raw/images/6.png'
LIMIT 5
```

## Documentation

- [System Architecture](docs/architecture.md)
- [Design Decisions](docs/design_decisions.md)
- [Storage Format](docs/storage_format.md)
- [Query Language](docs/query_language.md)
- [Experimental Methodology](docs/experimental_methodology.md)

## Project Status

Currently under development. System architecture and experimental planning have been completed.

Installation, build, and usage instructions will be provided as implementation progresses.

## Acknowledgments

Pokémon metadata and media references are obtained through PokéAPI and its associated repositories. Pokémon-related intellectual property belongs to its respective rights holders.

This project is developed for academic and educational purposes.