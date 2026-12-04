#!/usr/bin/env python3
"""Writes the DAW keyswitch maps for the GUITAR stage from one list.

  JediPalm Guitar.plist          Logic Pro Articulation Set
  JediPalm Guitar.expressionmap  Cubase / Nuendo Expression Map

Both send the twelve latching keys at the default keyswitch octave (C-2,
MIDI 0; C3 = 60). The held modifiers (force down/up, choke, scrape, force
string) are played as notes, not mapped. Keep this list in step with
guitar::keys in Performer.h.
"""
import plistlib
import sys
from pathlib import Path
from xml.sax.saxutils import quoteattr

# (key, name, kind): kind 0 is how the note is played, kind 1 what a note
# does to the one it overlaps. The instrument latches the two independently.
KEYS = [
    (0, "Velocity", 0),
    (1, "Open", 0),
    (2, "PM Tight", 0),
    (3, "PM Medium", 0),
    (4, "PM Open", 0),
    (5, "Dead", 0),
    (6, "Pinch", 0),
    (7, "Harmonic", 0),
    (8, "Legato", 1),
    (9, "Slide", 1),
    (10, "Re-pick", 1),
    (11, "Fretless", 1),
]
NAME = "JediPalm Guitar"
VELOCITY = 100


def logic(path: Path) -> None:
    # Velocity is first: Logic may play a note with no articulation as the
    # first row, and velocity zones are the instrument's own default.
    articulations = [
        {
            "ArticulationID": i + 1,
            "ID": 1001 + i,
            "Name": name,
            "Output": [{"MB1": key, "Status": "Note On", "ValueLow": VELOCITY}],
        }
        for i, (key, name, _) in enumerate(KEYS)
    ]
    with path.open("wb") as f:
        plistlib.dump({"Articulations": articulations, "Name": NAME}, f)


def cubase(path: Path) -> None:
    # One sound slot per key, each a direction (it lasts until the next), all
    # in one group: a slot is found for any key alone, and the instrument keeps
    # the articulation and the overlap apart itself. Kind only picks the colour.
    # The remote key is the keyswitch itself, so playing it selects the slot.
    ids = iter(range(1000, 100000))
    visuals = []
    slots = []
    for key, name, kind in KEYS:
        v = next(ids)
        visual = (
            f'<obj class="USlotVisuals" ID="{v}">'
            f'<int name="displaytype" value="1"/><int name="articulationtype" value="1"/>'
            f'<int name="symbol" value="0"/><string name="text" value={quoteattr(name)}/>'
            f'<string name="description" value={quoteattr(name)}/><int name="group" value="0"/></obj>'
        )
        visuals.append(visual)
        changer = (
            '<int name="channel" value="-1"/><float name="velocityFact" value="1"/><float name="lengthFact" value="1"/>'
            '<int name="minVelocity" value="0"/><int name="maxVelocity" value="127"/><int name="transpose" value="0"/>'
            '<int name="minPitch" value="0"/><int name="maxPitch" value="127"/>'
        )
        slots.append(
            f'<obj class="PSoundSlot" ID="{next(ids)}">'
            f'<obj class="PSlotThruTrigger" name="remote" ID="{next(ids)}"><int name="status" value="144"/><int name="data1" value="{key}"/></obj>'
            f'<obj class="PSlotMidiAction" name="action" ID="{next(ids)}"><int name="version" value="600"/>'
            f'<member name="noteChanger"><int name="ownership" value="1"/><list name="obj" type="obj">'
            f'<obj class="PSlotNoteChanger" ID="{next(ids)}">{changer}</obj></list></member>'
            f'<member name="midiMessages"><int name="ownership" value="1"/><list name="obj" type="obj">'
            f'<obj class="POutputEvent" ID="{next(ids)}"><int name="status" value="144"/><int name="data1" value="{key}"/><int name="data2" value="{VELOCITY}"/></obj>'
            f'</list></member>{changer}<int name="key" value="-1"/></obj>'
            f'<member name="sv"><int name="ownership" value="2"/><list name="s" type="obj">{visual}</list></member>'
            f'<member name="name"><string name="s" value={quoteattr(name)}/></member><int name="color" value="{kind}"/></obj>'
        )
    xml = (
        '<?xml version="1.0" encoding="utf-8"?>\n<InstrumentMap>'
        f'<string name="name" value={quoteattr(NAME)}/>'
        f'<member name="slots"><int name="ownership" value="1"/><list name="obj" type="obj">{"".join(slots)}</list></member>'
        '<member name="controller"><int name="ownership" value="1"/><list name="obj" type="obj"/></member>'
        f'<member name="articulations"><int name="ownership" value="1"/><list name="obj" type="obj">{"".join(visuals)}</list></member>'
        '</InstrumentMap>\n'
    )
    path.write_text(xml, encoding="utf-8")


if __name__ == "__main__":
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent
    logic(out / f"{NAME}.plist")
    cubase(out / f"{NAME}.expressionmap")
    print(f"wrote {out / (NAME + '.plist')} and {out / (NAME + '.expressionmap')}")
