#pragma once
#include <juce_dsp/juce_dsp.h>
#include <mutex>
#include "IRWaveform.h"

namespace monolith {
/** Immutable prepared convolution engines are published to the audio callback.
    Only non-audio callers allocate or retire engines; process() never takes a lock.
    prepare() follows the host contract: processing is suspended during preparation. */
class CabinetSlot {
public:
    struct Asset {
        juce::AudioBuffer<float> samples;
        double rate = 48000;
        juce::String name;
        juce::MemoryBlock wav;
    };
    static juce::Result decode(const juce::MemoryBlock&, const juce::String&, Asset&);
    static juce::Result readFile(const juce::File&, Asset&);
    void prepare(double, int);
    void install(Asset); // Non-audio thread only; an empty Asset clears the slot.
    void reset(); // Audio thread, or while processing is suspended.
    void process(juce::dsp::AudioBlock<float> input,
                 juce::dsp::AudioBlock<float> fallback,
                 juce::dsp::AudioBlock<float> output) noexcept;
    struct Snapshot {juce::String name;juce::MemoryBlock bytes;};
    Snapshot save() const;
    IRWaveform waveform() const;
    juce::String name() const;
    size_t retainedEngines() const; // Diagnostics; non-audio thread only.
private:
    struct Node {
        std::unique_ptr<juce::dsp::Convolution> convolution;
        juce::AudioBuffer<float> scratch;
        std::atomic<bool> retired{false};
    };
    std::unique_ptr<Node> makeNode() const;
    void collect();
    mutable std::mutex producerMutex;
    Asset asset;
    IRWaveform preview;
    double sampleRate = 48000;
    int maximum = 512;
    bool prepared = false;
    std::vector<std::unique_ptr<Node>> nodes;
    std::atomic<Node*> pending{nullptr};
    Node* current = nullptr;
    Node* previous = nullptr;
    bool transitioning = false;
    juce::SmoothedValue<float> fade;
};
}
