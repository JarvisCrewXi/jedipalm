#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Parameters.h"
#include "CabinetSlot.h"
#include "Reverb.h"
#include "Pitch.h"
#include "FastPitch.h"
#include "CapturedChannel.h"

namespace monolith {
// Coefficient updates are values, not heap-owning JUCE coefficient objects.
struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
    enum Type { HP, LP, Peak };
    // Cache coefficient inputs only; never cache the running audio state.
    double cachedRate=0,cachedHz=0,cachedQ=0,cachedDb=0;
    Type cachedType=HP;
    bool coefficientsValid=false;
    void set(Type, double rate, double frequency, double q, double db=0);
    float tick(float x) noexcept;
    void reset() noexcept { z1=z2=0; }
};
class Engine {
public:
    void prepare(double sampleRate, int maximumBlock);
    void reset();
    void process(juce::AudioBuffer<float>&, int inputChannels, const Settings&) noexcept;
    // Reference mode for regression/benchmark comparison; set off the callback.
    void setIdleOptimizationEnabled(bool enabled) noexcept { idleOptimization=enabled; }
    // Factory cabinet impulse (index 0 to factoryCabs-1, see factoryCab()) at a
    // host rate; the convolution, the preview and the checks all use it.
    static juce::AudioBuffer<float> syntheticCab(int index, double rate);
    static IRWaveform syntheticWaveform(int index,double rate) {return IRWaveform::from(syntheticCab(index,rate),rate);}
    juce::String captureError(int selected=1) const {return selected==2?cleanCapture.error():selected==3?mildCapture.error():capture.error();}
    bool captureReady(int selected=1) const noexcept {return selected==0 || (selected==2?cleanAvailable.load():selected==3?mildAvailable.load():captureAvailable.load());}
    int latency() const noexcept { return latencySamples; }
    // What transpose adds: HI-RES's fixed 53 ms; LOW LATENCY reports none, as hardware does (it wanders 3 to 26 ms).
    int pitchLatency(int mode=1) const noexcept {return mode==1?pitch.latency():0;}
    float pitchDelayMs() const noexcept {return pitchModeNow==0?fastDelay.load(std::memory_order_relaxed):float(pitch.latency())*1000.f/float(sampleRateNow);}
    float ampPeak() const noexcept {return lastAmpPeak;}
    struct VisualFrame {std::array<float,256> a{},b{};};
    void visualFrame(VisualFrame&) const noexcept;
    float inputPeak() const noexcept { return lastInputPeak; }
    float outputPeak() const noexcept { return lastOutputPeak; }
    CabinetSlot& customCabinet(int slot) { return customCabinets.at(static_cast<size_t>(slot)); }
private:
    struct Channel {
        Biquad tight, bass, mid, treble, presence, lowCut, highCut, boostTone, biteHP, biteLP, weightFilter, air;
        float detector=0, gateGain=0, fast=0, slow=0, low=0, weightLow=0, sag=0, dcIn=0, dcOut=0;
        bool gateOpen=false;
    };
    void processChunk(juce::AudioBuffer<float>&, int offset, int count, int inputs, const Settings&) noexcept;
    CapturedChannel capture,cleanCapture,mildCapture;
    std::atomic<bool> cleanAvailable{false},mildAvailable{false};
    std::array<juce::SmoothedValue<float>,4> channelWeights;
    juce::AudioBuffer<float> cleanAudio,mildAudio;
    std::atomic<bool> captureAvailable{false};
    std::array<float,4> channelTrimGain{1.f,1.f,1.f,1.f};
    bool firstChannelBlock=true;
    bool idleOptimization=true,wetSleeping=false;
    int bypassDrain=0,drainSamples=0;
    std::array<int,3> captureDrain{};
    juce::AudioBuffer<float> captureAudio,captureControls;
    std::array<std::vector<float>,2> channelDelay;
    int channelDelayPosition=0;
    double rate=48000;
    int maximum=512, latencySamples=0, coefficientCounter=0;
    std::array<Channel,2> channel;
    std::array<juce::SmoothedValue<float>,Count> smooth;
    std::vector<float> widthDelay;
    int widthPosition=0;
    Biquad widthHP,widthLP;
    Reverb reverb;
    Pitch pitch;FastPitch fastPitch;int pitchModeNow=-1;std::atomic<float> fastDelay{0};double sampleRateNow=48000;
    juce::SmoothedValue<float> pitchMix;
    bool pitchWasOn=false,firstPitchBlock=true,pitchWanted=false;int pitchWarm=0,transposedDelay=0;
    std::array<std::atomic<float>,256> scopeA{},scopeB{};
    std::atomic<int> scopePosition{0};
    int scopeCounter=0;
    juce::SmoothedValue<float> conditionMix, weightMix, ampMix, cabMix, enabledMix, polarityA, polarityB, voiceMix;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    std::array<juce::dsp::Convolution,factoryCabs> cabinets;
    // Sections at rest (unused, state cleared) until they are heard again.
    bool legacyResting=false,reverbResting=false;std::array<bool,factoryCabs> cabResting{};std::array<bool,2> customResting{};
    juce::AudioBuffer<float> work, controls, dry, pitched;
    // Slot A's choices, then slot B's.
    std::array<juce::SmoothedValue<float>,2*cabChoices> cabSelection;
    juce::SmoothedValue<float> cabOffA,cabOffB;
    std::array<CabinetSlot,2> customCabinets;
    std::array<juce::AudioBuffer<float>,2> customBuffer;
    std::array<juce::AudioBuffer<float>,factoryCabs> cabBuffer;
    std::array<std::vector<float>,2> bypassDelay;
    int bypassPosition=0;
    float lastInputPeak=0,lastOutputPeak=0,lastAmpPeak=0;
};
}
