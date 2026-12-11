# PokéDB — Experimental Methodology

**Course:** CPSC 513 — Database System Implementation  
**Instructor:** Professor Erik Linstead  
**Institution:** Chapman University  
**Semester:** Fall 2026

## Authors

| Name | Email |
|---|---|
| Brent Matthew Ortizo | ortizo@chapman.edu |
| Manuel Pangelinan | mpangelinan@chapman.edu |

## 1. Research Objective

Evaluate the efficiency, accuracy, and scalability of traditional indexing, exact vector retrieval, approximate nearest-neighbor indexing, and hybrid query execution within a multimodal database engine.

## 2. Datasets

| Dataset | Entities | Images | Audio | Total Objects |
|---|---:|---:|---:|---:|
| D0 — Generation I | 151 | 151 | 151 | 302 |
| D1 — Small synthetic | 500 | 500 | 500 | 1,000 |
| D2 — Medium synthetic | 5,000 | 5,000 | 5,000 | 10,000 |
| D3 — Large synthetic | 50,000 | 50,000 | 50,000 | 100,000 |

Synthetic datasets use clustered embeddings derived from real embedding centers and sampled Pokémon metadata profiles. All datasets are maintained separately and generated reproducibly.

The generator samples real Pokémon profiles uniformly with replacement from profiles with both live modalities. Each sampled profile uses its own real image and audio centers, taking the smallest live object ID per modality if a profile contains multiple records. In each space, it adds independent Gaussian noise with a per-coordinate standard deviation of `0.15 / sqrt(dimension)`, then L2-normalizes the vector. The default seed is 42. The manifest records the source snapshot hashes, source embedding settings, seed, algorithm, and NumPy version. Compare reproducible runs with the same source snapshot and software environment.

These counts were verified in the archived D0–D3 runs.

## 3. Benchmark Workloads

| ID | Workload | Evaluation |
|---|---|---|
| W1 | Object-ID point lookup | Sequential scan versus an isolated B+ tree built on object ID |
| W2 | Structured metadata retrieval | Full scan versus indexed retrieval |
| W3 | Exact similarity retrieval | Exhaustive vector search scalability |
| W4 | Approximate similarity retrieval | HNSW latency and recall |
| W5 | Hybrid retrieval | Filter-first versus vector-first |
| W6 | B+ tree organization | Effect of node capacity |
| W7 | Query optimization | AUTO versus manually selected strategies |
| W8 | Index construction | Construction time, size, and memory overhead |
| W10 | Logical deletion | Retrieval correctness after deletion |
| W11 | Persistence | Database restart and reconstruction correctness |

W1–W5 are the primary benchmark workloads. The deployed GET command uses the catalog hash map. The report separately measures the deployed typed GET path on macOS. W6–W8 provide additional performance analysis, while W10 and W11 evaluate correctness.

## 4. Research Hypotheses

- B+ tree point retrieval scales better than sequential scanning.
- Traditional indexes provide greater benefits for selective predicates.
- Exact vector retrieval scales approximately linearly with candidate count for fixed dimensionality and result count.
- HNSW trades retrieval accuracy for potentially lower query latency.
- Increasing HNSW search breadth generally improves recall at additional computational cost.
- Filter-first execution performs better for sufficiently restrictive metadata predicates.
- Selectivity-aware optimization improves execution strategy selection.

## 5. Performance Metrics

| Metric | Measurement |
|---|---|
| Query latency | Mean, minimum, maximum, p50, p95, and standard deviation |
| Index construction time | Individual indexes and total construction time |
| Index size | Serialized size or estimated allocated size, identified separately |
| Storage size | Persistent filesystem size |
| Memory usage | Process RSS and component-level estimates |
| Candidates examined | Metadata records, index entries, and vector comparisons |
| Retrieval accuracy | Recall@1, @5, @10, and @20 |
| Hybrid execution | Overfetch attempts, completeness, and fallback rate |

Exact retrieval establishes the ground truth for approximate retrieval. Hybrid accuracy is evaluated against exact filtered results.

Recall is calculated as the proportion of exact results recovered by approximate retrieval. Queries with no eligible results are excluded from recall aggregation and evaluated separately for correctness.

## 6. Experimental Parameters

| Parameter | Evaluated Values |
|---|---|
| Dataset size | 302, 1K, 10K, 100K objects |
| B+ tree order | 5, 16, 32, 64 |
| Top-k | 1, 5, 10, 20 |
| Predicate selectivity | Approximately 1%, 5%, 10%, 25%, 50%, 100% |
| HNSW M | 8, 16, 32 |
| HNSW efConstruction | 100, 200 |
| HNSW efSearch | 10, 25, 50, 100, 200 |
| Media modality | Image, audio |

