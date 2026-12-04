"""Evaluate a frozen CH2/CH3 candidate without fitting or automatic alignment.

Validation is for model selection. Use holdout only after selecting a candidate.
Output WAVs are labelled experimental. No plugin or installed preset is changed.
"""
import argparse
import json
import os
from pathlib import Path
os.environ.setdefault('MPLBACKEND', 'Agg')
import numpy as np
import soundfile as sf
import torch
from nam.models import init_from_nam


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', required=True)
    parser.add_argument('--split', choices=['validation', 'holdout'], default='validation')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    folder = root / 'models/local' / args.run
    config = json.loads((folder / 'config.json').read_text())
    capture = config['capture']
    if not capture or capture.get('synthetic_test_only'):
        parser.error('Use a real, prepared channel capture')
    if args.out.exists():
        parser.error('Choose a fresh output folder')
    dry, rate = sf.read(config['data']['common']['x_path'], dtype='float32')
    wet, wet_rate = sf.read(config['data']['common']['y_path'], dtype='float32')
    assert rate == wet_rate == capture['sample_rate'] and len(dry) == len(wet)
    start, stop = [round(t * rate) for t in capture[args.split + '_seconds']]
    delay = config['arguments']['delay']
    # Exactly reproduce training's pairing convention: target time = input time
    # + delay. A negative shift adds delay to playback; never hide it in metrics.
    assert start + delay >= 0 and stop + delay <= len(wet)
    net = init_from_nam(json.loads((folder / 'monolith-experimental.nam').read_text())).cpu().eval()
    torch.set_num_threads(8)
    prediction = np.empty(stop - start, dtype=np.float32)
    history = net.receptive_field - 1
    with torch.inference_mode():
        for at in range(start, stop, rate):
            end = min(stop, at + rate)
            context = max(0, at - history)
            generated = net(torch.from_numpy(dry[context:end].copy()), pad_start=True).numpy()
            prediction[at-start:end-start] = generated[at-context:]
    target = wet[start+delay:stop+delay]
    assert np.isfinite(prediction).all()
    residual = prediction.astype(np.float64) - target.astype(np.float64)
    target_energy = float(np.sum(target.astype(np.float64)**2))
    assert target_energy > 1e-12
    report = {'run': args.run, 'split': args.split, 'amp_channel': capture['amp_channel'],
              'start_seconds': start/rate, 'stop_seconds': stop/rate,
              'dataset_delay_samples': delay,
              'global_esr': float(np.sum(residual**2)/target_energy),
              'target_rms': float(np.sqrt(np.mean(target.astype(np.float64)**2))),
              'prediction_rms': float(np.sqrt(np.mean(prediction.astype(np.float64)**2))),
              'prediction_peak_dbfs': float(20*np.log10(max(np.max(np.abs(prediction)), 1e-20))),
              'model_receptive_field': net.receptive_field,
              'normalization_for_metrics': False, 'alignment_fitted_on_evaluation': False,
              'cabinet_included': capture.get('cabinet_included', 'unknown'),
              'source_normalization': capture.get('source_normalization', 'unknown'),
              'release_ready': False,
              'interpretation': 'Unseen region of the same recorded performance; not an independent player/take or proof of perceptual quality.'}
    args.out.mkdir(parents=True, exist_ok=False)
    sf.write(args.out/'model-experimental.wav', prediction, rate, subtype='FLOAT')
    sf.write(args.out/'hardware-reference.wav', target, rate, subtype='FLOAT')
    sf.write(args.out/'dry-reference.wav', dry[start:stop], rate, subtype='FLOAT')
    # Same excerpt, separate RMS compensation, with shared peak-safe attenuation.
    # Listening only: measured error above always uses untouched model output.
    n = min(len(target), 20*rate)
    gain = report['target_rms'] / max(report['prediction_rms'], 1e-12)
    safety = min(1.0, .8/max(float(np.max(abs(target[:n]))), float(np.max(abs(prediction[:n]*gain))), 1e-12))
    sf.write(args.out/'listen-hardware.wav', target[:n]*safety, rate, subtype='PCM_24')
    sf.write(args.out/'listen-model.wav', prediction[:n]*gain*safety, rate, subtype='PCM_24')
    report['listening_only_model_gain_db'] = float(20*np.log10(gain))
    report['listening_common_attenuation_db'] = float(20*np.log10(safety))
    (args.out/'evaluation.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(report, indent=2), flush=True)


if __name__ == '__main__':
    main()
