"""Local, CPU-first NAM baseline. Take 4 is deliberately excluded.

Run with .venv-training/bin/python scripts/train_capture.py --help.
Original recordings are read-only. This is an engineering experiment, not a
release-quality amp or a measurement of physical hardware latency.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import time

os.environ.setdefault("MPLBACKEND", "Agg")
os.environ.setdefault("HF_HUB_OFFLINE", "1")
os.environ.setdefault("TOKENIZERS_PARALLELISM", "false")

import numpy as np
import pytorch_lightning as pl
import torch
from torch.utils.data import DataLoader
from nam.data import Split, init_dataset
from nam.train.lightning_module import LightningModule


class Progress(pl.Callback):
    def on_train_epoch_start(self, trainer, module):
        self.started = time.monotonic()

    def on_validation_epoch_end(self, trainer, module):
        if trainer.sanity_checking:
            return
        metrics = {k: float(v) for k, v in trainer.callback_metrics.items()}
        print(json.dumps({"epoch": trainer.current_epoch + 1,
                          "seconds": round(time.monotonic() - self.started, 2),
                          "metrics": metrics}), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nam-source", type=Path, help="Path to the installed neural-amp-modeler source checkout for provenance")
    parser.add_argument("--run", required=True)
    parser.add_argument("--delay", type=int, default=0)
    parser.add_argument("--epochs", type=int, default=3)
    parser.add_argument("--batches", type=int, default=40,
                        help="Maximum batches per epoch; 0 uses full training split")
    parser.add_argument("--threads", type=int, default=8)
    parser.add_argument("--channels", type=int, default=8)
    parser.add_argument("--capture", type=Path,
                        help="capture.json from prepare_channel_capture.py; defaults to the historical take-2 experiment")
    parser.add_argument("--alignment-reviewed", action="store_true",
                        help="Explicit confirmation that capture pairing and alignment were reviewed")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    if Path(args.run).name != args.run:
        parser.error("run must be a single directory name")
    if args.channels < 2 or args.channels > 32 or args.channels % 2 or args.epochs < 1 or args.threads < 1 or args.batches < 0:
        parser.error("Use an even channel count 2–32, positive epochs/threads, and nonnegative batches")
    capture = None
    if args.capture:
        if not args.alignment_reviewed:
            parser.error("Review the dry/wet alignment first, then pass --alignment-reviewed")
        capture = json.loads(args.capture.read_text())
        if capture.get('amp_channel') not in (1, 1.5, 2, 3):
            parser.error("Invalid channel capture manifest")
    out = root / "models/local" / args.run
    out.mkdir(parents=True, exist_ok=False)
    torch.set_num_threads(args.threads)
    torch.set_num_interop_threads(2)
    pl.seed_everything(20260906, workers=True)
    c = args.channels
    model_config = {
        "net": {"name": "WaveNet", "config": {"layers_configs": [
            {"condition_size": 1, "input_size": 1, "channels": c,
             "head": {"out_channels": c // 2, "kernel_size": 1, "bias": False},
             "kernel_size": 3, "dilations": [1, 2, 4, 8, 16, 32, 64, 128],
             "activation": "Tanh"},
            {"condition_size": 1, "input_size": c, "channels": c // 2,
             "head": {"out_channels": 1, "kernel_size": 1, "bias": True},
             "kernel_size": 3, "dilations": [1, 2, 4, 8, 16, 32, 64, 128],
             "activation": "Tanh"}], "head_scale": 0.02}},
        "optimizer": {"lr": 0.003},
        "lr_scheduler": {"class": "ExponentialLR", "kwargs": {"gamma": 0.98}}}
    model = LightningModule.init_from_config(model_config)
    data_config = {
        "common": {"x_path": str(root / "Samples/Prepared/take_2/clean_2_mono.wav"),
                   "y_path": str(root / "Samples/Prepared/take_2/distorted_2_mono.wav"),
                   "delay": args.delay, "nx": model.net.receptive_field,
                   # Continuous playing has no exact digital silence. Dataset
                   # windows provide the full finite WaveNet receptive field;
                   # there is a five-second gap between train and validation.
                   "require_input_pre_silence": None},
        "train": {"start_seconds": 1, "stop_seconds": 220, "ny": 8192},
        "validation": {"start_seconds": 225, "stop_seconds": 265, "ny": 8192}}
    if capture:
        data_config['common']['x_path'] = str(args.capture.resolve().parent / 'dry.wav')
        data_config['common']['y_path'] = str(args.capture.resolve().parent / 'wet.wav')
        for split, key in [('train', 'train_seconds'), ('validation', 'validation_seconds')]:
            start, stop = capture[key]
            data_config[split].update(start_seconds=start, stop_seconds=stop)
    train_ds = init_dataset(data_config, Split.TRAIN)
    val_ds = init_dataset(data_config, Split.VALIDATION)
    for ds in (train_ds, val_ds):
        ds.handshake(model.net)
        model.net.handshake(ds)
    model.net.sample_rate = train_ds.sample_rate
    config = {"arguments": {k: str(v) if isinstance(v, Path) else v for k, v in vars(args).items()}, "data": data_config, "model": model_config,
              "nam_commit": subprocess.check_output(
                  ["git", "-C", str(args.nam_source or root / "third_party/neural-amp-modeler"),
                   "rev-parse", "HEAD"], text=True).strip(),
              "torch_version": torch.__version__, "accelerator": "cpu",
              "interpretation": "Delay is an experimental dataset shift, not measured physical latency.",
              "capture": capture,
              "holdout": "Manifest holdout excluded from training and validation." if capture else "Take 4 excluded. Validation is a separate region of take 2 only."}
    (out / "config.json").write_text(json.dumps(config, indent=2) + "\n")
    checkpoint = pl.callbacks.ModelCheckpoint(dirpath=out / "checkpoints",
                                              monitor="val_loss", save_top_k=1,
                                              filename="best-{epoch:02d}")
    trainer = pl.Trainer(accelerator="cpu", devices=1, max_epochs=args.epochs,
                         limit_train_batches=args.batches or 1.0,
                         logger=pl.loggers.CSVLogger(str(out), name="metrics"),
                         callbacks=[checkpoint, Progress()], enable_progress_bar=False,
                         num_sanity_val_steps=0, log_every_n_steps=10,
                         gradient_clip_val=1.0, default_root_dir=out)
    started = time.monotonic()
    print(json.dumps({"event": "training_started", "run": args.run,
                      "cpu_threads": args.threads, "delay_samples": args.delay,
                      "receptive_field": model.net.receptive_field}), flush=True)
    trainer.fit(model, DataLoader(train_ds, batch_size=8, shuffle=True, num_workers=0),
                DataLoader(val_ds, batch_size=8, shuffle=False, num_workers=0))
    model = LightningModule.load_from_checkpoint(
        checkpoint.best_model_path, **LightningModule.parse_config(model_config))
    model.cpu().eval()
    model.net.sample_rate = train_ds.sample_rate
    # Accumulate energy globally: averaging per-batch ESR can bias quiet passages.
    error_energy = target_energy = prediction_energy = 0.0
    samples = 0
    with torch.inference_mode():
        for x, y in DataLoader(val_ds, batch_size=8, shuffle=False):
            pred = model(x, pad_start=False)
            if not torch.isfinite(pred).all():
                raise RuntimeError("Non-finite model output; refusing export")
            error_energy += float(torch.sum((pred.double() - y.double()) ** 2))
            target_energy += float(torch.sum(y.double() ** 2))
            prediction_energy += float(torch.sum(pred.double() ** 2))
            samples += y.numel()
    model.net.export(out, basename="monolith-experimental")
    result = {"status": "experimental_baseline_completed", "seconds": time.monotonic() - started,
              "global_validation_esr": error_energy / target_energy,
              "validation_samples": samples,
              "target_rms": float(np.sqrt(target_energy / samples)),
              "prediction_rms": float(np.sqrt(prediction_energy / samples)),
              "best_checkpoint": checkpoint.best_model_path,
              "take_4_evaluated": False, "release_ready": False}
    (out / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result), flush=True)


if __name__ == "__main__":
    main()
