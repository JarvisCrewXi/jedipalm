"""Read-only timing diagnostic for take 2; does not claim physical latency."""
import json
from pathlib import Path
import numpy as np
import soundfile as sf
from scipy import signal

root = Path(__file__).resolve().parents[1]
x, sr = sf.read(root / "Samples/Prepared/take_2/clean_2_mono.wav")
y, target_sr = sf.read(root / "Samples/Prepared/take_2/distorted_2_mono.wav")
assert x.ndim == y.ndim == 1 and len(x) == len(y) and sr == target_sr
windows = []
for start in [0, 40, 80, 120, 160, 200]:
    a, b = x[start*sr:(start+20)*sr], y[start*sr:(start+20)*sr]
    _, power = signal.welch(a, sr, nperseg=4096, noverlap=2048)
    _, cross = signal.csd(a, b, sr, nperseg=4096, noverlap=2048)
    response = np.fft.irfft(cross / (power + np.max(power)*1e-5), n=4096)
    lags = np.arange(-256, 512)
    values = response[lags % 4096]
    strongest = np.argsort(np.abs(values))[-8:][::-1]
    windows.append({"start_seconds": start, "strongest_response_samples": [
        {"lag": int(lags[i]), "amplitude": float(values[i])} for i in strongest]})
report = {
    "take": 2, "sample_rate": sr,
    "method": "Regularized best linear approximation from Welch cross spectrum",
    "windows": windows,
    "conclusion": "Response is concentrated near zero lag, with mixed signs and negative-lag energy. A nonlinear filtered rig cannot be aligned by a raw correlation maximum alone.",
    "physical_latency_samples": None,
    "applied_file_shift_samples": 0,
    "next_experiment": "Compare fixed dataset delays -32, 0, +32 samples on take-2 validation only. These are modeling offsets, not physical-latency measurements.",
    "take_4_used": False}
out = root / "output/training"
out.mkdir(parents=True, exist_ok=True)
(out / "alignment-diagnostic.json").write_text(json.dumps(report, indent=2) + "\n")
print(json.dumps({"report": str(out / "alignment-diagnostic.json"),
                  "physical_latency_samples": None}))
