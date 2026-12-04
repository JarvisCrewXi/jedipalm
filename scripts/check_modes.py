"""Checks the 3.1 test build's Mode switch against the renders made before it existed.

  .venv-training/bin/python output/a2-experiment/scripts/check_modes.py <baseline dir>

The baseline holds 12 s renders (from 160 s) of each channel by the separate builds:
ref-3.0-ch<n>.wav, a2-lite-ch<n>.wav, a2-full-ch<n>.wav. Requires:
- 3.0 renders unchanged by the refactor (bit-identical),
- Quality mode == the old full build and Efficiency == the old lite build (bit-identical),
- a mid-note switch at 5 s: identical to the old mode through the warm-up, then within 60 dB
  of the new mode once the 20 ms crossfade is over (bit-identity is impossible there: the
  crossfade itself rings on in the reverb and filter tails), and no step larger than the
  music's own.
"""
import subprocess, sys, tempfile
from pathlib import Path
import numpy as np, soundfile as sf

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / "output/a2-experiment/build"
DI = {"1": "output/clean-channels-take2/ch1/capture", "1.5": "output/clean-channels-take2/ch15/capture",
      "3": "Samples/Prepared/channel3-take1", "2": "output/clean-channels-take2/ch1/capture"}
RATE, SWITCH = 48000, 5.0
base = Path(sys.argv[1])
tmp = Path(tempfile.mkdtemp())
failed = []


def render(build, ch, mode):
    out = tmp / f"{build}-{ch}-{mode.replace('>', '-').replace('@', '-')}.wav"
    subprocess.check_output([str(BUILD / build / "monolith_a2_render_artefacts/Release/monolith_a2_render"),
                             str(ROOT / DI[ch] / "dry.wav"), str(out), ch, "160", "12", mode])
    return sf.read(out, dtype="float32")[0]


def check(name, ok, detail=""):
    print(f"{'PASS' if ok else 'FAIL'}  {name} {detail}")
    if not ok:
        failed.append(name)


for ch in DI:
    old = {k: sf.read(base / f"{k}-ch{ch}.wav", dtype="float32")[0] for k in ("ref-3.0", "a2-lite", "a2-full")}
    check(f"CH{ch} 3.0 unchanged", np.array_equal(render("ref-3.0", ch, "quality"), old["ref-3.0"]))
    quality, efficiency = render("v31", ch, "quality"), render("v31", ch, "efficiency")
    check(f"CH{ch} Quality == full build", np.array_equal(quality, old["a2-full"]))
    check(f"CH{ch} Efficiency == lite build", np.array_equal(efficiency, old["a2-lite"]))
    if ch == "2":
        continue  # the modelled amp has no captures to switch
    for a, b, A, B in (("quality", "efficiency", quality, efficiency), ("efficiency", "quality", efficiency, quality)):
        y = render("v31", ch, f"{a}>{b}@{SWITCH}")
        at = int(SWITCH * RATE)
        settled = at + 6347 + 960 + 256  # receptive field, fade, one block
        # The incoming captures warm up unheard for their receptive field (6347 samples).
        same_before = np.array_equal(y[:at + 6000], A[:at + 6000])
        tail = 10 * np.log10(np.sum((y[settled:] - B[settled:]) ** 2) / np.sum(B[settled:] ** 2) + 1e-30)
        same_after = tail < -60
        step = np.abs(np.diff(y[at - 4800:settled + 4800, 0])).max()
        music = max(np.abs(np.diff(A[:, 0])).max(), np.abs(np.diff(B[:, 0])).max())
        check(f"CH{ch} {a} -> {b} switch", same_before and same_after and step <= music,
              f"(identical through warm-up {same_before}, after the fade {tail:.0f} dB from the new mode, largest step {step:.4f} vs music {music:.4f})")
print("ALL PASS" if not failed else f"{len(failed)} FAILED: {failed}")
sys.exit(1 if failed else 0)
