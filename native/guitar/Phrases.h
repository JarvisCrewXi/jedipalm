#pragma once
#include "Performer.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

// PATTERNS: JediPalm's own riffs, strums, licks and technique studies, to
// audition on the GUITAR tab and drag into a DAW as MIDI. Written in strings
// and frets' terms, so they keep their shape in every tuning and key map.
namespace guitar::phrases {
struct Note {
    enum Kind : std::uint8_t { offset,keyswitch,technique,pitch };
    double beat=0,length=.25;
    Kind kind=offset;
    int value=0;       // offset: semitones above the lowest open string; keyswitch: 0..23 above the keyswitch octave;
                       // technique: 0..7 above C7; pitch: a concert pitch (C3 = 60)
    int velocity=100;
};
struct Phrase {
    juce::String name,category,about;
    double bpm=120,beats=4;
    std::vector<Note> notes;
};

// Built once, on the message thread; read by the audio thread for previews.
std::vector<Phrase> library();
// The key a note sends, for these settings (keyswitch octave, note map, tuning); -1 if none.
int keyOf(const Note&,const Settings&) noexcept;
// The phrase as a type-1 MIDI file at its own tempo, for these settings.
bool write(const Phrase&,const Settings&,const juce::File&);
// Where the files go, one per phrase: ~/Music/JediPalm/Guitar Patterns.
juce::File folder();
juce::File fileFor(const Phrase&);
}
