# PokéDB — System Architecture

**Course:** CPSC 513 — Database System Implementation  
**Instructor:** Dr. Erik Linstead  
**Institution:** Chapman University  
**Semester:** Fall 2026

## Authors

| Name | Email |
|---|---|
| Brent Matthew Ortizo | ortizo@chapman.edu |
| Manuel Pangelinan | mpangelinan@chapman.edu |

## 1. Overview

PokéDB is a multimodal database engine designed to store, index, and retrieve Pokémon metadata, images, and audio recordings. The system supports structured queries, vector similarity searches, and hybrid queries combining both retrieval methods.

The core database engine is implemented in C++, while Python is used for dataset acquisition, embedding generation, synthetic data generation, and experimental analysis.

## 2. System Components

| Component | Responsibility |
|---|---|
| StorageManager | Persistent storage, data loading, and validation |
| MetadataCatalog | Metadata management, relationships, and statistics |
| BPlusTree | Traditional point and range indexing |
| VectorIndex | Exact and approximate vector similarity retrieval |
| QueryParser | Query tokenization, parsing, and validation |
| QueryPlanner | Physical execution plan selection and optimization |
| QueryEngine | Query execution and result construction |
| Benchmark | Performance measurement and experimental evaluation |
| CLI | User interaction with the database engine |

## 3. Storage Architecture

PokéDB separates persistent storage into three categories:

- **Metadata:** Structured Pokémon and media records stored in JSON.
- **Media:** Image and audio files stored in the local filesystem.
- **Embeddings:** Modality-specific vectors stored in binary files.

Metadata, embeddings, and indexes are maintained in memory during execution. Indexes are reconstructed at startup, while media payloads are accessed on demand.

## 4. Indexing and Retrieval

The system employs three primary retrieval mechanisms:

- **B+ Tree:** Self-implemented traditional indexing for structured attributes.
- **Exact Search:** Exhaustive vector comparison using cosine similarity and a bounded min-heap.
- **Approximate Search:** HNSW indexing through hnswlib.

Image and audio embeddings are generated using ResNet-18 and MFCC, respectively, and maintained in independent vector spaces.

## 5. Query Processing

Queries pass through the parser, planner, and execution engine before accessing the appropriate retrieval mechanisms.

The query planner uses rule-based optimization with selectivity awareness to choose among sequential scans, traditional indexes, exact vector searches, approximate searches, and hybrid execution.

Hybrid queries support two strategies:

- **Filter-first:** Metadata filtering followed by exact vector retrieval.
- **Vector-first:** Approximate vector retrieval followed by metadata filtering, with adaptive overfetching and exact fallback.

## 6. Experimental Evaluation

The system includes benchmarking and correctness testing to evaluate retrieval latency, scalability, index construction costs, memory consumption, and retrieval accuracy.

Experiments utilize both real Generation I Pokémon data and synthetic datasets of increasing sizes.

## 7. Design Scope

PokéDB uses single-process, single-threaded, in-memory query execution with persistent local storage. Distributed processing, transaction management, and full SQL support are outside the initial project scope.

This document describes the planned system architecture and will be updated throughout implementation.