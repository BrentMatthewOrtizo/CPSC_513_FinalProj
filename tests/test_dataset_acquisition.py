import json
from io import BytesIO

import numpy as np
import pytest
import soundfile
import torch
from torchvision.io import encode_png

from scripts import download_dataset as dataset


def fixture_payloads(pokemon_id):
    species = {
        "id": pokemon_id, "name": "bulbasaur", "generation": {"name": "generation-i"},
        "is_legendary": False, "is_mythical": False,
    }
    pokemon = {
        "id": pokemon_id, "name": "bulbasaur", "is_default": True, "height": 7, "weight": 69,
        "types": [{"slot": 2, "type": {"name": "poison"}}, {"slot": 1, "type": {"name": "grass"}}],
        "stats": [{"stat": {"name": name.replace("_", "-")}, "base_stat": 45} for name in dataset.STATS],
    }
    audio = BytesIO()
    soundfile.write(audio, np.zeros(800), 8000, format="OGG", subtype="VORBIS")
    return {
        f"{dataset.API}/pokemon-species/{pokemon_id}/": json.dumps(species).encode(),
        f"{dataset.API}/pokemon/{pokemon_id}/": json.dumps(pokemon).encode(),
        dataset.media_source(pokemon_id, "image"): bytes(encode_png(torch.zeros((3, 2, 4), dtype=torch.uint8)).tolist()),
        dataset.media_source(pokemon_id, "audio"): audio.getvalue(),
    }


def test_acquisition_reuses_validated_files_and_preserves_snapshot(tmp_path, monkeypatch):
    payloads = fixture_payloads(1)
    monkeypatch.setattr(dataset, "fetch", payloads.__getitem__)
    expected = dataset.acquire_dataset(tmp_path, [1])
    assert (expected["pokemon_count"], expected["image_count"], expected["audio_count"]) == (1, 1, 1)
    pokemon = dataset.read_json(tmp_path / "raw/pokemon.json")[0]
    images, audio = dataset.read_json(tmp_path / "raw/catalog.json")
    assert (pokemon["primary_type"], pokemon["secondary_type"]) == ("grass", "poison")
    assert (images["width_px"], images["height_px"], audio["sample_rate_hz"]) == (4, 2, 8000)
    snapshots = {path: path.read_bytes() for path in (tmp_path / "raw").glob("*.json")}
    monkeypatch.setattr(dataset, "fetch", lambda url: pytest.fail(f"Unexpected fetch: {url}"))
    assert dataset.acquire_dataset(tmp_path, [1]) == expected
    assert snapshots == {path: path.read_bytes() for path in snapshots}


def test_mislabeled_mp3_is_saved_under_its_actual_format(tmp_path, monkeypatch):
    payloads = fixture_payloads(1)
    audio = BytesIO()
    soundfile.write(audio, np.zeros(8000), 8000, format="MP3")
    payloads[dataset.media_source(1, "audio")] = audio.getvalue()
    monkeypatch.setattr(dataset, "fetch", payloads.__getitem__)
    dataset.acquire_dataset(tmp_path, [1])
    record = dataset.read_json(tmp_path / "raw/catalog.json")[1]
    assert record["format"] == "mp3"
    assert record["physical_location"] == "raw/audio/1.mp3"
    assert record["source_url"].endswith(".ogg")
    assert (tmp_path / record["physical_location"]).read_bytes() == audio.getvalue()


def test_validation_detects_corrupted_media(tmp_path, monkeypatch):
    monkeypatch.setattr(dataset, "fetch", fixture_payloads(1).__getitem__)
    dataset.acquire_dataset(tmp_path, [1])
    (tmp_path / "raw/audio/1.ogg").write_bytes(b"corrupt")
    with pytest.raises(ValueError, match="Checksum mismatch"):
        dataset.validate_dataset(tmp_path, [1])


def test_acquisition_rejects_wrong_generation(tmp_path, monkeypatch):
    payloads = fixture_payloads(1)
    url = f"{dataset.API}/pokemon-species/1/"
    species = json.loads(payloads[url])
    species["generation"]["name"] = "generation-ii"
    payloads[url] = json.dumps(species).encode()
    monkeypatch.setattr(dataset, "fetch", payloads.__getitem__)
    with pytest.raises(RuntimeError, match="expected Generation I"):
        dataset.acquire_dataset(tmp_path, [1])
    assert not (tmp_path / "raw/acquisition.json").exists()
