#pragma once
#include <array>
#include <cstddef>

// SCALE: which pitch classes the screen lets you play, and the thirds a Scale
// chord is built from. Masks are twelve bits above the key, bit 0 the key.
namespace guitar {
template<typename... T> constexpr int pitchClasses(T... n){return ((1<<n)|...);}
struct Scale { const char* name; int mask; int chordScale; };   // chordScale: the seven-note scale a Scale chord takes its thirds from
inline constexpr std::array<Scale,14> scales{{
    {"Off",0xfff,1},
    {"Major",pitchClasses(0,2,4,5,7,9,11),1},
    {"Natural minor",pitchClasses(0,2,3,5,7,8,10),2},
    {"Harmonic minor",pitchClasses(0,2,3,5,7,8,11),3},
    {"Melodic minor",pitchClasses(0,2,3,5,7,9,11),4},
    {"Dorian",pitchClasses(0,2,3,5,7,9,10),5},
    {"Phrygian",pitchClasses(0,1,3,5,7,8,10),6},
    {"Lydian",pitchClasses(0,2,4,6,7,9,11),7},
    {"Mixolydian",pitchClasses(0,2,4,5,7,9,10),8},
    {"Locrian",pitchClasses(0,1,3,5,6,8,10),9},
    {"Major pentatonic",pitchClasses(0,2,4,7,9),1},
    {"Minor pentatonic",pitchClasses(0,3,5,7,10),2},
    {"Blues",pitchClasses(0,3,5,6,7,10),2},
    {"Phrygian dominant",pitchClasses(0,1,4,5,7,8,10),13},
}};
inline const char* const pitchNames[12]{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

inline int pitchClassAbove(int pitch,int key) noexcept {return ((pitch-key)%12+12)%12;}
inline bool inScale(int pitch,int key,int scale) noexcept {
    if(scale<=0||scale>=int(scales.size()))return true;
    return (scales[size_t(scale)].mask>>pitchClassAbove(pitch,key))&1;
}
// The scale's tone `steps` above `pitch`.
inline int scaleToneAbove(int pitch,int key,int scale,int steps) noexcept {
    int p=pitch;
    for(int guard=0;steps>0&&guard<48;++guard){++p;if(inScale(p,key,scale))--steps;}
    return p;
}
}
