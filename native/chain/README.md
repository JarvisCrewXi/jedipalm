# JediPalm Complete Chain

One audio effect and standalone rig using the existing processors and editors:
Guitar DI → Lifeblood → Monolith → Revenant → Spectre → Aftermath → output.

The tabs only select the editor. All stages continue processing in order. Each
stage can be bypassed independently; the host receives the summed processing
latency. The standalone owns one audio device manager. Its Audio Setup button
(or a click on the status bar's latency) opens the shared JUCE device settings in
brushed steel, without MIDI: no product takes MIDI, and macOS ends an app that opens
Bluetooth MIDI pairing without declaring Bluetooth use. Each buffer size there
is labelled with the round trip it would give. AU/VST3 use their host's device
settings.

The status bar along the foot is redrawn every frame. On the left is the latency:
in the standalone, the device's full round trip (both buffers included), split
into input, the stages and output; in a DAW, the stages' samples, which the DAW
compensates. Bypass keeps each stage's latency, so switching pedals never moves
it. Monolith's TRANSPOSE adds 2560 samples while it is on. In the middle is the
chain's DSP load over the last 8 s, with any dropouts (click to clear). On the
right is the edition and version; the SOURCE & UPDATES key opens the project
page in the browser. The plugin itself never uses the network.

`.jpchain` presets contain all five processors' complete state, including custom
IR data. Parameters keep stable namespaced IDs for DAW automation. This is an
audio effect and accepts mono or stereo guitar audio.

From 3.5.0 the same sources also build **JediPalm Complete Chain Instrument**
(`CompleteChainInstrument`, `JEDIPALM_CHAIN_INSTRUMENT=1`): an AU/VST3 instrument
with no audio input whose first stage, GUITAR (`native/guitar`), plays an 8-string
DI from MIDI into the same five stages. It writes schema 4 chains (GUITAR as stage
5); the effect loads them and keeps the GUITAR state untouched for the round trip,
and the instrument loads the effect's chains with GUITAR as it comes. It
ships in the Complete Chain plugin packages.

Build `CompleteChain_Standalone`, `CompleteChain_VST3`, and on macOS
`CompleteChain_AU`. `chain_check` runs the offline DSP and renderer tests.

Mac packages offer Standalone and combined AU + VST3 downloads. Windows packages
contain Standalone and VST3. Packages hold only compiled binaries, the license
and the third-party notices.

Current design: a compact top toolbar and full-width selected editor. No outer
dashboard or right sidebar. The shared window uses Monolith’s 1000:1324 housing aspect. Lifeblood and Revenant show the same two-row 1000 x 1194 board in the Chain as standalone.

Interface 0.2.6: tabs follow signal order without changing storage IDs or automation. Fixed-window mode keeps dimensions steady and fits each native aspect ratio; Native Size restores the full-width per-plugin window. Preset controls share one visual style. Embedded editors notify their processors on close so reopening the Chain is safe.

Interface 0.2.8: Lifeblood has Preamp/Dynamics above EQ/Echo/Space; Revenant has Tuner/Chorus/Flanger above Delay/Tremolo. PortraitPedals maps both live controls and artwork from their registered coordinates. Pedals retain 95% of their original size at the reference width. Tab changes preserve the window size; FIT SCREEN restores the preferred size within the current display. Aftermath retains its own aspect at full available width. No DSP order, model, parameter ID, licensing, or preset format changes. The chain_check harness checks control hit targets, row counts, steady window size, editor reopening, audio parity and recall.

Interface 0.2.9 restores the original Blender slate material, green/teal area lights and continuous cast shadows in the two-row boards. Full portrait artwork replaces cropped/feathered tiles; live controls retain the same registration. Regenerate with scripts/render_portrait_pedals.py using the saved Lifeblood Interface-v022 and Revenant Pedals source scenes.

Interface 0.2.10: all Chain-hosted sections share a header with name, preset menu, Save, input/output meters and Setup (Open EQ for Aftermath). Stage bypass stays in the Chain toolbar; duplicate Load, comparison/info/power controls and Fit Screen are hidden. Dropdowns provide preset import; Revenant saves/imports copies to its local preset library. Individual standalone layouts retain their own controls.

Layout 3.6.0: the section headers are out of the Chain (the chain preset on the toolbar does their job). `ChainEditor` holds the plugins in a clipping `stage` (component ID `chain-stage`) between the toolbar and the 62 px status bar; each plugin sits full width at y = -header (`headers[]`), so the stage hides its header strip and its 10 px foot. The effect window is 1000x1268; the instrument build keeps 1348 because GUITAR's header holds its own controls. Lifeblood's SETUP moves onto its board; Aftermath's LEVEL MATCH is the Chain's AUTO LEVEL. The status bar shows dropouts only while five or more fell within the last five minutes (a click clears them).

Revenant V3: the Revenant tab shows the same 1000 x 1194 board as the standalone, Chorus/Flanger/Delay above Velvet/Tremolo/Wraith, drawn from vector art (native/revenant/art/v3) instead of PortraitPedals. Wraith replaces the retired tuner. No change to the Chain's routing, presets, licensing or storage format; Revenant's own parameters only gained appended Wraith IDs.

Lifeblood V3: the Lifeblood tab shows the same 1000 x 1194 board as the standalone, Tuner/Preamp/Dynamics above Equalizer/Looper, drawn from vector art (native/lifeblood/art/v3). Echo and Space are retired for the looper. A chain saved before it (Lifeblood state schema below 4) has them moved onto Revenant's Delay and Wraith as it opens, at matching levels, unless Revenant already uses that pedal or is switched off with pedals engaged; the factory chains were rewritten this way (`chain_check --rewrite-factory-presets <dir>`), and the nine that used Space now carry it on Wraith. Velvet Clean already ran Revenant's Delay, so it keeps that one delay rather than two.

The looper records at Lifeblood's output (PRE) or after Aftermath (POST, the default), set while there are no loops. The Chain gives it the device round trip and the later stages' latency, so loops land on the grid either way; the click is added after everything and never recorded. Revenant keeps its own tempo (its TEMPO window, or the host's): the loops never change it, so the two can run at different tempos. The looper's keys work on every tab (RIGHT/DOWN/PAGE DOWN = REC / PLAY, LEFT/UP/PAGE UP = STOP, BACKSPACE = UNDO, 1-4 = pads): buttons and lists in the tabs never keep the keyboard, while text fields and the equalizers keep their own keys. chain_check covers the migration, loops on the grid before and after the amp, the latched loop point and Revenant on its own tempo under the loops.

Spectre (3.2.0): the fifth stage, after Revenant and before Aftermath, with its own tab and power switch, in signal order on the toolbar. It is appended to storage and automation (stage id 4, `spectre.*` parameters), so nothing earlier moves; chains are saved as schema 3, and a schema 1 or 2 chain (every factory chain included) opens with Spectre at its default and switched off, so it sounds as before. Spectre's ears (AUTO's pick detector and PHANTOM's envelope) hear the chain's dry DI, kept in a line and read back as late as the stages before Spectre delay the sound (`spectreKeyDelay`), so a pick is heard where it sounds and Revenant's echoes never read as picks. The footswitch's expression CC (CC 11, or one learnt with Spectre's EXP) moves Spectre's treadle. Saving a chain also files a `.jpspc` copy in Spectre's preset library. chain_check covers recall, the four-stage migration, the export, the expression CC, tab order, five rendered tabs and serial parity with Spectre engaged and keyed.

Routing (3.5.0): the amp and every Revenant and Spectre pedal (MONOLITH, CHORUS, FLANGER, DELAY, VELVET, TREMOLO, WRAITH, DOPPEL, PHANTOM, BANSHEE) run in the order the player sets with the ROUTING key, between Lifeblood (and GUITAR in the instrument) in front and Aftermath last. The boards and tabs look the same whatever the order. The ROUTING key takes AUDIO SETUP's place in a DAW and shares the toolbar with it in the standalone app; its panel covers the window (a row of chrome-rimmed keys patched together; drag a key, or pick it and use LEFT/RIGHT; STANDARD ORDER, ORDER BEFORE 3.5, DONE). The order is saved with each chain as the `route` attribute (`Routing.h` names); a chain without one, every factory chain included, plays in the standard order: Velvet in front of the amp, the rest after it, in the order they had before. Each run of one board's pedals side by side is one pass of that board's engine (`Engine::begin/run/finish` in Revenant and Spectre), so a board split across the amp runs in two or more passes inside the block; INPUT goes on at each pass and comes off at the end of all but the last, so the amp hears the same level wherever a pedal sits. Spectre's ears are lined up with its first pedal (the amp's latency counted only if the amp comes first). A route change dips the output out over 8 ms, changes in the silence and comes back over 8 ms; a chain that has not played yet, or a bypassed one, changes at once. `chain_render route=standard|before35|<names>` renders any order. chain_check proves the text and packing, recall and fallbacks, Spectre's alignment either side of the amp, the standard order sample for sample against a serial reference (Lifeblood, a Velvet-only Revenant, the amp, a second Revenant, Spectre, Aftermath), a click-free change, long blocks in pieces, and the panel's keys, arrows, ESCAPE and DONE (routing.png, routing-moved.png).

AUTO LEVEL (3.5.0): Aftermath's LEVEL MATCH key inside the Chain, lit when on (3.6.0; a toolbar key between ROUTING and BYPASS in 3.5). It holds every set of settings (each chain, each amp channel, the knobs where they were left) at one loudness, -16 LUFS K-weighted at Aftermath's leveler point, with one steady gain before the limiter: no compression, and it never rides the notes. The settings are fingerprinted (`AutoLevel.h`): every stage's parameters in 0.25% steps and the route, leaving out what is played rather than set (tuners, the looper, TAP and delay time, FREEZE, Spectre's treadle and tempo, Aftermath's leveler, Level Match and mono check, GUITAR's key setup). The first time a set is played Aftermath listens in 100 ms blocks (silence and fading tails left out), eases to its level after 0.4 s and on over 1.5 s, and after eight seconds of playing locks; the chain then keeps that loudness in `~/Library/Application Support/JediPalm/Complete Chain/Auto Level.txt`. From then on a switch to settings heard before lands at their level within 20 ms of the switch. New settings after a chain or channel switch start with no correction; after a knob is moved they keep the gain they had until they are heard. Nothing is learned while the looper plays; at most ±15 dB. It is Aftermath's gain, so it needs Aftermath on (every factory chain has it on). Saved with each chain as `autoLevel`: a chain without it, every factory chain and every chain from before 3.5.0, opens with it on; a chain saved with it off stays off (a louder lead chain, say), and off means no correction (the LEVELER knob is not used in the Chain). The plugin keeps the file; chain_render and the checks keep theirs in memory (`chain_render levels=<file>` to use one, `autolevel=0|1` to override the chain's setting). chain_check proves the file round trip, the attribute and its default, one change per recall, that the treadle and tuner are not new settings, a clean and a heavy chain learned within 10 s and within 3 dB of each other (9 dB apart with it off), a switch to known settings landing within 0.5 dB, amp channels learned and recalled, and a knob change holding the gain.
