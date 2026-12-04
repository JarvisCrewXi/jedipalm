#pragma once
#include "Parameters.h"
#include "AdvancedFilter.h"
#include "Analysis.h"
#include "Destruction.h"
#include "NoteGrit.h"
#include "Impact.h"
#include "../lifeblood/Eq.h"
#include <juce_dsp/juce_dsp.h>
#include <atomic>
namespace aftermath {
class Engine {
public:
 void prepare(double,int);void process(juce::AudioBuffer<float>&,int,const Settings&)noexcept;
 int latency()const noexcept{return delaySamples;}
 Analysis* analysis=nullptr;
 std::atomic<bool> recalled{false};   // set by a preset recall: the leveler and Level Match settle fast
 // The Complete Chain's AUTO LEVEL, in place of the leveler: one steady gain
 // before the limiter, never riding the notes. The chain says how loud the
 // settings playing now are when it already knows (known, loudness), and
 // moves epoch on whenever the settings change; for settings it does not
 // know, this listens to the playing, eases over once and, after eight
 // seconds of it, locks and reports what it heard (learned, learnedEpoch).
 struct Held {
  std::atomic<bool> active{false},on{true},known{false},fresh{false},paused{false};
  std::atomic<float> loudness{target};   // LUFS at the leveler, for the settings now
  std::atomic<int> epoch{0},learnedEpoch{-1};
  std::atomic<float> learned{target},gainDb{0};
  static constexpr float target=-16.f,range=15.f;
  static constexpr int provisional=4,lock=80;   // 100 ms blocks of playing
 } held;
private:
 // AUTO LEVEL's own state: K-weighting at the 4x rate, the playing heard
 // since the settings changed, and the gain gliding to where it belongs.
 std::array<std::array<lifeblood::EqBand,2>,2> heldWeighting;
 int heldEpoch=-1,heldBlocks=0,heldCount=0,blockLength=19200;double heldSum=0,blockEnergy=0;bool heldLocked=false;
 float heldDb=0,heldGoal=0,heldCoeff=0;
 void heldBlock(int samples) noexcept;
 float heldStep(float ms) const noexcept{return ms<=0?0.f:float(std::exp(-1./(osRate*.001*ms)));}
 bool sleeping=false,meteringActive=false;
 Destruction destruction;
 Impact impact;
 std::array<NoteGrit,2> noteGrit;
 using Biquad=lifeblood::EqBand;
 double rate=48000,osRate=192000;int maximum=256,look=384,delaySamples=0,dryAt=0,lookAt=0;bool first=true;int settleLeft=0;unsigned counter=0;long long sampleIndex=0;
 std::unique_ptr<juce::dsp::Oversampling<float>> os,peakOS;
 juce::AudioBuffer<float> work,dry,visual;
 std::array<juce::SmoothedValue<float>,Count> smooth;
 std::array<juce::SmoothedValue<float>,6> enabled;juce::SmoothedValue<float> bypassMix,monoMix;std::array<juce::SmoothedValue<float>,3> voiceMix;
 std::array<std::array<AdvancedFilter,maxBands>,2> eq;std::array<std::array<Biquad,maxBands>,2> detector;
 std::array<juce::SmoothedValue<float>,maxBands> bandWet;
 std::array<std::array<Biquad,2>,2> weighting;
 std::array<float,maxBands> bandEnv{},actualGain{},actualWet{},envelopeAmount{};
 std::array<std::vector<float>,2> dryLine,lookLine;
 std::vector<float> gainLine;int gainAt=0;double gainSum=0;std::vector<float> peaks;std::vector<long long> times;int head=0,tail=0,queueSize=0;
 std::array<float,2> bodyLow{},biteLow{},dcIn{},dcOut{};
 float sideLow=0,compEnv=0,compDb=0,levelEnv=0,levelDb=0,inputEnv=0,wetEnv=0,matchDb=0,postEnv=0,cutDb=0,limitGain=1,ceilingSmooth=1;
 double corrL=0,corrR=0,corrLR=0,loudSum=0;std::vector<double> loudWindow;size_t loudAt=0;
 void bandpass(Biquad&,float,float)noexcept;
 float coeff(float ms)const noexcept{return float(std::exp(-1./(osRate*.001*ms)));}
};
}
