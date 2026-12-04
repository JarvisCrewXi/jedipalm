# Revenant V3

Continue here. Do not use historical root native copies or render output as source.

Six pedals, three over three: **Chorus, Flanger, Delay** on top, **Velvet,
Tremolo, Wraith** below. The sound meets them as a pedalboard's would, the
drive first: **Velvet → Chorus → Flanger → Delay → Tremolo → Wraith** (3.5.0;
before it Velvet came between Delay and Tremolo). In the Complete Chain each
pedal can sit anywhere around the amp (ROUTING): the engine runs any group of
its pedals as one pass (`Engine::begin/run/finish`), INPUT on at each group's
start and off at its end except the last, which gives OUTPUT, so the amp hears
the same level wherever they sit.

- Chorus (Vintage / Lush / Dimension), Flanger (Jet / Through Zero / Barber),
  Delay (Analog / Tape / Digital, tap tempo), Velvet distortion, Tremolo
  (Optical / Bias / Harmonic) and Wraith, a reverb with three rooms.
- Mono and stereo host layouts; mono-to-stereo supported when the host requests it.
- Fresh instances use Straight Through: no pedals enabled, unity input/output.
- Free rate or tempo sync for Tremolo and Delay, both a quarter note by default.
  States saved before 3.0.0 often carry the old eighth-note default with SYNC
  off; they open on the quarter note, while a division saved with SYNC on keeps
  its setting. Host BPM takes priority; otherwise the tempo tapped on Delay's TAP switch. Delay's
  sync follows BPM; Tremolo's also locks its pulse to the host's beat while
  the transport runs (since 3.3). Delay's line holds 3 s, a synced half note down to
  40 BPM; slower than that a synced time halves until it fits.
- Delay trails: switched off, Delay hears nothing new but its repeats ring out.
  While it is off its feedback is held to 80% at most, so a self-oscillating
  setting dies away. Bypassing the whole board still stops everything.
- Changing Chorus's voicing dips it to dry for 8 ms and back, so the switch
  never clicks.
- TAP: the first tap after a pause starts fresh, the second sets the tempo from
  that one interval, and every tap after averages the whole session, so the
  longer you tap the closer it gets. Tapping turns Delay's SYNC on.
- TEMPO, in the footer, is the same tempo set by hand: click in time to tap it,
  drag or scroll to move it (Shift for fine steps), or right-click to type it,
  40 to 260 BPM. Setting it turns Delay's SYNC on too. A host's tempo takes
  over when it sends one (the window then reads HOST). In the Complete Chain it
  stays Revenant's own: Lifeblood's loops never change it.
- Double-click a knob to reset; double-click its value to type. Save/load .jprev
  presets. Eleven factory presets; the last four feature Wraith.
- Analog/BBD and tape-inspired voicings, not a validated circuit emulation of a
  named commercial pedal.

## Wraith

A studio plate in the classic figure-eight form, last on the board so it washes
every pedal before it. Six input allpasses and four in the tank make the tail
dense within 40 ms, and a few cents of slow movement keep its modes from ringing;
nothing in it bends pitch audibly. Each mode is its own tank, so switching rooms
lets the old one ring out under the new one with no click or pitch glide.

- **MIX** is the reverb: how much of the selected room is added. Zero is no reverb at
  all, the centre is the room at its natural level (a little under the note),
  and full is 12 dB louder; the taper is square, so a quarter is a trace.
  Everything else shapes the room MIX sets, and each of them changes it
  audibly at any setting of the others, the shortest DECAY included.
- **DECAY** is the RT60, from a short room (0.3 s) to 10 seconds, within 10% in
  every room at 44.1, 48 and 96 kHz. It always fades; only FREEZE holds a tail.
- **BLOOM** sends each note to the room through two small, dense reverbs in a
  row (eight delays each, spreading a note over up to 2.4 s), so the reverb
  starts softly with the note, swells to a peak about a third of a second
  after the pick at full, and blooms into a bigger room that rings on seconds
  past what DECAY alone would give: at the shortest DECAY a chord's reverb
  goes on for about 3.5 s instead of 1.2. The note itself stays exactly as
  played. At zero the reverb starts with the note.
