#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"
#include "FactoryPresets.h"

class MonolithProcessor final : public juce::AudioProcessor, private juce::Timer, private juce::AudioProcessorValueTreeState::Listener {
private:
 bool inChain = false;
public:
 bool isHostedInChain() const noexcept { return inChain; }
    explicit MonolithProcessor(bool hostedInChain=false);
    ~MonolithProcessor() override;
    juce::String captureError(int channel=1) const {return engine.captureError(channel);}
    bool captureReady(int channel=1) const noexcept {return engine.captureReady(channel);}
    void visualFrame(monolith::Engine::VisualFrame& frame) const {engine.visualFrame(frame);}
    juce::Result loadIR(int slot,const juce::File&);
    void clearIR(int slot);
    void applyFactoryPreset(int index);
    void setUserPresetName(const juce::String&);
    juce::String currentPresetName() const;
    int currentFactoryPreset() const noexcept {return factoryIndex.load();}
    monolith::IRWaveform irWaveform(int slot) {return engine.customCabinet(slot).waveform();}
    juce::String irName(int slot) {return engine.customCabinet(slot).name();}
    juce::String assetError() const {std::lock_guard lock(assetMessageMutex);return lastAssetError;}
    void prepareToPlay(double,int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override {return true;}
    const juce::String getName() const override {return "Monolith";}
    bool acceptsMidi() const override {return false;}
    bool producesMidi() const override {return false;}
    double getTailLengthSeconds() const override {return 5.0;}
    int getNumPrograms() override {return 1;}
    int getCurrentProgram() override {return 0;}
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override {return "Monolith";}
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;
    juce::AudioProcessorValueTreeState state;
    std::atomic<float> inputMeter{0},outputMeter{0},ampMeter{0};
    std::atomic<double> currentRate{0};
    static bool supported(int p) {return p>=0 && p<monolith::Count ;}
private:
    void timerCallback() override;
    void parameterChanged(const juce::String&,float) override;
    std::atomic<int> baseLatency{0};
public:
    std::atomic<int> transposeLatency{0};std::atomic<float>* pitchModeValue=nullptr;
    int pitchMode() const noexcept {return pitchModeValue&&pitchModeValue->load()>.5f?1:0;}
    // LOW LATENCY's delay as it plays, for the PITCH readout (averaged there).
    float pitchDelayMs() const noexcept {return engine.pitchDelayMs();}
    // LOW LATENCY's delay now while PITCH is on, 0 otherwise or in HI-RES
    // (whose delay is reported to the host): what the Chain's readout adds.
    float liveTransposeMs() const noexcept {return switches[11]->load()>.5f&&pitchMode()==0?engine.pitchDelayMs():0.f;}
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    monolith::Settings settings() const;
    std::atomic<int> factoryIndex{0};
    monolith::Engine engine;
    std::array<std::atomic<float>*,monolith::Count> values{};
    std::array<std::atomic<float>*,15> switches{};
    mutable std::mutex assetMessageMutex;
    juce::String lastAssetError, userPresetName;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MonolithProcessor)
};
