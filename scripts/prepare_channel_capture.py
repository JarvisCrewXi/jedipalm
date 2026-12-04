"""Validate a simultaneous dry/wet recording and prepare an isolated training set.

Never normalizes, resamples, aligns, trims or overwrites original recordings.
Alignment must be reviewed before training. No amp model is trained by this step.
"""
import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
import soundfile as sf


def read_mono(path, channel):
    data, rate = sf.read(path, dtype='float64', always_2d=True)
    if not np.isfinite(data).all():
        raise ValueError(f'{path.name}: non-finite audio')
    if channel is not None:
        if not 1 <= channel <= data.shape[1]:
            raise ValueError(f'{path.name}: requested channel does not exist')
        mono = data[:, channel - 1]
    elif data.shape[1] == 1:
        mono = data[:, 0]
    elif data.shape[1] == 2 and np.max(np.abs(data[:, 0] - data[:, 1])) < 1e-7:
        mono = data[:, 0]
    else:
        raise ValueError(f'{path.name}: specify --dry-channel/--wet-channel for stereo; never blindly sum channels')
    peak = float(np.max(np.abs(mono)))
    rms = float(np.sqrt(np.mean(mono * mono)))
    if peak >= .999:
        raise ValueError(f'{path.name}: samples reach the recording ceiling; check for interface/export clipping')
    if rms < 1e-6:
        raise ValueError(f'{path.name}: selected channel is silent')
    return mono, rate, {'peak': peak, 'rms': rms, 'selected_channel': channel or 1,
                        'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--dry', type=Path, required=True)
    p.add_argument('--wet', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--amp-channel', type=float, choices=[1, 1.5, 2, 3], required=True)
    p.add_argument('--performance-end-seconds', type=float, help='End of useful performance for split selection; WAV copies remain full length')
    p.add_argument('--dry-channel', type=int)
    p.add_argument('--wet-channel', type=int)
    p.add_argument('--cabinet-included', choices=['yes', 'no', 'unknown'], default='unknown')
    args = p.parse_args()
    if args.out.exists():
        p.error('Output folder already exists; choose a new capture name')
    if args.dry.resolve() == args.wet.resolve():
        p.error('Dry and wet must be separate exports')
    try:
        dry, rate, dry_info = read_mono(args.dry, args.dry_channel)
        wet, wet_rate, wet_info = read_mono(args.wet, args.wet_channel)
        if rate != wet_rate or len(dry) != len(wet):
            raise ValueError('Export both tracks with the same sample rate and exact start/end points')
        if rate not in (44100, 48000, 88200, 96000):
            raise ValueError('Use 44.1, 48, 88.2 or 96 kHz WAV')
        duration = len(dry) / rate
        if duration < 60:
            raise ValueError('Record at least 60 seconds; 3–5 minutes with varied playing is preferable')
    except (ValueError, RuntimeError) as exc:
        p.error(str(exc))
    end = args.performance_end_seconds or duration
    if not 60 <= end <= duration:
        p.error('Performance end must be between 60 seconds and the recording duration')
    splits = {'train_seconds': [1, round(end * .70, 3)],
              'validation_seconds': [round(end * .70 + 2, 3), round(end * .85, 3)],
              'holdout_seconds': [round(end * .85 + 2, 3), round(end - 1, 3)]}
    split_rms = {}
    for name, (start, stop) in splits.items():
        levels = [float(np.sqrt(np.mean(audio[round(start*rate):round(stop*rate)]**2))) for audio in (dry, wet)]
        if min(levels) < 1e-6:
            p.error(f'{name} is silent; use --performance-end-seconds to exclude export padding')
        split_rms[name] = {'dry': levels[0], 'wet': levels[1]}
    args.out.mkdir(parents=True, exist_ok=False)
    # Float WAV preserves the original PCM samples without another quantization.
    sf.write(args.out / 'dry.wav', dry, rate, subtype='FLOAT')
    sf.write(args.out / 'wet.wav', wet, rate, subtype='FLOAT')
    manifest = {
        'amp_channel': args.amp_channel, 'sample_rate': rate, 'samples': len(dry),
        'seconds': duration, 'cabinet_included': args.cabinet_included,
        'dry_source': str(args.dry.resolve()), 'wet_source': str(args.wet.resolve()),
        'dry': dry_info, 'wet': wet_info,
        'alignment_reviewed': False, 'normalized': False, 'resampled': False,
        **splits, 'split_rms': split_rms, 'performance_end_seconds': end,
        'release_ready': False,
        'note': 'Same performance must be confirmed by the recorder. Frame counts do not prove sample alignment. Holdout must not inform training or model selection.'}
    (args.out / 'capture.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(json.dumps(manifest, indent=2))


if __name__ == '__main__':
    main()
