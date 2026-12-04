# JediPalm Lifeblood 0.1.1

Independent AU, VST3, and standalone guitar preamp/effects companion. Monolith's
engine, gate, presets, identity, and installed bundles are not changed.

## Try it in Logic

Save and restart Logic, then choose **Audio Units > JediPalm > Lifeblood**.
For the first test, insert Lifeblood immediately before Monolith and choose
**DI Foundation**. Start with Input and Output at 0 dB. Raise Sustain gradually,
then adjust Compression to soften the pick. Makeup compensates lost level;
Parallel blends the dynamics with the original input.

For a clean sound, try **Clean Bloom** on the DI track. Lifeblood provides a
clean preamp character, not a captured clean power amp or cabinet. If you use
Monolith after it, Monolith's selected amp and cabinet still determine the tone.

Compression/sustain usually work well before distortion. Delay/reverb before
high gain also get distorted; for clear tails, use a second Lifeblood instance
**after** Monolith with the **After Monolith** preset. These are two ordinary
instances in the DAW chain, not internal routing around another plugin.

Standalone: open `/Applications/Lifeblood.app`, select Volt 2 as input/output,
enable the guitar's physical input and both monitor outputs, then unmute audio
input. Disable Volt direct monitoring to hear the processed signal. Standalone
Lifeblood does not host Monolith; combine the two in Logic or another DAW.

## Controls

- Preamp: global Input, 4x-oversampled Warmth, Body (220 Hz region), Air
  (2.7 kHz and up). The Preamp switch controls Warmth/Body/Air and the new EQ; Input is global.
- Three-band EQ: Bass shelf at 120 Hz, broad Mid at 850 Hz, Treble shelf at
  4.2 kHz; each cuts/boosts up to 12 dB. Flat at 0 dB. The curve previews this
  EQ section. Existing presets reopen flat, preserving their previous tone.
- Master level and IN/OUT meters live above the pedalboard.
- Dynamics: soft-knee Compression, independent upward Sustain, Attack, Release,
  Parallel blend, manual Makeup and Tail floor. Both dynamics lanes share the
  stereo detector. No lookahead or automatic makeup gain.
- Sustain adds up to 18 dB to quieter note decay. Lift fades in over 220 ms and
  retreats in 8 ms when a fresh attack arrives. Tail floor fades lift away over
  a 16 dB range; it never mutes the dry note. This cannot recreate a note after
  the string stops vibrating, recover missing recorded audio, or reproduce
  acoustic feedback between a physical speaker and guitar.
- Echo: 40–1000 ms, feedback capped at 75%, filtered repeats, Warm echo and Clear
  delay voicings. Time changes glide rather than jump. The clock is milliseconds,
  not tempo-synchronized in this first version.
- Space: original Room/Plate/Church FDN reverb shared from Monolith, plus a
  separate ducking control shared by echo/reverb. Dry signal stays present.
- Peak guard: linked instantaneous gain reduction above 0.98 sample peak, held
  10 ms then recovering over 80 ms. The hold (3.3) keeps a held note's gain
  still: without it the gain twitched on every cycle's sampled peak, and a
  steady tone pushed 6 dB over came out with harmonics at -31 dB (now -61). This is not a true-peak mastering limiter. Reduce Output if
  you don't want the guard changing strong peaks.
- Save/Load: `.lifeblood` snapshots, independent from `.monolith` presets.

Signal order: Input -> parallel compression/sustain -> oversampled preamp/tone -> three-band EQ
-> echo -> reverb -> ambience ducking -> Output/Peak guard. All switches fade;
bypass is delayed to match reported processing latency (6 samples). Blocks
larger than the prepared maximum are processed in preallocated chunks.

## Starting points

DI Foundation: dry conditioning before Monolith.
Clean Bloom: moderate sustain and a small room.
Long String: stronger sustain with quiet echo and plate.
Tape Halo: warmer repeats and plate ambience.
After Monolith: dynamics/preamp bypassed, ducked echoes and church reverb.

## Build and verification

