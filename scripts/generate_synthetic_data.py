"""Generate reproducible clustered PokéDB snapshots from real processed embeddings."""

import argparse
import hashlib
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

import numpy as np


SIZES = {"d1": 500, "d2": 5_000, "d3": 50_000}
DIMENSIONS = {"image": 512, "audio": 80}
DEFAULT_SEED = 42
NOISE_SCALE = 0.15
BATCH_SIZE = 4096
DATASET_VERSION = "synthetic-clustered-1"
VECTOR_DTYPE = np.dtype("<f4")


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path, value):
    with path.open("w", encoding="utf-8", newline="\n") as output:
        json.dump(value, output, separators=(",", ":"), sort_keys=True, allow_nan=False)
        output.write("\n")


def embedding_path(processed, modality):
    return processed / "embeddings" / f"{modality}_embeddings.bin"


def read_source(processed):
    manifest = read_json(processed / "manifest.json")
    settings = manifest["embeddings"]
    if (
        manifest["schema_version"] != 1 or manifest["dataset_kind"] != "real"
        or settings["format"] != "float32-le"
        or any(settings[name]["dimension"] != dim for name, dim in DIMENSIONS.items())
    ):
        raise ValueError("Source must be a real v1 snapshot with 512D image and 80D audio embeddings")

    pokemon = read_json(processed / "pokemon.json")
    catalog = read_json(processed / "catalog.json")
    profiles = {row["pokemon_id"]: row for row in pokemon}
    counts = {"pokemon": len(pokemon), "images": 0, "audio": 0}
    selected = {modality: {} for modality in DIMENSIONS}
    if len(profiles) != len(pokemon) or len({row["object_id"] for row in catalog}) != len(catalog):
        raise ValueError("Source Pokémon and object IDs must be unique")
    for row in sorted(catalog, key=lambda row: row["object_id"]):
        modality = row["media_type"]
        pokemon_id = row["pokemon_id"]
        if modality not in DIMENSIONS or pokemon_id not in profiles:
            raise ValueError("Source media has an invalid modality or Pokémon ID")
        counts["images" if modality == "image" else "audio"] += 1
        if not row["is_deleted"]:
            selected[modality].setdefault(pokemon_id, row)
    if manifest["record_counts"] != counts:
        raise ValueError("Source manifest counts do not match its records")

    paired_ids = sorted(selected["image"].keys() & selected["audio"].keys())
    if not paired_ids:
        raise ValueError("Source must contain at least one Pokémon with live image and audio embeddings")
    media = {modality: [records[pokemon_id] for pokemon_id in paired_ids]
             for modality, records in selected.items()}
    centers = {}
    for modality, dim in DIMENSIONS.items():
        path = embedding_path(processed, modality)
        stride = dim * VECTOR_DTYPE.itemsize
        length = path.stat().st_size
        rows = []
        if length % stride:
            raise ValueError(f"Source {modality} embedding file contains a partial vector")
        for record in media[modality]:
            offset = record["embedding_offset"]
            if (type(offset) is not int or offset < 0 or offset % stride or offset + stride > length
                    or record["embedding_dimension"] != dim):
                raise ValueError(f"Invalid {modality} offset or dimension for object {record['object_id']}")
            rows.append(offset // stride)
        vectors = np.fromfile(path, dtype=VECTOR_DTYPE).reshape(-1, dim)
        chosen = vectors[rows].astype(np.float64)
        norms = np.linalg.norm(chosen, axis=1)
        if not np.isfinite(norms).all() or np.any(np.abs(norms - 1) > 1e-4):
            raise ValueError(f"Source {modality} centers must be finite and L2-normalized")
        centers[modality] = chosen / norms[:, None]
    return manifest, [profiles[pokemon_id] for pokemon_id in paired_ids], media, centers


def write_clustered_vectors(path, centers, sampled, rng):
    dim = centers.shape[1]
    with path.open("wb") as output:
        for start in range(0, len(sampled), BATCH_SIZE):
            batch = centers[sampled[start:start + BATCH_SIZE]]
            # A sample's expected squared noise norm is independent of dimension.
            batch += rng.normal(0, NOISE_SCALE / np.sqrt(dim), size=batch.shape)
            batch /= np.linalg.norm(batch, axis=1, keepdims=True)
            batch.astype(VECTOR_DTYPE).tofile(output)


def generate_dataset(source_root, output_root, count, seed=DEFAULT_SEED):
    """Publish a new synthetic processed snapshot with one image and cry per profile."""
    if type(count) is not int or not 1 <= count <= max(SIZES.values()):
        raise ValueError(f"Profile count must be between 1 and {max(SIZES.values())}")
    if type(seed) is not int or not 0 <= seed < 2**64:
        raise ValueError("Seed must be an unsigned 64-bit integer")
    source = source_root.resolve() / "processed"
    output_root = output_root.resolve()
    destination = output_root / "processed"
    if destination.is_relative_to(source.resolve()):
        raise ValueError("Synthetic output must be separate from the source snapshot")
    if destination.exists() or destination.is_symlink():
        raise ValueError(f"Processed output already exists: {destination}")

    manifest, profiles, source_media, centers = read_source(source)
    streams = np.random.SeedSequence(seed).spawn(3)
    sampled = np.random.default_rng(streams[0]).integers(len(profiles), size=count)
    pokemon = []
    catalog = []
    for index, center in enumerate(sampled):
        pokemon_id = index + 1
        # Preserve sampled attributes while giving each synthetic profile a unique identity.
        pokemon.append(dict(profiles[center], pokemon_id=pokemon_id, name=f"synthetic-{pokemon_id:05d}"))
        for modality_index, (modality, dim) in enumerate(DIMENSIONS.items()):
            catalog.append(dict(
                source_media[modality][center],
                pokemon_id=pokemon_id,
                object_id=2 * index + modality_index + 1,
                physical_location="",
                source_url="",
                checksum="",
                embedding_offset=index * dim * VECTOR_DTYPE.itemsize,
                embedding_dimension=dim,
                is_deleted=False,
            ))

    source_digests = {}
    for path in (source / "manifest.json", source / "pokemon.json", source / "catalog.json",
                 *(embedding_path(source, modality) for modality in DIMENSIONS)):
        with path.open("rb") as data:
            source_digests[path.relative_to(source).as_posix()] = hashlib.file_digest(data, "sha256").hexdigest()

    counts = {"pokemon": count, "images": count, "audio": count}
    generation = {
        "algorithm": DATASET_VERSION,
        "source_dataset_version": manifest["dataset_version"],
        "source_sha256": source_digests,
        "center_count": len(profiles),
        "noise_scale": NOISE_SCALE,
        "seed": seed,
        "random_generator": "PCG64",
        "numpy": np.__version__,
    }
    settings = {"format": "float32-le"}
    for modality, dim in DIMENSIONS.items():
        settings[modality] = {"dimension": dim, "generation": dict(
            generation, source_generation=manifest["embeddings"][modality]["generation"]
        )}
    output_manifest = {
        "schema_version": 1,
        "dataset_kind": "synthetic",
        "dataset_version": DATASET_VERSION,
        "record_counts": counts,
        "embeddings": settings,
    }

    output_root.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".synthetic-stage-", dir=output_root) as temporary:
        staged = Path(temporary) / "processed"
        (staged / "embeddings").mkdir(parents=True)
        for modality, stream in zip(DIMENSIONS, streams[1:], strict=True):
            write_clustered_vectors(embedding_path(staged, modality), centers[modality], sampled,
                                    np.random.default_rng(stream))
        write_json(staged / "pokemon.json", pokemon)
        write_json(staged / "catalog.json", catalog)
        write_json(staged / "manifest.json", output_manifest)
        if destination.exists() or destination.is_symlink():
            raise ValueError(f"Processed output already exists: {destination}")
        staged.rename(destination)
    return counts


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    data_root = Path(__file__).resolve().parents[1] / "data"
    parser.add_argument("--source-dir", type=Path, default=data_root, help="Root of a real processed snapshot")
    parser.add_argument("--output-dir", type=Path, help="Synthetic dataset root, default: data/synthetic/<size>")
    parser.add_argument("--size", choices=SIZES, required=True, help="Dataset size preset from the methodology")
    parser.add_argument("--seed", type=int, default=DEFAULT_SEED, help="Random seed (default: 42)")
    args = parser.parse_args(argv)
    output = args.output_dir if args.output_dir is not None else data_root / "synthetic" / args.size
    try:
        counts = generate_dataset(args.source_dir, output, SIZES[args.size], args.seed)
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f"Synthetic generation failed: {error}", file=sys.stderr)
        return 1
    print(f"Wrote {counts['pokemon']} Pokémon and {counts['images'] + counts['audio']} media objects to {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
