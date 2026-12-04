"""Split each trained A2 container into its two plain WaveNet models for the 3.1 test build.

  python3 output/a2-experiment/scripts/extract_a2.py

output/a2-comparison/models/<ch>-a2/model.nam  ->  native/models/a2/<ch>-lite.nam (3 channels, Efficiency mode)
                                                   native/models/a2/<ch>-full.nam (8 channels, Quality mode)
"""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / "output/a2-comparison/models"
DST = Path(__file__).resolve().parents[1] / "native/models"

for tag in ("ch1", "ch15", "ch3"):
    box = json.loads((SRC / f"{tag}-a2" / "model.nam").read_text())
    assert box["architecture"] == "SlimmableContainer"
    subs = sorted(box["config"]["submodels"], key=lambda s: s["max_value"])
    for size, sub in zip(("lite", "full"), subs):
        model = dict(sub["model"])
        for key in ("version", "sample_rate", "metadata"):
            model.setdefault(key, box.get(key))
        channels = model["config"]["layers"][0]["channels"]
        assert (size, channels) in (("lite", 3), ("full", 8)), (tag, size, channels)
        out = DST / "a2" / f"{tag}-{size}.nam"; out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(json.dumps(model, separators=(",", ":")))
        print(out.relative_to(DST.parent.parent), channels, "channels", len(model["weights"]), "weights")
