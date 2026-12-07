"""Generate the processed PokéDB dataset from the acquired Generation I media."""

import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

import librosa
import numpy as np
import torch
import torchvision
from torchvision.io import ImageReadMode, decode_png
from torchvision.models import ResNet18_Weights, resnet18


IMAGE_DIMENSION = 512
AUDIO_DIMENSION = 80
SAMPLE_RATE = 22050
FFT_SIZE = 512
HOP_LENGTH = 160
MEL_BANDS = 64
MFCC_COUNT = 20
DELTA_WIDTH = 9
IMAGE_WEIGHTS = ResNet18_Weights.IMAGENET1K_V1
DATASET_VERSION = "generation-i-1"


def normalized_vector(values, dimension):
    vector = np.asarray(values, dtype=np.float64)
    if vector.shape != (dimension,) or not np.isfinite(vector).all():
        raise ValueError(f"Expected {dimension} finite embedding components, got shape {vector.shape}")
    norm = np.linalg.norm(vector)
    if not np.isfinite(norm) or norm == 0:
        raise ValueError("Cannot normalize an embedding with a zero or nonfinite norm")
    return np.asarray(vector / norm, dtype="<f4")


def image_embedder():
    model = resnet18(weights=IMAGE_WEIGHTS, progress=False).eval()
    model.fc = torch.nn.Identity()
    preprocess = IMAGE_WEIGHTS.transforms()

    @torch.inference_mode()
    def embed(payload):
        pixels = decode_png(torch.frombuffer(bytearray(payload), dtype=torch.uint8), mode=ImageReadMode.RGB)
        return normalized_vector(model(preprocess(pixels).unsqueeze(0)).squeeze(0).numpy(), IMAGE_DIMENSION)

    return embed


def mfcc_vector(samples):
    if samples.ndim != 1 or not samples.size or not np.isfinite(samples).all() or not np.any(samples):
        raise ValueError("Expected a nonempty, finite, nonsilent mono waveform")
    if samples.size < FFT_SIZE:
        samples = np.pad(samples, (0, FFT_SIZE - samples.size))
    coefficients = librosa.feature.mfcc(
        y=samples, sr=SAMPLE_RATE, n_mfcc=MFCC_COUNT, n_fft=FFT_SIZE,
        hop_length=HOP_LENGTH, n_mels=MEL_BANDS,
    )
    deltas = librosa.feature.delta(coefficients, width=DELTA_WIDTH, mode="nearest")
    features = np.concatenate((coefficients.mean(axis=1), coefficients.std(axis=1),
                               deltas.mean(axis=1), deltas.std(axis=1)))
    return normalized_vector(features, AUDIO_DIMENSION)


def audio_embedding(payload):
    samples, _ = librosa.load(BytesIO(payload), sr=SAMPLE_RATE, mono=True, res_type="soxr_hq")
    return mfcc_vector(samples)


def media_payload(root, record):
    relative = Path(record["physical_location"])
    path = (root / relative).resolve()
    if relative.is_absolute() or ".." in relative.parts or not path.is_relative_to(root):
        raise ValueError("Media path escapes the dataset root")
    payload = path.read_bytes()
    if len(payload) != record["size_bytes"] or hashlib.sha256(payload).hexdigest() != record["checksum"]:
        raise ValueError(f"Size or SHA-256 mismatch at {relative}")
    return payload


def read_snapshot(root, expected_ids):
    pokemon = json.loads((root / "raw/pokemon.json").read_text())
    catalog = json.loads((root / "raw/catalog.json").read_text())
    summary = json.loads((root / "raw/acquisition.json").read_text())
    expected_pairs = {(pokemon_id, media_type) for pokemon_id in expected_ids for media_type in ("image", "audio")}
    actual_pairs = {(record["pokemon_id"], record["media_type"]) for record in catalog}
    if (
        summary["dataset"] != "generation-i"
        or sorted(record["pokemon_id"] for record in pokemon) != list(expected_ids)
        or len(catalog) != len(expected_pairs) or actual_pairs != expected_pairs
        or len({record["object_id"] for record in catalog}) != len(catalog)
    ):
        raise ValueError("The raw snapshot must contain one image and one cry per expected Pokémon")
    return sorted(pokemon, key=lambda record: record["pokemon_id"]), sorted(catalog, key=lambda r: r["object_id"])


