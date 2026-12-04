#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

namespace jedipalm {
// ASIO drivers that are not an interface's own: wrappers around Windows Audio,
// routers between apps, and onboard sound. They add latency or need setting up
// first, so a new install never opens one by itself; Audio Setup still lists them.
inline bool isGenericAsioDriver(const juce::String& name)
{
    for (const auto* generic : { "asio4all", "flexasio", "generic low latency", "built-in asio", "asio2wasapi",
                                 "realtek", "voicemeeter", "vb-audio", "jackrouter", "asio2jack", "rearoute",
                                 "fl studio asio", "magix low latency", "odeus" })
        if (name.containsIgnoreCase(generic)) return true;
    return false;
}

// Called only for Windows standalones. Explicit saved settings always win.
// A new install opens the interface's own ASIO driver when one is installed
// and its interface answers (3.7), and otherwise Windows Audio (Low Latency
// Mode), then Windows Audio.
inline juce::String initialiseWindowsAudio(
    juce::AudioDeviceManager& manager, int inputs, int outputs,
    const juce::XmlElement* saved, const juce::String& preferredName,
    const juce::AudioDeviceManager::AudioDeviceSetup* preferredSetup)
{
    if (saved != nullptr || preferredName.isNotEmpty() || preferredSetup != nullptr)
        return manager.initialise(inputs, outputs, saved, true, preferredName, preferredSetup);

    const auto opened = [&](const juce::String& typeName) {
        auto* device = manager.getCurrentAudioDevice();
        return device != nullptr && manager.getCurrentAudioDeviceType() == typeName
            && (inputs == 0 || !device->getInputChannelNames().isEmpty())
            && (outputs == 0 || !device->getOutputChannelNames().isEmpty());
    };

    // One ASIO driver serves input and output. A driver whose interface is
    // unplugged fails to open, or opens with no channels; try the next.
    for (auto* type : manager.getAvailableDeviceTypes()) {
        if (type->getTypeName() != "ASIO") continue;
        type->scanForDevices();
        for (const auto& driver : type->getDeviceNames(false)) {
            if (isGenericAsioDriver(driver)) continue;
            juce::XmlElement state("DEVICESETUP");
            state.setAttribute("deviceType", "ASIO");
            if (inputs > 0) state.setAttribute("audioInputDeviceName", driver);
            if (outputs > 0) state.setAttribute("audioOutputDeviceName", driver);
            if (manager.initialise(inputs, outputs, &state, false).isEmpty() && opened("ASIO")) return {};
            manager.closeAudioDevice();
        }
    }

    // A driver can enumerate successfully yet fail to open in low-latency mode.
    // Try shared mode next, without overwriting a returning user's choices.
    for (const auto* name : { "Windows Audio (Low Latency Mode)", "Windows Audio" }) {
        for (auto* type : manager.getAvailableDeviceTypes()) {
            if (type->getTypeName() != name) continue;
            type->scanForDevices();
            const auto inputNames = type->getDeviceNames(true);
            const auto outputNames = type->getDeviceNames(false);
            const auto inputIndex = type->getDefaultDeviceIndex(true);
            const auto outputIndex = type->getDefaultDeviceIndex(false);
            if ((inputs > 0 && !juce::isPositiveAndBelow(inputIndex, inputNames.size()))
                || (outputs > 0 && !juce::isPositiveAndBelow(outputIndex, outputNames.size())))
                continue;
            juce::XmlElement state("DEVICESETUP");
            state.setAttribute("deviceType", name);
            if (inputs > 0) state.setAttribute("audioInputDeviceName", inputNames[inputIndex]);
            if (outputs > 0) state.setAttribute("audioOutputDeviceName", outputNames[outputIndex]);
            if (manager.initialise(inputs, outputs, &state, false).isEmpty()) return {};
        }
    }
    return manager.initialise(inputs, outputs, nullptr, true, preferredName, preferredSetup);
}
} // namespace jedipalm
