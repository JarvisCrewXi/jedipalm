"""3.0 vs 3.1-A2 capture comparison: accuracy against the real amp and CPU, per channel.

  python3 output/a2-experiment/scripts/compare_a2.py [--models output/a2-comparison/models] [--out output/a2-comparison/results]

Every model is run by a2_bench, which uses the plugin's own NAM core with the plugin's
release flags, on the channel's holdout region: audio that neither the 3.0 nor the A2
model was trained or selected on. A 1 s pre-roll fills each model's receptive field first.
Scores are against the real amp recording at the shipped models' dataset offset:
  ESR   error energy / amp energy (lower is closer; 0.01 = 1%), and the same in dB
  bands per octave: tonal balance vs the amp (dB) and the error left in that band (ESR dB)
CPU is microseconds per 128-sample block at 48 kHz on one core, and that as a share of
the 2.67 ms real-time budget. Monolith runs one model for a mono guitar.
"""
import argparse, json, subprocess
from pathlib import Path
import numpy as np, soundfile as sf

ROOT = Path(__file__).resolve().parents[3]
BIN = ROOT / "output/a2-comparison/bin"
SHIPPED = ROOT / "output/a2-experiment/native/models"
CHANNELS = {   # tag: (capture manifest, shipped 3.0 model, dataset offset used by both)
    "ch1":  (ROOT / "output/clean-channels-take2/ch1/capture/capture.json", "ch1-clean-take2-v1.nam", -16),
    "ch15": (ROOT / "output/clean-channels-take2/ch15/capture/capture.json", "ch15-mild-take2-v1.nam", -16),
    "ch3":  (ROOT / "Samples/Prepared/channel3-take1/capture.json", "ch3-take1-v1.nam", 0),
}
PREROLL = 48000


def bench(binary, model, x, out, slim=-1.0, passes=3):
    inp = out.with_suffix(".in.f32"); res = out.with_suffix(".out.f32")
    x.astype(np.float32).tofile(inp)
    line = subprocess.check_output([str(BIN / binary), str(model), str(inp), str(res), str(slim), str(passes)], text=True)
    y = np.fromfile(res, dtype=np.float32); inp.unlink(); res.unlink()
    return json.loads(line), y


def octave_bands(pred, target, rate=48000, n=4096):
    """Per octave: tonal balance (model minus amp, dB, long-term average) and that band's ESR in dB."""
    win = np.hanning(n); hop = n // 2; frames = range(0, len(target) - n, hop)
    spec = lambda s: np.array([np.fft.rfft(win * s[i:i + n]) for i in frames])
    P, T = spec(pred), spec(target); E = P - T
    f = np.fft.rfftfreq(n, 1 / rate); out = {}
    for lo in (63, 125, 250, 500, 1000, 2000, 4000, 8000):
        m = (f >= lo) & (f < 2 * lo)
        tp, pp, ep = (float(np.sum(np.abs(Z[:, m]) ** 2)) for Z in (T, P, E))
        out[str(lo)] = {"balance_db": round(10 * np.log10(pp / tp), 2), "esr_db": round(10 * np.log10(ep / tp), 2)}
    return out


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--models", type=Path, default=ROOT / "output/a2-comparison/models")
    p.add_argument("--out", type=Path, default=ROOT / "output/a2-comparison/results")
    p.add_argument("--channels", nargs="*", default=list(CHANNELS))
    a = p.parse_args(); a.out.mkdir(parents=True, exist_ok=True)
    report = {}
    for tag in a.channels:
        manifest, shipped, delay = CHANNELS[tag]
        cap = json.loads(manifest.read_text()); folder = manifest.parent
        x, rate = sf.read(folder / "dry.wav", dtype="float32"); y, _ = sf.read(folder / "wet.wav", dtype="float32")
        x = x if x.ndim == 1 else x[:, 0]; y = y if y.ndim == 1 else y[:, 0]
        start, stop = [round(t * rate) for t in cap["holdout_seconds"]]
        target = y[start + delay:stop + delay].astype(np.float64)
        source = x[start - PREROLL:stop]
        a2 = a.models / f"{tag}-a2" / "model.nam"
        runs = {"3.0": ("a2_bench_generic", SHIPPED / shipped, -1.0)}
        if a2.exists():
            runs |= {"A2 lite": ("a2_bench_generic", a2, 0.0), "A2 full": ("a2_bench_generic", a2, 1.0),
                     "A2 lite (fast path)": ("a2_bench_a2fast", a2, 0.0), "A2 full (fast path)": ("a2_bench_a2fast", a2, 1.0)}
        chan = report[tag] = {"holdout_seconds": cap["holdout_seconds"], "dataset_offset": delay, "models": {}}
        waves = {"amp": target}
        for name, (binary, model, slim) in runs.items():
            t, out = bench(binary, model, source, a.out / f"{tag}-{name.replace(' ', '_')}", slim)
            pred = out[PREROLL:].astype(np.float64)
            esr = float(np.sum((pred - target) ** 2) / np.sum(target ** 2))
            chan["models"][name] = {"esr": round(esr, 6), "esr_db": round(10 * np.log10(esr), 2),
                                    "rms_db_vs_amp": round(20 * np.log10(np.sqrt(np.mean(pred ** 2)) / np.sqrt(np.mean(target ** 2))), 2),
                                    "octave_bands": octave_bands(pred, target), "cpu": t, "model": str(model)}
            if "fast path" not in name: waves[name] = pred
            else:   # the fast path must render what the generic path renders
                ref = waves[name.replace(" (fast path)", "")]
                chan["models"][name]["max_diff_vs_generic"] = float(np.max(np.abs(pred - ref)))
            print(tag, name, json.dumps({k: chan["models"][name][k] for k in ("esr", "esr_db", "rms_db_vs_amp")}),
                  f"{t['mean_us']:.1f} us/block {t['core_percent']:.2f}% core", flush=True)
        # Listening copies: the first 20 s, one shared gain per channel so relative level holds.
        n = 20 * rate; gain = min(1.0, 0.89 / max(float(np.abs(w[:n]).max()) for w in waves.values()))
        for name, w in waves.items():
            sf.write(a.out / f"{tag}-{name.replace(' ', '_')}-precab.wav", (w[:n] * gain).astype(np.float32), rate, subtype="PCM_24")
        chan["listening_gain"] = round(gain, 4)
    (a.out / "comparison.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
