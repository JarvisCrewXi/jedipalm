#pragma once
#include "Engine.h"
#include "Looper.h"
#include "../TapTempo.h"
#include "../ui/StandaloneControls.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <limits>
class LifebloodProcessor final:public juce::AudioProcessor,public jedipalm::StandaloneControls {
private:
 bool inChain = false;
 mutable juce::CriticalSection presetLock;juce::String userPresetName;
public:
 bool isHostedInChain() const noexcept { return inChain; }
 explicit LifebloodProcessor(bool hostedInChain=false);
 void prepareToPlay(double,int) override;void releaseResources()override{}
 void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&)override;
 void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&)override;
 bool isBusesLayoutSupported(const BusesLayout&)const override;
 juce::AudioProcessorEditor* createEditor()override;bool hasEditor()const override{return true;}
 const juce::String getName()const override{return "Lifeblood";}bool acceptsMidi()const override{return false;}bool producesMidi()const override{return false;}
 // Without loops the board's longest tail is the sustain lift letting go.
 // Loops play with no input at all, so while there are any the tail never
 // ends; AU has no way to say so, and gets an hour.
 double getTailLengthSeconds()const override{return holdingLoops()?(wrapperType==wrapperType_VST3?std::numeric_limits<double>::infinity():3600.):.5;}
 int getNumPrograms()override{return int(lifeblood::presetNames.size());}int getCurrentProgram()override{return program.load();}
 void setCurrentProgram(int)override;const juce::String getProgramName(int i)override{return i>=0&&i<getNumPrograms()?lifeblood::presetNames[size_t(i)]:"";}void changeProgramName(int,const juce::String&)override{}
 void setUserPresetName(const juce::String& n){juce::ScopedLock l(presetLock);userPresetName=n.substring(0,100);}
 juce::String getUserPresetName()const{juce::ScopedLock l(presetLock);return userPresetName;}
 void getStateInformation(juce::MemoryBlock&)override;void setStateInformation(const void*,int)override;
 juce::AudioProcessorParameter* getBypassParameter()const override;
 jedipalm::Tuner& tuner() noexcept {return engine.tuner;}
 juce::AudioProcessorValueTreeState state;
 lifeblood::Analysis analysis;
 std::atomic<float> inPeak{0},outPeak{0},reduction{0},lift{0},guard{0};

 // LOOPER. Presses arrive on the message thread, from the board or from the
 // Complete Chain's keys.
 void loop(lifeblood::Looper::Cmd,int which=0);
 void tapLoopTempo();
 // The bars LOOP LENGTH records: a fixed choice, or CUSTOM's own number.
 int loopBars()const;
 // EXPORT: writes what the loops play, mixed, as a WAV that loops seamlessly
 // (24-bit, at the session's rate, tempo tagged). Message thread.
 juce::Result exportLoops(const juce::File&);
 const lifeblood::Looper::View& looper()const noexcept{return loopEngine.view();}
 // Message thread, a few times a second: frees finished loop audio, puts the
 // click's switch back to AUTO when the last loop goes, and keeps the
 // standalone app's round trip current.
 void collectLoops(){loopEngine.collect();
  if(hadLoops&&!holdingLoops())if(auto* p=state.getParameter("loopClickOn");p&&p->getValue()!=0.f){p->beginChangeGesture();p->setValueNotifyingHost(0.f);p->endChangeGesture();}
  hadLoops=holdingLoops();
  if(!inChain&&standaloneDevice)if(auto* device=standaloneDevice->getCurrentAudioDevice())setLooperTiming(device->getInputLatencyInSamples()+device->getOutputLatencyInSamples(),0);}
 bool holdingLoops()const noexcept{return loopEngine.view().locked.load(std::memory_order_relaxed);}
 // Where the loops are recorded and played: at the end of the Complete
 // Chain, after the amp, or at Lifeblood's output, before it. It holds while
 // loops exist, since moving it would change every loop already played.
 bool looperAfterAmp()const noexcept{return loopAfterAmp.load(std::memory_order_relaxed);}
 std::atomic<bool> loopTempoFromHost{false};
 // The Complete Chain runs the looper after its last stage when it is set
 // after the amp, and adds the click after everything either way. Alone,
 // Lifeblood does both itself.
 void processLooperAtEnd(juce::AudioBuffer<float>&)noexcept;
 void addLooperClick(juce::AudioBuffer<float>&)noexcept;
 // The device's round trip and the latency of the stages after Lifeblood.
 // The Complete Chain knows both and sets them; alone, neither is known.
 void setLooperTiming(int roundTrip,int laterStages)noexcept{loopRoundTrip.store(roundTrip,std::memory_order_relaxed);loopLaterStages.store(laterStages,std::memory_order_relaxed);}
 // Lifeblood's own standalone app hands over its device, so the looper can
 // line loops up against that device's round trip as the Chain does.
 void attachAudioDevice(juce::AudioDeviceManager* d,std::function<void()> settings)override{standaloneDevice=d;audioSettings=std::move(settings);}
 std::function<void()> audioSettings;
private:
 static juce::AudioProcessorValueTreeState::ParameterLayout layout();lifeblood::Settings settings()const;void run(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool);
 void looperBlock(juce::AudioBuffer<float>&)noexcept;void runLooper(juce::AudioBuffer<float>&)noexcept;
 lifeblood::Engine engine;std::atomic<int> program{0};std::array<std::atomic<float>*,lifeblood::Count> values{};std::array<std::atomic<float>*,6> toggles{};std::atomic<float>* bypass=nullptr,*tunerMute=nullptr,*loopCount=nullptr,*loopPoint=nullptr,*loopClickOn=nullptr;
 lifeblood::Looper loopEngine;lifeblood::LooperSettings loopSettings;
 std::atomic<bool> loopAfterAmp{false};std::atomic<int> loopRoundTrip{0},loopLaterStages{0};
 jedipalm::TapTempo loopTap;
 juce::AudioDeviceManager* standaloneDevice=nullptr;
 bool hadLoops=false;
 juce::TimedCallback collector{[this]{collectLoops();}};
 JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LifebloodProcessor)
};
