# JediPalm / MONOLITH assets

## Interactive amplifier / 0.8.3

The current `monolith-still.png` and `monolith-ch3.png` are 1800 x 900
transparent Cycles renders from `scripts/render_interactive_amp.py`. The charcoal-gray marble
control plate sits slightly behind the leather, with space for native values
below the knobs. Drive and Boost have smaller faces and rings; the two round
channel switches illuminate lime for CH2 and pink for CH3. The center LCD uses
emissive media and a nearly reflection-free cover to keep its lettering clear.

The render uses a straight-on orthographic camera and measures the visible
silhouette to fill the shared panel width. The image is centered in the gap
between the upper panels and cabinet deck, at editor bounds (70, 476, 858, 429).
The render writes `output/interactive-amp/controls.json` and regenerates
`native/InteractiveAmpLayout.h` from the same camera. Native parameter pointers,
values, power symbols and channel labels are drawn over the rendered hardware.
Run with `-- --cinematic` for the alternate lime-left / teal-right studio lights;
those renders go in `output/interactive-amp/cinematic`. Copy the selected pair
into this directory and rebuild to embed them. Both states share cached static
images; lighting adds no audio processing or runtime 3D rendering.

## V3 hardware around the amplifier

Everything around the amp is V3 hardware: the brushed, anodised plates of the
Lifeblood, Revenant and Aftermath V3 boards, drawn from the shared parts library
(`native/ui/v3/parts.js`) by `art/v3/board.html`. CONDITION is olive, WEIGHT
midnight, PITCH / SPACE teal and the Cabinet Lab / Reverb deck graphite, between
titanium input/output rails and footer. The page mirrors `MonolithEditor::resized`,
so it prints the knob sockets and bodies, toggle sockets, LCD bezels, meter
windows and every static legend where the controls are: move a control and move
it on the board too.

`python3 art/v3/build.py assets` renders `assets/v3/hardware.png` at twice the
1000 x 1194 surface on a transparent ground; `preview` renders it over the stone
for review. `drawPanel` draws it once into the cached backdrop, over the stone
and clear of the header and amplifier. Values, readouts, IR waveforms, meters,
clip lamps and the V3 knobs' arcs and pointers stay live. The amplifier, its
controls, the header and `volcanic-teal.png` are unchanged.

The version-specific notes below describe historical assets and behavior.

### Polished upper control panels (retained, no longer embedded)

V3 hardware replaced the three images and knob atlases below.


`monolith-steel-panels.png` is rendered by `scripts/render_monolith_panels.py`
using Lifeblood's original machined nickel material and subdued lime/teal studio lights.
Its 1736 x 430 image maps to the editor rectangle (64, 258, 868, 215).
The nine upper controls reuse Lifeblood's `knob_0`, `knob_2`, and `knob_4`
64-pose atlases through `MonolithControlAssets`, with their original rotating
indices, polished bevels, and stationary lighting. They retain their existing
parameter bindings, text entry, reset, and precision-drag behavior.

The same script renders `monolith-steel-rails.png` for the input/output sides,
mapped to (0, 81, 1000, 1074). Dark inset meter windows preserve contrast against
the metal. A camera-invisible reflection card balances the lower rail midtones
against the adjacent deck, with lime on the left and teal on the right.
Each level segment retains its own color: green below -12 dBFS,
yellow from -12 dBFS, and red from -3 dBFS; the input/output LEDs indicate
levels at or above 0 dBFS. Meter preview screenshots use synthetic display
levels supplied by the UI check, without changing audio or saved presets.

`monolith-cabinet-plate.png` is a continuous 1736 x 480 polished steel deck,
mapped to (64, 907, 868, 240). Cabinet A and B occupy matching 326 x 87 native
LCD windows around the centered Blend knob. Below, the three reverb mode
buttons, centered 0-10 Reverb knob, and matching amount LCD share the same deck.
Low Cut sits below Trim in the left rail; High Cut sits below Level on the right.
The amount LCD reports the Reverb parameter and selected mode, not an audio
level or wet/dry percentage. UI previews select Church without altering presets.

