import math
from io import BytesIO

import librosa
import torch
from matplotlib.backends.backend_agg import FigureCanvasAgg
from matplotlib.figure import Figure
from torchvision.models import resnet18


def test_resnet18_produces_image_features():
    model = resnet18(weights=None).eval()
    model.fc = torch.nn.Identity()

    with torch.inference_mode():
        features = model(torch.zeros(1, 3, 64, 64))

    assert features.shape == (1, 512)
    assert torch.isfinite(features).all().item()


def test_librosa_extracts_mfccs_from_a_synthetic_tone():
    sample_rate = 16_000
    time = torch.arange(sample_rate, dtype=torch.float32) / sample_rate
    waveform = torch.sin(2 * math.pi * 440 * time).numpy()

    coefficients = librosa.feature.mfcc(y=waveform, sr=sample_rate, n_mfcc=13)

    assert coefficients.ndim == 2
    assert coefficients.shape[0] == 13
    assert coefficients.shape[1] > 0
    assert torch.isfinite(torch.from_numpy(coefficients)).all().item()


def test_matplotlib_renders_a_png_without_a_display():
    figure = Figure(figsize=(2, 2))
    figure.subplots().plot([0, 1], [0, 1])

    output = BytesIO()
    FigureCanvasAgg(figure).print_png(output)

    assert output.getvalue().startswith(b"\x89PNG\r\n\x1a\n")
