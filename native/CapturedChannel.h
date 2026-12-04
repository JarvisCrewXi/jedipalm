#pragma once
#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <mutex>
#include <string>

namespace monolith {
// All model construction and buffer allocation happen while the host is stopped.
class CapturedChannel {
public:
    CapturedChannel();
    ~CapturedChannel();
    bool prepare(double rate, int maximum, int channel = 1);
    void reset();
    // Called only after the hidden model has drained on silence. Does not call
    // NAM Reset (which can allocate/prewarm) from the audio callback.
    void clearSignalHistory() noexcept;
    void advanceSilence(int count) noexcept;
    int latency() const noexcept;
    // Host samples of silence that empty every model's history.
    int historySamples() const noexcept;
    bool ready() const noexcept;
    std::string error() const {std::lock_guard lock(errorMutex);return loadError;}
    // Controls: numeric Parameters, condition mix, weight mix, amp mix.
    // mode picks the captures (Settings::engineMode): Quality, CPU Efficiency or Balanced.
    void process(juce::AudioBuffer<float>& audio, const juce::AudioBuffer<float>& controls, int count, int mode = 0) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    mutable std::mutex errorMutex;
    std::string loadError;
};
}
