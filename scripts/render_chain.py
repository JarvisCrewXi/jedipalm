"""3.0 vs 3.1 A2 through the whole Monolith engine: listening files and whole-amp CPU.

  .venv-training/bin/python output/a2-experiment/scripts/render_chain.py [--out output/a2-comparison/results]

Plays each channel's held-out DI (the same audio compare_a2.py scores) through the Monolith
engine three ways: 3.0, and the 3.1 test build in Efficiency mode (A2 lite) and Quality mode
(A2 full). Settings are the factory ones
with Drive 10 / Boost 0, cab and tone stack on, mono guitar in. CH2 is the modelled amp and
identical in every build, so it is the control: its CPU should not move.
Writes <ch>-<build>-monolith.wav (20 s, one shared gain per channel so levels compare) and
chain.json: engine CPU per build (median of three runs) and how far each A2 render is from
the 3.0 render (difference energy in dB below the 3.0 signal).
"""
import argparse, json, statistics, subprocess
from pathlib import Path
import numpy as np, soundfile as sf

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / "output/a2-experiment/build"
BUILDS = {"3.0": ("ref-3.0", "quality"), "A2 lite": ("v31", "efficiency"), "A2 full": ("v31", "quality")}
CHANNELS = {  # tag: (DI, holdout start s, channel name for the renderer)
    "ch1": (ROOT / "output/clean-channels-take2/ch1/capture", "1"),
    "ch15": (ROOT / "output/clean-channels-take2/ch15/capture", "1.5"),
    "ch3": (ROOT / "Samples/Prepared/channel3-take1", "3"),
    "ch2": (ROOT / "output/clean-channels-take2/ch1/capture", "2"),   # control: same DI as CH1
}
PREROLL, LISTEN = 2.0, 20.0


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--out", type=Path, default=ROOT / "output/a2-comparison/results")
    p.add_argument("--runs", type=int, default=3)
    a = p.parse_args(); a.out.mkdir(parents=True, exist_ok=True)
    report = {}
    for tag, (folder, name) in CHANNELS.items():
        cap = json.loads((folder / "capture.json").read_text())
        start, stop = cap["holdout_seconds"]; length = stop - start + PREROLL
        waves, chan = {}, report.setdefault(tag, {"builds": {}})
        for build, (folder_name, mode) in BUILDS.items():
            binary = BUILD / folder_name / "monolith_a2_render_artefacts/Release/monolith_a2_render"
            out = a.out / f"{tag}-{build.replace(' ', '_')}-monolith-full.wav"
            runs = [json.loads(subprocess.check_output([str(binary), str(folder / "dry.wav"), str(out), name,
                                                        str(start - PREROLL), str(length), mode], text=True)) for _ in range(a.runs)]
            y, rate = sf.read(out, dtype="float64"); out.unlink()
            waves[build] = y[int(PREROLL * rate):]
            chan["builds"][build] = {"mean_us": round(statistics.median(r["mean_us"] for r in runs), 1),
                                     "p99_us": round(statistics.median(r["p99_us"] for r in runs), 1),
                                     "core_percent": round(statistics.median(r["core_percent"] for r in runs), 2),
                                     "latency": runs[0]["latency"]}
        ref = waves["3.0"]
        for build, w in waves.items():
            if build != "3.0":
                diff = 10 * np.log10(np.sum((w - ref) ** 2) / np.sum(ref ** 2) + 1e-30)
                chan["builds"][build]["difference_from_3_0_db"] = round(float(diff), 1)
        n = int(LISTEN * rate); gain = min(1.0, 0.89 / max(float(np.abs(w[:n]).max()) for w in waves.values()))
        for build, w in waves.items():
            sf.write(a.out / f"{tag}-{build.replace(' ', '_')}-monolith.wav", (w[:n] * gain).astype(np.float32), rate, subtype="PCM_24")
        chan["listening_gain"] = round(gain, 4)
        print(tag, json.dumps(chan["builds"]), flush=True)
    (a.out / "chain.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