- **SHIMMER** is a halo an octave above the notes, with a trace of the octave
  below. Part of it is passed on at every crossing of the tank, so it gathers in
  the tail; the rest is a pad of the room's own sound, taken from the guitar's
  middle rather than its low strings and detuned 5 cents apart on each side, so
  it moves against the guitar's own harmonics like a choir instead of hiding in
  them, sustained by a hall of its own (2.5 to 6 s) so it rings on as an
  ambient pad even over a short room. It sits between about 300 Hz and 2.8 kHz:
  it never whistles in the highs (4-8 kHz does not rise) and never thickens a
  low tuning. The first third of the knob is a glow; at full it is a choir over
  the room, about 6 dB louder on a riff. Each shifter head starts from a seeded
  random point, so every pitch shimmers equally.
- **GLASS** goes from dark to bright: down, the reverb closes to 800 Hz at
  12 dB an octave with a little more body below 300 Hz; up, its highs lift up
  to 9 dB from 2 kHz and its lows thin out below 320 Hz. It also sets how
  quickly the highs fade from the tail. Turning it up changes the colour, not
  the loudness: above the centre the reverb's loudness is measured before and
  after the brightening (on a K-weighting-like curve, over 0.4 s) and held,
  so it stays put on whatever is playing. A distorted riff through a cabinet
  stays within half a dB of the centre in every room and at any DECAY. Until
  3.3 this was a fixed 4.8 dB trim, which left such a riff 3.5 dB quieter at
  the top.

On a distorted drop-D riff, each knob's full sweep changes what you hear (the
mean change in third-octave level over the riff) at least three times as much
as a 2.5 dB step of MIX, and BLOOM and SHIMMER up to ten times as much at the
shortest DECAY.

Every room has the warmth that was once its own knob, at what was its default: a
slightly asymmetric tube-style send that rounds off loud notes, a little more
low-mid body and a slightly darker tail, trimmed so it colours without getting
louder.

There is no pre-delay. The pick attack is never touched: at every MIX the dry
signal is exact, and with BLOOM at zero the reverb begins 1.3 ms (Plate), 1.9 ms
(Hall) or 2.7 ms (Cathedral) after the note and is within 3 dB of full level by
20 ms. A fixed 100 Hz low cut keeps the reverb out of the sub-bass a low tuning
lives in.

Three rooms on lamp buttons: **Plate** (dense, bright and close), **Hall** (a
larger room that builds a little before it decays) and **Cathedral** (slow to
build, dark and wide). **DUCK** pulls the tail back while you play. **FREEZE** is
a second footswitch that holds the tail without growth or leakage; presets never
load holding it. The tail trails off after the ENGAGE switch lifts, then the
engine sleeps once it is silent.

## Compatibility

Every 0.1.13 host parameter keeps its ID and index. Wraith's nine parameters are
appended with AU version hint 2, so AU hosts list them after everything an earlier
session knew. MIX and GLASS keep the IDs `wraithLevel` and `wraithTone`.
Wraith's test builds had a separate MIX (`wraithMix`), a LEVEL and a WARMTH: a
session that saved them opens with the one MIX giving the room it had (the old
pair folded into it), and DECAY at zero, which was no reverb then, opens on the
shortest room at that level. The tuner is retired: its switch, reference, display and mute IDs
remain readable and labelled "(retired)" but do nothing. Sessions from 0.1.13 open
with Wraith off and every other pedal as saved. The Tremolo/Velvet migrations of
earlier versions are unchanged.

## Interface

One 1000 x 1194 board in the standalone and in the Complete Chain tab, with the
shared section header (preset, Save, meters, then Bypass standalone or Setup in
Chain). Brushed aluminium enclosures under a clear coat, lit status bars at the
top and bottom of every pedal, metal footswitches with light-pipe rings, and two
screens: Delay's seven-segment readout (milliseconds, BPM, repeat bars)
and Wraith's particle display, which fades with the tail. With the board bypassed,
engaged pedals keep their lights at standby and both screens go dark.

The art is vector, not a 3D render. `art/v3/board.html` draws the board;
`art/v3/build.py` renders it with headless Chrome:

    python3 build.py preview     the engaged board, for review
    python3 build.py assets      assets/v3/plate.jpg, lit.png, thumb.png and Layout.h
    python3 build.py font        assets/v3/oxanium-semibold.ttf (needs fontTools)

