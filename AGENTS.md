# PokéDB — Agent Instructions

## 1. Project Context

PokéDB is a multimodal database engine developed for CPSC 513 — Database System Implementation at Chapman University.

**Instructor:** Professor Erik Linstead

**Authors:**
- Brent Matthew Ortizo (ortizo@chapman.edu)
- Manuel Pangelinan (mpangelinan@chapman.edu)

The project focuses on storage, indexing, query execution, and performance evaluation using Pokémon metadata, images, and audio.

AI-assisted development is permitted by the project specification. However, the authors remain responsible for understanding, verifying, and defending all engineering decisions and experimental results.

## 2. Source of Truth

Consult the relevant repository documentation before implementing or modifying functionality.

| Document | Purpose |
|---|---|
| README.md | Project overview, setup, and usage |
| docs/architecture.md | System architecture and component responsibilities |
| docs/design_decisions.md | Approved engineering decisions and trade-offs |
| docs/storage_format.md | Data schemas, storage formats, and integrity policies |
| docs/query_language.md | Query grammar and execution semantics |
| docs/experimental_methodology.md | Benchmarking and correctness testing |
| docs/implementation_plan.md | Implementation roadmap and progress |
| docs/development_log.md | Significant changes and verification results |

Treat approved documentation as the intended design. Inspect the actual implementation to determine the current state of the system.

Report material inconsistencies between documentation and implementation rather than silently resolving conflicting decisions.

## 3. Established Engineering Decisions

Preserve the following approved decisions unless explicitly authorized to revise them:

- C++20 for the database engine.
- Python 3.12 for preprocessing and experimental analysis.
- Generation I Pokémon as the initial real dataset.
- Separate Pokémon metadata and media catalog records.
- JSON metadata and binary float32 vector storage.
- External media storage with on-demand payload access.
- Single-process, single-threaded, in-memory execution.
- Index reconstruction at startup.
- Logical deletion rather than physical deletion.
- Self-implemented B+ tree for traditional indexing.
- ResNet-18 image embeddings and MFCC audio embeddings.
- Independent image and audio embedding spaces.
- L2-normalized vectors and cosine similarity.
- Exhaustive vector retrieval using a bounded min-heap.
- HNSW through hnswlib for approximate retrieval.
- Handwritten recursive-descent query parser.
- Lightweight hybrid query execution.
- Filter-first and vector-first retrieval strategies.
- Adaptive overfetching with exact fallback.
- Rule-based optimization with selectivity awareness.
- Clustered synthetic datasets for scalability experiments.
- Catch2 and CTest for C++ correctness testing.

Refer to the design documentation for detailed configurations and trade-offs.

## 4. Engineering Decisions and Human Supervision

### Routine Decisions

The agent may independently make implementation decisions that preserve the approved design, including:

- Internal naming and helper functions.
- Appropriate standard library containers.
- Private implementation organization.
- Error handling and input validation.
- Test fixtures and test organization.
- Minor refactoring and documentation corrections.
- Performance improvements that preserve required behavior.

Briefly explain meaningful implementation decisions in the completion report.

### Significant Decisions

Obtain human approval before changing:

- System architecture or component boundaries.
- Public interfaces, database schemas, or persistent formats.
- Indexing algorithms or retrieval semantics.
- Embedding models or similarity metrics.
- Query grammar or observable behavior.
- External dependencies or required software versions.
- Experimental methodology or accuracy guarantees.
- Project scope or repository structure.

When proposing a significant decision, provide:

1. The problem or limitation.
2. Reasonable alternatives.
3. The recommended approach.
4. Rationale and relevant trade-offs.
5. Affected components and documentation.

Continue independent, non-conflicting work when possible. Do not implement significant unapproved changes.

Do not request approval for trivial implementation details.

## 5. Branching Strategy

Use a lightweight feature-branch workflow.

The main branch represents the latest reviewed and integrated project state. All substantial development must occur on a separate branch.

### Branch Conventions

| Prefix | Purpose |
|---|---|
| feature/ | New functionality |
| fix/ | Bug fixes |
| refactor/ | Internal implementation improvements |
| docs/ | Documentation changes |
| test/ | Testing improvements |
| chore/ | Environment and configuration |
| experiment/ | Benchmarking and experimental work |

Use descriptive, lowercase, hyphen-separated branch names.

Examples:

- feature/bplus-tree
- feature/storage-manager
- feature/query-parser
- fix/vector-normalization
- chore/development-environment
- experiment/hnsw-recall

Branches should represent coherent implementation milestones or related sets of changes rather than individual authors.

### Starting Development

Before beginning a task:

1. Inspect the current branch and working tree.
2. Identify the requested milestone and its dependencies.
3. Fetch the latest remote repository state.
4. Confirm that the intended base contains the required approved changes.
5. Identify the appropriate development branch.
6. Create or switch to the branch when authorized.

New feature branches should normally originate from the latest origin/main.

Do not branch from stale or unrelated development branches without explaining the dependency and obtaining approval.

