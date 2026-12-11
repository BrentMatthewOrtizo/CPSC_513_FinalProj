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
| Python 3.12 | Data preprocessing and experimental analysis |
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

Enter this query on one line at the `pokedb>` prompt.

```sql
FIND IMAGE WHERE primary_type = 'fire' AND base_stat_total >= 450 SIMILAR TO 'raw/images/6.png' LIMIT 5
```

## Documentation

- [System Architecture](docs/architecture.md)
- [Design Decisions](docs/design_decisions.md)
- [Storage Format](docs/storage_format.md)
- [Query Language](docs/query_language.md)
- [Experimental Methodology](docs/experimental_methodology.md)

## Python Setup

From the repository root, create the project virtual environment with Python 3.12 if it does not already exist.

```sh
python3.12 -m venv .venv
```

On macOS ARM64, install the pinned wheels from PyPI.

```sh
.venv/bin/python -m pip install --only-binary=:all: -r requirements.txt
```

On Linux, install the CPU builds of PyTorch and Torchvision first. The constraints file supplies the same version pins used for the rest of the environment.

```sh
.venv/bin/python -m pip install --only-binary=:all: \
    --index-url https://download.pytorch.org/whl/cpu -c requirements.txt torch torchvision
.venv/bin/python -m pip install --only-binary=:all: -r requirements.txt
```

Verify the installed dependency metadata and run the smoke tests.

```sh
.venv/bin/python -m pip check
.venv/bin/python -m pytest -q
```

The tests use generated inputs to exercise ResNet-18, MFCC extraction, and PNG rendering. They run without a display, model downloads, or a dataset.

## Generation I Dataset

From the repository root, run the acquisition script using the project virtual environment.

```sh
.venv/bin/python scripts/download_dataset.py
.venv/bin/python scripts/download_dataset.py --validate-only
```

The script acquires IDs 1–151 from PokéAPI, with one official artwork image and one latest cry per Pokémon. It saves an ignored snapshot under `data/raw/` and reports record counts and media bytes. Reruns reuse validated per-Pokémon checkpoints. The offline validator checks IDs, media metadata, and SHA-256 checksums. Use `--data-dir` to select a separate dataset root.

## C++ Build

From the repository root, use CMake 3.20 or newer, a C++20 compiler, Make, and the OpenSSL development library. The first configure downloads the pinned C++ dependencies from GitHub.

On macOS with Homebrew OpenSSL, pass `-DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"` when configuring a preset if CMake needs a location hint. On Ubuntu, the development package is `libssl-dev`.

```sh
cmake --preset debug
cmake --build --preset debug --parallel 4
./build-debug/pokedb --help
```

Use `--help` to check the executable before you have a processed dataset. For an application-only build, use the `release` preset.

```sh
cmake --preset release
cmake --build --preset release --parallel 4
./build-release/pokedb --help
```

## Generate Embeddings

After acquiring the raw Generation I snapshot and building the Debug preset, run:

```sh
.venv/bin/python scripts/generate_embeddings.py --cache-dir data/raw/.acquisition/torch-hub
./build-debug/pokedb_validate_dataset data
```

The first run may download the official pretrained ResNet-18 checkpoint. Subsequent runs can reuse the cache. The generator writes a new `data/processed/` snapshot and preserves existing output. Give `--data-dir` a separate dataset root containing a raw snapshot to generate another copy.

## Generate Synthetic Datasets

Generate a benchmark snapshot from an existing, validated Generation I processed dataset.

```sh
.venv/bin/python scripts/generate_synthetic_data.py --size d1
./build-debug/pokedb_validate_dataset data/synthetic/d1
```

The sizes `d1`, `d2`, and `d3` produce 1,000, 10,000, and 100,000 media objects, respectively. Each synthetic Pokémon has one image embedding and one audio embedding. The defaults read from `data/processed`, save under `data/synthetic/<size>/processed`, and use seed 42. Override these with `--source-dir`, `--output-dir`, and `--seed`. Choose a new output root for each run that you want to retain.