Build targets: Lifeblood_AU, Lifeblood_VST3, Lifeblood_Standalone, lifeblood_check.
The native output is under `build/native/native/lifeblood/`.
`lifeblood_audio_state` checks measurable tail lift, peak compression, rejection
of sub-floor sustain lift, decaying delay feedback, all three reverb tails,
peak guard, bypass latency, block-size invariance, sample rates 44.1–192 kHz,
mono/stereo layouts, preset/state recall and zero C++ allocations in callbacks.
Evidence: `output/tests-lifeblood-v011.log`. The initial decaying-sine test at
maximum sustain measured about 12.5 dB more tail energy between 2–3 seconds;
that is a synthetic test, not a universal gain or sustain-time promise.

The checked-in JUCE dependency and existing project license still apply.
No new third-party DSP dependencies or amp captures are introduced. Apple
signing/notarization remains a separate distribution task.

## Design references

- Compression theory: https://www.uaudio.com/blogs/ua/audio-compression-basics
- Typical effects placement: https://articles.boss.info/the-ultimate-guide-to-guitar-effects-pedal-order-and-signal-chain/
- Reverb design: ../../docs/REVERB.md

These inform the workflow; the compressor and echo are original implementations,
not advertised emulations of a named hardware pedal.

## 0.2.0 — Rendered five-pedal interface

The native AU, VST3 and standalone use the approved Blender assemblies as cached
orthographic artwork. No 3D rendering, video decoding or image-frame rotation runs
while playing. Knobs, footswitches, mode strips and LCDs are live native controls.
Resize the window to suit your display. The EQ has a large editing view.

- Preamp: Input, Warmth, Body, Air; live before/after envelope LCD.
- Dynamics: Compression, Sustain, Attack, Release, Parallel, Makeup. Input and
  output meters show stereo-maximum sample peaks in dBFS, with peak hold. The
  centre GR meter shows wet compressor attenuation in dB, before makeup, sustain
  and parallel blending. Amber GR grows downward; it is not the difference
  between the input and output meters. Click the meter area to clear OVER dots.
- EQ: low shelf, three bells, high shelf. Five draggable frequency/gain points;
  selected-band Frequency, Gain and Q/shelf slope controls. Wheel over the graph
  adjusts Q/slope. Shift-drag is fine adjustment; double-click resets a band.
  Arrow keys adjust the selected band's frequency/gain. Double-click knob values
  for numeric entry. EQ has its own footswitch.
- Echo: Time, Repeats, Echo amount, Tone, Warm/Clear. The bottom LCD shows measured
  wet repeat levels across five seconds, with markers spaced by the delay time.
- Space: Reverb, Ducking, Room/Plate/Church. Its LCD shows measured wet decay.
- Setup: master output, sustain floor and peak guard. There is no noise gate.

The EQ spectrum shows the actual signal immediately before and after the five
filters. Grey is input, teal is output, amber shades removed energy. Both use the
same fixed 0 to -90 dBFS per-bin scale; the separate response curve uses gain in dB.
Analysis uses a 2048-point Hann FFT and mean stereo power (opposite-polarity
channels do not cancel visually). It is an analyzer, not a true-peak/LUFS meter.
The displays stop refreshing signal history when audio stops and decay to silence.
Visual data uses a bounded single-producer/single-consumer buffer; if the editor
falls behind, display samples are dropped without interrupting audio.

Existing parameter IDs and the first 29 host parameter positions are retained.
The original Bass/Mid/Treble gains become bands 1/3/5, with their original default
frequencies and shapes. Two new bell gains, five frequencies, five Q/slope values
and EQ bypass are appended. Old snapshots reset missing controls to defaults and
inherit the previous preamp bypass for EQ, preserving their saved tone. In new
sessions Preamp and EQ bypass independently. Old automation of Preamp bypass now
only bypasses Preamp; automate the EQ footswitch as well if both should follow.

Actual internal order, preserving the previous audio character:
Input → Dynamics → Preamp colour → EQ → Echo → Space → Output / Peak guard.
Latency remains 6 samples; bypass is latency-aligned. Tail reporting remains 30s.

Artwork source: `art/build_pedals.py`; native export: `art/export_interface.py`.
OFL-licensed Anton/Oxanium fonts are embedded; notices are included in installed
bundle resources. This local release does not change Monolith or public downloads.

## 0.2.1 — Angled photographic controls

The pedal pictures are Cycles renders at 25 degrees off vertical, viewed from the
footswitch end to match the supplied angle reference. Metal switches remain part
of the photograph. The five enclosures retain their actual edges and shadows.
All controls and screens use matching projected coordinates; Engage is printed
inside the front face with clearance from the lower edge.

