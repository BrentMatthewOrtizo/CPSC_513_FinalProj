import json
from pathlib import Path

import numpy as np
import pytest

from scripts import generate_synthetic_data as synthetic


@pytest.fixture
def source(tmp_path):
    root = tmp_path / "real"
    processed = root / "processed"
    (processed / "embeddings").mkdir(parents=True)
    pokemon = [
        {
            "pokemon_id": pokemon_id, "name": name, "generation": 1,
            "primary_type": primary_type, "secondary_type": None,
            "height_dm": pokemon_id + 5, "weight_hg": 60, "hp": 45,
            "attack": 45, "defense": 45, "speed": 45, "special_attack": 45,
            "special_defense": 45, "is_legendary": False, "is_mythical": False,
        }
        for pokemon_id, name, primary_type in [(1, "one", "fire"), (2, "two", "water"), (3, "three", "grass")]
    ]
    catalog = []
    counts = {"pokemon": 3, "images": 3, "audio": 3}
    settings = {"format": "float32-le"}
    for modality_index, (modality, dim) in enumerate(synthetic.DIMENSIONS.items()):
        settings[modality] = {"dimension": dim, "generation": {"fixture": True}}
        vectors = np.zeros((3, dim), dtype="<f4")
        for index in range(3):
            vectors[index, index + modality_index] = 1
            metadata = ({"width_px": 8, "height_px": 8, "format": "png"} if modality == "image"
                        else {"duration_seconds": 0.5, "sample_rate_hz": 22050, "format": "ogg"})
            catalog.append(dict(
                metadata, object_id=2 * index + modality_index + 1, pokemon_id=index + 1,
                media_type=modality, channels=1, physical_location="not-copied", size_bytes=9,
                timestamp=0, source_url="https://example.test/source", checksum="unused",
                embedding_offset=index * dim * 4, embedding_dimension=dim,
                is_deleted=modality == "audio" and index == 2,
            ))
        vectors.tofile(processed / f"embeddings/{modality}_embeddings.bin")
    for filename, value in [
        ("pokemon.json", pokemon), ("catalog.json", list(reversed(catalog))),
        ("manifest.json", {"schema_version": 1, "dataset_kind": "real", "dataset_version": "fixture",
                           "record_counts": counts, "embeddings": settings}),
    ]:
        (processed / filename).write_text(json.dumps(value), encoding="utf-8")
    return root


def snapshot_files(root):
    return {path.relative_to(root): path.read_bytes() for path in root.rglob("*") if path.is_file()}


def test_generates_deterministic_paired_clusters_and_storage_metadata(source, tmp_path):
    original = snapshot_files(source)
    left, right, different = (tmp_path / name for name in ("left", "right", "different"))
    count = 32
    assert synthetic.generate_dataset(source, left, count, 42) == {"pokemon": count, "images": count, "audio": count}
    synthetic.generate_dataset(source, right, count, 42)
    synthetic.generate_dataset(source, different, count, 43)
    assert snapshot_files(left) == snapshot_files(right)
    assert snapshot_files(left) != snapshot_files(different)
    assert snapshot_files(source) == original

    processed = left / "processed"
    manifest = json.loads((processed / "manifest.json").read_bytes())
    pokemon = json.loads((processed / "pokemon.json").read_bytes())
    catalog = json.loads((processed / "catalog.json").read_bytes())
    assert manifest["dataset_kind"] == "synthetic"
    assert manifest["schema_version"] == 1
    assert len({row["name"] for row in pokemon}) == count
    assert [row["pokemon_id"] for row in pokemon] == list(range(1, count + 1))
    assert {row["primary_type"] for row in pokemon} == {"fire", "water"}
    assert [row["object_id"] for row in catalog] == list(range(1, 2 * count + 1))
    assert all(not row["is_deleted"] and not row["physical_location"] and not row["checksum"]
               and not row["source_url"] for row in catalog)

    for modality_index, (modality, dim) in enumerate(synthetic.DIMENSIONS.items()):
        metadata = manifest["embeddings"][modality]
        assert metadata["dimension"] == dim
        assert metadata["generation"]["seed"] == 42
        assert metadata["generation"]["center_count"] == 2
        assert len(metadata["generation"]["source_sha256"]) == 5
        binary = Path(f"processed/embeddings/{modality}_embeddings.bin")
        assert (left / binary).read_bytes() != (different / binary).read_bytes()
        vectors = np.fromfile(left / binary, dtype="<f4").reshape(count, dim)
        np.testing.assert_allclose(np.linalg.norm(vectors, axis=1), 1, atol=1e-6)
        records = catalog[modality_index::2]
        for index, (vector, record) in enumerate(zip(vectors, records, strict=True)):
            assert record["media_type"] == modality
            assert record["pokemon_id"] == index + 1
            assert record["embedding_offset"] == index * dim * 4
            assert record["embedding_dimension"] == dim
            center = modality_index + (pokemon[index]["primary_type"] == "water")
            assert 0.9 < vector[center] < 1


def test_cli_size_preset_and_output_protection(source, tmp_path, capsys):
    target = tmp_path / "d1"
    args = ["--source-dir", str(source), "--output-dir", str(target), "--size", "d1"]
    assert synthetic.main(args) == 0
    assert "500 Pokémon and 1000 media objects" in capsys.readouterr().out
    assert synthetic.SIZES == {"d1": 500, "d2": 5_000, "d3": 50_000}
    original = snapshot_files(target)
    assert synthetic.main(args) == 1
    assert "already exists" in capsys.readouterr().err
    assert snapshot_files(target) == original
    with pytest.raises(ValueError, match="separate"):
        synthetic.generate_dataset(source, source, 2)
    with pytest.raises(ValueError, match="unsigned 64-bit"):
        synthetic.generate_dataset(source, tmp_path / "bad-seed", 2, -1)


@pytest.mark.parametrize(("corruption", "message"), [
    ("offset", "offset or dimension"),
    ("partial", "partial vector"),
    ("nonfinite", "finite and L2-normalized"),
    ("unpaired", "at least one Pokémon"),
])
def test_rejects_invalid_source_without_publishing(source, tmp_path, corruption, message):
    processed = source / "processed"
    catalog_path = processed / "catalog.json"
    catalog = json.loads(catalog_path.read_bytes())
    binary = processed / "embeddings/image_embeddings.bin"
    if corruption == "offset":
        next(row for row in catalog if row["object_id"] == 1)["embedding_offset"] = 1
    elif corruption == "partial":
        binary.write_bytes(binary.read_bytes()[:-1])
    elif corruption == "nonfinite":
        vectors = np.fromfile(binary, dtype="<f4")
        vectors[0] = np.nan
        vectors.tofile(binary)
    else:
        for row in catalog:
            if row["media_type"] == "audio":
                row["is_deleted"] = True
    catalog_path.write_text(json.dumps(catalog), encoding="utf-8")

    target = tmp_path / "invalid"
    with pytest.raises(ValueError, match=message):
        synthetic.generate_dataset(source, target, 2)
    assert not target.exists()


def test_generation_failure_leaves_no_partial_snapshot(source, tmp_path, monkeypatch):
    def fail(*args):
        raise OSError("test write failure")

    monkeypatch.setattr(synthetic, "write_json", fail)
    target = tmp_path / "failed"
    with pytest.raises(OSError, match="test write failure"):
        synthetic.generate_dataset(source, target, 2)
    assert not list(target.iterdir())