Experiments vary selected parameters while keeping other conditions consistent. Actual predicate selectivity is measured rather than assumed.

## 7. Experimental Controls

| Control | Configuration |
|---|---|
| Build configuration | CMake Release |
| Execution | Single-threaded |
| Random seed | 42 |
| Warm-up executions | 20 per configuration |
| Distinct queries | 100 per configuration, where feasible |
| Query repetitions | 10 |
| Index construction repetitions | 3 |
| Timing mechanism | std::chrono::steady_clock |
| Query ordering | Reproducibly shuffled |

Measurements exclude terminal output, dataset acquisition, and embedding generation. Experimental parameters may be adjusted based on implementation constraints.

## 8. Correctness Testing

Correctness testing uses Catch2 and CTest. The environment smoke tests cover JSON round-tripping and nearest-neighbor lookup in a tiny deterministic HNSW index. The offline component and integration tests exercise the following behaviors.

| Component | Validation |
|---|---|
| B+ tree | Structural invariants, insertion, point and range retrieval |
| Storage layer | Persistence, serialization, and integrity |
| Metadata catalog | Relationships, predicates, and nullable attributes |
| Exact vector search | Comparison against exhaustive full-sort results |
| HNSW | Recall against exact retrieval |
| Query parser | Valid and invalid query syntax |
| Query planner | Strategy selection and execution overrides |
| Query engine | Result correctness, ordering, and limits |
| Hybrid execution | Predicate satisfaction, overfetching, and fallback |

Additional tests cover empty datasets, duplicate identifiers, invalid embeddings, logical deletion, and database restart.

## 9. Reporting and Reproducibility

Raw benchmark measurements are exported as CSV files and analyzed using Python and Matplotlib.

Experimental reports include:

- Query latency and scalability comparisons.
- Index construction and memory costs.
- ANN recall versus latency.
- Hybrid execution versus predicate selectivity.
- Query optimizer effectiveness.

Hardware specifications, operating system, compiler versions, dependency versions, dataset configurations, and random seeds are recorded for reproducibility.

## 10. Limitations

PokéDB evaluates in-memory query execution rather than disk-based indexing or buffer management. Synthetic datasets may not fully reproduce real embedding distributions. Retrieval recall measures agreement with exact vector search rather than human-perceived similarity.

Exact fallback results are reported separately to avoid obscuring ANN performance.

## 11. Benchmark Runner

The Release executable `pokedb_benchmark DATASET_ROOT OUTPUT_DIR` writes one CSV row per measured call and a `run.json` with the dataset manifest, compiler, Linux host information, storage bytes, and run controls. Run datasets sequentially. `--smoke` uses one warm-up, up to three queries, and one repetition of retrieval and index construction. The regular run applies the controls in Section 7. Query specs, references, validation, and formatting are prepared outside timed calls. Metadata and hybrid measurements start at the typed-query entry point. Vector-only measurements include vector normalization and retrieval. The runner uses distinct object IDs where feasible and deduplicates metadata ranges when ties or a broad target yield the same bounds.

- W1–W5, W7, and default index construction run on D0–D3. W2 and W5 cover six selectivity targets. W5 compares forced FILTER_FIRST and VECTOR_FIRST at k=10, and W7 measures AUTO on those same queries against the W5 baselines. The actual strategy and actual selectivity are recorded.
- W3 and default W4 cover all four k values in both modalities. W4 sweeps search breadth at k=10. Use `--parameter-sweeps` on D2 for W6 and the additional W4/W8 HNSW M and efConstruction configurations. Those HNSW comparisons use k=10 and efSearch=50 to isolate the construction settings.
- Candidate counts denote examined scan rows, B+ tree entries returned for residual evaluation, exact vector comparisons, or candidates returned by HNSW and rescored. For hybrid ANN, counts sum rescored candidates over all rounds and exclude any extra exact fallback comparisons. HNSW internal graph comparisons are unavailable from this runner.
- W8 records normalized vector preparation separately from HNSW graph construction, and the analysis sums default component times per build repetition. HNSW index bytes represent serialized size. B+ tree bytes are a leaf key payload lower bound. Linux RSS is sampled after construction and covers the whole process, including allocator reuse and other resident structures.
- `--correctness` adds untimed W10–W11 checks on a private copy of the snapshot. It validates deletion visibility across lookup, metadata, and vector retrieval, then reopens the snapshot and checks the tombstone and a surviving record. The source is never modified.

Use `scripts/plot_results.py` with one `--run LABEL=DIR` per dataset and a fresh `--output-dir`. It exports grouped means, minima, maxima, medians, p95s, and population standard deviations with charts for scalability, ANN recall and latency, hybrid selectivity, and build time. It reports ANN-only recall and fallback rate separately and excludes correctness markers from latency summaries.
