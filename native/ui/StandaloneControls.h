#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <functional>
namespace jedipalm {
// Implemented only by the combined processor. The standalone wrapper supplies
// its one device manager; AU/VST3 never own or reconfigure the host's device.
struct StandaloneControls {
    virtual ~StandaloneControls() = default;
    virtual void attachAudioDevice(juce::AudioDeviceManager*, std::function<void()>) = 0;
};
}