Knobs use 64 separately rendered rotation poses of the real Blender assemblies,
including machined rims and pointers, under invariant lighting. Adjacent poses
blend smoothly. Two embedded atlases cover regular and large controls. The
recessed knob LEDs remain signal-independent parameter indicators, while the
live LCDs retain their existing audio analysis. No 3D renderer runs in the plugin.
Source: `art/render_knob_atlas.py` and `art/export_interface.py`.

### 0.2.2 photographic material and typography revision

Static names, legends and Engage lettering are now actual Blender screen print
on the pedal face, lit and projected in the same render as the enclosure.
Editable readouts, selector labels and the embedded EQ use the matching camera
foreshortening. The expanded EQ remains a straight-on editing view.

The knobs are newly modelled one-piece graphite aluminium assemblies with
fine axial grip, a narrow polished shoulder, a shallow dished crown and an
inlaid enamel index. Five regular atlases and one large atlas are photographed
under the original pedal studio lights, preserving surrounding surfaces in
reflection rays. The frames therefore share the enclosure's lime/teal lighting.
Source: `art/premium_hardware.py`, `art/render_premium_atlases.py`.

## Lifeblood V3 — the looper board

One 1000 x 1194 board for the standalone and the Complete Chain alike: Tuner,
Preamp and Dynamics above, Equalizer and Looper below, and Click with its ON
key, Count in, Tempo, Loop length, and Output with its EXPORT key along the
bottom. The art is vector, built as
Revenant V3's is: `art/v3/board.html` rendered by `art/v3/build.py assets`,
which writes `assets/v3/` and `Layout.h` together, so every control sits on its
printed part. The old Blender renders and `PortraitPedals.h` no longer draw
Lifeblood (Monolith still embeds `assets/knob_0/2/4.png`).

**Echo and Space are retired.** Monolith has its reverb and Revenant its Delay
and Wraith, so the bottom row is now a looper. Their parameter IDs stay, marked
"(retired)" and inert, so automation slots and old sessions keep their places.
A Lifeblood preset or session that used them opens without them. In the
Complete Chain, a chain saved before the looper has them moved onto Revenant's
Delay and Wraith when it opens, at matching levels, unless Revenant already uses
that pedal, or is switched off with pedals engaged.

Factory presets: DI Foundation, Clean Bloom, Long String, Warm Push and Even
Loops (firmer compression, so one loud strum does not stand out every time a
loop comes round). Presets shape the tone, never the looper's tempo or levels.

### Looper

Four loops on one sample-accurate clock (`Looper.h`).

- **Loop 1 sets the clock.** Press REC / PLAY (or pad 1): the click counts in
  4 or 8 beats at TEMPO, the loop records exactly LOOP LENGTH bars, then turns
  into playback on the downbeat by itself.
- **LOOP LENGTH** is 1, 2, 4, 8 or 16 bars, or CUSTOM: its menu's CUSTOM lists
  every length from 1 to 16, and the window then shows the one chosen (7 BARS).
  It sets each new loop; loops already recorded keep theirs.
- **Loops 2 to 4 need no click.** Each starts on the next boundary of its own
  length, or of loop 1's when it is longer, records once round and stops as
  the loop comes back to its top, so every loop stays in bar. Pressed up to
  half a beat late, a loop still starts on the boundary just gone, taken from
  a short history of the input. One armed while another waits or records
  queues up behind it. (3.2 started each loop on the next bar line and
  recorded on round past the top; 3.3 went back to this.)
- **Stopping keeps the take.** STOP, or the loop's pad, while a loop records
  keeps what it has: those bars play, in place, and the rest of the loop is
  silent until something fills it. UNDO takes it back. Stopped less than a beat
  in, it is dropped.
  Custom lengths that do not divide each other (3 bars over 2) cross like a
  polyrhythm and meet again after their least common multiple.
- **The click** is never recorded, and at full CLICK it is twice 3.0's level
  (the downbeat peaks at -2.2 dBFS, the other beats at -6.1). ON, beside the
  knob, says when it plays. Until pressed it is AUTO: lit while there are no
  loops, so it counts in and plays through loop 1, then out once a loop plays,
  so later count-ins are silent. Pressed, it turns the click on (every beat
  while the clock runs, count-ins included) or off (never, not even a count-in).
  It goes back to AUTO when the last loop goes, and is not part of a preset or
  session.
