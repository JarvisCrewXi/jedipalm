#pragma once
#include <array>
#include <memory>
#include <string>
namespace nam { class DSP; }

namespace monolith {
// Capture-lab playback, deliberately not connected to the released amp engine.
// Load/prepare only while processing is suspended. The trainer's sample rate is
// enforced: never play a 48 kHz capture at 44.1/96 kHz and change its response.
class CaptureRuntime {
public:
    CaptureRuntime();
    ~CaptureRuntime();
    bool prepare(const std::string& modelFile, double sampleRate, int maximumBlock,
                 std::string& error);
    bool process(float* const input[2], float* const output[2], int frames) noexcept;
    double modelSampleRate() const noexcept { return rate; }
private:
    std::array<std::unique_ptr<nam::DSP>,2> models;
    double rate=0;
    int maximum=0;
};
}
