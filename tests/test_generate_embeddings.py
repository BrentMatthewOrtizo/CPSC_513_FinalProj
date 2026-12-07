import hashlib
from io import BytesIO
import json

import numpy as np
import pytest
import soundfile

from scripts import generate_embeddings as embeddings


def test_mfcc_embedding_is_finite_and_normalized():
    t = np.arange(4096) / embeddings.SAMPLE_RATE
    signal = np.sin(2 * np.pi * 440 * t).astype(np.float32)
    vector = embeddings.mfcc_vector(signal)
    assert vector.shape == (80,)
    assert vector.dtype == np.dtype("<f4")
    assert np.isfinite(vector).all()
    assert np.linalg.norm(vector) == pytest.approx(1.0, abs=1e-6)
    with pytest.raises(ValueError, match="nonsilent"):
        embeddings.mfcc_vector(np.zeros(512, dtype=np.float32))


def test_embedding_snapshot_offsets_and_preservation(tmp_path):
    raw = tmp_path / "raw"
    raw.mkdir()
    audio = BytesIO()
    t = np.arange(4096) / embeddings.SAMPLE_RATE
    soundfile.write(audio, np.sin(2 * np.pi * 440 * t), embeddings.SAMPLE_RATE, format="OGG")
    records = []
    for object_id, pokemon_id, modality, payload in (
        (1, 1, "image", b"image fixture one"), (2, 1, "audio", audio.getvalue()),
        (7, 4, "image", b"image fixture two"), (8, 4, "audio", audio.getvalue()),
    ):
        path = raw / str(object_id)
        path.write_bytes(payload)
        records.append({
            "object_id": object_id, "pokemon_id": pokemon_id, "media_type": modality,
            "physical_location": f"raw/{object_id}", "size_bytes": len(payload),
            "checksum": hashlib.sha256(payload).hexdigest(),
        })
    (raw / "pokemon.json").write_text(json.dumps([{"pokemon_id": 4}, {"pokemon_id": 1}]))
    (raw / "catalog.json").write_text(json.dumps(records[::-1]))
    (raw / "acquisition.json").write_text('{"dataset": "generation-i"}')

    def fake_image_factory():
        return lambda _: embeddings.normalized_vector(np.ones(512), 512)

    assert embeddings.generate_dataset(tmp_path, [1, 4], fake_image_factory) == {"pokemon": 2, "images": 2, "audio": 2}
    processed = tmp_path / "processed"
    catalog = json.loads((processed / "catalog.json").read_text())
    assert [record["object_id"] for record in catalog] == [1, 2, 7, 8]
    assert [record["embedding_offset"] for record in catalog] == [0, 0, 2048, 320]
    assert catalog[0]["checksum"] == records[0]["checksum"]
    assert (processed / "embeddings/image_embeddings.bin").stat().st_size == 4096
    assert (processed / "embeddings/audio_embeddings.bin").stat().st_size == 640
    assert json.loads((processed / "manifest.json").read_text())["embeddings"]["format"] == "float32-le"

    with pytest.raises(ValueError, match="already exists"):
        embeddings.generate_dataset(tmp_path, [1, 4], fake_image_factory)


def test_embedding_rejects_tampered_payload(tmp_path):
    media = tmp_path / "sample"
    media.write_bytes(b"changed")
    with pytest.raises(ValueError, match="SHA-256 mismatch"):
        embeddings.media_payload(tmp_path, {"physical_location": "sample", "size_bytes": 7, "checksum": "wrong"})
