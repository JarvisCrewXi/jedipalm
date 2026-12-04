#pragma once
#include <array>
#include <cstring>

// STRUM: one to four bars of sixteenths the right hand plays over whatever
// chord the left holds, in time with the host (or from the first chord when it
// is stopped). A longer pattern changes from bar to bar, counted from the
// host's bar 1. Each step:
//   D d   downstroke across the chord, accented or not
//   U u   upstroke, which catches only the higher strings
//   X x   a muted strum: the left hand lifts, the pick scratches the strings
//   P p   a palm-muted downstroke on the lowest strings (a chug)
//   1-6   one string of the chord, counted up from the lowest: an arpeggio
//   ?     a chug, an open hit or a rest, chosen anew each time round (by the
//         song position, so a bounce repeats it)
//   -     the hand stops the strings
//   .     nothing: what is ringing rings on
// Even steps fall on the hand's way down, odd on its way up, as a strumming
// hand keeps moving. New patterns go at the end: a session keeps the index.
namespace guitar {
struct StrumPattern { const char* name; const char* steps; };
inline constexpr std::array<StrumPattern,22> strumPatterns{{
    {"Off",""},
    {"Whole notes","D..............."},
    {"Quarter downs","D...d...d...d..."},
    {"Eighth downs","D.d.d.d.D.d.d.d."},
    {"Down-up eighths","D.u.d.u.D.u.d.u."},
    {"Folk","D...D.U...U.D.U.D...D.U...U.D-.."},
    {"Pop sixteenths","D.du.uduD.du.uduD.du.uduD.d-..du"},
    {"Funk chucks","D.duXuduD.duXudu"},
    {"Offbeat skank","..d-..d-..d-..d-"},
    {"Half-time hit","D.......X......."},
    {"Gallop","P.ppP.ppP.ppP.pp"},
    {"Chug sixteenths","PpppPpppPpppPppp"},
    {"Chug and hit","P.p.P.p.P.p.D...P.p.P.p.D.-.D-.."},
    {"Arpeggio","1.2.3.4.5.4.3.2."},
    {"Arpeggio sixteenths","1234543212345432"},
    // Four bars of chugs in sevens across the four-four, the open hit landing
    // somewhere new each time, then a stop-start fill.
    {"Djent polymeter","P.PP.D-P.PP.D-P.PP.D-P.PP.D-P.PP.D-P.PP.D-P.PP.D-P.PP.D-P.PPD-D-"},
    {"Djent chaos","P.?P.?D-P?.?P.D-PP.?D-.?P.?PD-??"},
    {"Breakdown","P..P..D.....-.P.P..P..D...-.D-D-"},
    {"Thrash gallop","P.ppP.ppP.ppD.ppP.ppP.ppD.D.P.pp"},
    {"Syncopated pop","D.d..u.uD.d..uduD.d..u.u..d.D-.u"},
    {"Funk ghost notes","D.xuxud.xUxu.uxuDxxU.uX.d.xuD-.."},
    {"Travis picking","1.4.3.5.2.4.3.5.1.4.35..2.4.53.4"},
}};
inline int patternLength(int pattern) noexcept {
    if(pattern<=0||pattern>=int(strumPatterns.size()))return 0;
    return int(std::strlen(strumPatterns[size_t(pattern)].steps));
}
}
