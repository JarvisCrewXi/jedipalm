# JediPalm Aftermath 0.3.10

A native guitar finishing rack for **Lifeblood → Monolith → Aftermath**, with its own AU, VST3 and standalone identity. This is the first local testing build, not a publicly released or Apple-notarized distribution.

## Use in Logic

Insert **Audio Units → JediPalm → Aftermath** after Monolith, or on a stereo guitar bus. Start with **First Light**. Save and reopen Logic if the new Audio Unit has not appeared yet. The standalone processes its own input; it does not host Lifeblood or Monolith.

## Rack

- **Sculpt:** starts with five active bands; add or remove bands up to ten. Every band supports Bell, Low Shelf, High Shelf, Low Cut, High Cut, Notch, Envelope Low Cut and Envelope High Cut. Cuts use 12/24/36/48 dB-per-octave Butterworth cascades. Frequency spans 20 Hz–20 kHz; bell/shelf gain is ±18 dB. Q spans 0.2–10 (shelf slope internally caps at 1; cut Q is fixed by the Butterworth alignment).
  - **OPEN EQ**, next to **DYNAMIC**, opens the full editor. Drag coloured nodes, Shift-drag for fine changes, scroll for Q, double-click empty space to add a band, right-click for shapes, or type exact values into the controls. Ten numbered selectors keep all slots accessible. Remove disables a slot; Add reuses a disabled slot.
  - Bell/shelf dynamic gain moves from zero toward the selected gain over the 12 dB above the detector threshold. Notch and cut dynamic modes interpolate between dry and filtered audio. Envelope-cut shapes always follow the envelope. Threshold, attack (1–200 ms) and release (20–1500 ms) are per band. These are band-limited, stereo-linked detectors, not spectral dynamics or an external sidechain.
  - An 8192-point Hann analyzer shows actual input and post-EQ energy with stereo-power summation, temporal smoothing and interpolated fractional-octave display smoothing. Grey is input; teal is EQ output; white is the target response and teal the instantaneous dynamic response. Coloured shading between spectra shows measured attenuation, attributed visually to the strongest local cut. Overlapping filters and transient/phase differences mean this is not an isolated measurement of each band's removed energy. Freeze affects graphics only.
  - The graph and DSP share complex filter coefficients, including the dry/wet response of dynamic cuts. The engine remains minimum-phase and oversampled; there is no linear-phase mode, spectral processing, EQ matching or claim of feature/quality parity with FabFilter. Existing 0.1 sessions retain their original five bells and automation indices.

- **Glue:** linked stereo RMS compression, 6 dB soft knee, threshold, ratio, attack, release, parallel mix and manual makeup. Separate input/output meters and gain-reduction display.
- **Density:** oversampled harmonic coloration with Body, Bite, Tone and Mix. Silk, Iron and Edge vary saturation, asymmetry and upper-band character. The display shows the actual post-Density spectrum.
- **Destruction:** parallel octave undertone and low-band grind, plus independent current-note Grit and overall Mix. See the audition details below. Scope and correlation show the output signal.
- **Finish:** a slow leveler with a maximum ±4 dB correction, drive and ceiling. The stereo-linked limiter has 2 ms lookahead and operates at 4× sample rate. A conservative 1.25 dB internal allowance protects against reconstruction overshoot; the ceiling is an upper limit, not a promise to peak exactly at the number selected. Automatic release adapts between 60 and 240 ms; switched off, release is 100 ms.

In the Complete Chain (3.5.0) the leveler gives way to the Chain's AUTO LEVEL: one held gain at the same point, before the limiter, glided to a level learned once for each set of settings and never riding the notes (`Engine::Held`; see the Chain README). The standalone Aftermath plugin keeps the leveler as it was.

**Level Match** slowly compares input and processed RMS. A processed signal quieter than the input is lifted up to 12 dB before the limiter; one louder is brought down up to 12 dB after it, measured on what the limiter let through, so the limiting you are comparing stays in and the ceiling still holds (until 3.3 both went before the limiter, which undid DRIVE and hid the limiting). It is for comparisons, not loudness normalization. The leveler fades its correction out below the signal floor instead of lifting silence.

Short-term LUFS uses a three-second rolling K-weighted stereo/mono energy window. True peak is measured from the actual output with separate 4× interpolation. This is not an integrated-loudness or broadcast-compliance meter. Silence reads minus infinity. Preset and session state include all processing controls.

## Presets

Six starting points: First Light, Iron Covenant, Deep Horizon, Lead Ascendant, Velvet Steel, Destruction. Save and Import use `.aftermath` snapshots. Saved/imported presets appear under **User presets** and are kept in `~/Music/JediPalm/Aftermath/Presets`.

## Artwork and operation

The rack is V3 hardware: the brushed, anodised faceplates of the Revenant and Lifeblood V3 boards, drawn from the shared parts library (`native/ui/v3/parts.js`) by `art/v3/board.html`. Each unit has its own finish (Sculpt jade, Glue graphite, Density emerald, Destruction oxblood, Impact midnight, Finish carbon) under a titanium header. The page mirrors `AftermathEditor::point`, so each faceplate frames its live screen, seats its knobs in wells and prints their legends where the controls are: move a control and move it on the board too. A unit's lamp lights while it is engaged, and the strip across the header while the rack is not bypassed. `python3 art/v3/build.py assets` renders `assets/v3/plate.jpg`, the lamp sheet `assets/v3/lit.png` and `Layout.h`; `preview` renders the whole rack lit for review, and `aftermath_check --snapshot <png>` renders the standalone editor.

