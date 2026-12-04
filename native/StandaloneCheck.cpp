#include "Processor.h"
#include "ui/WindowsAudioStartup.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

// Exercise the same AudioProcessorPlayer used by the standalone wrapper, with
// physical Input 2 enabled and two output channels. No real device is opened.
class TestDevice : public juce::AudioIODevice {
public:
    explicit TestDevice(int channel, const juce::String& type = "Test") : AudioIODevice("Test interface", type), selected(channel) {}
    juce::StringArray getOutputChannelNames() override { return {"Monitor L", "Monitor R"}; }
    juce::StringArray getInputChannelNames() override { return {"Input 1", "Input 2"}; }
    juce::Array<double> getAvailableSampleRates() override { return {48000.0}; }
    juce::Array<int> getAvailableBufferSizes() override { return {128}; }
    int getDefaultBufferSize() override { return 128; }
    juce::String open(const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start(juce::AudioIODeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 128; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return juce::BigInteger(3); }
    juce::BigInteger getActiveInputChannels() const override { return juce::BigInteger(1 << selected); }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
private:
    int selected;
};

class StartupDevice final : public TestDevice {
public:
    StartupDevice(const juce::String& type, bool fail) : TestDevice(0, type), shouldFail(fail) {}
    juce::String open(const juce::BigInteger&, const juce::BigInteger&, double, int) override {
        opened = !shouldFail;
        return shouldFail ? "Driver cannot open this mode" : "";
    }
    bool isOpen() override { return opened; }
    void close() override { opened = false; }
private:
    bool shouldFail, opened = false;
};
class StartupType final : public juce::AudioIODeviceType {
public:
    // `devices` are the drivers it lists; those in `failing` refuse to open,
    // as an installed driver does when its interface is unplugged.
    StartupType(const juce::String& name, bool fail, juce::StringArray devices = { "Test interface" }, juce::StringArray failing = {})
        : AudioIODeviceType(name), shouldFail(fail), names(std::move(devices)), refuse(std::move(failing)) {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames(bool) const override { return names; }
    int getDefaultDeviceIndex(bool) const override { return names.isEmpty() ? -1 : 0; }
    int getIndexOfDevice(juce::AudioIODevice*, bool) const override { return 0; }
    bool hasSeparateInputsAndOutputs() const override { return getTypeName() != "ASIO"; }
    juce::AudioIODevice* createDevice(const juce::String& output, const juce::String& input) override {
        const auto name = output.isNotEmpty() ? output : input;
        if (!names.contains(name)) return nullptr;
        return new StartupDevice(getTypeName(), shouldFail || refuse.contains(name));
    }
private:
    bool shouldFail;
    juce::StringArray names, refuse;
};
class StartupManager final : public juce::AudioDeviceManager {
public:
    explicit StartupManager(bool failLowLatency = false, juce::StringArray asio = {}, juce::StringArray asioFailing = {})
        : failLow(failLowLatency), asioDrivers(std::move(asio)), asioRefuse(std::move(asioFailing)) {}
    void createAudioDeviceTypes(juce::OwnedArray<juce::AudioIODeviceType>& types) override {
        types.add(new StartupType("Windows Audio", false));
        types.add(new StartupType("Windows Audio (Low Latency Mode)", failLow));
        types.add(new StartupType("ASIO", false, asioDrivers, asioRefuse));
    }
private:
    bool failLow;
    juce::StringArray asioDrivers, asioRefuse;
};
void checkWindowsStartup()
{
    // No ASIO driver: Windows Audio (Low Latency Mode), falling back to Windows Audio.
    for (bool failLow : { false, true }) {
        StartupManager manager(failLow);
        require(jedipalm::initialiseWindowsAudio(manager, 1, 2, nullptr, {}, nullptr).isEmpty(),
                "Windows startup failed");
        require(manager.getCurrentAudioDeviceType() == (failLow ? "Windows Audio" : "Windows Audio (Low Latency Mode)"),
                "Windows low-latency preference or fallback failed");
    }
    // 3.7: the interface's own ASIO driver opens first, past generic ones.
    {
        StartupManager manager(false, { "ASIO4ALL v2", "Universal Audio Thunderbolt" });
        require(jedipalm::initialiseWindowsAudio(manager, 1, 2, nullptr, {}, nullptr).isEmpty(), "ASIO startup failed");
        require(manager.getCurrentAudioDeviceType() == "ASIO" && manager.getCurrentAudioDevice() != nullptr
                && manager.getAudioDeviceSetup().outputDeviceName == "Universal Audio Thunderbolt"
                && manager.getAudioDeviceSetup().inputDeviceName == "Universal Audio Thunderbolt",
                "A new install did not open the interface's own ASIO driver");
    }
    // Only generic ASIO drivers: Windows Audio (Low Latency Mode), not ASIO4ALL.
    {
        StartupManager manager(false, { "ASIO4ALL v2", "Generic Low Latency ASIO Driver", "FlexASIO", "Realtek ASIO" });
        require(jedipalm::initialiseWindowsAudio(manager, 1, 2, nullptr, {}, nullptr).isEmpty(), "Startup with generic ASIO failed");
        require(manager.getCurrentAudioDeviceType() == "Windows Audio (Low Latency Mode)", "A generic ASIO driver was opened by default");
    }
    // An installed driver whose interface is unplugged is passed over.
    {
        StartupManager manager(false, { "Focusrite USB ASIO", "Universal Audio Thunderbolt" }, { "Focusrite USB ASIO" });
        require(jedipalm::initialiseWindowsAudio(manager, 1, 2, nullptr, {}, nullptr).isEmpty(), "Startup past an unplugged interface failed");
        require(manager.getCurrentAudioDeviceType() == "ASIO" && manager.getAudioDeviceSetup().outputDeviceName == "Universal Audio Thunderbolt",
                "An unplugged interface's driver stopped the next one opening");
        StartupManager unplugged(false, { "Focusrite USB ASIO" }, { "Focusrite USB ASIO" });
        require(jedipalm::initialiseWindowsAudio(unplugged, 1, 2, nullptr, {}, nullptr).isEmpty(), "Startup with no ASIO interface failed");
        require(unplugged.getCurrentAudioDeviceType() == "Windows Audio (Low Latency Mode)", "No interface answered ASIO, yet Windows Audio was not opened");
    }
    // A saved choice always wins, ASIO or not.
    for (const auto* type : { "ASIO", "Windows Audio" }) {
        StartupManager manager(false, { "Test interface", "Universal Audio Thunderbolt" });
        juce::XmlElement saved("DEVICESETUP");
        saved.setAttribute("deviceType", type);
        saved.setAttribute("audioInputDeviceName", "Test interface");
        saved.setAttribute("audioOutputDeviceName", "Test interface");
        require(jedipalm::initialiseWindowsAudio(manager, 1, 2, &saved, {}, nullptr).isEmpty(), "Saved driver failed");
        require(manager.getCurrentAudioDeviceType() == juce::String(type), "Saved driver was overwritten");
    }
   #if JUCE_WINDOWS
    // The Windows build carries ASIO (Steinberg agreement countersigned Oct 2026).
    {
        juce::AudioDeviceManager real;
        juce::OwnedArray<juce::AudioIODeviceType> types;
        real.createAudioDeviceTypes(types);
        bool asio = false;
        for (auto* t : types) asio = asio || t->getTypeName() == "ASIO";
       #if JUCE_ASIO
        require(asio, "This Windows build lists no ASIO driver type");
       #else
        require(!asio, "ASIO is listed in a build without it");
       #endif
    }
   #endif
}

void checkRouting(int physicalChannel)
{
    TestDevice device(physicalChannel);
    MonolithProcessor amp;
    MonolithProcessor reference;
    juce::AudioProcessorPlayer player;
    player.setProcessor(&amp);
    player.audioDeviceAboutToStart(&device);
    require(amp.getTotalNumInputChannels() == 1 && amp.getTotalNumOutputChannels() == 2,
            "Single physical input did not negotiate mono-to-stereo processing");
    reference.setPlayConfigDetails(1, 2, 48000, 128);
    reference.prepareToPlay(48000, 128);
    double leftEnergy = 0, rightEnergy = 0, wetDifference = 0;
    for (int block = 0; block < 200; ++block) {
        juce::AudioBuffer<float> input(1, 128), output(2, 128), expected(2, 128);
        expected.clear();
        for (int i = 0; i < 128; ++i) {
            const auto sample = 0.12f * std::sin(float(block * 128 + i) * 0.021f);
            input.setSample(0, i, sample);
            expected.setSample(0, i, sample);
        }
        // Device callbacks pack enabled channels, so physical Input 2 arrives as
        // the sole input pointer. Compare this route to direct mono amp processing.
        player.audioDeviceIOCallbackWithContext(input.getArrayOfReadPointers(), 1,
            output.getArrayOfWritePointers(), 2, 128, {});
        juce::MidiBuffer midi;
        reference.processBlock(expected, midi);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 128; ++i) {
            const auto wet = output.getSample(c, i);
            require(std::isfinite(wet), "Nonfinite standalone output");
            require(std::abs(wet - expected.getSample(c, i)) < 1.e-6f,
                    "Standalone input differs from direct mono amp processing");
            (c == 0 ? leftEnergy : rightEnergy) += wet * wet;
            wetDifference += std::abs(wet - input.getSample(0, i));
        }
    }
    require(leftEnergy > 0.1 && rightEnergy > 0.1, "Guitar is missing from an output channel");
    require(wetDifference > 1.0, "Standalone passed only dry input");
    player.audioDeviceStopped();
    player.setProcessor(nullptr);
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    try {
        checkWindowsStartup();
        if (argc == 2 && juce::String(argv[1]) == "--startup-only") {
            std::cout << "PASS: Windows startup: the interface's own ASIO driver first (generic and unplugged passed over), then low-latency Windows Audio with fallback; saved driver preserved\n";
            return 0;
        }
        checkRouting(0);
        checkRouting(1);
        std::cout << "PASS: Windows startup preference, fallback, saved selection; individual Input 1 and Input 2 produce processed stereo output\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
