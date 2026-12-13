# PokéDB — Development Log

**Course:** CPSC 513 — Database System Implementation  
**Instructor:** Professor Erik Linstead  
**Institution:** Chapman University  
**Semester:** Fall 2026

## Authors

| Name | Email |
|---|---|
| Brent Matthew Ortizo | ortizo@chapman.edu |
| Manuel Pangelinan | mpangelinan@chapman.edu |

## 1. Purpose

This document records significant implementation progress, engineering decisions, verification results, and outstanding issues.

Detailed source code changes are maintained through Git commits and pull requests.

Entries should remain concise and distinguish implemented, verified, approved, and integrated functionality.

## 2. Development History

### Initial System Planning

**Milestones:** Steps 1–7  
**Status:** Approved

**Completed Work:**

- Defined the project scope and data requirements.
- Established the logical and physical data models.
- Selected traditional and vector indexing mechanisms.
- Designed query processing and hybrid retrieval strategies.
- Established experimental workloads and correctness testing methodology.

**Documentation:**

- README.md
- docs/architecture.md
- docs/design_decisions.md
- docs/storage_format.md
- docs/query_language.md
- docs/experimental_methodology.md

### Initial Repository Configuration

**Milestone:** 8.0–8.1.2  
**Author:** Brent Matthew Ortizo

**Completed Work:**

- Established the repository directory structure.
- Configured .gitignore.
- Configured CMake and C++20.
- Verified CMake configuration and build file generation.

**Verification:**

- CMake configuration succeeded.
- Generated build files are ignored by Git.

### C++ Dependency Configuration

**Milestone:** 8.1.3  
**Author:** Brent Matthew Ortizo  
**Reference commit:** 00a6efa

| Dependency | Version |
|---|---|
| nlohmann/json | 3.12.0 |
| hnswlib | 0.8.0 |
| Catch2 | 3.8.1 |

**Decisions:**

- Manage C++ dependencies through CMake FetchContent.
- Pin dependency versions for reproducibility.
- Maintain dependencies within the local build directory.

**Verification:**

- All three dependencies were downloaded and configured successfully.

**Remaining Issues:**

- C++ compilation and execution require verification.
- Catch2 tests have not yet been registered and executed.

### Python Virtual Environment

**Milestone:** 8.1.4  
**Author:** Brent Matthew Ortizo  
**Status:** Verified locally

**Environment:**

| Component | Version |
|---|---|
| macOS | 26.7.3 |
| Architecture | ARM64 |
| Python | 3.12.16 |
| pip | 26.3 |
| Apple Clang | 17.0.0 |
| CMake | 4.0.1 |

**Completed Work:**

- Resolved a Homebrew Python and macOS library compatibility issue through an operating system update.
- Created and activated the project virtual environment.
- Upgraded pip within the virtual environment.
- Verified isolation from system Python packages.
- Confirmed that .venv is ignored by Git.

**Remaining Issues:**

- Project Python dependencies have not yet been verified.
- The environment must be independently configured on Manuel's machine.

### Development Workflow

**Status:** Established; repository safeguards require confirmation.

**Decisions:**

- Use feature branches originating from main.
- Keep main as the reviewed and integrated project baseline.
- Use AGENTS.md to guide AI-assisted development.
- Require human approval for significant engineering decisions.
- Verify implementation through appropriate automated tests.
- Update technical documentation alongside implementation.
- Integrate changes through reviewed pull requests and squash merging.

**Remaining Work:**

- Complete development environment verification.
- Establish continuous integration.
- Enable required CI checks after successful workflow execution.

### 2026-12-06 — Python Dependency Verification

- **Milestone:** 8.1.5
- **Branch:** `chore/development-environment`
- **Status:** Verified on ARM64 macOS and Linux. Awaiting author review.

**Changes**

