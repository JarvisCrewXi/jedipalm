# Built in from 3.1.0: NAM A2 captures, two sizes

From 3.1.0 Monolith's captured channels (CH1 Clean, CH1.5 Blues, CH3 Metal) run NAM A2
models trained on the same recordings, splits and offsets as 3.0's, without A2's -18 dBFS
normalisation so the channel trims still apply. The editor's Mode switch picks the size,
machine-wide (`native/EngineMode.h`), never per preset or session:

- **Quality** (default): the 8-channel `*-full.nam`. More accurate than 3.0 on every
  channel on held-out audio (ESR CH1 -33.5 dB, CH1.5 -34.7 dB, CH3 -28.6 dB; 3.0 was
  -27.6, -27.7 and -19.0), and fixes 3.0 CH1's missing 4-8 kHz.
- **CPU Efficiency**: the 3-channel `*-lite.nam`, about a quarter less CPU for the whole
  amp, a very similar sound with a little less top-end detail.

Latency is the same in both. CH2 is the modelled amp and has no capture. Training and the
comparison with 3.0: `scripts/train_capture_a2.py` and `scripts/compare_a2.py`. The 3.0 captures below stay here for reference and are no
longer built in.

| Model | SHA-256 |
|---|---|
| `a2/ch1-full.nam` | `9edc5b4057a4e812022cc9141310e5430cfa6154384ebf1f979cfd812def2e4a` |
| `a2/ch1-lite.nam` | `1681151339fc49087231712df0e5adb2a41da8877190399b6923e00ee58dd66b` |
| `a2/ch15-full.nam` | `6415edc347502cd0866de398d27193369e8ffa93f1369e8bc8f821767f6b22bf` |
| `a2/ch15-lite.nam` | `d78533793db4bf2fb8ff97a9756683fe68262cd6a69b4b0ad129f292dfd1932c` |
| `a2/ch3-full.nam` | `237b671bc7cfa27933476b3d15ce7428db030292615ff058c3e2a87356af1557` |
| `a2/ch3-lite.nam` | `cbe4a8432cc5ff6084cc0efb745468870e83819a123241741437eccbe8def80f` |

# Embedded CH3 v1

`ch3-take1-v1.nam` is an immutable, locally trained WaveNet candidate from the
owner's simultaneous dry/high-gain CH3 recording of their own amp.
No cabinet simulation, microphone, or normalization (user confirmation).

SHA-256: 8f4c75578f1ef19bea50a0c46a81afa22e22ab632bfa74ae92ff010f3801f7ca
Model sample rate: 48000 Hz. Stereo uses two independent mono instances.

The model is compiled into local AU/VST3/standalone binaries. The runtime never
opens the source sample folder or model path during playback or state recall.
Do not replace these weights in-place in future versions: retain this identity
for existing sessions, and add a new model identity if the capture changes.

This is a local test candidate pending user listening approval. No accuracy
percentage or exact adjustable-hardware-knob model is claimed. Drive changes
input level into a capture of one fixed hardware setting; additional controls
shape the capture. The source recording itself is not redistributed.
