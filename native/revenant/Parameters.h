#pragma once
#include <array>
namespace revenant {
// Stable parameter identities. The board's signal order is Velvet > Chorus >
// Flanger > Delay > Tremolo > Wraith (the Complete Chain can route each pedal
// anywhere around the amp). The tuner is retired (Lifeblood's covers
// it at the front of the chain) but keeps its IDs, so host automation slots
// and old sessions stay where they were; new controls are only ever appended.
enum Param {TunerRef,
 ChorusRate,ChorusDepth,ChorusMix,ChorusTone,
 FlangerRate,FlangerDepth,FlangerRegen,FlangerManual,
 TremRate,TremDepth,TremShape,TremSpread,
 DelayTime,DelayFeedback,DelayMix,DelayTone,DelayMod,
 Input,Output,LegacyCount,VelvetDrive=LegacyCount,VelvetBody,VelvetSmooth,VelvetMix,VelvetEnd,
 // Wraith in its knobs' order on the pedal: MIX, then what shapes the room.
 WraithMix=VelvetEnd,WraithDecay,WraithBloom,WraithShimmer,WraithGlass,WraithEnd,Count=WraithEnd};
struct Info {const char* id;const char* name;float lo,hi,initial,step;const char* unit;float skew=1.f;};
inline constexpr std::array<Info,Count> parameters{{
 {"tunerRef","Tuner reference (retired)",415,466,440,.1f," Hz"},
 {"chorusRate","Rate",.05f,8,.55f,.01f," Hz"},{"chorusDepth","Depth",0,100,42,.1f,"%"},
 {"chorusMix","Mix",0,100,45,.1f,"%"},{"chorusTone","Tone",400,12000,5200,1," Hz"},
 {"flangerRate","Rate",.02f,6,.24f,.01f," Hz"},{"flangerDepth","Depth",0,100,65,.1f,"%"},
 {"flangerRegen","Regen",-95,95,58,.1f,"%"},{"flangerManual","Manual",.15f,10,1.1f,.01f," ms"},
 {"tremRate","Rate",.1f,20,4.6f,.01f," Hz"},{"tremDepth","Depth",0,100,55,.1f,"%"},
 {"tremShape","Shape",0,100,18,.1f,"%"},{"tremSpread","Spread",0,180,0,1,"°"},
 {"delayTime","Time",20,2000,420,1," ms"},{"delayFeedback","Feedback",0,110,34,.1f,"%"},
 {"delayMix","Mix",0,100,30,.1f,"%"},{"delayTone","Tone",600,16000,4200,1," Hz"},
 {"delayMod","Delay mod (retired)",0,100,22,.1f,"%"},
 {"input","Input",-18,18,0,.1f," dB"},{"output","Output",-24,12,0,.1f," dB"},
 {"velvetDrive","Drive",0,100,70,.1f,"%"},{"velvetBody","Scoop",0,100,45,.1f,"%"},
 {"velvetSmooth","Smooth",0,100,35,.1f,"%"},{"velvetMix","Mix",0,100,100,.1f,"%"},
 // MIX is the reverb: zero is none, half the room at its own level, full
 // four times that. Its ID is wraithLevel: Wraith's test builds had a MIX and
 // a LEVEL, and wraithMix in a saved state is how those are recognised. DECAY is an RT60 from a short room to ten seconds, capped
 // so a tail always ends; FREEZE is the way to hold one. Its skew puts the
 // knob's centre near 3 s.
 {"wraithLevel","Mix",0,100,40,.1f,"%"},{"wraithDecay","Decay",.3f,10,3.5f,.01f," s",.5f},
 {"wraithBloom","Bloom",0,100,25,.1f,"%"},{"wraithShimmer","Shimmer",0,100,30,.1f,"%"},{"wraithTone","Glass",0,100,50,.1f,"%"}
}};
inline constexpr std::array<const char*,7> switches{"tunerOn","chorusOn","flangerOn","tremOn","delayOn","velvetOn","wraithOn"};
inline constexpr std::array<const char*,7> switchNames{"Tuner (retired)","Chorus","Flanger","Tremolo","Delay","Velvet","Wraith"};
inline constexpr std::array<const char*,3> wraithModes{"Plate","Hall","Cathedral"};
// Beats per cycle for tremolo, beats per repeat for delay.
inline constexpr std::array<float,6> divisions{2.f,1.f,.75f,.5f,1.f/3.f,.25f};
inline constexpr std::array<const char*,6> divisionNames{"1/2","1/4","1/8.","1/8","1/8T","1/16"};
struct Settings {
 std::array<float,Count> value{};
 std::array<bool,7> on{};
 int chorusMode=0,flangerMode=0,tremMode=0,delayMode=0,tremDiv=1,delayDiv=1,tunerDisplay=0,wraithMode=0;
 bool tremSync=false,delaySync=false,delayPing=false,tunerMute=true,bypass=false,wraithFreeze=false,wraithDuck=false;
 double bpm=120;bool hostPlaying=false;double hostPpq=-1;   // hostPpq: the block's position in quarter notes while the host plays
 Settings(){for(int i=0;i<Count;++i)value[size_t(i)]=parameters[size_t(i)].initial;}
};
inline constexpr std::array<const char*,11> presetNames{"Straight Through","Slow Swirl","Jet Stream","Velvet Shimmer","Ghost Repeats","Velvet Current","Baritone Bloom",
 "Wraith Plate","Chorus Hall","Cathedral Ghosts","Ducked Hall"};
inline Settings preset(int index){Settings s;s.on={false,true,true,true,true};auto& v=s.value;
 if(index==0){s.on={false,false,false,false,false};}
 if(index==1){v[ChorusRate]=.42f;v[ChorusDepth]=55;v[ChorusMix]=58;s.chorusMode=2;s.on[2]=s.on[3]=false;v[DelayMix]=18;v[DelayTime]=380;}
 if(index==2){s.on[3]=false;v[FlangerRate]=.16f;v[FlangerDepth]=88;v[FlangerRegen]=82;s.flangerMode=1;s.on[1]=false;v[DelayMix]=12;}
 if(index==3){v[TremRate]=3.1f;v[TremDepth]=72;v[TremShape]=46;v[TremSpread]=180;s.tremMode=2;s.on[2]=false;v[ChorusMix]=28;v[DelayMix]=22;v[DelayTime]=300;}
 if(index==4){v[DelayTime]=520;v[DelayFeedback]=62;v[DelayMix]=44;v[DelayMod]=48;v[DelayTone]=2600;s.delayMode=1;s.on[2]=s.on[3]=false;v[ChorusMix]=30;}
 if(index==5){s.on={false,false,false,true,false};v[VelvetDrive]=70;v[VelvetBody]=45;v[VelvetSmooth]=35;v[VelvetMix]=100;}
 if(index==6){s.on={false,false,false,true,false};v[VelvetDrive]=60;v[VelvetBody]=70;v[VelvetSmooth]=55;v[VelvetMix]=100;}
 // Wraith presets. They return before the Velvet line below, which only
 // exists to keep the first seven factory tones exactly as they were.
 if(index>=7){
  s.on={};s.on[6]=true;
  if(index==7){s.on[4]=true;v[DelayTime]=380;v[DelayFeedback]=28;v[DelayMix]=16;s.delayMode=1;
   v[WraithMix]=37;v[WraithDecay]=2.6f;v[WraithBloom]=0;v[WraithShimmer]=0;v[WraithGlass]=58;}
  if(index==8){s.on[1]=true;s.chorusMode=1;v[ChorusMix]=30;v[ChorusDepth]=45;s.wraithMode=1;
   v[WraithMix]=41;v[WraithDecay]=4.5f;v[WraithBloom]=20;v[WraithShimmer]=15;v[WraithGlass]=48;}
  if(index==9){s.on[4]=true;v[DelayTime]=520;v[DelayFeedback]=35;v[DelayMix]=18;s.delayMode=0;s.wraithMode=2;
   v[WraithMix]=46;v[WraithDecay]=7.5f;v[WraithBloom]=45;v[WraithShimmer]=55;v[WraithGlass]=44;}
  if(index==10){s.wraithMode=1;s.wraithDuck=true;
   v[WraithMix]=47;v[WraithDecay]=6;v[WraithBloom]=60;v[WraithShimmer]=35;v[WraithGlass]=52;}
  return s;
 }
 s.on[5]=s.on[3];s.on[3]=false; // Preserve the preceding Velvet factory tones.
 return s;
}
}
