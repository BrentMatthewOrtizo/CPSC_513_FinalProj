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

### Point Lookup

```sql
GET 49
```

### Structured Metadata Retrieval

```sql
FIND IMAGE
WHERE primary_type = 'fire'
AND base_stat_total >= 450
LIMIT 10
```

### Pokémon Type Retrieval

```sql
FIND IMAGE
WHERE type CONTAINS 'flying'
```

### Image Similarity Search

```sql
FIND IMAGE
SIMILAR TO 'raw/images/25.png'
LIMIT 5
USING EXACT
```

### Audio Similarity Search

```sql
FIND AUDIO
SIMILAR TO 'raw/audio/6.ogg'
LIMIT 5
USING ANN
```

### Hybrid Retrieval

```sql
FIND IMAGE
WHERE primary_type = 'water'
SIMILAR TO 'raw/images/7.png'
LIMIT 5
USING FILTER_FIRST
```

### Execution Plan

```sql
EXPLAIN FIND IMAGE
WHERE base_stat_total >= 500
USING INDEX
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