The generator uses existing metadata and vectors, so it needs no media downloads or model inference. To query the generated snapshot, pass its dataset root to PokéDB, for example `./build-debug/pokedb --data-dir data/synthetic/d1`.

## Run Queries

Start PokéDB from the repository root after generating a processed dataset:

```sh
./build-debug/pokedb --data-dir data
```

The dataset root defaults to `data`. Enter one complete query per line at the prompt. For example:

```text
FIND IMAGE WHERE primary_type = 'fire' LIMIT 5
EXPLAIN FIND IMAGE WHERE base_stat_total >= 500 USING INDEX
FIND AUDIO SIMILAR TO 'raw/audio/6.ogg' LIMIT 5 USING ANN
STATS
EXIT
```

Use `HELP` to list commands or end input to quit. You can pipe commands into the program or redirect a file with one query per line. Batch mode sends results to stdout and errors to stderr. It continues after query errors and exits with status 1 if any query failed. Invalid startup arguments exit with status 2. DELETE persists a tombstone in the selected dataset.

## B+ Tree Lookup

Create one `pokedb::BPlusTree` per unsigned numeric attribute you want to index, such as `object_id`, `pokemon_id`, or `base_stat_total`. Populate it with `insert(attribute, object_id)` using live catalog records. `lookup(value)` returns matching object IDs. `range(lower, upper)` returns IDs ordered by attribute and then object ID. Each bound can be omitted or set to `Bound{value, inclusive}`. The default order is 32, with a constructor option for experiments.

The query engine can use these IDs to fetch catalog records, apply remaining predicates, and exclude logically deleted objects. Rebuild the in-memory indexes from the catalog at startup.

## Query and Vector Interfaces

`QueryParser::parse(text)` produces a typed command for the planner or throws `QueryParseError` with a byte offset. `VectorIndex` builds a single image or audio search space from a loaded dataset. It supports exact retrieval over the whole space or a candidate list and HNSW after `build_ann()`. Both methods return ranked object IDs and cosine scores. The [planner and executor handoff](docs/query_language.md#10-planner-and-executor-handoff) describes defaults, error handling, and index lifetime.

## C++ Tests

After building the `debug` preset, run CTest from the repository root.

```sh
ctest --preset debug
```

CTest discovers the Catch2 cases for storage, indexing, retrieval, parsing, planning, execution, and the terminal interface. The Debug test preset fails if it discovers zero tests.

## Run Benchmarks

Build the Release preset and run a dataset-free test suite separately from performance measurements. With a processed Generation I snapshot available, use a new output directory for a small benchmark smoke run.

```sh
cmake --preset release
cmake --build --preset release --parallel 4
./build-release/pokedb_benchmark data data/results/d0-smoke --smoke --parameter-sweeps --correctness
.venv/bin/python scripts/plot_results.py --run D0=data/results/d0-smoke --output-dir data/results/smoke-plots
```

For the full evaluation, run the Release benchmark sequentially on D0–D3 without `--smoke`. Use `--parameter-sweeps --correctness` on D2 or use `--correctness` on a separate smaller run. See the [experimental methodology](docs/experimental_methodology.md#11-benchmark-runner) for coverage and metric definitions.

## Continuous Integration

The [Environment checks workflow](.github/workflows/environment.yml) runs one Ubuntu 24.04 job for pull requests targeting `main` and pushes to `main`. It builds the Debug preset, runs the executable and CTest, installs the Linux CPU wheels, and runs `pip check` and pytest. The smoke tests use generated inputs.

## Project Status

Currently under development. System architecture and experimental planning have been completed.

The repository includes Generation I acquisition and embeddings, processed storage, a metadata catalog, a B+ tree, vector search, a query parser, and Python and C++ tests. The query planner, execution engine, and terminal interface support structured, similarity, and hybrid queries.

## Acknowledgments

Pokémon metadata and media references are obtained through PokéAPI and its associated repositories. Pokémon-related intellectual property belongs to its respective rights holders.

This project is developed for academic and educational purposes.