Preserve uncommitted user changes. Do not automatically stash, discard, or overwrite them.

If another task is already modifying the same files, report the potential conflict before proceeding.

### Branching Permissions

The agent may recommend appropriate branch names and branching strategies.

If a task explicitly authorizes branch creation, the agent may create the requested branch without requiring a second confirmation.

Do not switch branches, merge, rebase, or rewrite history without authorization.

Do not implement feature changes directly on main.

## 6. Development Workflow

For each assigned implementation task:

1. Identify the milestone, scope, dependencies, and acceptance criteria.
2. Inspect relevant documentation, source files, and existing tests.
3. Verify the development branch and working tree.
4. Provide a concise implementation plan for non-trivial tasks.
5. Implement focused changes.
6. Add or update appropriate correctness tests.
7. Build and validate affected components.
8. Review changes for errors and unintended modifications.
9. Update relevant documentation and milestone progress.
10. Provide a concise completion report for human review.

Do not automatically begin another milestone.

Avoid unnecessary abstractions, premature optimization, unrelated refactoring, and scope expansion.

For longer tasks, provide brief progress updates at meaningful implementation checkpoints.

If human input or manual intervention is required, explain:

- What action is needed.
- Why it is necessary.
- The exact command or procedure, when applicable.
- Whether development can continue without it.

Do not silently bypass blockers or environmental restrictions.

## 7. Coding Standards

- Favor simple, modular, readable, and maintainable implementations.
- Follow existing naming and formatting conventions.
- Use descriptive identifiers and appropriate data types.
- Prefer standard library functionality where appropriate.
- Use RAII and explicit ownership in C++.
- Avoid unnecessary memory allocations and copies.
- Validate external inputs and provide meaningful errors.
- Document public interfaces and non-obvious algorithms.
- Avoid hardcoded machine-specific paths.
- Keep platform-specific functionality isolated.
- Do not introduce placeholder implementations that silently behave incorrectly.

The traditional B+ tree and exact vector retrieval must be implemented within the project rather than delegated to external database or indexing implementations.

## 8. Environment and Dependencies

- Use the project's Python 3.12 virtual environment.
- Install Python packages through the virtual environment's interpreter.
- Maintain Python dependencies in requirements.txt.
- Manage nlohmann/json, hnswlib, and Catch2 through CMake FetchContent.
- Locate the system OpenSSL Crypto library through CMake FindOpenSSL.
- Pin verified dependency versions for reproducibility.
- Do not install global packages or modify system configurations without authorization.
- Do not require administrator privileges unnecessarily.
- Do not introduce unnecessary dependencies.

Approved C++ dependencies:

| Dependency | Version |
|---|---|
| nlohmann/json | 3.12.0 |
| hnswlib | 0.8.0 |
| Catch2 | 3.8.1 |
| OpenSSL Crypto | System installation |

Report dependency incompatibilities rather than silently replacing approved libraries.

## 9. Testing and Verification

Testing is part of implementation.

### General Requirements

- Add unit tests for new functionality.
- Add regression tests when fixing reproducible bugs.
- Test normal behavior, boundary conditions, and invalid inputs.
- Use integration tests for changes affecting multiple components.
- Use deterministic fixtures and fixed random seeds where appropriate.
- Keep automated tests independent of network access when practical.
- Do not weaken or remove valid tests merely to obtain passing results.
- Review the implementation independently of its tests.

### Database-Specific Correctness

Verify applicable properties:

- B+ tree ordering, occupancy, splitting, and leaf relationships.
- Unique identifiers and valid metadata relationships.
- Embedding dimensions, offsets, and normalization.
- Exact top-k retrieval against a full-sort reference.
- Indexed metadata retrieval against sequential scans.
- ANN recall against exact retrieval.
- Hybrid retrieval against exact filtered results.
- Deterministic result ordering and tie-breaking.
- Logical deletion and persistence across restarts.

Approximate retrieval must not violate structured predicates.

### Validation Commands

Run applicable commands based on the implementation state.

- Configure: `cmake -S . -B build`
- Compile: `cmake --build build --parallel`
- C++ tests: `ctest --test-dir build --output-on-failure --no-tests=error`
- Python dependency verification: `.venv/bin/python -m pip check`
- Git review: `git diff --check`

Run targeted tests during development and broader regression tests before completing significant changes.

Use Debug builds and memory sanitizers when appropriate. Use Release builds for performance benchmarks.

Report the actual verification performed, including commands, test counts, failures, and skipped tests.

A successful build without executed tests is not sufficient evidence of correctness.

If tests cannot be executed, report the reason and remaining verification required.

## 10. Experimental Integrity

Follow the approved experimental methodology.

- Separate correctness testing from performance benchmarking.
- Use consistent build configurations and measurement conditions.
- Preserve deterministic benchmark workloads.
- Compare optimized implementations against appropriate baselines.
- Distinguish real datasets from synthetic datasets.
- Record relevant configurations, parameters, and random seeds.
- Distinguish measured results from estimates and hypotheses.
- Never fabricate benchmark results or experimental observations.
- Report limitations, unexpected findings, and failed experiments.
- Do not optimize for particular benchmarks at the expense of general correctness.

