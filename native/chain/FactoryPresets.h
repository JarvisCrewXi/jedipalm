#pragma once
#include <array>
namespace chain_presets {
inline constexpr std::array<const char*,4> categories{"CH1 - Clean","CH1.5 - Blues","CH2 - Heavy","CH3 - Metal"};
inline constexpr std::array<int,4> channelChoices{1,2,0,3};
// Factory chains ship as real saved chains, embedded verbatim. They used to be
// synthesised from a row of scalars, which can only reach the handful of knobs
// the row names: four plugins' worth of state does not fit in a struct, so the
// tones players heard were never the tones anyone had actually dialled in.
struct FactoryTone {const char* name;const char* file;};
inline constexpr std::array<FactoryTone,22> factoryTones{{
 {"Crystal Glass","crystal-glass.jpchain"},
 {"Velvet Clean","velvet-clean.jpchain"},
 {"Silver Chorus","silver-chorus.jpchain"},
 {"Midnight Pulse","midnight-pulse.jpchain"},
 {"Cathedral Air","cathedral-air.jpchain"},
 {"Grey Steel","grey-steel.jpchain"},
 {"Russell's Chain","russells-chain.jpchain"},
 {"Slow Burn","slow-burn.jpchain"},
 {"Blue Ember","blue-ember.jpchain"},
 {"Smoke Lead","smoke-lead.jpchain"},
 {"Rust Slap","rust-slap.jpchain"},
 {"Delta Tremble","delta-tremble.jpchain"},
 {"Iron Rhythm","iron-rhythm.jpchain"},
 {"Copper Lead","copper-lead.jpchain"},
 {"Tool","tool.jpchain"},
 {"Pnuema","pnuema.jpchain"},
 {"Anvil Crunch","anvil-crunch.jpchain"},
 {"Razor Tight","razor-tight.jpchain"},
 {"Abyss Octave","abyss-octave.jpchain"},
 {"Void Horizon","void-horizon.jpchain"},
 {"World Breaker","world-breaker.jpchain"},
 {"Meaty","meaty.jpchain"}
}};
// The table is in menu order, so each channel is a run: start[g]..start[g+1].
// Channels hold different numbers of chains, and padding the short ones back
// out to five would put back the invented tones these replaced. Each added
// chain is dialled from a real one (chain_render save=) and auditioned.
inline constexpr std::array<int,5> factoryGroupStart{0,7,12,17,22};
}