- Pinned PyTorch 2.15.0, Torchvision 0.29.2, Librosa 1.0.1, Matplotlib 3.11.2, and pytest 9.2.0 in `requirements.txt`. Transitive versions are resolved for each platform.
- Added three offline pytest smoke cases covering ResNet-18 feature extraction, MFCC extraction from a synthetic tone, and headless PNG rendering.
- Documented installation with PyPI wheels on macOS and CPU wheels for PyTorch and Torchvision on Linux.

**Verification**

- macOS 26.7.3 ARM64 and Python 3.12.16. The project virtual environment installed all pinned packages from wheels, `pip check` passed, and `python -B -m pytest -q -p no:cacheprovider` passed all three cases. The initial pytest run could not write the Numba cache under the session sandbox. The rerun used a writable temporary directory through `NUMBA_CACHE_DIR` and `MPLCONFIGDIR`.
- Debian Bookworm ARM64 and Python 3.12.16 in the `python:3.12-slim-bookworm` container. The two-step Linux install selected the `+cpu` wheels, `pip check` passed, and the same pytest invocation passed all three cases.

**Remaining Work**

- The emulated Linux x86-64 run lost its connection to Docker during wheel installation. Linux x86-64 runtime verification remains pending.
- Each contributor still needs to verify their own environment.

### 2026-12-06 — C++ Compilation and Execution

- **Milestone:** 8.1.6
- **Branch:** `chore/development-environment`
- **Status:** Verified on ARM64 macOS. Awaiting author review.

**Change**

- Replaced the invalid entry-point signature with `int main()`. The executable currently uses no command-line arguments.

**Verification**

- On macOS ARM64 with Apple Clang 17.0.0 and CMake 4.0.1, the syntax-only compiler check reproduced the entry-point error before the fix and passed afterward.
- `cmake -S . -B build-8.1.6 -DCMAKE_BUILD_TYPE=Debug` configured a fresh directory with C++20 and the approved FetchContent pins.
- `cmake --build build-8.1.6 --parallel 4` compiled and linked `pokedb` and built both Catch2 libraries.
- `./build-8.1.6/pokedb` exited with status `0`.

**Remaining Work**

- Project Catch2 test registration, dependency behavior checks, and CTest execution are part of 8.1.7. Linux C++ verification remains pending.

### 2026-12-06 — Catch2 and CTest Integration

- **Milestone:** 8.1.7
- **Branch:** `chore/development-environment`
- **Status:** Verified on ARM64 macOS. Awaiting author review.

**Changes**

- Added `pokedb_tests` under `BUILD_TESTING`, linked to the approved Catch2, nlohmann/json, and hnswlib targets.
- Registered two tests through `catch_discover_tests`. The fixtures check JSON round-tripping and deterministic HNSW retrieval using three normalized vectors.

**Verification**

- `cmake -S . -B build-8.1.7 -DCMAKE_BUILD_TYPE=Debug` and `cmake --build build-8.1.7 --parallel 4` succeeded on ARM64 macOS with Apple Clang 17.0.0 and CMake 4.0.1.
- `ctest --test-dir build-8.1.7 --output-on-failure --no-tests=error` discovered and passed both tests. `./build-8.1.7/pokedb` exited with status `0`.
- A fresh Debug build configured with `-DBUILD_TESTING=OFF` built and ran `pokedb` successfully. Catch2 sources and the test executable were absent from that build.

**Remaining Work**

- Linux C++ verification and continuous integration remain pending.

### 2026-12-06 — Shared CMake Presets and Continuous Integration

- **Milestone:** 8.1.8
- **Branch:** `chore/development-environment`
- **Status:** Implemented and locally verified. First GitHub-hosted run pending.

**Changes**

- Added Debug build and test presets and an application-only Release preset. The presets use Unix Makefiles and the CMake 3.20 preset format.
- Added one Ubuntu 24.04 GitHub Actions job for pull requests targeting `main` and pushes to `main`. It uses CPU-only PyTorch wheels and pins both GitHub-provided actions to release commits.
- Set pytest's default discovery path to `tests/`. The combined run initially collected hnswlib's bundled Python tests from the ignored CMake build directories. The project suite passed after the discovery fix.

