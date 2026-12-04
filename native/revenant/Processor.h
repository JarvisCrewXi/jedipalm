#pragma once
#include "../TapTempo.h"
#include "Engine.h"
#include <juce_audio_utils/juce_audio_utils.h>
class RevenantProcessor final:public juce::AudioProcessor {
private:
 bool inChain=false;
 mutable juce::CriticalSection presetLock;juce::String userPresetName;
public:
 bool isHostedInChain() const noexcept {return inChain;}
 explicit RevenantProcessor(bool hostedInChain=false);
 void prepareToPlay(double,int) override;void releaseResources()override{}
 void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&)override;
 void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&)override;
 bool isBusesLayoutSupported(const BusesLayout&)const override;
 juce::AudioProcessorEditor* createEditor()override;bool hasEditor()const override{return true;}
 const juce::String getName()const override{return "Revenant";}
 bool acceptsMidi()const override{return false;}bool producesMidi()const override{return false;}
 // Wraith's longest DECAY is a 10 s RT60, and it starts with the note; a
 // held FREEZE is not a tail.
 double getTailLengthSeconds()const override{return 15;}
 int getNumPrograms()override{return int(revenant::presetNames.size());}
 int getCurrentProgram()override{return program.load();}
 void setCurrentProgram(int)override;
 const juce::String getProgramName(int i)override{return i>=0&&i<getNumPrograms()?revenant::presetNames[size_t(i)]:"";}
 void changeProgramName(int,const juce::String&)override{}
 void setUserPresetName(const juce::String& n){juce::ScopedLock l(presetLock);userPresetName=n.substring(0,100);}
 juce::String getUserPresetName()const{juce::ScopedLock l(presetLock);return userPresetName;}
 void getStateInformation(juce::MemoryBlock&)override;void setStateInformation(const void*,int)override;
 juce::AudioProcessorParameter* getBypassParameter()const override;

 juce::AudioProcessorValueTreeState state;
 revenant::Analysis analysis;
 std::atomic<float> inPeak{0},outPeak{0},wraithPeak{0};
 // What the board is actually running at, once sync and glide are resolved.
 std::atomic<float> liveDelayMs{420},liveTremHz{4.6f},liveBpm{120};
 std::atomic<bool> tempoFromHost{false};
 // The board's own tempo, for when no host sends one: tapped, or set by hand
 // in the TEMPO window. Either way the delay syncs to it.
 void tap() noexcept;
 void setTempo(float bpm) noexcept;
 void syncDelay() noexcept;
 // The Complete Chain's routing, which places each pedal anywhere around the
 // amp (Engine::begin/run/finish): begin once a block, run each group of
 // pedals where it sits, finish once. Blocks no longer than routedCapacity().
 void beginRouted(int samples,bool off);
 void runRouted(juce::AudioBuffer<float>&,const int* pedals,int count,bool firstGroup,bool lastGroup);
 void finishRouted();
 int routedCapacity() const noexcept {return engine.capacity();}

private:
 static juce::AudioProcessorValueTreeState::ParameterLayout layout();
 revenant::Settings settings()const;
 void run(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool);
 revenant::Settings blockSettings(bool off);
 void publish(const revenant::Settings&) noexcept;
 revenant::Settings routed;
 revenant::Engine engine;std::atomic<int> program{0};
 std::array<std::atomic<float>*,revenant::Count> values{};
 std::array<std::atomic<float>*,revenant::switches.size()> toggles{};
 std::atomic<float> *chorusMode=nullptr,*flangerMode=nullptr,*tremMode=nullptr,*delayMode=nullptr;
 std::atomic<float> *tremDiv=nullptr,*delayDiv=nullptr,*tunerDisplay=nullptr;
 std::atomic<float> *tremSync=nullptr,*delaySync=nullptr,*delayPing=nullptr,*tunerMute=nullptr,*bypass=nullptr,*tapBpm=nullptr;
 std::atomic<float> *wraithMode=nullptr,*wraithFreeze=nullptr,*wraithDuck=nullptr;
 std::atomic<double> hostBpm{0};
 jedipalm::TapTempo tapTempo;
 JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RevenantProcessor)
};
