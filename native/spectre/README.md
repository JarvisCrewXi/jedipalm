# Spectre

A swell, pitch and filter board on the same 1000 × 1194 surface as Revenant and Lifeblood:

- **BANSHEE** stands lengthwise down the left. It is the treadle pedal: volume and ambience.
- **DOPPEL**, a fixed-interval shifter, sits top right.
- **PHANTOM**, an envelope filter, sits bottom right.
- The footer rail carries the trims, the expression input, the treadle readout and the lag.

On the board the sound meets DOPPEL, PHANTOM, then BANSHEE. In the Complete Chain (3.5.0) each of the three can sit
anywhere around the amp (ROUTING; AUTO only moves the treadle, so it has no place in the line): the engine runs any
group of them as one pass (`Engine::begin/run/finish`). The first group's input is what the ears fall back on and
what AUTO hears; DOPPEL and PHANTOM each add their change to every channel, so the three side by side are exactly the
board on its own.

## Pedals

### BANSHEE

A volume pedal and an ambience in one treadle. It comes last on the board, after DOPPEL and PHANTOM, as a volume
pedal and a reverb do. The ambience is Revenant's Wraith (stereo), so it has no pre-delay and only ever adds to the
dry note. MODE picks what the treadle does:

- **VOLUME:** a volume pedal (half way down is −12 dB, the heel silent).
- **SWELL:** a volume pedal into a hall. The note swells in through it and the tail rings on after you heel back:
  violin swells and pads.
- **WASH:** the dry note never moves; the treadle is how much hall.
- **HALO:** WASH with Wraith's octave halo over the note.
- **BLOOM:** the treadle grows the space, from a short room at the heel to a cathedral of twice DECAY at the toe. It
  grows as fast as the treadle and shrinks over a few seconds, so heeling back never chops a tail.
- **FREEZE:** the treadle is how much ambience, and at the toe (above 92%, released below 85%) the sound hangs while
  you play over it.

Controls:

