#pragma once
#include <array>
namespace aftermath {
enum Param { F1,F2,F3,F4,F5,G1,G2,G3,G4,G5,Q1,Q2,Q3,Q4,Q5,T1,T2,T3,T4,T5,Threshold,Ratio,Attack,Release,Mix,Makeup,Body,Bite,Tone,DensityMix,Width,LowFocus,Balance,Leveler,Drive,Ceiling,LegacyCount=36,F6=LegacyCount,F7,F8,F9,F10,G6,G7,G8,G9,G10,Q6,Q7,Q8,Q9,Q10,T6,T7,T8,T9,T10,A1,A2,A3,A4,A5,A6,A7,A8,A9,A10,R1,R2,R3,R4,R5,R6,R7,R8,R9,R10,ExistingCount,Strength=ExistingCount,Weight,Grind,PreviousCount,DestructionMix=PreviousCount,Grit,ImpactPunch,ImpactSustain,ImpactFocus,ImpactMix,Count };
struct Parameter {const char* id;const char* name;const char* unit;float lo,hi,step,initial,mid=0;};
inline constexpr std::array<Parameter,Count> parameters{{
 {"freq1","Band 1 frequency"," Hz",20,20000,1,80,1000},{"freq2","Band 2 frequency"," Hz",20,20000,1,250,1000},{"freq3","Band 3 frequency"," Hz",20,20000,1,850,1000},{"freq4","Band 4 frequency"," Hz",20,20000,1,2600,1000},{"freq5","Band 5 frequency"," Hz",20,20000,1,8000,1000},
 {"gain1","Band 1 gain"," dB",-18,18,.1f,0},{"gain2","Band 2 gain"," dB",-18,18,.1f,0},{"gain3","Band 3 gain"," dB",-18,18,.1f,0},{"gain4","Band 4 gain"," dB",-18,18,.1f,0},{"gain5","Band 5 gain"," dB",-18,18,.1f,0},
 {"q1","Band 1 Q","",.2f,10,.01f,.7f},{"q2","Band 2 Q","",.2f,10,.01f,1},{"q3","Band 3 Q","",.2f,10,.01f,1},{"q4","Band 4 Q","",.2f,10,.01f,1},{"q5","Band 5 Q","",.2f,10,.01f,.7f},
 {"dynThreshold1","Band 1 dynamic threshold"," dBFS",-60,0,.1f,-24},{"dynThreshold2","Band 2 dynamic threshold"," dBFS",-60,0,.1f,-24},{"dynThreshold3","Band 3 dynamic threshold"," dBFS",-60,0,.1f,-24},{"dynThreshold4","Band 4 dynamic threshold"," dBFS",-60,0,.1f,-24},{"dynThreshold5","Band 5 dynamic threshold"," dBFS",-60,0,.1f,-24},
 {"threshold","Threshold"," dB",-48,0,.1f,-18},{"ratio","Ratio"," : 1",1,10,.1f,2},{"attack","Attack"," ms",.2f,100,.1f,30,15},{"release","Release"," ms",20,1000,1,120,180},{"mix","Parallel mix"," %",0,100,.1f,70},{"makeup","Makeup"," dB",-12,12,.1f,0},
 {"body","Body"," %",0,100,.1f,15},{"bite","Bite"," %",0,100,.1f,10},{"tone","Tone"," %",0,100,.1f,50},{"densityMix","Density mix"," %",0,100,.1f,20},
 {"width","Width"," %",0,200,.1f,100},{"lowFocus","Low focus"," Hz",20,400,1,120},{"balance","Balance"," %",-100,100,.1f,0},
 {"leveler","Leveler"," %",0,100,.1f,0},{"drive","Limit drive"," dB",0,18,.1f,0},{"ceiling","Ceiling"," dBTP",-12,-.1f,.1f,-1} ,
 {"freq6","Band 6 frequency"," Hz",20.0f,20000.0f,1.0f,1000.0f,1000.0f},
 {"freq7","Band 7 frequency"," Hz",20.0f,20000.0f,1.0f,1000.0f,1000.0f},
 {"freq8","Band 8 frequency"," Hz",20.0f,20000.0f,1.0f,1000.0f,1000.0f},
 {"freq9","Band 9 frequency"," Hz",20.0f,20000.0f,1.0f,1000.0f,1000.0f},
 {"freq10","Band 10 frequency"," Hz",20.0f,20000.0f,1.0f,1000.0f,1000.0f},
 {"gain6","Band 6 gain"," dB",-18.0f,18.0f,0.1f,0.0f,0.0f},
 {"gain7","Band 7 gain"," dB",-18.0f,18.0f,0.1f,0.0f,0.0f},
 {"gain8","Band 8 gain"," dB",-18.0f,18.0f,0.1f,0.0f,0.0f},
 {"gain9","Band 9 gain"," dB",-18.0f,18.0f,0.1f,0.0f,0.0f},
 {"gain10","Band 10 gain"," dB",-18.0f,18.0f,0.1f,0.0f,0.0f},
 {"q6","Band 6 Q","",0.2f,10.0f,0.01f,1.0f,0.0f},
 {"q7","Band 7 Q","",0.2f,10.0f,0.01f,1.0f,0.0f},
 {"q8","Band 8 Q","",0.2f,10.0f,0.01f,1.0f,0.0f},
 {"q9","Band 9 Q","",0.2f,10.0f,0.01f,1.0f,0.0f},
 {"q10","Band 10 Q","",0.2f,10.0f,0.01f,1.0f,0.0f},
 {"dynThreshold6","Band 6 dynamic threshold"," dBFS",-60.0f,0.0f,0.1f,-24.0f,0.0f},
 {"dynThreshold7","Band 7 dynamic threshold"," dBFS",-60.0f,0.0f,0.1f,-24.0f,0.0f},
 {"dynThreshold8","Band 8 dynamic threshold"," dBFS",-60.0f,0.0f,0.1f,-24.0f,0.0f},
 {"dynThreshold9","Band 9 dynamic threshold"," dBFS",-60.0f,0.0f,0.1f,-24.0f,0.0f},
 {"dynThreshold10","Band 10 dynamic threshold"," dBFS",-60.0f,0.0f,0.1f,-24.0f,0.0f},
 {"eqAttack1","Band 1 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack2","Band 2 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack3","Band 3 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack4","Band 4 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack5","Band 5 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack6","Band 6 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack7","Band 7 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack8","Band 8 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack9","Band 9 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqAttack10","Band 10 envelope attack"," ms",1.0f,200.0f,0.1f,8.0f,20.0f},
 {"eqRelease1","Band 1 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease2","Band 2 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease3","Band 3 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease4","Band 4 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease5","Band 5 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease6","Band 6 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease7","Band 7 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease8","Band 8 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease9","Band 9 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"eqRelease10","Band 10 envelope release"," ms",20.0f,1500.0f,1.0f,120.0f,200.0f},
 {"destructionStrength","Strength"," %",0,100,.1f,0},
 {"destructionWeight","Weight"," %",0,100,.1f,50},
 {"destructionGrind","Grind"," %",0,100,.1f,40},
 {"destructionMix","Destruction Mix"," %",0,100,.1f,100},
 {"destructionGrit","Grit"," %",0,100,.1f,0},
 {"impactPunch","Punch"," %",-100,100,.1f,0},
 {"impactSustain","Sustain"," %",-100,100,.1f,0},
 {"impactFocus","Focus"," %",0,100,.1f,50},
 {"impactMix","Impact Mix"," %",0,100,.1f,100}
}};
inline constexpr std::array<const char*,6> unitIDs{"sculptOn","glueOn","densityOn","dimensionOn","finishOn","impactOn"};
inline constexpr std::array<const char*,6> unitNames{"Sculpt","Glue","Density","Destruction","Finish","Impact"};
inline constexpr int maxBands=10;
inline constexpr std::array<const char*,maxBands> dynIDs{"dynamic1","dynamic2","dynamic3","dynamic4","dynamic5","dynamic6","dynamic7","dynamic8","dynamic9","dynamic10"};
inline constexpr std::array<const char*,maxBands> bandIDs{"bandOn1","bandOn2","bandOn3","bandOn4","bandOn5","bandOn6","bandOn7","bandOn8","bandOn9","bandOn10"};
inline constexpr std::array<const char*,maxBands> typeIDs{"filterType1","filterType2","filterType3","filterType4","filterType5","filterType6","filterType7","filterType8","filterType9","filterType10"};
inline constexpr std::array<const char*,maxBands> slopeIDs{"slope1","slope2","slope3","slope4","slope5","slope6","slope7","slope8","slope9","slope10"};
inline constexpr std::array<int,maxBands> freqParams{F1,F2,F3,F4,F5,F6,F7,F8,F9,F10};
inline constexpr std::array<int,maxBands> gainParams{G1,G2,G3,G4,G5,G6,G7,G8,G9,G10};
inline constexpr std::array<int,maxBands> qParams{Q1,Q2,Q3,Q4,Q5,Q6,Q7,Q8,Q9,Q10};
inline constexpr std::array<int,maxBands> thresholdParams{T1,T2,T3,T4,T5,T6,T7,T8,T9,T10};
inline constexpr std::array<int,maxBands> attackParams{A1,A2,A3,A4,A5,A6,A7,A8,A9,A10};
inline constexpr std::array<int,maxBands> releaseParams{R1,R2,R3,R4,R5,R6,R7,R8,R9,R10};
enum FilterType { Bell,LowShelf,HighShelf,LowCut,HighCut,Notch,EnvelopeLowCut,EnvelopeHighCut };
inline constexpr std::array<const char*,8> filterNames{"Bell","Low shelf","High shelf","Low cut","High cut","Notch","Envelope low cut","Envelope high cut"};

inline constexpr std::array<const char*,6> presetNames{"First Light","Iron Covenant","Deep Horizon","Lead Ascendant","Velvet Steel","Destruction"};
struct Settings {std::array<float,Count> v{};std::array<bool,6> on{true,true,true,true,true,true};std::array<bool,maxBands> dynamic{},bandOn{true,true,true,true,true};std::array<int,maxBands> type{},slope{};int character=1;bool destruction=true,bypass=false,match=false,mono=false,autoRelease=true;Settings(){for(int i=0;i<Count;++i)v[size_t(i)]=parameters[size_t(i)].initial;}};
inline Settings preset(int i){Settings s;if(i==1){s.v[G2]=-2.5f;s.v[G4]=-2;s.dynamic[3]=true;s.v[Threshold]=-24;s.v[Ratio]=3;s.v[Body]=35;s.v[Bite]=25;s.v[DensityMix]=35;s.v[Drive]=3;}
 if(i==2){s.v[G1]=-1;s.v[G5]=1;s.v[Width]=135;s.v[LowFocus]=160;s.v[Mix]=50;s.v[Drive]=1;}
 if(i==3){s.v[G3]=1.5f;s.v[G4]=-2;s.dynamic[3]=true;s.v[Leveler]=55;s.v[Attack]=12;s.v[Makeup]=1;s.v[Body]=30;s.v[Drive]=2;}
 if(i==4){s.character=0;s.v[Body]=40;s.v[Bite]=5;s.v[DensityMix]=35;s.v[G5]=-1.5f;s.v[Threshold]=-26;s.v[Ratio]=1.5f;s.v[Release]=250;}
 if(i==5){s.v[Strength]=35;s.v[Weight]=65;s.v[Grind]=55;s.v[DensityMix]=10;s.v[Mix]=35;s.v[Drive]=0;}
 return s;}
}
