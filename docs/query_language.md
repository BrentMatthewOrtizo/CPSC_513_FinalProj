# PokéDB — Query Language

**Course:** CPSC 513 — Database System Implementation  
**Instructor:** Professor Erik Linstead  
**Institution:** Chapman University  
**Semester:** Fall 2026

## Authors

| Name | Email |
|---|---|
| Brent Matthew Ortizo | ortizo@chapman.edu |
| Manuel Pangelinan | mpangelinan@chapman.edu |

## 1. Overview

PokéDB uses a lightweight SQL-like query language supporting structured metadata retrieval, vector similarity search, and hybrid queries.

## 2. Query Syntax

```text
FIND <media_type>
    [WHERE <predicates>]
    [SIMILAR TO <reference>]
    [LIMIT <k>]
    [USING <strategy>]
```

Supported media types:

- `IMAGE` — Image objects
- `AUDIO` — Audio objects
- `OBJECT` — All media objects

## 3. Formal Grammar

```text
command       ::= find_query | get_query | delete_query
                | explain_query | "HELP" | "STATS" | "EXIT"

find_query    ::= "FIND" media_type
                  ["WHERE" predicates]
                  ["SIMILAR" "TO" reference]
                  ["LIMIT" integer]
                  ["USING" strategy]

get_query     ::= "GET" integer

delete_query  ::= "DELETE" integer

explain_query ::= "EXPLAIN" (find_query | get_query)

predicates    ::= predicate {"AND" predicate}

predicate     ::= attribute comparison value
                | attribute "CONTAINS" string
                | attribute "IS" ["NOT"] "NULL"

comparison    ::= "=" | "!=" | "<" | "<=" | ">" | ">="

media_type    ::= "IMAGE" | "AUDIO" | "OBJECT"

reference     ::= integer | string

value         ::= string | number | boolean

strategy      ::= "AUTO" | "SCAN" | "INDEX"
                | "EXACT" | "ANN"
                | "FILTER_FIRST" | "VECTOR_FIRST"
```

## 4. Supported Operators

| Operator | Description |
|---|---|
| `=` | Equality |
| `!=` | Inequality |
| `<` | Less than |
| `<=` | Less than or equal to |
| `>` | Greater than |
| `>=` | Greater than or equal to |
| `AND` | Logical conjunction |
| `CONTAINS` | Match either Pokémon type |
| `IS NULL` | Check for a missing value |
| `IS NOT NULL` | Check for an existing value |

## 5. Queryable Attributes

| Category | Attributes |
|---|---|
| Identity | object_id, pokemon_id, name, generation |
| Classification | primary_type, secondary_type, type |
| Physical | height_dm, height_m, weight_hg, weight_kg |
| Statistics | hp, attack, defense, special_attack, special_defense, speed, base_stat_total |
| Boolean | is_legendary, is_mythical |
| Media | media_type, size_bytes, timestamp, format, channels |
| Image | width_px, height_px |
| Audio | duration_seconds, sample_rate_hz |

Internal storage and administrative attributes are not publicly queryable.

## 6. Execution Strategies

| Strategy | Description |
|---|---|
| AUTO | Automatically select an execution strategy |
| SCAN | Sequential metadata scan |
| INDEX | B+ tree retrieval |
| EXACT | Exhaustive vector similarity search |
| ANN | HNSW approximate similarity search |
| FILTER_FIRST | Metadata filtering followed by exact vector search |
| VECTOR_FIRST | ANN retrieval followed by metadata filtering |

## 7. Administrative Commands

| Command | Description |
|---|---|
| `GET <object_id>` | Retrieve a specific media object |
| `DELETE <object_id>` | Logically delete a media object |
| `EXPLAIN <query>` | Display the selected execution plan |
| `STATS` | Display database and index statistics |
| `HELP` | Display supported commands |
| `EXIT` | Exit PokéDB |

## 8. Example Queries

Enter one complete command per line at the `pokedb>` prompt. These examples use the Generation I dataset.

### Point Lookup

```sql
GET 49
```

### Structured Metadata Retrieval

```sql
FIND IMAGE WHERE primary_type = 'fire' AND base_stat_total >= 450 LIMIT 10
```

### Pokémon Type Retrieval

```sql
FIND IMAGE WHERE type CONTAINS 'flying'
```

### Image Similarity Search

```sql
FIND IMAGE SIMILAR TO 'raw/images/25.png' LIMIT 5 USING EXACT
```

### Audio Similarity Search

```sql
FIND AUDIO SIMILAR TO 'raw/audio/6.ogg' LIMIT 5 USING ANN
```

### Hybrid Retrieval

```sql
FIND IMAGE WHERE primary_type = 'water' SIMILAR TO 'raw/images/7.png' LIMIT 5 USING FILTER_FIRST
```

### Execution Plan

```sql
EXPLAIN FIND IMAGE WHERE base_stat_total >= 500 USING INDEX
```

## 9. Query Policies

