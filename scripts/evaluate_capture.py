"""Evaluate a frozen NAM export on take 4 without fitting or gain correction."""
import argparse
import json
import os
from pathlib import Path
os.environ.setdefault("MPLBACKEND", "Agg")
import numpy as np
import soundfile as sf
import torch
from nam.models import init_from_nam
from nam.train.lightning_module import LightningModule


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", help="Training run directory under models/local")
    args = parser.parse_args()
    if Path(args.run).name != args.run:
        parser.error("run must be a directory name")
    root = Path(__file__).resolve().parents[1]
    folder = root / "models/local" / args.run
    config = json.loads((folder / "config.json").read_text())
    result = json.loads((folder / "result.json").read_text())
    net = init_from_nam(json.loads((folder / "monolith-experimental.nam").read_text()))
    net.cpu().eval()
    torch.set_num_threads(8)
    x, sr = sf.read(root / "Samples/Prepared/take_4/clean_4_mono.wav", dtype="float32")
    y, target_sr = sf.read(root / "Samples/Prepared/take_4/distorted_4_mono.wav", dtype="float32")
    assert sr == target_sr == 48000 and x.ndim == y.ndim == 1 and len(x) == len(y)
    delay = config["arguments"]["delay"]
    if delay > 0:
        x, y = x[:-delay], y[delay:]
    elif delay < 0:
        x, y = x[-delay:], y[:delay]
    # Verify exported weights reproduce the trained checkpoint in Python.
    checkpoint = LightningModule.load_from_checkpoint(
        result["best_checkpoint"], **LightningModule.parse_config(config["model"]))
    checkpoint.cpu().eval()
    probe = torch.from_numpy(x[:16384].copy())
    with torch.inference_mode():
        roundtrip_error = float(torch.max(torch.abs(net(probe) - checkpoint(probe))))
    if roundtrip_error > 1e-5:
        raise RuntimeError(f"NAM export roundtrip mismatch: {roundtrip_error}")
    rf = net.receptive_field
    prediction = np.zeros(len(x), np.float32)
    # Each block includes the complete causal context, avoiding reset seams.
    with torch.inference_mode():
        for start in range(0, len(x), 48000):
            stop = min(len(x), start + 48000)
            context = max(0, start-rf+1)
            values = net(torch.from_numpy(x[context:stop].copy()), pad_start=True).numpy()
            prediction[start:stop] = values[start-context:]
    if not np.isfinite(prediction).all():
        raise RuntimeError("Non-finite prediction")
    # Exclude initialization; preserve the rest of the performance unchanged.
    target = y[sr:].astype(np.float64)
    predicted = prediction[sr:].astype(np.float64)
    esr = float(np.sum((predicted-target)**2) / np.sum(target**2))
    report = {"status": "frozen_baseline_evaluated_on_take_4", "run": args.run,
              "global_esr": esr, "delay_from_take_2_samples": delay,
              "export_roundtrip_max_abs_error": roundtrip_error,
              "gain_adjustment_db": 0, "normalization": False,
              "prediction_peak_dbfs": float(20*np.log10(max(np.max(np.abs(prediction)), 1e-20))),
              "calibration_caveat": "Amp settings confirmed unchanged. Interface/Logic gains and cabinet/output identity remain unconfirmed.",
              "interpretation": "One separate performance from the same player; not a broad quality benchmark or proof of host compatibility.",
              "release_ready": False}
    output = root / "output/training" / args.run
    output.mkdir(parents=True, exist_ok=True)
    # Float WAV preserves raw output even if a future model exceeds full scale.
    sf.write(output / "take4-model-full.wav", prediction, sr, subtype="FLOAT")
    # Short, identical-range excerpts for listening, with no loudness matching yet.
    for name, audio in [("take4-model-preview.wav", prediction),
                        ("take4-hardware-preview.wav", y),
                        ("take4-dry-preview.wav", x)]:
        sf.write(output / name, audio[10*sr:30*sr], sr, subtype="FLOAT")
    (output / "evaluation.json").write_text(json.dumps(report, indent=2)+"\n")
    print(json.dumps(report), flush=True)


if __name__ == "__main__":
    main()