The stationary knob bodies are a Blender render (`assets/knobbody.png`) of Lifeblood's shared premium hardware. Each knob uses one marker-free body image with fixed lighting and opacity; only its native index and light arc move. Recessed black light tracks and bright enamel-style pointers make the rotary positions clear. The LCD keys use raised metal edges and inset state lamps; Glue readouts sit beneath their knobs. No Blender process or live 3D rendering is needed while using the plugin.

All audio work uses prepared buffers and filters. Host bypass is delayed to match reported latency; each unit's switch fades. Blocks larger than the preparation size are processed in chunks. UI analysis uses a bounded audio-to-editor queue; overflow drops graphics, not audio.

## Build and validation

CMake targets: `Aftermath_AU`, `Aftermath_VST3`, `Aftermath_Standalone`, `aftermath_check`, `aftermath_bundle_check`. Build output: `build/native/native/aftermath/`.

`aftermath_check` exercises DSP responses, dynamic-band thresholds, parallel compression, harmonic characters, mono sum, leveler range, an independent 8× windowed-sinc peak measurement, sample rates/block partitions, state recall, layout support, UI hit testing and callback allocations. `aftermath_bundle_check` loads the actual packaged plugin without linking its processor into the host. Logs are in the root `output/aftermath-*.log` files.

Metering references: [ITU-R BS.1770](https://www.itu.int/rec/R-REC-BS.1770-5-202311-I/en), [JUCE oversampling](https://docs.juce.com/master/classjuce_1_1dsp_1_1Oversampling.html). The project uses its existing JUCE checkout and license obligations. No new external DSP library or third-party hardware model has been introduced.

## Local validation result

The installed AU passed Apple's `auval`, including parameter scheduling. The installed VST3 passed independent loading, factory presets, state recall, audio, limiting and editor creation at 44.1/48/96 kHz. DSP checks also covered 192 kHz, variable block sizes, stereo layouts and zero C++ audio-callback allocations. At 48 kHz the reported delay is 157 samples (about 3.27 ms).

For a requested +6 dB EQ boost at 1 kHz, the measured change was +5.99988 dB. The leveler lifted a quiet sustained test tone by +3.99 dB at its maximum setting. Independent 8x reconstruction checks stayed below the -1 dBTP ceiling across the tested tones and abrupt broadband bursts. These are measured test cases, not a claim of third-party mastering certification.

Evidence and exact local paths: `output/aftermath-local-install.json` in the project root. Actual plugin screenshots: `output/aftermath-plugin.png` and `output/aftermath-plugin-eq.png`.

## Destruction audition (September 19, 2026)

Destruction replaces Dimension in new sessions. Strength blends a mono-centered
parallel layer; Weight adds a filtered octave-down divider; Grind adds low-band
saturation. Best for low single-note riffs and palm-muted chugs. It is a texture
effect, not a polyphonic octave shifter. Dense chords can produce rough tracking.
The dry signal is not delayed by this stage. Existing 4x oversampling, Finish
limiter and total reported latency are unchanged. Strength defaults to zero;
the new Destruction factory preset starts at 35% Strength / 65% Weight / 55% Grind.

The earlier 0.3.9 audition retained a Dimension mode for older sessions. The
0.3.10 audition below supersedes that behavior: Destruction is always the fourth
section, with old parameter IDs retained for host compatibility.

Monolith and Lifeblood share the reverb send update: wet amplitude is multiplied
by 1.5 (+3.52 dB), keeping zero exactly dry, the existing decay times, ducking and
dry attack. Consequently saved presets with nonzero reverb sound wetter in this
audition. Public builds have not been replaced.

## Destruction / Grit Mac audition (0.3.10)

Destruction is now the only fourth-section view and processing path. Width, balance and old mode IDs remain reserved for host compatibility but do not switch the rack back to Dimension. Old width sessions open with neutral Destruction settings; this deliberately retires their widening in this new version. Previous released binaries remain available unchanged.

The existing Destruction DSP and gain are unchanged: Strength, Weight and Grind retain their earlier sound. **Grit** is an independent, slowly recovering saturation layer on the current low/mid notes (45–700 Hz), with 25 ms envelope attack and 220 ms recovery, envelope-based gain compensation and a rounded upper edge. It has no octave generation and works with Strength at zero. **Mix** controls the complete added layer. Grit defaults to zero and Mix to 100%, preserving the prior Destruction sound when upgrading an existing Destruction state.

Grit and the original octave voice operate inside the rack's existing 4x processing. No added lookahead, buffering or reported latency. Complete Chain routes Monolith (including transpose) into Revenant, then Aftermath; Destruction follows the audio reaching Aftermath, not an unprocessed guitar sidechain. No Windows build or publication is part of this audition.

## IMPACT (local Mac audition)

The sixth rack is inserted after Destruction and before Finish. Punch and Sustain
are bipolar: zero is neutral, negative softens/tightens and positive adds attack
or lifts existing decay. Focus blends low-body and pick-sensitive detection;
Mix is the parallel blend. Stereo-linked causal envelopes add no samples of
latency and do not generate sub-octaves, reverb, or a new tail after silence.
Existing parameter indices are preserved; new controls and impactOn append to
the host list. Older presets restore neutral Punch/Sustain. The original five
unit indices remain stable, with Impact stored as unit 5 but processed before 4.

Starting point for tight heavy rhythm: Punch +45, Sustain -50, Focus 30, Mix 70.
For a longer bloom try Sustain +50. Audition at matched perceived loudness and
watch Finish reduction: a driven final limiter can flatten added attack.
`aftermath_check --impact-audition INPUT.wav OUTPUT_DIRECTORY` exports original,
tight and bloom comparisons with identical headroom (no per-file normalization).
