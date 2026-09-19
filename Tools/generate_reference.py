"""Independent NumPy reference for the upstream Unity Algorithm.cs pipeline.

Run with: uv run --with numpy Tools/generate_reference.py
The intentionally additive FIR and floor resampling match uLipSync 3.1.5.
"""
import json
import math
from pathlib import Path

import numpy as np


def signal(rate: int, count: int) -> np.ndarray:
    t = np.arange(count, dtype=np.float64) / rate
    return (0.12 * np.sin(2 * np.pi * 173 * t) + 0.08 * np.sin(2 * np.pi * 719 * t + 0.3)
            + 0.04 * np.sin(2 * np.pi * 1963 * t + 0.7)).astype(np.float32)


def reference(rate: int) -> dict:
    raw = signal(rate, math.ceil(1024 * rate / 16000))
    cutoff = (8000 - 500) / rate
    taps = round(3.1 * rate / 500)
    if (taps + 1) % 2 == 0:
        taps += 1
    x = np.arange(taps) - (taps - 1) / 2
    b = 2 * cutoff * np.sinc(2 * cutoff * x)
    filtered = raw + np.convolve(raw, b, mode="full")[:len(raw)]
    down = filtered[np.floor(np.arange(1024) * rate / 16000).astype(int)]
    down[1:] -= 0.97 * down[:-1].copy()
    down *= np.hamming(1024)
    down /= np.abs(down).max()
    spectrum = np.abs(np.fft.fft(down))
    hz = lambda mel: 700 * (np.exp(mel / 1127) - 1)
    step = 1127 * np.log(8000 / 700 + 1) / 31
    mel = []
    df = 16000 / 1024
    for channel in range(30):
        begin, center, end = hz(step * np.arange(channel, channel + 3))
        bins = np.arange(math.ceil(begin / df) + 1, math.floor(end / df) + 1)
        weights = np.where(bins < round(center / df), (bins * df - begin) / (center - begin), (end - bins * df) / (end - center))
        mel.append(10 * np.log10(max(float(np.sum(weights * spectrum[bins] / ((end - begin) / 2))), 1e-20)))
    coefficients = [float(np.sum(np.array(mel) * np.cos((np.arange(30) + 0.5) * coefficient * np.pi / 30))) for coefficient in range(1, 13)]
    return {"rate": rate, "rawVolume": float(np.sqrt(np.mean(raw.astype(np.float64) ** 2))), "mfcc": coefficients}


if __name__ == "__main__":
    path = Path(__file__).resolve().parents[1] / "Resources" / "Tests" / "mfcc_reference.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps([reference(rate) for rate in (16000, 44100, 48000)], indent=2) + "\n", encoding="utf-8")
    print(path)