def manifest(record_counts):
    return {
        "schema_version": 1, "dataset_version": DATASET_VERSION, "dataset_kind": "real",
        "record_counts": record_counts,
        "embeddings": {
            "format": "float32-le",
            "image": {"dimension": IMAGE_DIMENSION, "generation": {
                "model": "ResNet-18", "weights": IMAGE_WEIGHTS.name, "weights_url": IMAGE_WEIGHTS.url,
                "preprocessing": "torchvision weights transforms with RGB decode",
                "feature_layer": "average pooling", "normalization": "L2", "device": "cpu",
                "torch": str(torch.__version__), "torchvision": torchvision.__version__,
            }},
            "audio": {"dimension": AUDIO_DIMENSION, "generation": {
                "features": "MFCC", "sample_rate_hz": SAMPLE_RATE, "channels": "mono",
                "resampling": "soxr_hq", "n_fft": FFT_SIZE, "hop_length": HOP_LENGTH, "n_mels": MEL_BANDS,
                "n_mfcc": MFCC_COUNT, "delta_width": DELTA_WIDTH, "delta_edge_mode": "nearest",
                "pooling": ["mfcc mean", "mfcc population std", "delta mean", "delta population std"],
                "normalization": "L2", "librosa": librosa.__version__,
            }},
        },
    }


def write_json(path, content):
    path.write_text(json.dumps(content, indent=2, sort_keys=True, allow_nan=False) + "\n", encoding="utf-8")


def generate_dataset(root, expected_ids, image_factory=image_embedder):
    root = root.resolve()
    processed = root / "processed"
    names = ("pokemon.json", "catalog.json", "embeddings", "manifest.json")
    for name in names:
        target = processed / name
        if target.exists() or target.is_symlink():
            raise ValueError(f"Processed output already exists: {target}")

    pokemon, catalog = read_snapshot(root, expected_ids)
    embed = image_factory()
    image_vectors, audio_vectors = [], []
    processed_catalog = []
    for record in catalog:
        try:
            payload = media_payload(root, record)
            if record["media_type"] == "image":
                vectors, dimension, vector = image_vectors, IMAGE_DIMENSION, embed(payload)
            else:
                vectors, dimension, vector = audio_vectors, AUDIO_DIMENSION, audio_embedding(payload)
            offset = len(vectors) * dimension * 4
            vectors.append(vector)
            processed_catalog.append(dict(record, embedding_offset=offset, embedding_dimension=dimension))
        except (OSError, ValueError, RuntimeError) as error:
            raise ValueError(f"Object {record['object_id']}: {error}") from error

    counts = {"pokemon": len(pokemon), "images": len(image_vectors), "audio": len(audio_vectors)}
    processed.mkdir(exist_ok=True)
    with TemporaryDirectory(prefix=".embedding-stage-", dir=processed) as stage:
        staged = Path(stage)
        (staged / "embeddings").mkdir()
        np.asarray(image_vectors, dtype="<f4").tofile(staged / "embeddings/image_embeddings.bin")
        np.asarray(audio_vectors, dtype="<f4").tofile(staged / "embeddings/audio_embeddings.bin")
        write_json(staged / "pokemon.json", pokemon)
        write_json(staged / "catalog.json", processed_catalog)
        write_json(staged / "manifest.json", manifest(counts))

        published = []
        try:
            for name in names:
                target = processed / name
                if target.exists() or target.is_symlink():
                    raise ValueError(f"Processed output already exists: {target}")
                (staged / name).rename(target)
                published.append(name)
        except (OSError, ValueError):
            for name in reversed(published):
                (processed / name).rename(staged / name)
            raise
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data-dir", type=Path, default=Path(__file__).resolve().parents[1] / "data")
    parser.add_argument("--cache-dir", type=Path, help="Override the Torch Hub directory for model checkpoints")
    args = parser.parse_args()
    if args.cache_dir:
        torch.hub.set_dir(str(args.cache_dir))
    try:
        print(json.dumps(generate_dataset(args.data_dir, range(1, 152)), sort_keys=True))
    except (OSError, ValueError, RuntimeError, KeyError) as error:
        print(f"Embedding generation failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
