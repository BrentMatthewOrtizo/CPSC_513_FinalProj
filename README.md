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

## Implemented Features

- Pokémon metadata, artwork, and audio storage.
- Self-implemented B+ tree indexing.
- ResNet-18 image embeddings and MFCC audio embeddings.
- Exact vector similarity search.
- HNSW approximate nearest-neighbor search.
- Filter-first and vector-first hybrid retrieval.
- Custom SQL-like query language.
- Selectivity-aware query optimization.
- Performance benchmarking and correctness testing.

## Build and Runtime Dependencies

| Dependency | Requirement |
|---|---|
| Platform | macOS ARM64 or Ubuntu Linux, including Ubuntu under WSL2 |
| C++ toolchain | A C++20 compiler, CMake 3.20 or newer, Make, Git, and OpenSSL development headers with Crypto |
| C++ libraries | CMake fetches nlohmann/json 3.12.0, hnswlib 0.8.0, and Catch2 3.8.1. Catch2 is used by the Debug test preset. |
| Python tools | Python 3.12 and the package versions in [requirements.txt](requirements.txt). Python handles acquisition, embeddings, synthetic datasets, tests, and plot generation. NumPy resolves through the scientific Python dependencies. Benchmark metadata records its version. |

The checked-in [CMake presets](CMakePresets.json) configure Debug and Release builds. A fresh setup needs network access for dependencies, the PokéAPI data and media, and the pretrained ResNet-18 weights. The query engine can run from a complete processed snapshot and its referenced media without accessing those services.

## Repository Structure

```text
PokéDB/
├── headers/          # C++ headers
├── src/              # C++ implementation
├── scripts/          # Python preprocessing and analysis
├── tests/            # Correctness tests
├── examples/         # Sample configuration and representative query batch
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

On Linux, install the CPU builds of PyTorch and Torchvision first. The first command uses `requirements.txt` as a constraints file so the CPU wheels match the project pins.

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

The tests use generated inputs to exercise the image and audio pipelines and benchmark plotting. The test suite runs offline. If Numba reports that its cache cannot be written, set `NUMBA_CACHE_DIR` to a writable directory and rerun pytest.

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

## Reproduce Representative Queries

After building Debug and validating the Generation I dataset, run this batch from the repository root:

```sh
. ./examples/generation-i.conf.sh
"$POKEDB_DEMO_BINARY" --data-dir "$POKEDB_DEMO_DATA_DIR" < "$POKEDB_DEMO_QUERIES"
```

The [sample configuration](examples/generation-i.conf.sh) selects the executable, dataset root, and [query file](examples/generation-i.pokedb). Source it in a POSIX-compatible shell, then override a variable if your checkout uses a different location. The sample uses the same `--data-dir` option as an interactive launch. The dataset root contains both the `processed/` snapshot and the referenced `raw/` media.

The batch exercises each core retrieval path without modifying the dataset. On the verified Generation I snapshot, look for these results:

| Query | Expected result |
|---|---|
| `STATS` | 151 Pokémon, 151 live images, 151 live audio objects, zero deletions, and both ANN graphs ready |
| `GET 11` and `GET 12` | Separate image and audio records for Pokémon ID 6, Charizard |
| `SCAN` and `INDEX` for images with base-stat total ≥ 500 | The same five IDs in order: 5, 11, 17, 61, 67 |
| `EXACT` and `ANN` for audio similar to object 12 | Five audio results tagged with the selected strategy. Exact order on the verified snapshot was 190, 260, 182, 134, 6. |
| `FILTER_FIRST` and `VECTOR_FIRST` for images similar to object 11 with the same metadata threshold | Five matching images per strategy. Filter-first order on the verified snapshot was 285, 61, 271, 297, 67. |
| `EXPLAIN` for the hybrid query with the default strategy | `VECTOR_FIRST` with candidate upper bound 151 |

Approximate rankings and floating-point scores can vary with the embeddings and platform. For the live demonstration, start `./build-debug/pokedb --data-dir data` from the repository root and enter the commands one at a time. Batch input returns status 1 if a query fails. Invalid startup arguments return status 2. Use a disposable snapshot to demonstrate `DELETE`, which persists a tombstone.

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

For the full evaluation, first generate and validate D1–D3 with the dataset commands above. With the default dataset paths, run each workload sequentially into a fresh output directory:

```sh
./build-release/pokedb_benchmark data data/results/evaluation-d0
./build-release/pokedb_benchmark data/synthetic/d1 data/results/evaluation-d1 --correctness
./build-release/pokedb_benchmark data/synthetic/d2 data/results/evaluation-d2 --parameter-sweeps
./build-release/pokedb_benchmark data/synthetic/d3 data/results/evaluation-d3
.venv/bin/python scripts/plot_results.py \
  --run D0=data/results/evaluation-d0 --run D1=data/results/evaluation-d1 \
  --run D2=data/results/evaluation-d2 --run D3=data/results/evaluation-d3 \
  --output-dir data/results/evaluation-report
```

The archived D0–D3 runs used Ubuntu under WSL2. Use their source hashes and run metadata when comparing regenerated datasets, and report timings from your own host separately. The [experimental methodology](docs/experimental_methodology.md#11-benchmark-runner) defines the workloads and metrics.

`PokéDB Benchmark Evidence - Optional.zip` contains the original D0–D3 samples, run metadata, environment details, D0 source hashes, `summary.csv`, and four plots. The ZIP is submitted separately as optional benchmark evidence.

## Continuous Integration

The [Environment checks workflow](.github/workflows/environment.yml) runs one Ubuntu 24.04 job for pull requests targeting `main` and pushes to `main`. It builds the Debug preset, runs the executable and CTest, installs the Linux CPU wheels, and runs `pip check` and pytest. The smoke tests use generated inputs.

## Project Status

The engine and D0–D3 evaluation are complete. Milestone 8.15 includes the final technical report, the recorded demo, and the reproducibility materials merged in PR #16. The PDF and demo video or viewing link accompany the source archive.

To replay the demo queries, follow [Reproduce Representative Queries](#reproduce-representative-queries). See the [implementation plan](docs/implementation_plan.md#8-current-development-checkpoint) and [development log](docs/development_log.md#3-current-checkpoint) for verification and status.

## Acknowledgments

Pokémon metadata and media references are obtained through PokéAPI and its associated repositories. Pokémon-related intellectual property belongs to its respective rights holders.

This project is developed for academic and educational purposes.