- Keywords, attribute names, Pokémon names, and type values are case-insensitive.
- File paths preserve their original case.
- An absent secondary type or an attribute from the other media modality evaluates as null. Ordinary comparisons with a null attribute do not match. Use `IS NULL` or `IS NOT NULL` to test presence.
- Single and double quotation marks are supported.
- Trailing semicolons are optional.
- Metadata queries return all matches unless a limit is specified.
- Similarity queries default to 10 results.
- AUTO is the default execution strategy.
- Similarity references support object IDs, existing media paths, and compatible precomputed vector files.
- Cross-modal similarity searches are not supported.
- Deleted objects and self-matches are excluded from similarity results.
- Similarity results are ordered by descending similarity, with ascending object ID as the tie-breaker.
- Invalid queries produce descriptive error messages.
- Approximate retrieval results are explicitly identified.

## 10. Planner and Executor Handoff

`QueryParser::parse(std::string_view)` returns the `Query` variant in `Query.h`. Match on its command type with `std::visit` or `std::get_if`. A `FindQuery` contains an optional modality, a vector of catalog predicates combined with AND, an optional similarity reference (object ID or preserved path string), an effective optional limit, and an execution strategy. `FIND OBJECT` has no modality filter. A similarity query without a limit gets 10. A metadata query without a limit remains unbounded, and a limit of zero requests zero results. The default strategy is `Auto`. The parser validates predicate types through the catalog’s rules. `QueryParseError::offset()` reports a zero-based byte offset. The planner checks strategy compatibility. The executor provides the modality of a resolved similarity reference when needed.

For a parsed `FindQuery`, call `QueryPlanner::plan` with current catalog statistics and the available B+ tree fields and ANN graphs. Keep the original query alongside the plan for its predicates and similarity reference. `EXPLAIN FIND` uses the same planner, and `GET` and `EXPLAIN GET` produce a point lookup plan.

- Metadata queries use SCAN or INDEX. INDEX requires a B+ tree on an unsigned catalog attribute and an equality or one-sided range predicate with a nonnegative integer literal. AUTO prefers the first usable equality, then the first usable range. The plan identifies the predicate and tree bounds. Execution must apply the modality and all predicates to candidates and exclude tombstones.
- Unfiltered similarity uses EXACT or ANN. AUTO uses ANN when the modality has a ready graph and the positive limit is smaller than the live population.
- Similarity with predicates uses FILTER_FIRST or VECTOR_FIRST. AUTO uses VECTOR_FIRST when the modality has a ready graph, the positive limit is below the candidate upper bound, and that bound exceeds 25% of the live modality population. The bound starts at the live population and can be lowered by object ID equality or the catalog-wide primary-type equality count. Other predicates leave the bound unchanged. FILTER_FIRST can use a B+ tree to obtain metadata candidates.
- Compatible overrides take precedence over AUTO rules. Incompatible strategies and overrides that require an unavailable index raise `std::invalid_argument`.
- Similarity planning uses one vector space. For `FIND OBJECT` with similarity, supply the reference modality. When an image or audio query also receives the reference modality, the planner checks that they match.

Construct `VectorIndex(dataset, modality)` once per image or audio space. The index copies live vectors, excludes tombstones present at construction, and normalizes finite, nonzero input vectors. Pass a vector of the index’s dimension, a result limit, and an optional self-match object ID to `search_exact` or `search_ann`. Both return `Neighbor{object_id, similarity}` sorted by descending cosine score and ascending object ID on ties. Exact search optionally accepts a span of candidate IDs from the catalog or traditional index. An omitted span searches the full modality. An empty span returns no matches, and duplicate or absent candidate IDs are ignored.

Call `build_ann(settings)` before ANN search. It builds the HNSW graph separately from exact search setup so the benchmark can measure construction time. ANN scores its selected candidates with the same cosine calculation as exact search. The executor identifies ANN results and applies residual predicates for vector-first queries. If a record is deleted after index construction, validate returned IDs against the current catalog or rebuild the index. Invalid vector input throws `std::invalid_argument`. Calling ANN before building the graph throws `std::logic_error`.

## 11. Query Engine

Construct `QueryEngine(dataset_root)` and call `execute(QueryParser::parse(command))` for a typed result. The engine builds the B+ tree on `base_stat_total` and builds separate image and audio ANN graphs. Pass `false` as the second constructor argument to disable ANN. `GET` returns the live media record, including its catalog path. Metadata FIND results sort by ascending object ID before applying LIMIT. Similarity results carry scores and report whether ANN or exact fallback produced them.

A media path selects an existing catalog embedding. Resolve relative catalog paths against the dataset root first and then the current working directory. An uncataloged path must contain exactly one finite, nonzero vector encoded as little-endian float32 values from the corresponding embedding space. An explicit modality fixes the expected dimension. `FIND OBJECT` can infer the modality when the dimension identifies a single space. An object ID or catalog path excludes that object from the result.

VECTOR_FIRST starts with up to LIMIT ANN candidates and doubles the request as needed up to the available index population. It applies the catalog predicates at every round. If too few matches survive, it runs filtered exact search and flags the fallback. DELETE persists a tombstone before updating the in-memory catalog. All access paths check that catalog, so tombstones are immediately excluded even when the startup indexes still contain their IDs.