**Verification**

- ARM64 macOS with Apple Clang 17.0.0 and CMake 4.0.1. Both `cmake --preset` configurations built via `cmake --build --preset` and both application binaries exited with status `0`. `ctest --preset debug` passed 2 tests. `pip check` and `pytest -q` passed, with 3 Python tests and a writable temporary Numba cache.
- Ubuntu 24.04 x86-64 in a disposable local container with GCC 13.3.0, CMake 3.28.3, and Python 3.12.3. The workflow's shell steps built and ran the Debug application, passed 2 CTest cases, installed the pinned CPU wheels, passed `pip check`, and passed 3 pytest cases.
- `actionlint` 1.7.12 passed on the workflow file.

**Remaining Work**

- Review the branch, obtain authorization for the Git and pull request steps, and verify the first hosted CI result before integration. Each contributor still needs to verify their local environment.

### 2026-12-06 — Dataset Acquisition and Core Data Structures

- **Milestones:** 8.2 and 8.3
- **Branch:** `feature/dataset-foundation`
- **Base:** `c7a982c` on `origin/main`, which contains the 8.1 merge (PR #3)
- **Status:** Verified locally. Awaiting author review.

**Changes**

- Added resumable Generation I acquisition and offline validation. The ignored raw snapshot contains normalized Pokémon metadata, media records, source URLs, decoded properties, and SHA-256 checksums.
- Preserved upstream media bytes. The first live run exposed a mislabeled Pikachu cry, which is stored as MP3 based on its actual container. Added an offline regression case.
- Added typed C++ Pokémon and media records with an optional secondary type, a derived 32-bit stat total, and a variant for modality-specific metadata.

**Verification**

- `.venv/bin/python -m pytest -q tests/test_dataset_acquisition.py` passed 4 fixture tests.
- `.venv/bin/python scripts/download_dataset.py` and the same command with `--validate-only` both reported 151 Pokémon records, 151 images, and 151 cries totaling 23,984,209 media bytes. The snapshot contains 151 PNGs, 150 Ogg files, and one MP3.
- `cmake --build --preset debug --parallel 4` succeeded, `./build-debug/pokedb` exited with status 0, and `ctest --preset debug` passed all 5 cases.
- `.venv/bin/python -m pytest -q` passed all 7 cases and `.venv/bin/python -m pip check` reported no broken requirements.

**Remaining Work**

- Torchvision 0.29.2 emits a PNG codec deprecation warning. Current decoding and tests passed with the approved dependency pins.
- The processed catalog, manifest, and embedding references are deferred to the corresponding storage and embedding milestones.

### 2026-12-06 — Storage Layer and Metadata Catalog

- **Milestones:** 8.4 and 8.5
- **Branch:** `feature/storage-catalog`
- **Base:** `172e058` on `origin/main` includes the 8.2–8.3 merge (PR #4)
- **Status:** Verified locally. Awaiting author review.

**Changes**

- Added processed snapshot loading, validation, and initial persistence. Storage verifies IDs and relationships, embedding dimensions, offsets, lengths and normalization, and real media byte sizes and SHA-256 checksums. Logical deletion persists a catalog tombstone through a temporary replacement file.
- Added an in-memory catalog with ID lookups, typed predicate evaluation, null handling, modality filtering, and live object statistics. Catalog retrieval excludes deleted objects.
- Documented the author-approved v1 manifest, little-endian float32 format, and system OpenSSL Crypto dependency. Both milestones share a deterministic offline fixture.

**Verification**

- The first CMake configure needed a Homebrew OpenSSL hint. `cmake --preset debug -DOPENSSL_ROOT_DIR=/opt/homebrew/opt/openssl@3` found OpenSSL Crypto 3.5.9.
- The focused storage suite passed 5 cases before catalog work began. The focused catalog suite passed 5 cases.
- `cmake --build --preset debug --parallel 4` succeeded, `./build-debug/pokedb` exited with status 0, and `ctest --preset debug` passed all 15 cases. `.venv/bin/python -m pytest -q` passed all 7 cases. `pip check` and `git diff --check` passed.

**Remaining Work**

- The tests use offline embeddings and validate the processed format. The real Generation I embeddings will be generated in 8.7. Hosted CI for this branch awaits the pull request.

### 2026-12-06 — B+ Tree and Generation I Embeddings

- **Milestones:** 8.6 and 8.7
- **Branch:** `feature/indexing-and-embeddings`
- **Base:** `3745210` on `origin/main` includes the 8.4–8.5 merge (PR #5)
- **Status:** Verified locally. Awaiting author review.

**Changes**

- Added an in-memory B+ tree with composite unsigned attribute and object-ID keys, configurable node order, insertion, leaf and internal splits, point lookup, and linked-leaf ranges.
- Added a ResNet-18 and MFCC preprocessing pipeline that writes L2-normalized vectors, media references, and the processed v1 manifest. Successful generation preserves the raw acquisition snapshot and records model settings.
- Added an application-side dataset validation utility and documented the index handoff to the query engine.

**Verification**

- The B+ tree matched a sorted reference across orders 3, 4, 5, 16, 32, and 64. Tests verify occupancy, balanced depth, separator keys, leaf links, and duplicate attributes. A catalog fixture verifies index results against a metadata scan.
- `.venv/bin/python scripts/generate_embeddings.py --cache-dir data/raw/.acquisition/torch-hub` generated the full Generation I snapshot. `./build-debug/pokedb_validate_dataset data` loaded and validated 151 Pokémon, 302 media records, 151 image vectors, and 151 audio vectors. The embedding files total 357,568 bytes.
- `cmake --build --preset debug --parallel 4`, `./build-debug/pokedb`, `ctest --preset debug`, `.venv/bin/python -m pytest -q`, `pip check`, and `git diff --check` passed. The full suite passed 19 CTest cases and 10 pytest cases.

**Remaining Work**

- Index selection and predicate execution are part of the query planner and engine milestones. Exact and approximate vector retrieval come next in 8.8.

### 2026-12-06 — Vector Retrieval and Query Parser

- **Milestones:** 8.8 and 8.9
- **Branch:** `feature/vector-search-and-parser`
- **Base:** `a46149b` on `origin/main` includes the 8.6–8.7 merge (PR #6)
- **Status:** Integrated into `main` in PR #7 (`2b1532c`).

**Changes**

- Implemented exact cosine top-k retrieval with a bounded heap and optional candidate IDs. Added separate HNSW graphs for image and audio search, with cosine rescoring of ANN candidates.
- Implemented a handwritten parser and typed command representation. Predicate semantic validation shares the catalog’s field rules. Added the planner and executor handoff covering limits, strategies, references, exceptions, and index lifetime.

**Verification**

- `./build-debug/pokedb_tests '[vector],[parser]'` passed the initial 8 focused cases, including a full-sort reference comparison and a deterministic HNSW fixture with a Recall@10 threshold of 0.95.
- `cmake --build --preset debug --parallel 4` succeeded, `./build-debug/pokedb` exited with status 0, and `./build-debug/pokedb_validate_dataset data` validated 151 image and 151 audio vectors.
- A local smoke probe on the existing Generation I dataset found 120/120 exact top-10 hits across 12 indexed image queries and 120/120 across 12 audio queries, with self-matches excluded. The full benchmark suite is deferred to 8.14.
- `ctest --preset debug` passed 28 cases, including a catalog-filtered retrieval test from a parsed query. `.venv/bin/python -m pytest -q` passed 10 cases. `pip check` and `git diff --check` passed.

**Remaining Work**

- Query planning starts in 8.10. Execution, media-reference resolution, and hybrid retrieval follow in 8.11.

### 2026-12-08 — 8.10 Query Planner

- **Branch:** `feature/query-planner`, based on `d853312` from the refreshed `origin/main`. PR #7 (`2b1532c`) supplies vector retrieval and parsing. PR #8 (`d853312`) supplies the handoff documentation.
- **Status:** Verified locally on Manny’s Ubuntu 24.04.1 WSL2 checkout, pending review.
- **Changes:** Added physical plan selection for metadata, similarity, and hybrid queries, point lookup plans, and shared planning for EXPLAIN. The planner validates explicit strategy overrides and emits B+ tree bounds where applicable.
- **Engineering decisions:** AUTO uses live catalog counts and available indexes. For hybrid queries, the 25% cutoff uses an upper bound derived from object ID or primary-type equality. Catalog-wide type counts can overestimate one modality’s candidates. The cutoff has fixture coverage and awaits performance evaluation.
- **Verification:** `cmake --preset debug -DFETCHCONTENT_UPDATES_DISCONNECTED=ON` and `cmake --build --preset debug --parallel 4` succeeded using cached dependencies. `ctest --preset debug` passed 28 baseline cases and all 33 cases after implementation. `./build-debug/pokedb_tests '[planner]'` passed 93 assertions across 5 offline cases. `./build-debug/pokedb` exited successfully.
- **Python:** `.venv/bin/python --version` reported 3.12.3, `.venv/bin/python -m pip check` found no broken requirements, and `.venv/bin/python -m pytest -q` passed all 10 cases with 13 TorchVision deprecation warnings.
- **Documentation:** Updated the roadmap and the Planner and Executor Handoff. Query execution, reference resolution, adaptive overfetching, and exact fallback are tracked in 8.11.
- **Manual actions:** Author review before commit.

### 2026-12-09 — 8.11 Query Execution Engine

- **Branch:** `feature/query-engine` from `origin/main` at `0f65bf5` (planner PR #9).
- **Status:** Verified locally in Ubuntu WSL, pending author review.
- **Changes:** Executed structured scans and B+ tree lookups, exact and ANN similarity, and both hybrid strategies. Added object ID, catalog path, and standalone vector reference resolution. Added typed results for GET, DELETE, EXPLAIN, and administrative commands.
- **Engineering decisions:** Build the `base_stat_total` B+ tree at startup and apply catalog predicates to index candidates. Vector-first doubles the requested ANN set up to index exhaustion and uses filtered exact search when the result is short. The in-memory catalog gates all lookups after persistent deletion, including IDs retained in the startup indexes.
- **Verification:** CMake Debug configuration with cached dependencies and the Debug build succeeded. `./build-debug/pokedb_tests '[engine]'` passed 5 offline cases and 60 assertions. `ctest --test-dir build-debug --output-on-failure --no-tests=error` passed all 38 cases. `.venv/bin/python -m pip check` found no broken requirements.
- **Python regression:** The initial pytest run stopped during collection because Numba could not write its cache. With `NUMBA_CACHE_DIR` pointing to a writable temporary directory, `.venv/bin/python -B -m pytest -q -p no:cacheprovider` passed all 10 cases with 13 TorchVision deprecation warnings.
- **Documentation:** Updated the query engine handoff and roadmap, including the 8.10 integration status.
- **Next step:** Author review. Command-line interaction is tracked in 8.12.

### 2026-12-09 — 8.12 Command-Line Interface

- **Branch:** `feature/cli` from `origin/main` at `5484bda` (query engine PR #10).
- **Status:** Verified locally in Ubuntu WSL, pending author review.
- **Changes:** Added interactive and piped input for existing query commands, with result rows, plans, statistics, errors, and help. `--data-dir` selects the dataset, and `--help` works without one. Updated the CI startup smoke command to use `--help`.
- **Engineering decisions:** Read one query per line through the existing parser and engine. Show prompts on terminals and keep batch output free of prompts. Continue after a query error and return a nonzero batch status if any query failed. Include approximate and exact fallback indicators in retrieval output.
- **Verification:** Cached Debug configuration and `cmake --build build-debug --parallel 4` succeeded. `./build-debug/pokedb --help` succeeded without a dataset. `./build-debug/pokedb_tests '[cli]'` passed 3 cases and 33 assertions. `ctest --test-dir build-debug --output-on-failure --no-tests=error` passed all 41 cases.
- **Application smoke:** Piped EXPLAIN, metadata and ANN FIND, STATS, and EXIT into `pokedb --data-dir data` against the local Generation I snapshot. Both modalities reported 151 live objects.
- **Python:** `.venv/bin/python -m pip check` found no broken requirements. With a temporary `NUMBA_CACHE_DIR`, `.venv/bin/python -B -m pytest -q -p no:cacheprovider` passed all 10 cases with 13 TorchVision deprecation warnings.
- **Documentation:** Added terminal usage to the README and updated the roadmap for 8.11 integration and 8.12 verification.
- **Next step:** Author review. Synthetic dataset generation is tracked in 8.13.

### 2026-12-09 — 8.13 Synthetic Datasets

- **Branch** `feature/synthetic-datasets` from `origin/main` at `876a9ac` (CLI PR #11).
- **Status** Verified locally in Ubuntu WSL, pending author review.
- **Changes** Added D1, D2, and D3 generation from a real processed snapshot. The generator samples paired live centers, assigns new synthetic IDs, and writes normalized image and audio embeddings in the v1 storage format. It stages output before publishing and rejects an existing destination.
- **Engineering decisions** Sample profiles uniformly with replacement. Perturb each embedding space with independent Gaussian noise scaled by dimension and normalize the result. Record seed, NumPy version, source hashes, and source embedding settings for reproducibility.
- **Python verification** The focused generator suite passed all 7 cases. `.venv/bin/python -m pip check` found no broken requirements. The full Python suite passed all 17 cases with 13 TorchVision deprecation warnings, using a temporary Numba cache.
- **C++ verification** The Debug build succeeded and CTest passed all 41 cases. After an initial sandbox failure to write the CTest log, the rerun completed with write access.
- **Dataset verification** Generated D1, D2, and D3 in temporary storage with seed 42 from Generation I. `pokedb_validate_dataset` loaded all three and confirmed 1,000, 10,000, and 100,000 media objects. The CLI returned ranked exact image matches on D1.
- **Documentation** Added generation instructions to the README, recorded the sampling configuration in the methodology, and updated the roadmap.
- **Next step** Author review. Performance experiments are tracked in 8.14.

### 2026-12-09 — 8.14 Experimental Evaluation

- **Branch** `experiment/performance-evaluation` from `origin/main` at `4c35112` (synthetic datasets PR #12).
- **Status** Integrated into `main` in PR #13 (`301b876`). Verified locally in Ubuntu WSL before integration.
- **Implementation** Added a Release benchmark executable and CSV analysis. Benchmarks run deterministic, single-threaded workloads and record actual selectivity, recall, ANN rounds, fallback, construction time, storage size, and process RSS. Timing excludes correctness validation and CSV output.
- **Verification** Release and Debug builds succeeded. The Release smoke run produced CSV and PNG outputs. The Debug CTest suite passed 42 cases. The Python analysis tests passed 2 focused cases and full pytest passed 19, with 13 TorchVision deprecation warnings. `pip check` found no broken requirements.
- **Measured runs** D0–D3 produced 295,426 timing samples and two untimed correctness markers. Runs used seed 42, up to 100 distinct queries, 20 warm-ups, 10 query repetitions, and 3 build repetitions. D2 ran tree order and additional HNSW parameter sweeps. D1 passed W10–W11 on a separate fixture. The 360-row summary, four figures, raw CSVs, and run metadata are retained locally under `data/results/evaluation-8.14`. Smoke data are stored separately.
- **D3 search** Median point lookup was 143 µs for the scan and 0.138 µs for the B+ tree. At k=10 and efSearch=50, median image search was 16.0 ms exact and 0.111 ms ANN with 100% mean Recall@10. Audio was 2.45 ms exact and 34.6 µs ANN with 99.8% mean Recall@10.
- **D3 planning** At 1.98% actual image selectivity, FILTER_FIRST took 0.555 ms median and VECTOR_FIRST took 94.7 ms. AUTO chose VECTOR_FIRST and took 94.7 ms. At 100% selectivity, VECTOR_FIRST took 0.121 ms and FILTER_FIRST 42.3 ms. For D3 metadata ranges targeting 1% selectivity, actual mean selectivity was 3.01%. INDEX took 9.06 ms median and SCAN took 1.77 ms. The current plan uses one range bound for the B+ tree and evaluates the other as a catalog predicate.
- **Limitations** Results describe one WSL host. Candidate counts omit internal HNSW graph distance comparisons. B+ tree size is a leaf payload lower bound and RSS covers the entire process. GCC 13 emitted a Release `-Wmaybe-uninitialized` warning in the existing similarity reference code.
- **Next step** Prepare the final deliverables in 8.15.

### 2026-12-10 — 8.15 Submission Reproducibility

- **Branch** `docs/final-deliverables`, based on `a1a9587`. Integrated in PR #16 (`0c183d8`).
- **Documentation** Consolidated setup, dependency, query, and benchmark instructions in the README. Added a shell sample configuration and a representative query batch in `examples/`. Updated the architecture, methodology, and milestone checkpoint.
- **Verification** Fresh Debug and Release builds passed on macOS ARM64 with cached C++ dependency sources. CTest passed 42 cases, `pip check` passed, and pytest passed 19 cases with 13 TorchVision deprecation warnings. The raw and processed Generation I snapshot, regenerated D1–D3 snapshots, and the representative query batch validated. A Release D0 smoke run passed. Replotting the four archived runs regenerated four figures and reproduced all 360 archived summary rows.

### 2026-12-12 — 8.15 Final report and recorded demo

- **Branch** `docs/submission-readiness` from `origin/main` at `0c183d8`.
- **Deliverables** The authors finalized the technical report and recorded the demo. The report has eight pages through the conclusion and two pages of references. The README identifies the optional benchmark archive and its contents.
- **Verification** Replayed the [representative queries](../examples/generation-i.pokedb) using the sample configuration on the Generation I snapshot. SCAN and INDEX returned the same five IDs. Exact and ANN audio results agreed, as did the two hybrid image rankings on this snapshot. EXPLAIN selected VECTOR_FIRST with a candidate upper bound of 151. All 15 files in the optional evidence ZIP passed the archive integrity check.

## 3. Current Checkpoint

**8.15 — Final deliverables.** The reproducibility materials are integrated in PR #16. The report and recording are ready for the [final packaging and playback checks](implementation_plan.md#8-current-development-checkpoint) before submission.

## 4. Development Entry Template

Use the following structure for subsequent significant implementation tasks.

### [Date] — [Milestone and Task]

**Author:**  
**Branch:**  
**Status:**  
**Commit or PR Reference:** If available.

**Changes:**

- Describe the implemented functionality.

**Engineering Decisions:**

- Record meaningful choices, rationale, and trade-offs.
- Reference approved design revisions where applicable.

**Verification:**

- Record commands executed and actual results.
- Identify failed, skipped, or unavailable tests.

**Documentation:**

- Identify documents updated.

**Manual Actions Required:**

- Describe required actions, or state None.

**Remaining Issues:**

- Identify blockers, limitations, and unverified functionality.

**Next Step:**

- Identify the recommended subsequent task.
