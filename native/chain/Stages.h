#pragma once
// The Complete Chain builds twice from one source: the effect (five stages,
// your guitar in) and the instrument (GUITAR in front of them, playing the DI
// from the host's MIDI). JEDIPALM_CHAIN_INSTRUMENT picks which.
#ifndef JEDIPALM_CHAIN_INSTRUMENT
 #define JEDIPALM_CHAIN_INSTRUMENT 0
#endif
namespace chain_stages {
inline constexpr bool instrument=JEDIPALM_CHAIN_INSTRUMENT!=0;
inline constexpr int count=instrument?6:5;
inline constexpr int guitarIndex=5;   // storage order: new stages are appended
}