- **EXPORT**, beside OUTPUT, saves what the loops play as a WAV: every loop not
  muted, at its LEVEL, from loop 1's first downbeat for as long as it takes
  them all to come round together (the least common multiple of their lengths,
  up to 128 bars, else the longest loop), so it loops seamlessly in a DAW.
  24-bit stereo at the session's rate, tagged with its tempo and beats (ACID),
  and turned down only if it would clip. It offers Documents/JediPalm/Loops.
  The screen says EXPORTED, and the key flashes, once it is saved.
- **Pads**: press an empty pad to record that loop; press it while it records
  to stop there and keep it; then to mute and unmute it. Hold it, or
  right-click, to clear it. LEVEL sets each loop, 100% as played.
- **REC / PLAY** records the next empty loop; stopped, it plays the loops again
  from the top. **STOP** stops; a loop recording keeps what it has, and one
  still waiting to record is dropped.
  **UNDO** removes the newest loop; **CLEAR** removes them all and frees the
  tempo.
- **TEMPO**: click in time to tap it, drag or scroll (Shift for fine steps),
  or right-click to type it, 40 to 240 BPM. A host's tempo takes over when it
  sends one. It locks while loops exist. It is Lifeblood's alone: Revenant
  keeps its own.
- **What you hear is what you played.** Input is recorded late by the device's
  round trip and the processing before the looper, and played early by the
  processing after it, so a note played on the click comes back on the beat.
  The standalone app reads its device's round trip; the Complete Chain also
  supplies the later stages' latency.
- **The seam is played, not cut.** Whatever still rings when a loop's last bar
  ends folds into its start, fading out over up to three seconds, and stops
  short of the next thing played.
- **PRE / POST** (Complete Chain): loops recorded at Lifeblood's output, so they
  play through Monolith, Revenant and Aftermath as you hear them, or at the very
  end of the chain (POST, the default). Set while there are no loops. Lifeblood
  alone has no amp and loops its own output; neither lamp lights.
- While loops exist the plugin reports an endless tail (an hour in AU), since
  they play without input. The looper keeps running with the board bypassed:
  loops are part of the performance, not the tone.
- The audio thread never allocates or frees. Commands arrive through a
  lock-free queue with their audio already allocated, and finished audio goes
  back to be freed on the message thread.

**Keys and page turners.** RIGHT, DOWN or PAGE DOWN is REC / PLAY; LEFT, UP or
PAGE UP is STOP; BACKSPACE is UNDO; 1 to 4 are the pads. SPACE is never the
looper's, in the standalone app or a DAW: in a DAW it stays the transport's, so
pressing play never starts or stops the loops. A key held
down acts once, never on the keyboard's repeat, and combinations with Command,
Control or Option are left alone. Most page-turner pedals send these keys. The
board takes the keyboard once when its window opens focused, and never from
another window. SETUP lists the keys.

### The rest of the board

- **Tuner**: a cents arc with a marker riding it, the note large beneath, and
  arrows for which way to turn. MUTE silences the board while it is on; THRU
  plays through. Reference 415 to 466 Hz.
- **Equalizer**: the five bands on its screen, over the live spectrum. BAND
  picks which band the three knobs turn; EXPAND opens the full-size editor.
- **SETUP**: sustain floor, peak guard, bypass (standalone), the audio device,
  and the keys. Escape closes it and the full-size equalizer.

### Verification

`lifeblood_looper` (`LooperCheck.cpp`): loops on the exact grid at any block
size, latency compensation, late presses, queueing, the seam, UNDO/CLEAR, the
click's AUTO / ON / OFF and level, a seven-bar CUSTOM loop, EXPORT's mix sample
for sample against what plays (and refused once its loops are freed), and a
real audio thread against a message thread sending random commands (no
allocation, finite output; clean under ASan/UBSan and TSan).
`lifeblood_audio_state` (`Check.cpp`): the looper and click through the
processor, bypassed and in the Chain; a CUSTOM three-bar loop exported while
another thread plays, read back as a WAV (length, format, ACID tempo, the note
in its place); the click's switch against presets and CLEAR; with a preview
path, LOOP LENGTH's menu, the editor's hit
targets at three sizes, every knob, footswitch and pad on its printed part, the
keys (a held key acting once, UNDO, Command-SPACE left to the host), and
previews of the board, looper, overlays and Chain tab.