- **MIX:** the ambience level. Zero is none.
- **DECAY:** 0.3 to 10 s.
- **GLASS:** dark to bright, never louder.
- **MIN:** where the heel sits, so the treadle swells from a floor (a tremolo's depth with AUTO).
- **STEADY:** a latching stomp (where TOE was). On, BANSHEE stays at full whatever the treadle and AUTO do: no swells,
  no cycling, no picks, just the volume pedal open and the ambience at MIX. PHANTOM's wah still follows the treadle. In
  FREEZE it keeps the ambience full and open; switch it off to freeze from the toe.

With AUTO: CYCLE is a tremolo, PICK with RAMP UP an auto-swell on every pick, SWELL a pad that blooms on held notes,
and FOLLOW with RAMP DOWN an ambience that fills the rests.

Put Spectre after the amp when BANSHEE's ambience matters: reverb into a high-gain amp turns to mud.

### DOPPEL

Holds a fixed interval from −24 to +24 semitones.

- **MIX**, **DETUNE** (±50 cents) and **GLIDE**.
- **TONE** darkens the shifted voice only.
- **Voicing** (3.5.0, automatic): shifting moves the guitar's tone with its notes, so an octave down came out
  muffled and boomy and an octave up thin and fizzy. The shifted voice gets part of its tone back, scaled by the
  octaves shifted and following every glide: down, highs +13 dB an octave from 2 kHz and lows -10 dB an octave
  below 120 Hz; up, lows +12 dB an octave below 250 Hz and highs -12 dB an octave above 3 kHz; 15 dB at most.
  On clean, crunch and high-gain chains that takes about 40% of the difference off an octave down and 45% off
  an octave up (`ShiftVoicing` in Shifter.h).
- **Stereo** (3.5.0): at full MIX none of the original pitch is left. The side shifts on a second line read by
  the same heads through the same splices; until 3.5.0 only the mono sum shifted, so a chorus, delay or reverb
  in front passed the original through at up to the shifted voice's level.
- **RISE** is a held stomp. With DOPPEL off it glides up to the interval; with DOPPEL on it falls back to unison.

### PHANTOM

An envelope filter (auto-wah): the harder you pick, the further a resonant filter opens, and it closes as the
note dies.

- The detector hears the board's dry input, so it follows your pick whatever the pitch pedals do.
- The filter sits at the end of the board, so a bent note is swept too.
- Controls: **SENS** (how far the pick opens it), **PEAK** (resonance), **RESPONSE** (how fast it closes),
  **RANGE** (where its 3½-octave sweep sits) and **MIX**.
- The slide switch picks **LOW**, **BAND** or **HIGH** pass. **DOWN** reverses the sweep.
- **WAH** latches the treadle (or your expression pedal) onto the filter as a wah, 2.7 octaves, 350 Hz
  to 2.3 kHz with RANGE in the middle (RANGE moves it an octave either way). The pick still pushes it as far as SENS allows.
- The screen draws the filter's response live.

### AUTO (no foot needed)

AUTO, in the footer, moves the treadle itself. That moves BANSHEE's swell, and PHANTOM too when WAH is on.

- **PEDAL**: the treadle is yours. Drag it, or learn an expression pedal's CC with **EXP**.
- **CYCLE**: rocks heel to toe in time. It locks to the host's beat while the transport runs; otherwise it uses the host
  tempo, or **TAP** in the standalone. After a pause, your first note restarts it from the heel.
- **PICK**: every pick fires one gesture. RAMP DOWN is an envelope filter's quack, SINE a scoop and back, SQUARE a stab.
- **SWELL**: short notes stay dry. A note held past SPEED blooms toward the toe, and the next pick drops it back.
- **FOLLOW**: the treadle follows how hard you play.

**SENS** is how light a pick AUTO hears: up if soft notes are missed, down if it fires on notes still ringing. The
screen's PICK lamp lights for every pick heard, in every mode. Besides the jump in the input's top end it listens for
the pick's click above 2.5 kHz, which a soft pick still makes over a ringing note. Against librosa's onsets on four DI
takes, SENS 65 (the default) hears 56% of them at 90% precision; 50, the first tuning, heard 48%. About a quarter of
the misses are second hits within 90 ms, which it counts as one pick on purpose.

**SPEED** is a note value with **SYNC** on (2 bars to 1/32, dotted and triplets between) and a time with it off
(3 s to 40 ms). **DEPTH** sets how far toward the toe it goes, and **SHAPE** picks the gesture. AUTO learns your level as
you play, so a light touch moves it as far as digging in does. The screen draws the treadle's last three seconds, and
its PICK lamp lights for each pick heard.

### Sidechain (the ears)

AUTO's pick detector and PHANTOM's envelope listen to the board's input. After a high-gain amp and a delay that input
blurs the picks: on the CH2 riff through Monolith and a dotted-eighth delay AUTO heard 1 pick where the DI has 15.
So Spectre has a sidechain input. In Logic, pick the dry DI track in the plugin's **Side Chain** menu; the ears move
to it while it carries signal (the AUTO screen shows EARS · SIDECHAIN) and back to the input after ten seconds of
digital silence, which is what Logic sends with no source chosen. The sidechain is only listened to, never heard.

### Expression pedal

A MIDI CC drives the treadle, CC 11 by default. To learn a different one, click the EXPRESSION window, then
move your pedal. The learnt CC is saved with the session and with presets.

## Engine

`Shifter.h` is a delay-line pitch shifter, ported from a Python prototype.

- **Splices:** the splice point is found by correlation and refined to a fraction of a sample. Going up, the
  shifter jumps about one cycle of the note (pitch-synchronous).
- **Crossfades:** compensated for correlation, so the level stays flat.
- **Reading:** going up, the heads read an input low-passed to remove aliasing, with Hermite interpolation.
- **Peak search:** a peak cut off at the low edge of the search range is skipped. Without this, a −24 bend was
  72 cents flat.

DOPPEL shifts the mono sum and the side together; PHANTOM filters the mono sum. Each adds its change to the
channels, so a pedal that is off or at unison passes the input sample for sample. BANSHEE then scales the board and adds the ambience on top (stereo).
In VOLUME at the toe, or WASH at the heel or at zero MIX, the board is still its input sample for sample.

Like the hardware, the board reports no latency. DOPPEL's voice lags 10 to 25 ms while it shifts.

## Checks

`spectre_check` (engine):

- passthrough is exact when off, in VOLUME at the toe, in WASH at the heel or zero MIX, at unison and bypassed, at
  four sample rates;
- VOLUME's taper (−12 dB half way), silence at the heel, MIN; STEADY at full, deaf to AUTO, PHANTOM still rocking;
- SWELL's tail after the heel, WASH's ambience, HALO's octave, BLOOM's longer toe, FREEZE holding;
- DOPPEL intervals and DETUNE;
- RISE;
- SENS hears lighter picks as it goes up;
- the sidechain: every pick heard through an amp and a delay, a silent key falling back, the input as key identical;
- identical output at any block size;
- random-settings stress;
- no allocation;
- CPU: the whole board on, DOPPEL shifting and BANSHEE in HALO, uses about 2% of one core.

`spectre_plugin_check` (wrapper):

- passthrough and preset restore;
- expression CC and learn;
- the sidechain bus: mono or stereo, listened to and never heard;
- controls placed on their artwork at three sizes;
- proof images: `spectre_plugin_check build/spectre-proof/spectre.png`.

## Art

Run from `art/v3`:

- `python3 build.py preview` renders a preview;
- `python3 build.py assets` regenerates the plate, the lit sheet and `Layout.h`;
- `python3 build.py font` regenerates the font.