The editor draws the plate, then the lit cells from the sheet for whatever is on,
then the live parts: knob pointers and value arcs, slide-switch thumbs, the
seven-segment digits (same polygons as the board) and Wraith's motes. `Layout.h`
is generated from the same page as the art, so controls and artwork cannot drift
apart. Never edit it by hand.

## Verification

`revenant_check`: dry/bypass, block sizes, sample rates, delay timing, feedback
stability, every Tremolo/Chorus/Flanger voicing, sync, Velvet, the retired tuner,
Wraith: the dry signal exact under the reverb in every room, MIX from silent
to four times, the shortest DECAY a short room, arrival without a swell, BLOOM's
swell, SHIMMER's halo without added highs, both heard over the shortest DECAY,
RT60 in every room at three rates, full DECAY always fading, trails to exact
silence, click-free room changes, FREEZE in every room and over a short room,
GLASS dark and bright without getting louder, duck, stereo from mono, extreme
settings and CPU per room.
`revenant_plugin_check [proof.png] [preset.jprev]`: bus layouts, preset recall,
the 0.1.13 parameter order, session migrations, controls attached and clickable at
three editor sizes, six footswitches in two rows, tempo readouts, TAP, lights and
screens dark when off or bypassed. With a path it writes the board at 1x and 2x,
the Chain tab, and the off/on/bypassed states.
`revenant_bundle_check /absolute/bundle`: independent AU/VST3 loader at 44.1/48/96
kHz. AU is registered only inside the test process, leaving user plugin folders
untouched.

## Velvet

A distortion pedal built the way the good analog ones are: two gain stages,
not one wall of digital gain. An op-amp stage whose gain rises above about
300 Hz and falls above about 6 kHz drives mismatched diodes in its feedback
loop (soft, still rising as it clips, one side first); a coupling cap and a
treble bleed feed a second stage into diodes to ground (a firmer knee). The
supply sags with what the first stage passes, so the second loses a little
gain and its bias shifts: a hard pick squashes and blooms, a light one cleans
up. The clipping runs 4x oversampled through allpass half-band filters (flat
to 20 kHz, -99 dB above 27.5 kHz), so aliasing is about -95 dB on a 330 Hz
note at full drive. No lookahead and no reported latency; switching and MIX
ease over 10 ms.

- DRIVE: +12 to +60 dB across the two stages. 20 is a light overdrive (soft and
  hard notes 12 dB apart), 40 a crunch (9 dB), 70 a full distortion (3 dB),
  100 a saturated wall.
- SCOOP (ID `velvetBody`, BODY before 3.5.0): mids around 600 Hz from +3 dB
  (mid-forward) to -10 dB (a deep metal scoop), with the lows and presence
  lifted as it goes and the level held, so it changes the shape, not the
  loudness.
- SMOOTH: a steep speaker-like roll-off from about 10 kHz down to 3.5 kHz.
- MIX: the pedal against the original signal; zero is exactly dry.
- Every knob's zero is the lightest it goes, never a bypass: until 3.5.0 DRIVE, SCOOP and SMOOTH all at zero
  passed the input, so half a percent of SCOOP or SMOOTH switched the whole circuit in (loudest after the amp).

Velvet comes on at the level it was off. For each setting of DRIVE, SCOOP,
SMOOTH and MIX (half-percent steps) and the board's INPUT, the makeup gain that
keeps the K-weighted loudness of what goes in is learned once from the playing:
50 ms blocks, silence and fading tails left out, eased in after the first block
and over half a second after that, locked after eight seconds and kept with the
board's state (`velvetLevels`), so settings heard before take their level with
the knobs' own 30 ms ramp. One held gain from -30 to +12 dB, never compression.
Velvet is therefore not a solo boost; Revenant's OUTPUT is.

Voiced against measurements of a commercial instrument's high-gain rhythm tone
(1/3-octave balance, compression, velocity spread): at DRIVE 70 / SCOOP 45 /
SMOOTH 35 the riff's balance is within 2.5 dB of it on average. Start with
**Velvet Current** (70 / 45 / 35 / 100) or **Baritone Bloom** (60 / 70 / 55 /
100). In the Complete Chain it sits in front of Monolith by default (ROUTING
moves it), so on a clean channel it is the distortion and on a high-gain one a
boost into the amp.