`volcanic-teal.png` is an unmodified copy of the image the owner supplied on
September 6, 2026: `hf_20260906_053700_df9667dd-d4ec-4f66-aebd-8215a87d705f.png`.
It is embedded in the native plugin, replacing the earlier generated background.
The outer surface applies a light dark tint; the source bitmap is unchanged.
Cards remain solid. The owner supplied this image and requested its use on the public download site.

## Static amplifier picture / 0.6.7

`monolith-still.png` is a byte-for-byte copy of the approved 1200 x 900 Cycles
render `output/blender-monolith/plugin-front-reactive/playing.png`. Its lighting
is baked into the picture. The editor clips transparent margins at decode time,
caches one 1007 x 513 image shared between editors, and uses high-quality image
resampling. There is no rotation, parallax, audio-driven illumination, click
handler, animation timer or runtime 3D renderer. The former lighting atlas is
retained as historical artwork but is no longer embedded.

## Front-facing reactive amp / 0.6.6

`monolith-front-lighting.png` contains two matching 800px-wide front views of
the approved JediPalm Blender model: dim and bright practical lighting. Both
passes have identical geometry and camera. Their shared crop is described by
`AmpLighting.h`. No surrounding views are blended, preserving sharp details.

Rendered offline with Blender 5.2.1 / Cycles using
`website/art/blender/front_reactive.py`. The supplied logo appears on the LCD.
`AmpArtwork.cpp` keeps one immutable front view and extracts a separate practical
LED mask once at editor startup. Playback never crossfades full images or rewrites
pixels. A slow elliptical parallax transform keeps the view near the front, with
no full rotation or sequence of different angle photographs. Only the LED mask
fades with a capped 24% opacity, 280 ms attack, one-second release and an additional
slew limit. The body and LCD remain fixed. GUI-only work; no added audio latency.
Click the artwork to freeze movement and lighting. Non-finite meter values are
ignored safely. The old bright full-frame image is used only to derive the mask
once; it is never drawn during playback.

## Earlier texture (retained, no longer embedded)

# Teal marble / MONOLITH 0.5.1

`marble-teal.png` is an original texture created for this project with the built-in
image-generation tool, September 6, 2026. It is embedded in the native plugin;
no external file or network request is needed at runtime. The UI shades this image
on the outer surface and paints opaque cards over it. Amp artwork is original
native vector drawing, not part of the generated bitmap.

Final generation prompt (verbatim):

> Use case: photorealistic-natural. Asset type: background texture for an original boutique metal guitar amplifier plugin called Monolith. Generate ONLY a full-bleed square dark teal-blue marble/slate mineral texture, top-down flat surface, softly lit with no perspective. Deep petroleum teal, blue-black and charcoal, delicate organic cloudy mineral layers, occasional thin muted blue-green veins, finely grained honed stone. Sophisticated and tactile, low contrast enough to carry pale UI text. Broad flowing stone formations, not repetitive little squiggles. All areas textured, no empty border. No interface, no knobs, no amplifier, no logo, no lettering, no frame, no gold. Original natural marble pattern, not a copy of any product artwork. High resolution square image.
# Channel 3 pink LEDs / 0.7.0 local preview

`monolith-ch3.png` is a 1200 x 900 transparent Cycles render of the same approved
scene/camera as `monolith-still.png`. `scripts/render_channel3.py` changes the
five practical light-emitting materials to pink, including LED bars, tube
surrounds, knob rings and illuminated meter. Geometry, leather, metal, camera
and LCD artwork are preserved. CH2 keeps the original image byte-for-byte.
Both channels use static, shared crops. No timer, reactive flashing or runtime
3D. CH3 artwork is a preview until its audio capture is trained and integrated.

The final 0.8.3 amp finish uses blue-teal leather at an intermediate brightness,
a recessed charcoal-gray marble control plate with subtle mineral veining,
and lime-left / teal-right lighting with a soft neutral front fill.

The approved final tube revision moves the complete valve assemblies 0.065 units
behind the grille and gives every visible tube part at least 0.02 units of
clearance behind the sheet. Continuous thin glass envelopes replace overlapping
solid cylinders and domes. Amber heaters, subdued nickel sockets and small
internal amber lights add warmth. Front fill is 100 W at (0, -8, 6.4), half the
previous power and twice the distance from its aim point (0, 0, 1.2).
