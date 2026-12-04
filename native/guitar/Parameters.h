#pragma once
#include "Patterns.h"
#include "Scales.h"
#include "Tunings.h"
#include <juce_audio_processors/juce_audio_processors.h>

// The GUITAR stage's controls. IDs are stable: the chain exposes them to the
// host as guitar.<id>, appended after every other stage's, so no automation
// slot ever moves. New controls go at the end.
namespace guitar::parameters {
struct Knob { const char* id; const char* name; float lo,hi,step,initial; const char* unit; };
inline constexpr std::array<Knob,17> knobs{{
    {"chordMs","Chord window",0,30,.1f,12,"ms"},
    {"ringOut","Note ring out",0,500,1,0,"ms"},
    {"pickReset","Pick reset",50,500,1,150,"ms"},
    {"slideTime","Slide time",20,400,1,80,"ms"},
    {"bendRange","Bend range",1,24,1,2,"st"},
    {"vibratoRate","Vibrato rate",3,9,.01f,5.5f,"Hz"},
    {"trim","DI trim",-12,12,.1f,0,"dB"},
    {"pickAttack","Pick attack",0,100,1,50,"%"},
    {"tightness","Tracking tightness",0,20,.1f,6,"ms"},
    {"detune","Take detune",0,10,.1f,4,"ct"},
    {"humanVelocity","Human velocity",0,100,1,15,"%"},
    {"humanTiming","Human timing",0,20,.1f,0,"ms"},
    {"noise","String noise",0,100,1,40,"%"},
    {"fineTune","Fine tune",-50,50,.1f,0,"ct"},
    {"a4","A4 reference",415,466,.1f,440,"Hz"},
    {"strum","Strum",0,60,.1f,20,"ms"},   // across six strings
    {"bendTime","Bend time",40,600,1,160,"ms"},
}};
// Added later, after the choices above.
inline constexpr std::array<Knob,4> moreKnobs{{
    {"pickNoise","Pick noise",0,100,1,50,"%"},
    {"scoop","Note scoops",0,100,1,0,"%"},
    {"pickupBlend","Neck blend",0,100,1,50,"%"},   // BOTH: how much of the mix is the neck pickup
    {"tone","Tone",0,10,.1f,10,""},                // the guitar's tone knob: 10 open, 0 the cap takes the top
}};
inline const juce::StringArray pickups{"Bridge","Both","Neck"};
inline const juce::StringArray playstyles{"Chug","Rhythm","Lead","Position 1","Position 2","Position 3","Position 4"};
inline const juce::StringArray overlaps{"Legato","Slide","Re-pick","Fretless"};
inline const juce::StringArray doubleTracks{"Off","On"};
inline const juce::StringArray keyswitchModes{"Latching","Momentary"};
// Two octaves of keyswitches and a playable range never reach the techniques at C7.
inline const juce::StringArray keyswitchOctaves{"C-2","C-1"};
inline const juce::StringArray chords{"Single notes","Power chord","Power chord + octave","Octaves","Major","Minor","Scale chord"};
inline const juce::StringArray noteMaps{"C0 = lowest string","Concert pitch"};
inline juce::StringArray tuningNames(){juce::StringArray n;for(const auto& t:tunings)n.add(t.name);return n;}
inline juce::StringArray scaleNames(){juce::StringArray n;for(const auto& x:scales)n.add(x.name);return n;}
inline juce::StringArray rootNames(){juce::StringArray n;for(const auto* x:pitchNames)n.add(x);return n;}
inline juce::StringArray patternNames(){juce::StringArray n;for(const auto& x:strumPatterns)n.add(x.name);return n;}

inline juce::AudioProcessorValueTreeState::ParameterLayout layout(){
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    const auto choice=[&](const char* id,const char* name,const juce::StringArray& items,int initial){
        l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id,1},name,items,initial));};
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass",1},"Guitar off",false));
    choice("tuning","Tuning",tuningNames(),0);
    choice("playstyle","Playstyle",playstyles,0);
    choice("overlap","Overlap",overlaps,0);
    choice("doubleTrack","Double track",doubleTracks,0);
    choice("keyswitchMode","Keyswitches",keyswitchModes,0);
    choice("keyswitchOctave","Keyswitch octave",keyswitchOctaves,0);
    choice("chord","Chord",chords,0);
    choice("noteMap","Note map",noteMaps,0);
    for(const auto& k:knobs)
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{k.id,1},k.name,juce::NormalisableRange<float>{k.lo,k.hi,k.step},k.initial,
              juce::AudioParameterFloatAttributes().withLabel(k.unit)));
    choice("scaleRoot","Key",rootNames(),0);
    choice("scale","Scale",scaleNames(),0);
    choice("pattern","Strum pattern",patternNames(),0);
    // STEREO & FEEL, and the pickup: appended after everything above.
    const auto pan=[](float v,int){return std::abs(v)<.5f?juce::String("C"):(v<0?"L ":"R ")+juce::String(juce::roundToInt(std::abs(v)));};
    l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"panLeft",1},"Left guitar pan",juce::NormalisableRange<float>{-100,100,1},-100.f,
          juce::AudioParameterFloatAttributes().withStringFromValueFunction(pan)));
    l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"panRight",1},"Right guitar pan",juce::NormalisableRange<float>{-100,100,1},100.f,
          juce::AudioParameterFloatAttributes().withStringFromValueFunction(pan)));
    choice("pickup","Pickup",pickups,0);
    for(const auto& k:moreKnobs)
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{k.id,1},k.name,juce::NormalisableRange<float>{k.lo,k.hi,k.step},k.initial,
              juce::AudioParameterFloatAttributes().withLabel(k.unit)));
    return l;
}
}
