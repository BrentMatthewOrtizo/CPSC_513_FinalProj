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

## 3. Current Checkpoint

**Current milestone:** 8.1 — Development Environment

**Next task:** 8.1.5 — Configure and verify Python dependencies.

No database implementation or performance benchmark results have been verified at this checkpoint.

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