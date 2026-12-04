#pragma once
// The Complete Chain's signal route between Lifeblood and Aftermath: the amp
// and every pedal on Revenant and Spectre, in the order the sound meets
// them. GUITAR and Lifeblood stay in front and Aftermath stays last; the
// boards look the same whatever the order. Saved with each chain as a list
// of names, so a chain from before routing (no list) opens in the standard
// order, which differs from the order before 3.5 only in putting Velvet in
// front of the amp.
#include "../revenant/Engine.h"
#include "../spectre/Engine.h"
#include <array>
#include <cstdint>
#include <optional>

namespace chain_routing {
enum Block : int {amp,chorus,flanger,delay,velvet,tremolo,wraith,doppel,phantom,banshee,count};
using Route=std::array<int,count>;
inline constexpr Route standard{velvet,amp,chorus,flanger,delay,tremolo,wraith,doppel,phantom,banshee};
// The fixed order every chain had before 3.5.
inline constexpr Route before35{amp,chorus,flanger,delay,velvet,tremolo,wraith,doppel,phantom,banshee};
inline constexpr std::array<const char*,count> ids{"amp","chorus","flanger","delay","velvet","tremolo","wraith","doppel","phantom","banshee"};
inline constexpr std::array<const char*,count> names{"MONOLITH","CHORUS","FLANGER","DELAY","VELVET","TREMOLO","WRAITH","DOPPEL","PHANTOM","BANSHEE"};
enum Board : int {monolithBoard,revenantBoard,spectreBoard};
constexpr int board(int block) noexcept {return block==amp?monolithBoard:block<=wraith?revenantBoard:spectreBoard;}
// The block's pedal on its own board's engine.
constexpr int pedalOf(int block) noexcept {
    switch(block){
        case chorus:return revenant::pedal::chorus;case flanger:return revenant::pedal::flanger;case delay:return revenant::pedal::delay;
        case velvet:return revenant::pedal::velvet;case tremolo:return revenant::pedal::tremolo;case wraith:return revenant::pedal::wraith;
        case doppel:return spectre::pedal::doppel;case phantom:return spectre::pedal::phantom;case banshee:return spectre::pedal::banshee;
        default:return -1;
    }
}
// Every block exactly once.
constexpr bool valid(const Route& r) noexcept {
    std::array<bool,count> seen{};
    for(int b:r){if(b<0||b>=count||seen[size_t(b)])return false;seen[size_t(b)]=true;}
    return true;
}
// Four bits a block, so the route crosses to the audio thread in one atomic.
constexpr std::uint64_t pack(const Route& r) noexcept {std::uint64_t v=0;for(size_t i=0;i<r.size();++i)v|=std::uint64_t(r[i])<<(4*i);return v;}
constexpr Route unpack(std::uint64_t v) noexcept {Route r{};for(size_t i=0;i<r.size();++i)r[i]=int((v>>(4*i))&15u);return valid(r)?r:standard;}
inline juce::String text(const Route& r){juce::StringArray s;for(int b:r)s.add(ids[size_t(b)]);return s.joinIntoString(",");}
inline std::optional<Route> parse(const juce::String& t){
    juce::StringArray s;s.addTokens(t,",",{});s.trim();s.removeEmptyStrings();
    if(s.size()!=count)return std::nullopt;
    Route r{};
    for(int i=0;i<count;++i){const int at=juce::StringArray(ids.data(),count).indexOf(s[i]);if(at<0)return std::nullopt;r[size_t(i)]=at;}
    if(!valid(r))return std::nullopt;
    return r;
}
// Where the amp sits, and the blocks in front of it.
constexpr int ampAt(const Route& r) noexcept {for(int i=0;i<count;++i)if(r[size_t(i)]==amp)return i;return 0;}
// Pedals that can make a mono guitar stereo: in front of the amp, the amp
// then runs a model for each side.
constexpr bool widens(int block) noexcept {return block==chorus||block==flanger||block==delay||block==tremolo||block==wraith||block==banshee;}
// Echoes and rooms, which a dirty amp distorts into each other.
constexpr bool trails(int block) noexcept {return block==delay||block==wraith||block==banshee;}
}
