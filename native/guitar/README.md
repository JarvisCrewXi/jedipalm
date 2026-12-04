# GUITAR (MIDI source stage)

The first stage of JediPalm Complete Chain Instrument (`aumu JpCi JdPm`, VST3
Instrument): MIDI in, an 8-string DI out, into Lifeblood → Monolith → Revenant →
Spectre → Aftermath. The effect build (`aufx JpCc`) does not contain it.

- `Performer` turns MIDI into commands: keyswitches, velocity zones, chords
  (note-ons within the chord window), strum spread, pick alternation, the string
  allocator, legato/slide/re-pick overlap, the techniques, CHORD shapes, SCALE,
  STRUM patterns, sustain, ring-out, vibrato, mute and bends. It allocates
  nothing and is deterministic: the same MIDI at the same song position gives the
  same commands at any buffer size.
- `Engine` renders them. Until the recorded DI library ships, the source is a
  modelled string calibrated against the captures' own DI: two polarizations
  (under a tenth of a hertz apart, so they swell over seconds; wider, they beat
  like a piano's paired strings and octaves sound out of tune), a fretting
  finger's drift of a fraction of a cent (none on an open string), a pinch that
  rings one harmonic two octaves up with a breath of the rest, stiffness allpasses fitted per note so the overtones stretch
  sharp, decay and darkening per pitch, two-stage palm mutes (grip, then a short
  ring), an attack that builds and blooms, a hard pick's settling glide, and the
  pickup comb, resonance and cable. A new note on a ringing string takes over its
  motion (what the pick does not stop) instead of starting from silence; slides
  step a fret at a time with a tick and a little drag per wire; a fretted note let
  go sags a few cents. Every stroke varies its pick position, edge and level a
  little. Take 2 of the double track is a second performance; each take has
  its own pan (constant power: hard left and right by default).
- `Phrases` is the PATTERNS library (MIDI phrases written in the current tuning
  and map, to hear or drag into the DAW).
- `GuitarProcessor` holds the controls (`Parameters.h`, appended to the chain as
  `guitar.*` after every other stage's) and the velocity zones, and renders into
  the chain buffer before the input meter, the licence gate and Spectre's key line.
- `Editor` is the GUITAR tab: fretboard, articulation keys, velocity zones, and
  five pages: PERFORMANCE, VELOCITY & KEYS, DI TONE (the pickup switch, NECK
  BLEND, the guitar's TONE knob, pick attack, DI trim, A4), PATTERNS and STEREO &
  FEEL (double track, each take's pan, take 2's tightness and detune, dimmed
  while single tracked; pick noise, string noise, note scoops and the humanize
  amounts). The neck carries only the
  tuning's strings, on a board as wide as a real neck with that many, and its
  AUDIENCE VIEW key turns it round as a guitarist is seen on stage (a player
  preference kept with the session, never with a preset).

## Note map (C3 = 60, keyswitch octave C-2 by default)

| Keys | What |
|---|---|
| C-2 … B-2 | Latching keys: Velocity, Open, PM Tight, PM Medium, PM Open, Dead, Pinch, Harmonic; then overlap Legato, Slide, Re-pick, Fretless |
| C-1 … D#-1 | Held: force downstroke, force upstroke; choke, scrape |
| E-1 … B-1 | Held: force string 8 … 1 |
| C0 up | The notes. NOTE MAP "C0 = lowest string" (the tab's default): C0 is the lowest string open in every tuning, so a part keeps its strings and frets when the tuning changes; "Concert" plays each key's own pitch |
| C7 … G7 | Techniques: BEND 1/2, BEND 1, VIBRATO, HAMMER, SLIDE IN (held); SLIDE OUT, MUTED DOWN, MUTED UP (pressed) |
| CC1 / CC2 / CC64 / CC11 | Vibrato / continuous palm mute / sustain / Spectre's treadle |

On the tab, HAMMER and SLIDE IN are one-shot: a click shapes the next note
played, then lets go. Clicked while nothing rings, a key plays itself on the
last note played: an articulation picks it, an overlap key plays it into the
next note up, a bend, VIBRATO, SLIDE OUT or CHOKE acts on it as it rings. The
overlap keys are the saved OVERLAP setting.

FRETLESS glides each new note out of the last one on its string (up to an
octave, held or let go under 0.7 s ago) with no fret steps and no pick, and
the line swells back toward the level it was picked at, so it sings on. A line
starts up the neck, with room to glide both ways.

A chord glides the same way on FRETLESS (or slides, on Slide, while the last
one is held): CHORD's shape moves with its key, every string at once and none
picked, and a chord of keys moves when it has as many notes. Velocity mode's
palm-mute and dead zones are always picked, never slid into or out of.

DI TONE's PICKUP switch is a guitar's three-way: BRIDGE (the humbucker 58 mm
from the bridge, shallow comb, 2.2 kHz peak: the calibrated sound), NECK (160
mm, a deeper comb and a softer 1.9 kHz peak: more fundamental, fewer upper
mids, round and warm) or BOTH (the two in parallel, mixed by NECK BLEND, the
peak up near 3 kHz: hollow and glassy). Every voice keeps both combs, so a
ringing note follows the switch, and the level stays within a dB. TONE is the
guitar's tone knob, a one-pole roll-off from open at 10 to 350 Hz at 0.

STEREO & FEEL: PICK NOISE is the pick's edge
leaving the string, a few milliseconds of bright noise per picked note (up to
+9 dB above 2.5 kHz in the first 12 ms, more on palm mutes). NOTE SCOOPS start
some single notes up to 0.6 semitone flat and bend them in, and now and then
slide in from a fret or two below. A finger's slide hiss is a wound-string
sound (a quarter as loud on plain strings) and never louder than what the
string still has.
STRUM patterns run one to four bars and follow the host's tempo and bars
(bar 1 of the song is a pattern's first); stopped, they count from the chord.
The two djent patterns mix chugs, open hits and stops off the beat; "Djent
chaos" picks some of its steps at random, seeded by the song position, so a
bounce repeats it.

SLIDE OUT glides down unstepped as the finger lifts, fading; slides between
notes step over the frets. SCRAPE is a pick's edge clicking over the
windings: a pitched zip that falls as the hand slows.

A fretted string gets stiffer up the neck (2^(fret/12), at most 2.2e-4), and
the stiffness allpasses are fitted so overtones 2, 3, 4 and 6 land where that
puts them, counting the loss filter's own dispersion: high on the wound
strings a power chord's overtones line up within a cent or two.

STRUM is the time the pick takes across six strings (20 ms by default); fewer
strings take their share, so chords sound strummed and power chords stay tight.
A stroke's root takes the pick hardest, and the wound strings drive the pickup
harder, so a power chord is its root with the fifth fused under it. STRUM patterns play held notes on the host's sixteenths
(from the chord while the host is stopped); their palm-muted strokes take PM
Tight / PM Open / Dead / Pinch / Harmonic from the keys, else a medium mute.

In Velocity mode the zones (editable on the tab) choose dead, three palm mutes,
soft and hard open; 127 is a pinch harmonic.

## DAW maps

`daw/make_maps.py` writes `JediPalm Guitar.plist` (Logic Articulation Set) and
`JediPalm Guitar.expressionmap` (Cubase) from one list of the twelve latching
keys. Re-run it after changing `guitar::keys`. Mac and Windows Complete Chain
plugin packages carry both in a `DAW Maps` folder.

## Checks and tools

- `guitar_check` (ctest `guitar_source`): zones, keyswitches, alternation,
  allocation, overlap, sustain, pitch at four rates and under bends, onset, DI
  level, palm-mute decay, all-sound-off, determinism across block sizes, double
  tracking, no allocation on the audio thread, and CPU.
- `chain_instrument_check` (ctest `complete_chain_instrument`): the instrument
  whole; with a folder argument it writes all six tab pictures.
- `chain_instrument_bundle_check` (ctest `complete_chain_instrument_packaged`):
  the built VST3 hosted on its own, including CC64 through the VST3 controller path.
- `guitar_render out.wav [riff=chugs|lead|note|file.mid|phrase:Name] [key=value …]`:
  renders the DI for listening (`phrase:` plays a PATTERNS phrase once). A tool,
  never shipped.