Use small benchmark smoke tests during ordinary development. Run expensive experimental workloads during dedicated benchmarking tasks.

## 11. Documentation Maintenance

Update relevant documentation in the same branch as the associated implementation.

| Change | Documentation |
|---|---|
| Architecture or component responsibilities | docs/architecture.md |
| Engineering decisions and trade-offs | docs/design_decisions.md |
| Schemas or serialization | docs/storage_format.md |
| Query syntax or behavior | docs/query_language.md |
| Testing or benchmark methodology | docs/experimental_methodology.md |
| Setup, dependencies, or usage | README.md |
| Milestone progress | docs/implementation_plan.md |
| Significant changes and validation | docs/development_log.md |

Keep documentation concise, technical, and consistent.

Avoid duplicating information or rewriting unaffected documents.

Record approved design revisions with the previous approach, new approach, rationale, and trade-offs.

Distinguish planned, implemented, verified, approved, and integrated functionality.

Do not mark a milestone as integrated before its changes have actually been merged into main.

## 12. Review and Commit Workflow

After implementation and verification:

1. Review the full set of changes.
2. Identify any unapproved decisions or deviations.
3. Update relevant documentation.
4. Provide the standardized completion report.
5. Recommend an appropriate commit message.
6. Wait for human approval before committing.

If the authors request revisions, make the necessary changes and repeat applicable verification.

Use focused commits with descriptive messages.

Recommended commit prefixes:

- feat: new functionality
- fix: bug fixes
- refactor: internal improvements
- test: testing changes
- docs: documentation
- build: build configuration
- chore: maintenance and configuration
- perf: performance improvements

Once authorized, stage only the relevant changes, commit them, and push the development branch if authorized.

Do not automatically stage unrelated user modifications.

## 13. Pull Request and Integration Workflow

After the implementation has been reviewed, committed, and pushed, prepare a pull request targeting main.

The pull request should include:

- Associated implementation milestone.
- Summary of implemented functionality.
- Significant engineering decisions and trade-offs.
- Relevant tests and verification results.
- Documentation changes.
- Known limitations and remaining issues.
- Required manual actions, if any.

Use a descriptive pull request title.

Before merging:

- Review the complete pull request diff.
- Confirm that required acceptance criteria are satisfied.
- Confirm that applicable automated checks pass.
- Identify and resolve merge conflicts.
- Verify compatibility with changes already integrated into main.
- Obtain explicit human approval.

If main has changed significantly since development began, update the branch through an approved integration strategy and rerun affected tests.

Do not merge pull requests automatically.

Pull request creation and merging require authorization. The authors retain final responsibility for approving integration.

After merging, synchronize the local main branch when authorized. Begin subsequent milestones from the updated main.

Delete completed development branches only when authorized.

## 14. Continuous Integration

When continuous integration is available:

- Ensure the proposed changes pass applicable CI checks.
- Investigate failed checks rather than bypassing them.
- Do not disable required checks to permit merging.
- Keep CI configuration aligned with supported build and testing instructions.
- Avoid downloading full datasets or running expensive benchmarks during routine CI.

If CI has not been configured, report the local verification performed instead.

## 15. Repository Safety

- Preserve existing author and teammate modifications.
- Remain within the authorized task and development branch.
- Do not force-push or rewrite shared history.
- Do not execute destructive Git commands without approval.
- Do not commit secrets, virtual environments, build artifacts, caches, or generated datasets.
- Do not change repository permissions or branch protection settings without approval.
- Report unexpected conflicts and overlapping modifications.

## 16. Completion Criteria

A task is ready for human review when:

- Requested functionality has been implemented.
- Appropriate tests have been added or updated.
- Applicable builds and tests have been executed.
- Relevant documentation reflects the implementation.
- Significant decisions and trade-offs have been explained.
- Remaining blockers and unverified behavior are identified.
- Changes are confined to the assigned scope.

Human review, commit approval, and integration remain separate checkpoints.

## 17. Completion Report

At the end of each task, provide a concise report using the following structure.

### Summary
Milestone, current branch, and implemented functionality.

### Files Changed
Relevant files created, modified, or removed.

### Engineering Decisions
Meaningful choices, rationale, trade-offs, and deviations from the approved design.

### Verification
Commands executed, compilation results, test results, and unverified behavior.

### Documentation
Documents and milestone statuses updated.

### Manual Actions Required
Actions the authors must perform, with reasons and instructions. State when none are required.

### Remaining Issues
Blockers, limitations, assumptions, and unresolved decisions.

### Git and Integration Status
Working tree status, suggested commit message, proposed pull request title, and readiness for review.

### Next Step
Recommended subsequent action or implementation milestone.

Do not automatically commit, push, open a pull request, merge, or begin the next milestone without authorization.