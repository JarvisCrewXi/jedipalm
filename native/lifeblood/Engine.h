#pragma once
#include "Parameters.h"
#include "Eq.h"
#include "Analysis.h"
#include "../Tuner.h"
#include <juce_dsp/juce_dsp.h>
namespace lifeblood {
class Engine {
public:
 void prepare(double,int);void process(juce::AudioBuffer<float>&,int,const Settings&) noexcept;
 int latency() const noexcept{return latencySamples;}
 Analysis* analysis=nullptr;
 // Observation only: fed the raw DI ahead of input gain and every stage, so
 // pitch detection sees a clean periodic signal rather than a processed one.
 jedipalm::Tuner tuner;
 float dynamicsPeak=0;
 float reduction=0,lift=0,inputPeak=0,outputPeak=0,guardReduction=0;
private:
 bool sleeping=false,tunerWasOn=false;
 double rate=48000;int maximum=64,latencySamples=0,dryPosition=0;bool first=true;
 std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
 juce::AudioBuffer<float> work,dry,controls,preVisual;
 std::array<juce::SmoothedValue<float>,Count> smooth;
 std::array<juce::SmoothedValue<float>,7> enabled;
 // ECHO and SPACE moved to Revenant; nothing of them runs here.
 std::array<std::vector<float>,2> dryLine;
 std::array<float,2> bass{},airLow{};
 float detector=0,gainDb=0,liftDb=0,guardGain=1,guardHeld=1;int guardHold=0;
 std::array<std::array<EqBand,5>,2> eq;unsigned eqCounter=0;
};
}
