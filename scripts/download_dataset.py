"""Acquire and verify the Generation I raw dataset."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
from io import BytesIO
import json
from pathlib import Path
import sys
from tempfile import NamedTemporaryFile
import time
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen

from librosa import load as load_audio
import torch
from torchvision.io import decode_png


API = "https://pokeapi.co/api/v2"
ASSETS = "https://raw.githubusercontent.com/PokeAPI"
GENERATION_I = range(1, 152)
TYPES = set("normal fire water electric grass ice fighting poison ground flying psychic bug rock ghost dragon dark steel fairy".split())
STATS = ("hp", "attack", "defense", "special_attack", "special_defense", "speed")


def fetch(url):
    request = Request(url, headers={"User-Agent": "PokeDB/0.1 (academic dataset acquisition)"})
    for attempt in range(3):
        try:
            with urlopen(request, timeout=30) as response:
                payload = response.read(8_000_001)
                if not 0 < len(payload) <= 8_000_000:
                    raise ValueError(f"Unexpected response size from {url}")
                return payload
        except (URLError, TimeoutError) as error:
            if attempt == 2 or isinstance(error, HTTPError) and error.code not in {429, 500, 502, 503, 504}:
                raise
            time.sleep(2 ** attempt)


def write_bytes(path, payload):
    path.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=path.parent, delete=False) as handle:
        temporary = Path(handle.name)
        try:
            handle.write(payload)
            handle.close()
            temporary.replace(path)
        finally:
            temporary.unlink(missing_ok=True)


def write_json(path, value):
    write_bytes(path, (json.dumps(value, indent=2, sort_keys=True) + "\n").encode())


def read_json(path):
    return json.loads(path.read_bytes())


def metadata(pokemon_id, species, pokemon):
    if (
        species["id"] != pokemon_id or pokemon["id"] != pokemon_id
        or species["name"] != pokemon["name"]
        or species["generation"]["name"] != "generation-i"
        or not pokemon["is_default"]
    ):
        raise ValueError("Upstream records do not identify the expected Generation I Pokémon")

    types = sorted((entry["slot"], entry["type"]["name"]) for entry in pokemon["types"])
    if [slot for slot, _ in types] not in ([1], [1, 2]) or any(name not in TYPES for _, name in types):
        raise ValueError("Invalid type slots or names")
    stats = {
        entry["stat"]["name"].replace("-", "_"): entry["base_stat"]
        for entry in pokemon["stats"]
    }
    if len(pokemon["stats"]) != len(STATS) or stats.keys() != set(STATS):
        raise ValueError("Expected six distinct base statistics")
    record = {
        "pokemon_id": pokemon_id,
        "name": species["name"],
        "generation": 1,
        "primary_type": types[0][1],
        "secondary_type": types[1][1] if len(types) == 2 else None,
        "is_legendary": species["is_legendary"],
        "is_mythical": species["is_mythical"],
        "height_dm": pokemon["height"],
        "weight_hg": pokemon["weight"],
        **stats,
    }
    validate_metadata(record, pokemon_id)
    return record


def validate_metadata(record, pokemon_id):
    if (
        record["pokemon_id"] != pokemon_id or record["generation"] != 1
        or not isinstance(record["name"], str) or not record["name"]
        or record["primary_type"] not in TYPES
        or record["secondary_type"] not in TYPES | {None}
        or record["secondary_type"] == record["primary_type"]
        or any(type(record[key]) is not bool for key in ("is_legendary", "is_mythical"))
    ):
        raise ValueError(f"Invalid metadata for Pokémon {pokemon_id}")
    for fields, limit in ((STATS, 65535), (("height_dm", "weight_hg"), 4294967295)):
        for key in fields:
            if type(record[key]) is not int or not 1 <= record[key] <= limit:
                raise ValueError(f"Invalid {key} for Pokémon {pokemon_id}")


def media_location(pokemon_id, modality, media_format):
    if modality == "image":
        return f"raw/images/{pokemon_id}.png"
    return f"raw/audio/{pokemon_id}.{media_format}"


def media_source(pokemon_id, modality):
    if modality == "image":
        return f"{ASSETS}/sprites/master/sprites/pokemon/other/official-artwork/{pokemon_id}.png"
    return f"{ASSETS}/cries/main/cries/pokemon/latest/{pokemon_id}.ogg"


def describe_media(payload, modality):
    if modality == "image":
        channels, height, width = decode_png(torch.frombuffer(bytearray(payload), dtype=torch.uint8)).shape
        return {"width_px": width, "height_px": height, "channels": channels, "format": "png"}
    if payload.startswith(b"OggS"):
        media_format = "ogg"
    elif payload.startswith(b"ID3") or len(payload) >= 2 and payload[0] == 255 and payload[1] & 224 == 224:
        media_format = "mp3"
    else:
        raise ValueError("Expected an Ogg or MP3 audio payload")
    samples, rate = load_audio(BytesIO(payload), sr=None, mono=False)
    count = samples.shape[-1]
    if rate <= 0 or count == 0:
        raise ValueError("Empty audio or invalid sample rate")
    return {
        "duration_seconds": count / rate,
        "sample_rate_hz": rate,
        "channels": 1 if samples.ndim == 1 else samples.shape[0],
        "format": media_format,
    }


def media_record(pokemon_id, modality, payload, timestamp):
    details = describe_media(payload, modality)
    return {
        "object_id": 2 * pokemon_id - (modality == "image"),
        "pokemon_id": pokemon_id,
        "media_type": modality,
        "physical_location": media_location(pokemon_id, modality, details["format"]),
        "size_bytes": len(payload),
        "timestamp": timestamp,
        "source_url": media_source(pokemon_id, modality),
        "checksum": hashlib.sha256(payload).hexdigest(),
        "is_deleted": False,
        **details,
    }


def validate_media(root, pokemon_id, modality, record):
    media_format = record["format"]
    if media_format not in ({"png"} if modality == "image" else {"ogg", "mp3"}):
        raise ValueError(f"Invalid {modality} format for Pokémon {pokemon_id}")
    path = root / media_location(pokemon_id, modality, media_format)
    payload = path.read_bytes()
    if hashlib.sha256(payload).hexdigest() != record["checksum"]:
        raise ValueError(f"Checksum mismatch for {path}")
    timestamp = record["timestamp"]
    if type(timestamp) is not int or not 0 <= timestamp < 2**63:
        raise ValueError(f"Invalid acquisition timestamp for {path}")
    if record != media_record(pokemon_id, modality, payload, timestamp):
        raise ValueError(f"Catalog metadata mismatch for {path}")


def acquire_one(root, pokemon_id):
    checkpoint = root / "raw/.acquisition" / f"{pokemon_id}.json"
    try:
        if checkpoint.is_file():
            saved = read_json(checkpoint)
            validate_metadata(saved["pokemon"], pokemon_id)
            image, audio = saved["media"]
            validate_media(root, pokemon_id, "image", image)
            validate_media(root, pokemon_id, "audio", audio)
            return saved

        species = json.loads(fetch(f"{API}/pokemon-species/{pokemon_id}/"))
        pokemon = json.loads(fetch(f"{API}/pokemon/{pokemon_id}/"))
        record = metadata(pokemon_id, species, pokemon)
        media = []
        for modality in ("image", "audio"):
            payload = fetch(media_source(pokemon_id, modality))
            entry = media_record(pokemon_id, modality, payload, int(time.time()))
            write_bytes(root / entry["physical_location"], payload)
            media.append(entry)
        saved = {"pokemon": record, "media": media}
        write_json(checkpoint, saved)
        return saved
    except (OSError, KeyError, ValueError, RuntimeError, TypeError) as error:
        raise RuntimeError(f"Pokémon {pokemon_id}: {error}") from error


def report(pokemon, catalog):
    return {
        "dataset": "generation-i",
        "pokemon_count": len(pokemon),
        "image_count": sum(record["media_type"] == "image" for record in catalog),
        "audio_count": sum(record["media_type"] == "audio" for record in catalog),
        "media_bytes": sum(record["size_bytes"] for record in catalog),
    }


def validate_dataset(root, ids):
    raw = root / "raw"
    pokemon = read_json(raw / "pokemon.json")
    catalog = read_json(raw / "catalog.json")
    if [record["pokemon_id"] for record in pokemon] != list(ids) or len(catalog) != 2 * len(ids):
        raise ValueError("Snapshot contains missing, duplicate or unordered records")
    if len({record["name"] for record in pokemon}) != len(ids):
        raise ValueError("Snapshot contains duplicate Pokémon names")
    for index, (pokemon_id, record) in enumerate(zip(ids, pokemon, strict=True)):
        validate_metadata(record, pokemon_id)
        validate_media(root, pokemon_id, "image", catalog[2 * index])
        validate_media(root, pokemon_id, "audio", catalog[2 * index + 1])
    summary = report(pokemon, catalog)
    if read_json(raw / "acquisition.json") != summary:
        raise ValueError("Acquisition report does not match the validated dataset")
    return summary


def acquire_dataset(root, ids):
    with ThreadPoolExecutor(max_workers=4) as pool:
        records = list(pool.map(lambda pokemon_id: acquire_one(root, pokemon_id), ids))
    pokemon = [entry["pokemon"] for entry in records]
    catalog = [record for entry in records for record in entry["media"]]
    write_json(root / "raw/pokemon.json", pokemon)
    write_json(root / "raw/catalog.json", catalog)
    write_json(root / "raw/acquisition.json", report(pokemon, catalog))
    return validate_dataset(root, ids)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data-dir", type=Path, default=Path(__file__).resolve().parents[1] / "data")
    parser.add_argument("--validate-only", action="store_true", help="Validate the local snapshot without network access")
    args = parser.parse_args()
    try:
        operation = validate_dataset if args.validate_only else acquire_dataset
        print(json.dumps(operation(args.data_dir, GENERATION_I), sort_keys=True))
    except (OSError, KeyError, ValueError, RuntimeError, TypeError) as error:
        print(f"Dataset acquisition failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
