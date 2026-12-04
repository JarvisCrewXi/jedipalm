#pragma once
#include "Engine.h"
#include <juce_audio_utils/juce_audio_utils.h>
class SpectreProcessor final:public juce::AudioProcessor {
private:
 bool inChain=false;
 mutable juce::CriticalSection presetLock;juce::String userPresetName;
public:
 bool isHostedInChain() const noexcept {return inChain;}
 explicit SpectreProcessor(bool hostedInChain=false);
 void prepareToPlay(double,int) override;void releaseResources()override{}
 void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&)override;
 void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&)override;
 bool isBusesLayoutSupported(const BusesLayout&)const override;
 juce::AudioProcessorEditor* createEditor()override;bool hasEditor()const override{return true;}
 const juce::String getName()const override{return "Spectre";}
 // An expression pedal's MIDI CC drives the treadle.
 bool acceptsMidi()const override{return true;}bool producesMidi()const override{return false;}
 double getTailLengthSeconds()const override{return 12;}   // BANSHEE's longest ambience
 int getNumPrograms()override{return int(spectre::presetNames.size());}
 int getCurrentProgram()override{return program.load();}
 void setCurrentProgram(int)override;
 const juce::String getProgramName(int i)override{return i>=0&&i<getNumPrograms()?spectre::presetNames[size_t(i)]:"";}
 void changeProgramName(int,const juce::String&)override{}
 void setUserPresetName(const juce::String& n){juce::ScopedLock l(presetLock);userPresetName=n.substring(0,100);}
 juce::String getUserPresetName()const{juce::ScopedLock l(presetLock);return userPresetName;}
 void getStateInformation(juce::MemoryBlock&)override;void setStateInformation(const void*,int)override;
 juce::AudioProcessorParameter* getBypassParameter()const override;
 // The Complete Chain: one block with the chain's dry DI as the ears' key
 // (lined up with the stages before Spectre), in place of the sidechain bus.
 void processInChain(juce::AudioBuffer<float>&,juce::MidiBuffer&,const juce::AudioBuffer<float>* key,bool bypassed);
 // The Complete Chain's routing, which places each pedal anywhere around the
 // amp (Engine::begin/run/finish): begin once a block with the dry DI for the
 // ears, run each group of pedals where it sits, finish once. Blocks no
 // longer than routedCapacity().
 void beginRouted(int samples,juce::MidiBuffer&,const juce::AudioBuffer<float>* key,bool off);
 void runRouted(juce::AudioBuffer<float>&,const int* pedals,int count,bool firstGroup,bool lastGroup);
 void finishRouted();
 int routedCapacity() const noexcept {return engine.capacity();}

 juce::AudioProcessorValueTreeState state;
 std::atomic<float> inPeak{0},outPeak{0};
 // What the pedals are doing now, for the screens.
 std::atomic<float> swellAmount{0},swellGain{1},ambiencePeak{0},decayNow{4},doppelShift{0},lagMs{0};std::atomic<bool> frozen{false};
 std::atomic<bool> bansheeActive{false},doppelActive{false},phantomActive{false};
 std::atomic<float> filterHz{400},filterSweep{0};
 // Where the treadle is (0..1) whoever moves it, picks AUTO has heard, and the tempo it keeps.
 std::atomic<bool> keyActive{false};   // AUTO and PHANTOM are listening to the sidechain
 std::atomic<float> treadleNow{0},tempoNow{120};std::atomic<unsigned> picks{0};std::atomic<bool> tempoLocked{false},tempoFromHost{false};
 // TAP, from the message thread: sets the tempo from the last few taps.
 void tap();
 // RISE, held: momentary, so never saved and never automated.
 std::atomic<bool> riseHeld{false};
 // Expression pedal: the MIDI CC that moves the treadle (-1: none), whether
 // the next CC moved is to become it, and the last value seen (-1: none yet).
 std::atomic<int> expressionCC{11},lastExpression{-1};
 std::atomic<bool> learning{false};
 // A preset: its settings, but the pedal learned on this rig stays. Only a
 // session (setStateInformation) brings back the CC it was saved with.
 void loadPresetState(const void* data,int bytes){const int cc=expressionCC.load();setStateInformation(data,bytes);expressionCC=cc;}
 // Moves the treadle from anything but the audio thread.
 void setTreadle(float percent);
 // Hands the last expression-pedal value to the treadle parameter (the
 // message-thread timer calls this; a test can too).
 void postExpression();

private:
 static juce::AudioProcessorValueTreeState::ParameterLayout layout();
 spectre::Settings blockSettings(juce::MidiBuffer&,bool off,int samples);
 void publish() noexcept;
 spectre::Settings routed;
 spectre::Settings settings()const;
 void run(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool,const juce::AudioBuffer<float>* key=nullptr);
 void readExpression(const juce::MidiBuffer&) noexcept;
 spectre::Engine engine;juce::AudioBuffer<float> keyBuffer;std::atomic<int> program{0};
 std::array<std::atomic<float>*,spectre::Count> values{};
 std::array<std::atomic<float>*,spectre::switches.size()> toggles{};
 std::atomic<float> *swellMode=nullptr,*bypass=nullptr,*filterMode=nullptr,*filterDown=nullptr,*filterWah=nullptr;
 std::atomic<float> *autoSource=nullptr,*autoShape=nullptr,*autoSync=nullptr,*swellSteady=nullptr;
 std::vector<double> taps;
 // A CC's value reaches the engine in the block it arrives, and the parameter
 // (so the host and the screen) a moment later: a message-thread timer posts
 // it, since the audio thread must not.
 std::atomic<float> pendingTreadle{-1};
 float heldTreadle=-1;int heldBlocks=0;   // audio thread: the CC's value until the parameter catches up
 struct Poster:juce::Timer {SpectreProcessor& owner;explicit Poster(SpectreProcessor& o):owner(o){startTimerHz(60);}void timerCallback()override;} poster{*this};
 JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpectreProcessor)
};
