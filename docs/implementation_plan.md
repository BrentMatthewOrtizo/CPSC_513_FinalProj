# PokéDB — Implementation Plan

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

This document defines the implementation roadmap, dependencies, acceptance criteria, and current development progress of PokéDB.

Implementation must follow the approved technical documentation and development guidelines established in AGENTS.md.

## 2. Milestone Statuses

| Status | Description |
|---|---|
| Pending | Work has not started |
| In Progress | Implementation is underway |
| Blocked | Requires a dependency, decision, or manual action |
| Implemented | Functionality exists but verification is incomplete |
| Verified | Applicable tests and acceptance criteria have passed |
| Approved | Implementation has been reviewed and approved by an author |
| Integrated | Approved changes have been merged into main |
| Deferred | Intentionally postponed |

## 3. Planning Milestones

| Step | Milestone | Status |
|---|---|---|
| 1 | Project scope | Approved |
| 2 | Data requirements | Approved |
| 3 | Logical data model | Approved |
| 4 | Physical storage design | Approved |
| 5 | Indexing and retrieval strategies | Approved |
| 6 | Query processing | Approved |
| 7 | Experimental evaluation | Approved |
| 8.0 | Initial documentation | Completed |

## 4. Implementation Roadmap

| Step | Milestone | Suggested Branch | Status |
|---|---|---|---|
| 8.1 | Development environment | chore/development-environment | Integrated |
| 8.2 | Dataset acquisition | feature/dataset-foundation | Integrated |
| 8.3 | Core data structures | feature/dataset-foundation | Integrated |
| 8.4 | Storage layer | feature/storage-catalog | Integrated |
| 8.5 | Metadata catalog | feature/storage-catalog | Integrated |
| 8.6 | Traditional indexing | feature/indexing-and-embeddings | Integrated |
| 8.7 | Embedding generation | feature/indexing-and-embeddings | Integrated |
| 8.8 | Vector retrieval | feature/vector-search-and-parser | Integrated |
| 8.9 | Query parser | feature/vector-search-and-parser | Integrated |
| 8.10 | Query planner | feature/query-planner | Integrated |
| 8.11 | Query execution engine | feature/query-engine | Integrated |
| 8.12 | Command-line interface | feature/cli | Integrated |
| 8.13 | Synthetic datasets | feature/synthetic-datasets | Integrated |
| 8.14 | Experimental evaluation | experiment/performance-evaluation | Integrated |
| 8.15 | Final deliverables | docs/submission-readiness | Implemented |

Branch names are recommendations. Larger milestones may be divided into smaller, independently reviewable changes.

Independent milestones may be developed concurrently when their dependencies and component interfaces are sufficiently established.

## 5. Development Environment

| Step | Task | Status |
|---|---|---|
| 8.1.1 | Verify installed development tools | Verified |
| 8.1.2 | Configure CMake and C++20 | Verified |
| 8.1.3 | Configure C++ dependencies | Verified |
| 8.1.4 | Configure Python virtual environment | Verified on Brent’s machine and Manny’s Ubuntu WSL checkout |
| 8.1.5 | Configure and verify Python dependencies | Verified on macOS ARM64 and Linux ARM64/x86-64 |
| 8.1.6 | Test C++ compilation and execution | Verified on macOS ARM64 and Linux x86-64 |
| 8.1.7 | Verify Catch2 and CTest integration | Verified on macOS ARM64 and Linux x86-64 |
| 8.1.8 | Finalize environment configuration and CI | Integrated in PR #3 |

Both CMake build presets and the Debug test preset are verified on ARM64 macOS. The CI shell steps passed in a local Ubuntu 24.04 x86-64 container. The development environment was merged in PR #3.

Each contributor must establish their own local development environment.

## 6. Acceptance Criteria

| Milestone | Acceptance Criteria |
|---|---|
| Development environment | C++ builds successfully, Python dependencies work, automated tests execute, and setup instructions are verified |
| Dataset acquisition | Generation I metadata and media are acquired reproducibly, validated, and reported |
| Core data structures | Typed Pokémon and media records represent the approved schemas |
| Storage layer | Metadata and embeddings can be persisted, loaded, and validated |
| Metadata catalog | Record relationships, predicates, nullable attributes, and statistics operate correctly |
| Traditional indexing | B+ tree invariants, point lookups, range queries, and duplicate attribute handling are verified |
| Embedding generation | Image and audio embeddings have valid dimensions, normalization, and reproducible preprocessing |
| Vector retrieval | Exact retrieval matches the reference implementation and HNSW recall can be evaluated |
| Query parser | Supported queries are parsed correctly and invalid queries produce meaningful errors |
| Query planner | Compatible physical plans are selected and execution overrides are honored |
| Query execution engine | Structured, exact, approximate, and both hybrid retrieval strategies operate correctly |
| Command-line interface | Supported commands, query results, errors, and execution plans are accessible |
| Synthetic datasets | Reproducible datasets of approved sizes can be generated and loaded |
| Experimental evaluation | Required workloads are executed and actual measurements are retained |
| Final deliverables | The source includes build and run instructions, dependencies, a sample configuration, and reproducible queries. The 6–8 page PDF (excluding references) and playable demo video or accessible link accompany the source. |

## 7. Integration Requirements

Every implementation milestone must include:

- Focused changes on an authorized development branch.
- Appropriate correctness tests and verification.
- Review of engineering decisions and trade-offs.
- Updates to relevant technical documentation.
- An updated development log and milestone status.
- Human-approved commits and pull requests.
- Successful applicable CI checks before merging, once CI is configured.

Do not mark a milestone as integrated until its changes have been merged into main.

## 8. Current Development Checkpoint

**8.15 — Final deliverables.** PR #16 (`0c183d8`) integrated the reproducibility instructions, [sample configuration](../examples/generation-i.conf.sh), and [query batch](../examples/generation-i.pokedb). The authors finalized the report and recorded the demo.

**Remaining checks** before submission

- Export the reviewed source from `main` after the final documentation merge.
- Check the final PDF and play the recording. If using a link, verify that the grader can open it.
- Confirm the package contains the source, report, and video or link, then submit it.

Update this document whenever milestone progress, dependencies, or acceptance criteria change.
