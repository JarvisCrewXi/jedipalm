#pragma once
#include "Engine.h"
#include <juce_audio_utils/juce_audio_utils.h>
class AftermathProcessor final:public juce::AudioProcessor {
private:
 bool inChain = false;
 mutable juce::CriticalSection presetLock;juce::String userPresetName;
public:
 bool isHostedInChain() const noexcept { return inChain; }
 explicit AftermathProcessor(bool hostedInChain=false);
 void prepareToPlay(double,int)override;void releaseResources()override{}
 bool isBusesLayoutSupported(const BusesLayout&)const override;
 void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&)override;void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&)override;
 juce::AudioProcessorEditor* createEditor()override;bool hasEditor()const override{return true;}
 const juce::String getName()const override{return "Aftermath";}bool acceptsMidi()const override{return false;}bool producesMidi()const override{return false;}double getTailLengthSeconds()const override{return .1;}
 int getNumPrograms()override{return int(aftermath::presetNames.size());}int getCurrentProgram()override{return program.load();}void setCurrentProgram(int)override;
 const juce::String getProgramName(int i)override{return i>=0&&i<getNumPrograms()?aftermath::presetNames[size_t(i)]:"";}void changeProgramName(int,const juce::String&)override{}
 void setUserPresetName(const juce::String& n){juce::ScopedLock l(presetLock);userPresetName=n.substring(0,100);}
 juce::String getUserPresetName()const{juce::ScopedLock l(presetLock);return userPresetName;}
 void getStateInformation(juce::MemoryBlock&)override;void setStateInformation(const void*,int)override;
 juce::AudioProcessorParameter* getBypassParameter()const override{return state.getParameter("bypass");}
 juce::AudioProcessorValueTreeState state;aftermath::Analysis analysis;
 // The Complete Chain's AUTO LEVEL (Engine::Held): it drives the held gain.
 aftermath::Engine::Held& autoLevel()noexcept{return engine.held;}const aftermath::Engine::Held& autoLevel()const noexcept{return engine.held;}
 void set(const juce::String&,float);float value(const juce::String& id)const{return state.getRawParameterValue(id)->load();}
private:
 static juce::AudioProcessorValueTreeState::ParameterLayout layout();aftermath::Settings settings()const;void run(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool);
 aftermath::Engine engine;std::atomic<int> program{0};std::array<std::atomic<float>*,aftermath::Count> params{};
 std::array<std::atomic<float>*,6> ons{};std::array<std::atomic<float>*,6> extras{};std::array<std::atomic<float>*,aftermath::maxBands> dyns{},bands{},types{},slopes{};
 JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AftermathProcessor)
};
