"""NAM A2 training on a Monolith channel capture, for the 3.1 A2 comparison only.

  .venv-training/bin/python output/a2-experiment/scripts/train_capture_a2.py \
      --capture output/clean-channels-take2/ch1/capture/capture.json --delay -16 --run ch1-a2

Same audio, splits and dataset offset as the shipped 3.0 model of that channel; the
holdout region stays out of training and model selection. The network and learning
schedule are the trainer's own A2 recipe (nam/train/_resources/config_model_packed.json:
a packed WaveNet with 3- and 8-channel submodels, batch 16, 100 epochs). One deliberate
difference: A2 normalises the amp recording to -18 dBFS, which is left out here so the
models keep the shipped captures' level and Monolith's channel trims still apply.
Writes <out>/<run>/model.nam (a SlimmableContainer holding both sizes) plus logs.
"""
import argparse, json, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]                 # the DSP Plugin workspace
NAM = ROOT / "third_party/neural-amp-modeler"


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--capture", type=Path, required=True)
    p.add_argument("--delay", type=int, required=True, help="dataset offset used by the shipped 3.0 model")
    p.add_argument("--run", required=True)
    p.add_argument("--out", type=Path, default=ROOT / "output/a2-comparison/models")
    p.add_argument("--epochs", type=int, default=100)
    p.add_argument("--accelerator", default="mps", choices=["mps", "cpu"])
    a = p.parse_args()

    from nam.train import full
    from nam.train.core import _get_packed_model_config
    import torch, pytorch_lightning as pl

    capture = json.loads(a.capture.read_text())
    if not capture.get("alignment_reviewed"):
        sys.exit("capture alignment has not been reviewed")
    out = a.out / a.run
    out.mkdir(parents=True, exist_ok=False)
    pl.seed_everything(20260906, workers=True)

    folder = a.capture.resolve().parent
    data_config = {
        "common": {"x_path": str(folder / "dry.wav"), "y_path": str(folder / "wet.wav"),
                   "delay": a.delay, "allow_unequal_lengths": True,
                   # Continuous playing: no digital silence before the validation region.
                   "require_input_pre_silence": None},
        "train": {"start_seconds": capture["train_seconds"][0], "stop_seconds": capture["train_seconds"][1], "ny": 8192},
        "validation": {"start_seconds": capture["validation_seconds"][0], "stop_seconds": capture["validation_seconds"][1], "ny": None},
    }
    model_config = _get_packed_model_config()
    device = {"accelerator": a.accelerator, "devices": 1}
    learning_config = {
        "train_dataloader": {"batch_size": 16, "shuffle": True, "pin_memory": False, "drop_last": True, "num_workers": 0},
        "val_dataloader": {},
        "trainer": {"max_epochs": a.epochs, **device, "enable_progress_bar": False,
                    "logger": False, "log_every_n_steps": 10},
    }
    provenance = {
        "capture": str(a.capture.resolve()), "holdout_seconds": capture["holdout_seconds"],
        "delay": a.delay, "epochs": a.epochs, "accelerator": a.accelerator,
        "nam_commit": subprocess.check_output(["git", "-C", str(NAM), "rev-parse", "HEAD"], text=True).strip(),
        "torch": torch.__version__,
        "difference_from_a2": "no -18 dBFS output normalisation (keeps the shipped capture level)",
    }
    (out / "provenance.json").write_text(json.dumps(provenance, indent=2) + "\n")
    t = time.monotonic()
    print(json.dumps({"event": "a2_training_started", "run": a.run}), flush=True)
    full.main(data_config, model_config, learning_config, out, no_show=True, make_plots=True)
    print(json.dumps({"event": "a2_training_done", "run": a.run, "seconds": round(time.monotonic() - t)}), flush=True)


if __name__ == "__main__":
    main()
