#pragma once
#include "Brain.h"
#include <array>
namespace spectre {
// Stable parameter identities. Signal order is DOPPEL (the fixed-interval
// shifter), PHANTOM (the envelope filter, whose detector hears the board's dry
// input), then BANSHEE (the treadle: volume and ambience, last as a volume
// pedal and a reverb are). New controls are only ever appended, so host
// automation slots and saved sessions stay where they were.
enum Param {Treadle,SwellMix,SwellDecay,SwellGlass,SwellMin,
 Interval,ShiftMix,Detune,ShiftGlide,ShiftTone,
 Input,Output,
 FilterSens,FilterPeak,FilterResponse,FilterRange,FilterMix,
 AutoSpeed,AutoDepth,Tempo,AutoSens,Count};
struct Info {const char* id;const char* name;float lo,hi,initial,step;const char* unit;float skew=1.f;};
inline constexpr std::array<Info,Count> parameters{{
 // The treadle: heel down is 0, toe down is 100. It starts at the toe, so
 // engaging BANSHEE as a volume pedal is full volume, not silence.
 {"treadle","Treadle",0,100,100,.01f,"%"},
 // BANSHEE: MIX is the ambience (zero is none; it only ever adds to the dry
 // note), DECAY how long it rings, GLASS its colour (brighter, never louder),
 // MIN where the heel sits: the treadle runs from MIN to full.
 {"swellMix","Mix",0,100,55,.1f,"%"},{"swellDecay","Decay",.3f,10,4,.01f," s",.5f},
 {"swellGlass","Glass",0,100,50,.1f,"%"},{"swellMin","Min",0,100,0,.1f,"%"},
 {"interval","Interval",-24,24,-12,1," st"},{"shiftMix","Mix",0,100,50,.1f,"%"},
 {"detune","Detune",-50,50,0,.1f," ct"},{"shiftGlide","Glide",0,2000,60,1," ms",.4f},
 // TONE darkens the shifted voice only, never the dry note under it.
 {"shiftTone","Tone",0,100,60,.1f,"%"},
 {"input","Input",-18,18,0,.1f," dB"},{"output","Output",-24,12,0,.1f," dB"},
 // PHANTOM: SENS is how far the pick opens it (zero: it sits still), PEAK the
 // resonance, RESPONSE how fast it closes after the pick, RANGE where its
 // sweep sits.
 {"filterSens","Sens",0,100,55,.1f,"%"},{"filterPeak","Peak",0,100,55,.1f,"%"},
 {"filterResponse","Response",20,1000,160,1," ms",.4f},{"filterRange","Range",0,100,35,.1f,"%"},
 {"filterMix","Mix",0,100,100,.1f,"%"},
 // AUTO (Brain.h): SPEED is a note value with SYNC on, slow to fast, and a
 // time with it off; DEPTH how far toward the toe; TEMPO the beat when the
 // host gives none (the standalone), set by TAP.
 {"autoSpeed","Auto speed",0,100,64,.1f,"%"},{"autoDepth","Auto depth",0,100,100,.1f,"%"},
 {"tempo","Tempo",40,240,120,.1f," bpm"},
 // SENS: how light a pick AUTO hears (and DOPPEL restarts on). 65 hears soft
 // picks on the DI takes with few false ones; 50 was the first tuning.
 {"autoSens","Sens",0,100,65,.1f,"%"}
}};
inline constexpr std::array<const char*,3> switches{"swellOn","shiftOn","filterOn"};
inline constexpr std::array<const char*,3> switchNames{"Banshee","Doppel","Phantom"};
inline constexpr std::array<const char*,3> filterModes{"LOW","BAND","HIGH"};
// BANSHEE's MODE dial, clockwise: what the treadle does.
//   VOLUME  a volume pedal: MIN at the heel, full at the toe.
//   SWELL   a volume pedal into the ambience: the note swells in through it and
//           the tail rings on after you heel back. Violin swells and pads.
//   WASH    the treadle is how much ambience; the dry note never moves.
//   HALO    the same, with Wraith's octave halo: a glow above the note.
//   BLOOM   the treadle grows the space: a short room at the heel, a slow,
//           swelling cathedral at the toe.
//   FREEZE  the treadle is how much ambience, and at the toe it hangs: the
//           chord you are on holds while you play over it.
inline constexpr int modeCount=6;
enum SwellMode {Volume,Swell,Wash,HaloMode,BloomMode,Freeze};
inline constexpr std::array<const char*,modeCount> modeNames{"VOLUME","SWELL","WASH","HALO","BLOOM","FREEZE"};
inline constexpr std::array<const char*,modeCount> modeTitles{"Volume","Swell","Wash","Halo","Bloom","Freeze"};
struct Settings {
 std::array<float,Count> value{};
 std::array<bool,3> on{};
 int filterMode=1;bool filterDown=false,filterWah=false;   // WAH: the treadle drives PHANTOM too
 int swellMode=Volume;
 int autoSource=Brain::Pedal,autoShape=Brain::Sine;bool autoSync=true;
 double hostBpm=-1,hostPpq=-1;bool hostPlaying=false;   // from the host each block; none in the standalone
 // STEADY latches BANSHEE at full: no treadle, no AUTO, the ambience at MIX.
 // RISE is momentary: true only while held.
 bool steady=false,rise=false,bypass=false;
 Settings(){for(int i=0;i<Count;++i)value[size_t(i)]=parameters[size_t(i)].initial;}
};
// A volume pedal's taper: half way down is -12 dB, the heel silent.
inline float volumeGain(float amount){amount=amount<0?0:amount>1?1:amount;return amount*amount;}
inline constexpr std::array<const char*,18> presetNames{"Straight Through","Volume Pedal","Violin Swells","Ambient Pad",
 "Harmony Fifth","Octave Down Blend","Detune Double","Whole-Step Drop","Funk Quack","Treadle Wah","Sub Synth Sweep",
 "Eighth-Note Wah","Pick Quack","Eighth-Note Tremolo","Halo Wash","Dynamic Wah","Freeze Drone","Rest Wash"};
inline Settings preset(int index){Settings s;auto& v=s.value;
 if(index==1){s.on[0]=true;s.swellMode=Volume;}
 // Every pick swells in over a quarter note, under a soft hall.
 if(index==2){s.on[0]=true;s.swellMode=Swell;v[SwellMix]=45;v[SwellDecay]=3;
  s.autoSource=Brain::Pick;s.autoShape=Brain::RampUp;s.autoSync=true;v[AutoSpeed]=36;}
 // Short notes dry; a held chord blooms into a long pad.
 if(index==3){s.on[0]=true;s.swellMode=Swell;v[SwellMix]=70;v[SwellDecay]=7;v[SwellMin]=60;v[SwellGlass]=40;
  s.autoSource=Brain::Swell;s.autoShape=Brain::Sine;s.autoSync=true;v[AutoSpeed]=36;}
 if(index==4){s.on[1]=true;v[Interval]=7;v[ShiftMix]=42;v[ShiftTone]=55;}
 if(index==5){s.on[1]=true;v[Interval]=-12;v[ShiftMix]=50;v[ShiftTone]=45;}
 if(index==6){s.on[1]=true;v[Interval]=0;v[Detune]=14;v[ShiftMix]=50;v[ShiftGlide]=0;}
 if(index==7){s.on[1]=true;v[Interval]=-2;v[ShiftMix]=100;v[ShiftTone]=100;v[ShiftGlide]=0;}
 if(index==8){s.on[2]=true;s.filterMode=1;v[FilterSens]=62;v[FilterPeak]=70;v[FilterResponse]=140;v[FilterRange]=30;}
 if(index==9){s.on[2]=true;s.filterWah=true;s.filterMode=1;v[FilterSens]=15;v[FilterPeak]=62;v[FilterRange]=45;v[Treadle]=50;}
 if(index==10){s.on[1]=s.on[2]=true;v[Interval]=-12;v[ShiftMix]=60;v[ShiftTone]=40;s.filterMode=0;v[FilterSens]=70;v[FilterPeak]=78;v[FilterResponse]=260;v[FilterRange]=10;}
 // AUTO presets: the treadle moves itself.
 if(index==11){s.on[2]=true;s.filterWah=true;v[FilterSens]=10;v[FilterPeak]=58;v[FilterRange]=50;
  s.autoSource=Brain::Cycle;s.autoShape=Brain::Sine;s.autoSync=true;v[AutoSpeed]=64;}           // 1/8
 if(index==12){s.on[2]=true;s.filterWah=true;v[FilterSens]=0;v[FilterPeak]=62;v[FilterRange]=45;
  s.autoSource=Brain::Pick;s.autoShape=Brain::RampDown;s.autoSync=true;v[AutoSpeed]=64;}        // open on the pick, closed by the next 1/8
 if(index==13){s.on[0]=true;s.swellMode=Volume;v[SwellMin]=50;
  s.autoSource=Brain::Cycle;s.autoShape=Brain::Sine;s.autoSync=true;v[AutoSpeed]=64;}           // a tremolo in eighths
 if(index==14){s.on[0]=true;s.swellMode=HaloMode;v[Treadle]=70;v[SwellMix]=60;v[SwellDecay]=5;}
 if(index==15){s.on[2]=true;s.filterWah=true;v[FilterSens]=0;v[FilterPeak]=55;v[FilterRange]=50;
  s.autoSource=Brain::Follow;s.autoShape=Brain::Sine;s.autoSync=false;v[AutoSpeed]=55;}
 if(index==16){s.on[0]=true;s.swellMode=Freeze;v[Treadle]=60;v[SwellMix]=65;v[SwellDecay]=6;}
 // The ambience fills the rests: play and it pulls back, stop and it blooms.
 if(index==17){s.on[0]=true;s.swellMode=Wash;v[SwellMix]=65;v[SwellDecay]=4.5f;
  s.autoSource=Brain::Follow;s.autoShape=Brain::RampDown;s.autoSync=false;v[AutoSpeed]=70;}
 return s;
}
}
