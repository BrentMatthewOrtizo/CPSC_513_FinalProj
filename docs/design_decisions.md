# PokéDB — Design Decisions

**Course:** CPSC 513 — Database System Implementation  
**Instructor:** Professor Erik Linstead  
**Institution:** Chapman University  
**Semester:** Fall 2026

## Authors

| Name | Email |
|---|---|
| Brent Matthew Ortizo | ortizo@chapman.edu |
| Manuel Pangelinan | mpangelinan@chapman.edu |

## 1. System Design

| Decision | Rationale | Trade-off |
|---|---|---|
| C++ database engine | Performance, memory control, and efficient data structures | Greater implementation complexity |
| Python preprocessing | Simplifies data acquisition and embedding generation | Separate preprocessing environment |
| Generation I Pokémon | Manageable and consistent dataset | Limited real-world scalability |
| In-memory execution | Simplifies retrieval and performance evaluation | Dataset size constrained by available memory |
| Single-threaded execution | Simplifies implementation and reproducibility | No concurrent query processing |

## 2. Data and Storage

| Decision | Rationale | Trade-off |
|---|---|---|
| Separate Pokémon and media records | Reduces redundancy and supports multiple modalities | Requires relationship resolution |
| JSON metadata storage | Readable and easy to maintain | Greater storage overhead than binary formats |
| External media storage | Avoids loading large media payloads unnecessarily | Requires file integrity management |
| Binary float32 embeddings | Compact and efficient vector representation | Not directly human-readable |
| Index reconstruction at startup | Simplifies persistence and consistency | Additional startup time |
| Logical deletion | Simplifies index maintenance | Deleted records continue occupying storage until cleanup |

## 3. Indexing and Similarity Retrieval

| Decision | Rationale | Trade-off |
|---|---|---|
| Self-implemented B+ tree | Supports point and range queries | Construction and memory overhead |
| Composite index keys | Supports duplicate attribute values | Larger index keys |
| ResNet-18 image embeddings | Lightweight pretrained visual feature extraction | Not specifically trained on Pokémon |
| MFCC audio embeddings | Efficient acoustic feature extraction | Limited temporal representation |
| Cosine similarity | Compares vector orientation independently of magnitude | Discards magnitude information |
| Bounded min-heap | Efficient exact top-k selection | Requires heap maintenance |
| HNSW via hnswlib | Efficient approximate retrieval for high-dimensional vectors | Additional memory and imperfect recall |

### Traditional index and embedding configuration

The B+ tree uses order to mean maximum internal children. Leaves store ordered `(attribute, object_id)` pairs and link to the next leaf for range scans. Internal separators are the first pair in the right subtree. This implementation targets unsigned numeric catalog attributes. The catalog remains responsible for residual predicates and tombstone filtering.

Image embeddings use the CPU ResNet-18 average-pooling output, explicit ImageNet-1K V1 weights, RGB input, and the associated resize, crop, and normalization transforms. Audio embeddings use mono clips resampled to 22,050 Hz and 20 MFCC coefficients with a 512-sample FFT, 160-sample hop, and 64 mel bands. Concatenating the mean and population standard deviation of the MFCCs and their first-order deltas gives 80 components. This describes whole clips and discards most temporal ordering. Both modalities are L2-normalized independently, and the processed manifest records preprocessing and package versions.

## 4. Query Processing

| Decision | Rationale | Trade-off |
|---|---|---|
| Custom SQL-like language | Readable and tailored to multimodal retrieval | Limited expressiveness |
| Recursive-descent parser | Simple, extensible, and dependency-free | Manual parser maintenance |
| Lightweight hybrid execution | Balances pipelining and materialization | Requires explicit materialization decisions |
| Filter-first execution | Guarantees exact filtered results | Potentially expensive for broad predicates |
| Vector-first execution | Exploits approximate vector indexing | May require repeated searches |
| Adaptive overfetching | Improves filtered result completeness | Additional retrieval overhead |
| Exact fallback | Ensures result completeness | Potential latency increase |
| Selectivity-aware rule-based optimizer | Balances adaptability and implementation complexity | Does not guarantee optimal execution plans |

## 5. Experimental Evaluation

| Decision | Rationale | Trade-off |
|---|---|---|
| Clustered synthetic datasets | Enables controlled scalability experiments | May not fully represent real data distributions |
| Exact retrieval as ground truth | Provides a consistent ANN accuracy reference | Additional computational cost |
| Fixed random seeds | Ensures reproducible experiments | Limited variation across randomized trials |
| Catch2 and CTest | Supports systematic correctness testing | Additional development dependency |
| CSV reporting | Simplifies experimental analysis and visualization | Requires separate analysis scripts |

## 6. Deferred Features

- Concurrent query processing
- Transaction management and recovery
- Distributed storage
- Disk-based indexing and buffer management
- Full SQL support
- Cross-modal similarity retrieval
- Physical deletion and index compaction
- Full cost-based query optimization