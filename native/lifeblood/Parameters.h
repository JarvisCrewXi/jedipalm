#pragma once
#include <array>
namespace lifeblood {
// Stable parameter identities. ECHO and SPACE moved to Revenant (its DELAY
// and WRAITH); their IDs stay, marked retired and inert, so host automation
// slots and old sessions keep their places. New controls are only appended.
enum Param {Input,Warmth,Body,Air,Compress,Sustain,Attack,Release,CompMix,Makeup,Floor,Time,Feedback,DelayMix,Tone,Space,Duck,Output,Bass,Mid,Treble,LowMidGain,HighMidGain,Freq1,Freq2,Freq3,Freq4,Freq5,Q1,Q2,Q3,Q4,Q5,TunerRef,
 LoopTempo,LoopClick,LoopLevel1,LoopLevel2,LoopLevel3,LoopLevel4,Count};
struct Info {const char* id;const char* name;float lo,hi,initial,step;const char* unit;};
inline constexpr std::array<Info,Count> parameters{{
 {"input","Input",-18,18,0,.1f," dB"},{"warmth","Warmth",0,10,1,.01f,""},
 {"body","Body",-6,6,0,.1f," dB"},{"air","Air",-6,6,0,.1f," dB"},
 {"compress","Compression",0,10,3,.01f,""},{"sustain","Sustain",0,10,3,.01f,""},
 {"attack","Attack",1,60,12,1," ms"},{"release","Release",60,1000,220,1," ms"},
 {"compMix","Parallel",0,100,80,.1f,"%"},{"makeup","Makeup",0,12,0,.1f," dB"},
 {"floor","Tail floor",-90,-40,-72,1," dB"},
 {"time","Echo time (retired)",40,1000,320,1," ms"},{"feedback","Echo repeats (retired)",0,75,25,.1f,"%"},
 {"delayMix","Echo (retired)",0,10,0,.01f,""},{"tone","Echo tone (retired)",800,10000,3800,1," Hz"},
 {"space","Reverb (retired)",0,10,0,.01f,""},{"duck","Ducking (retired)",0,100,40,1,"%"},
 {"output","Output",-24,12,0,.1f," dB"},
 {"eqBass","Bass",-12,12,0,.1f," dB"},{"eqMid","Mid",-12,12,0,.1f," dB"},{"eqTreble","Treble",-12,12,0,.1f," dB"},
 {"eqLowMid","Low mid",-12,12,0,.1f," dB"},{"eqHighMid","High mid",-12,12,0,.1f," dB"},
 {"eqFreq1","Band 1 frequency",20,20000,120,1," Hz"},{"eqFreq2","Band 2 frequency",20,20000,350,1," Hz"},
 {"eqFreq3","Band 3 frequency",20,20000,850,1," Hz"},{"eqFreq4","Band 4 frequency",20,20000,2400,1," Hz"},{"eqFreq5","Band 5 frequency",20,20000,4200,1," Hz"},
 {"eqQ1","Band 1 slope",.2f,1,1,.01f,""},{"eqQ2","Band 2 Q",.2f,12,.8f,.01f,""},
 {"eqQ3","Band 3 Q",.2f,12,.8f,.01f,""},{"eqQ4","Band 4 Q",.2f,12,.8f,.01f,""},{"eqQ5","Band 5 slope",.2f,1,1,.01f,""},
 {"tunerRef","Reference",415,466,440,.1f," Hz"},
 // LOOPER. Its tempo is the click's and the first loop's, and holds while
 // loops exist; each loop's level is a gain, 100% as it was played.
 {"loopTempo","Loop tempo",40,240,120,.1f," BPM"},{"loopClick","Click",0,100,60,1,"%"},
 {"loopLevel1","Loop 1 level",0,150,100,.1f,"%"},{"loopLevel2","Loop 2 level",0,150,100,.1f,"%"},
 {"loopLevel3","Loop 3 level",0,150,100,.1f,"%"},{"loopLevel4","Loop 4 level",0,150,100,.1f,"%"}
}};
inline constexpr int PresetEnd=LoopTempo;   // presets shape the tone, never the looper's tempo or levels
inline constexpr std::array<int,5> eqGains{Bass,LowMidGain,Mid,HighMidGain,Treble};
inline constexpr std::array<const char*,6> switches{"preOn","compOn","delayOn","spaceOn","guardOn","tunerOn"};
inline constexpr std::array<const char*,6> switchNames{"Preamp","Dynamics","Echo enabled (retired)","Reverb enabled (retired)","Peak guard","Tuner"};
// A board that mutes the moment it loads is a bad first impression, so the
// tuner is the one stage that starts disengaged.
inline constexpr std::array<bool,6> switchDefaults{true,true,true,true,true,false};
inline constexpr int TunerSwitch=5;
inline constexpr std::array<int,5> loopBarChoices{1,2,4,8,16};
inline constexpr std::array<const char*,5> loopBarNames{"1 bar","2 bars","4 bars","8 bars","16 bars"};
// 3.1: LOOP LENGTH's sixth choice, CUSTOM, records loopBarsCustom bars.
inline constexpr int LoopBarsCustom=5,customBarsMax=16;
struct Settings {
 std::array<float,Count> value{};std::array<bool,6> on{true,true,true,true,true,false};bool bypass=false,eqEnabled=true,tunerMute=true;
 Settings(){for(int i=0;i<Count;++i)value[size_t(i)]=parameters[size_t(i)].initial;}
};
inline constexpr std::array<const char*,5> presetNames{"DI Foundation","Clean Bloom","Long String","Warm Push","Even Loops"};
inline Settings preset(int index){Settings s;auto& v=s.value;
 if(index==1){v[Warmth]=2;v[Body]=1;v[Air]=.5f;v[Sustain]=5;v[Compress]=4;}
 if(index==2){v[Sustain]=8;v[Compress]=6;v[CompMix]=100;v[Release]=360;}
 if(index==3){v[Warmth]=4.5f;v[Body]=1.5f;v[Air]=-.5f;v[Sustain]=4;v[Compress]=3.5f;}
 // Steady levels for layering: firmer compression, so one loud strum does not
 // stand out every time the loop comes round.
 if(index==4){v[Compress]=6.5f;v[Sustain]=3;v[Attack]=8;v[Release]=280;v[CompMix]=90;v[Makeup]=2;}
 return s;
}
}
