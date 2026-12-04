#pragma once
#include <array>

namespace guitar {
// String 1 (the highest) first. Six- and seven-string tunings leave the lower
// strings unused. Every tuning stays within a few semitones of the 8-string
// F# standard the DI library is recorded in, so repitched notes stay natural.
struct Tuning { const char* name; int strings; std::array<int,8> open; };
inline constexpr int maxStrings=8,maxFret=24;
inline constexpr std::array<Tuning,20> tunings{{
    {"8-string F# standard", 8,{64,59,55,50,45,40,35,30}},
    {"8-string drop E",      8,{64,59,55,50,45,40,35,28}},
    {"8-string F standard",  8,{63,58,54,49,44,39,34,29}},
    {"8-string drop D#",     8,{63,58,54,49,44,39,34,27}},
    {"8-string E standard",  8,{62,57,53,48,43,38,33,28}},
    {"8-string drop D",      8,{62,57,53,48,43,38,33,26}},
    {"8-string Eb standard", 8,{61,56,52,47,42,37,32,27}},
    {"7-string B standard",  7,{64,59,55,50,45,40,35,0}},
    {"7-string drop A",      7,{64,59,55,50,45,40,33,0}},
    {"7-string Bb standard", 7,{63,58,54,49,44,39,34,0}},
    {"7-string drop G#",     7,{63,58,54,49,44,39,32,0}},
    {"7-string A standard",  7,{62,57,53,48,43,38,33,0}},
    {"7-string drop G",      7,{62,57,53,48,43,38,31,0}},
    {"7-string G standard",  7,{60,55,51,46,41,36,31,0}},
    {"6-string E standard",  6,{64,59,55,50,45,40,0,0}},
    {"6-string drop D",      6,{64,59,55,50,45,38,0,0}},
    {"6-string Eb standard", 6,{63,58,54,49,44,39,0,0}},
    {"6-string D standard",  6,{62,57,53,48,43,38,0,0}},
    {"6-string drop C",      6,{62,57,53,48,43,36,0,0}},
    {"6-string drop B",      6,{61,56,52,47,42,35,0,0}},
}};
inline const Tuning& tuning(int index){return tunings[size_t(index<0||index>=int(tunings.size())?0:index)];}
inline int lowestNote(const Tuning& t){return t.open[size_t(t.strings-1)];}
inline int highestNote(const Tuning& t){return t.open[0]+maxFret;}
}
