# Chisholm factory collection

These presets are based on the user's saved Monolith tones. In 0.7.7, the first five
receive the requested +2.0 dB input Trim, 50% Blend, and No IR on Cab B.
All other saved settings are preserved. The source originals are unchanged;
`provenance.json` records source and revised asset SHA-256 hashes and overrides.

| Factory name | Original | Role |
| --- | --- | --- |
| Sovereign | ChisTone2.monolith | Main preset; new-instance and host reset defaults |
| Riftbreaker | ChisTone1.monolith | First saved tone |
| Iron Verdict | ChisTone3.monolith | Third saved tone |
| Grave Current / Drop C | chisholm4.monolith | -2 semitones, PITCH on; Drop D input becomes Drop C |
| Drive it Deep | DriveItDeep2.monolith | Fifth saved tone; replaced with the user's second revision in 0.6.5 |
| Blacksteel | CH3_DailyDriver.monolith | CH3 daily rhythm tone; high drive and presence, Room reverb |
| Glassfang | CH3_ClearGain.monolith | CH3 with tighter bass, softer presence, and restrained Church reverb |
| Cathedral Surge | CH3_TrimGain.monolith | CH3 driven by input Trim, strong Impact/Bite, and pronounced Church ambience |
| Abyssal Crown / Drop B | EPIC-DROP_B_TUNING.monolith | CH3, -3 semitones with pitch enabled; Drop D input becomes Drop B |
| Worldbreaker | EPIC-STANDARD_60_IR_BLEND.monolith | CH3 maximum Drive, 60.5% Blend, Church reverb; pitch disabled |

Each selection loads the entire saved state, including input/output trims,
module switches, voice, cabinet selections/polarities, spatial effects and pitch.
Legacy files receive the same neutral missing-feature values as ordinary imports:
ChisTone1 predates Boost/Bite/Width/AirCut/Reverb and pitch; ChisTone2 and ChisTone3
predate pitch. They must not inherit newer effects from a previously loaded tone.
The first five use the original authored synthetic Cab A, mixed equally with
the unfiltered amp through Cab B's No IR. All ten have empty external-IR slots.
No external audio assets are distributed in these presets.

Only new instances start from Sovereign. Loading a saved project or user preset
restores that saved state. Existing parameter IDs, ordering and ranges remain
unchanged. The factory identifier is optional state metadata for the preset name;
old sessions without it display Session tone. Host parameter reset and knob
double-click values follow the current Sovereign revision. DSP math and hidden
channel trims are unchanged in 0.7.8. Re-select a factory preset to apply the
updated settings in an existing project.

## CH3 collection added in 0.7.8

The five new CH3 tones preserve every parameter and embedded-IR entry from the
personal source files. Only factory identity/name metadata changes. The 0.7.7
50% Blend / +2 dB Trim policy is not applied to these newly supplied tones.
Their original files remain in the personal library. The original five factory
presets and Sovereign startup defaults remain unchanged. All ten have renamed
exports in `Music/Logic/Monolith Factory/`. Provenance hashes include both source
and bundled versions.

## Personal presets

Monolith 0.6.8 adds a persistent User Presets submenu. Saved/imported tones retain
their own names across project recall. See [user preset instructions](../../docs/USER-PRESETS.md).
