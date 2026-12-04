#pragma once
#include <array>

namespace monolith {
enum Parameter { Input, Output, Gate, Tight, Attack, Impact, Body, Focus,
    Transpose, Width, AirCut, Drive, Bass, Mid, Treble, Depth, Presence, Sag,
    Blend, LowCut, HighCut, Boost, Bite, ReverbAmount, Count };
struct ParameterInfo { const char* id; const char* name; float lo, hi, initial, step; bool logarithmic; const char* unit; };
inline constexpr std::array<ParameterInfo, Count> parameters {{
    {"input","Input",-24,24,0,0.1f,false," dB"},
    {"output","Output",-36,12,-6,0.1f,false," dB"},
    {"gate","Gate",-80,-20,-52,0.1f,false," dB"},
    {"tight","Tight",0,100,64,0.1f,false,"%"},
    {"attack","Attack",0,100,38,0.1f,false,"%"},
    {"impact","Impact",0,100,58,0.1f,false,"%"},
    {"body","Low dirt",0,100,24,0.1f,false,"%"},
    {"focus","Focus",70,350,145,1,true," Hz"},
    {"transpose","Transpose",-12,12,0,1,false," st"},
    {"width","Width",0,100,0,0.1f,false,"%"},
    {"airCut","Air cut",4000,16000,16000,1,true," Hz"},
    {"drive","Drive",0,10,6.4f,0.01f,false,""},
    {"bass","Bass",-12,12,-1.5f,0.1f,false," dB"},
    {"mid","Mid",-12,12,2.8f,0.1f,false," dB"},
    {"treble","Treble",-12,12,1.2f,0.1f,false," dB"},
    {"depth","Depth",0,100,42,0.1f,false,"%"},
    {"presence","Presence",0,100,56,0.1f,false,"%"},
    {"sag","Sag",0,100,12,0.1f,false,"%"},
    {"blend","Blend",0,100,35,0.1f,false,"%"},
    {"lowCut","Low cut",20,200,65,1,true," Hz"},
    {"highCut","High cut",2000,16000,8500,1,true," Hz"},
    {"boost","Boost",0,18,0,0.1f,false," dB"},
    {"bite","Bite",0,100,0,0.1f,false,"%"},
    {"reverb","Reverb",0,10,0,0.01f,false,""}
}};
// Cabinet choices in host order. Custom IR keeps index 3 from when there were
// three factory cabinets; later ones are appended so saved values keep meaning.
inline constexpr int cabChoices = 6, customCab = 3, factoryCabs = 5;
inline constexpr std::array<const char*, cabChoices> cabNames {
    "Obelisk / synthetic", "Basalt / synthetic", "Hollow / synthetic", "Custom IR",
    "Granite / 4x12 closed", "Cedar / 2x12 open" };
// Factory cabinet (0-4) behind a choice, -1 for Custom IR; and back.
constexpr int factoryCab(int choice) noexcept { return choice == customCab ? -1 : choice < customCab ? choice : choice - 1; }
constexpr int cabChoice(int factory) noexcept { return factory < customCab ? factory : factory + 1; }
struct Settings {
    std::array<float, Count> value {};
    bool condition = true, weight = true, amp = true, cab = true, enabled = true;
    bool phaseA = false, phaseB = false, pitchOn = false, cabOffA = false, cabOffB = false;
    // DSP channel IDs remain 0=CH2, 1=CH3; new captures are 2=CH1, 3=CH1.5.
    int cabA = 0, cabB = 1, voice = 0, reverbType = 0, ampChannel = 0;
    // 0 = Quality captures, 1 = CPU Efficiency captures (EngineMode.h).
    int engineMode = 0;
    // Transpose: 0 LOW LATENCY (FastPitch, 10 to 20 ms), 1 HI-RES (the spectral transposer, 53 ms).
    int pitchMode = 0;
    Settings() { for (int i=0;i<Count;++i) value[i]=parameters[i].initial; }
};
}
