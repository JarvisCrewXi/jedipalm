#pragma once

#include <deque>
#include <functional>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>

namespace jedipalm {
// The standalone apps' buffer size. A new install, and the first launch of each
// new version, start at 64 samples (or the interface's nearest size above),
// with the input unmuted: JUCE mutes it by default against feedback, which a
// guitar player on headphones or monitors hears as a dead app. After that the
// player's own choices are kept. Neither is ever part of a preset.
// Returns true when it changed something. Nothing is marked done until a
// device is open, so a first launch with no interface still gets 64 once one
// appears.
inline bool defaultBufferOnNewVersion(juce::AudioDeviceManager& manager, juce::PropertySet* settings,
                                      const juce::String& version, juce::Value* muteInput = nullptr, int preferred = 64)
{
    if (settings == nullptr || settings->getValue("bufferDefaultFor") == version) return false;
    auto* device = manager.getCurrentAudioDevice();
    if (device == nullptr) return false;
    settings->setValue("bufferDefaultFor", version);
    if (muteInput != nullptr) muteInput->setValue(false);
    auto sizes = device->getAvailableBufferSizes();
    sizes.sort();
    int pick = 0;
    for (const int size : sizes) if (size >= preferred) { pick = size; break; }
    if (pick == 0 && !sizes.isEmpty()) pick = sizes.getLast();
    if (pick > 0 && pick != device->getCurrentBufferSizeSamples()) {
        auto setup = manager.getAudioDeviceSetup();
        setup.bufferSize = pick;
        manager.setAudioDeviceSetup(setup, true);
    }
    return true;
}

// Steps the buffer up when the interface keeps dropping out: four dropouts
// within a minute double it, once, up to 128 samples and never past. A single
// dropout is left alone, and a size the player chose above 128 is never touched.
// The interface counts its own dropouts (CoreAudio overloads, WASAPI xruns);
// one that cannot (-1) is left alone.
class BufferGuard final : private juce::Timer {
public:
    static constexpr int dropouts = 4, ceiling = 128;
    static constexpr double windowMs = 60000;

    BufferGuard(juce::AudioDeviceManager& m, std::function<void()> changed)
        : manager(m), onChange(std::move(changed)) { startTimer(1000); }
    ~BufferGuard() override { stopTimer(); }

    // The size it stepped up to, or 0. Public so the checks can drive it.
    int poll(double nowMs) {
        auto* d = manager.getCurrentAudioDevice();
        if (d == nullptr) { device = nullptr; return 0; }
        const int count = d->getXRunCount();
        if (count < 0) return 0;
        if (d != device || count < last) { device = d; last = count; times.clear(); return 0; }
        for (int k = last; k < count; ++k) times.push_back(nowMs);
        last = count;
        while (!times.empty() && nowMs - times.front() > windowMs) times.pop_front();
        if (int(times.size()) < dropouts) return 0;
        times.clear();
        const int current = d->getCurrentBufferSizeSamples();
        if (current >= ceiling) return 0;
        const int target = std::min(current * 2, ceiling);
        auto sizes = d->getAvailableBufferSizes();
        sizes.sort();
        int next = 0;
        for (const int size : sizes) if (size >= target && size <= ceiling) { next = size; break; }
        if (next <= current) return 0;
        auto setup = manager.getAudioDeviceSetup();
        setup.bufferSize = next;
        if (manager.setAudioDeviceSetup(setup, true).isNotEmpty()) return 0;
        device = manager.getCurrentAudioDevice();
        last = device != nullptr ? device->getXRunCount() : 0;
        if (onChange) onChange();
        return next;
    }

private:
    juce::AudioDeviceManager& manager;
    std::function<void()> onChange;
    juce::AudioIODevice* device = nullptr;
    int last = 0;
    std::deque<double> times;
    void timerCallback() override { poll(juce::Time::getMillisecondCounterHiRes()); }
};
} // namespace jedipalm
