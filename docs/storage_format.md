# PokéDB — Storage Format

**Course:** CPSC 513 — Database System Implementation  
**Instructor:** Professor Erik Linstead  
**Institution:** Chapman University  
**Semester:** Fall 2026

## Authors

| Name | Email |
|---|---|
| Brent Matthew Ortizo | ortizo@chapman.edu |
| Manuel Pangelinan | mpangelinan@chapman.edu |

## 1. Storage Organization

PokéDB separates structured metadata, media payloads, and vector embeddings.

```text
data/
├── raw/
│   ├── images/
│   └── audio/
├── processed/
│   ├── pokemon.json
│   ├── catalog.json
│   ├── manifest.json
│   └── embeddings/
│       ├── image_embeddings.bin
│       └── audio_embeddings.bin
├── synthetic/
└── results/
```

## 2. Pokémon Metadata

Stored in `pokemon.json`.

| Attribute | Data Type |
|---|---|
| pokemon_id | uint32 |
| name | string |
| generation | uint8 |
| primary_type | PokemonType |
| secondary_type | optional PokemonType |
| is_legendary | bool |
| is_mythical | bool |
| height_dm | uint32 |
| weight_hg | uint32 |
| hp | uint16 |
| attack | uint16 |
| defense | uint16 |
| special_attack | uint16 |
| special_defense | uint16 |
| speed | uint16 |
| base_stat_total | uint32 (derived) |

Height and weight are stored in decimeters and hectograms, respectively. Base stat total is calculated from the six base statistics rather than stored redundantly.

## 3. Media Catalog

Stored in `catalog.json`.

| Attribute | Data Type |
|---|---|
| object_id | uint64 |
| pokemon_id | uint32 |
| media_type | MediaType |
| physical_location | string |
| size_bytes | uint64 |
| timestamp | int64 |
| embedding_offset | uint64 |
| embedding_dimension | uint32 |
| source_url | string |
| checksum | string (SHA-256) |
| is_deleted | bool |

Each media object has a unique object ID and references an existing Pokémon through its Pokémon ID.

### Image Metadata

| Attribute | Data Type |
|---|---|
| width_px | uint32 |
| height_px | uint32 |
| channels | uint8 |
| format | string |

### Audio Metadata

| Attribute | Data Type |
|---|---|
| duration_seconds | double |
| sample_rate_hz | uint32 |
| channels | uint8 |
| format | string |

Each media record contains metadata corresponding to its modality.

## 4. Vector Storage

Embeddings are stored as contiguous binary float32 arrays in separate files for each modality.

| Property | Image | Audio |
|---|---|---|
| Feature extraction | ResNet-18 | MFCC |
| Dimensions | 512 | 80 |
| Bytes per vector | 2,048 | 320 |
| Normalization | L2 | L2 |
| Similarity metric | Cosine | Cosine |

Media records reference their embeddings through byte offsets and dimensionality. Image and audio vectors remain in independent embedding spaces.

## 5. Dataset Manifest

The manifest contains dataset-level information required for loading, validation, and reproducibility.

- Schema and dataset versions
- Record counts
- Embedding dimensions and generation configurations
- Binary storage format
- Real or synthetic dataset designation

## 6. Data Integrity

- Object IDs are unique, stable, and never reused.
- Media records must reference valid Pokémon records.
- Media paths are relative to the dataset root.
- Real media files are validated using file metadata and checksums.
- Embedding offsets and dimensions must be valid.
- Invalid or nonfinite embeddings are rejected.
- Deleted records are excluded from retrieval.
- Synthetic records may omit physical media payloads under an explicitly designated synthetic dataset mode.

## 7. Persistence

Metadata and embeddings persist on disk and are loaded into memory at startup. Traditional and vector indexes are reconstructed from stored records.

Deletion is logical rather than physical. Metadata updates use temporary files before replacing existing files to reduce the risk of incomplete writes. Full transactional guarantees and crash recovery are outside the initial project scope.