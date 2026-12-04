#pragma once
#include <deque>
#include "HardwareTabs.h"
#include "Stages.h"
#include <array>
#include <functional>

namespace chain_ui {
// Everything the bar along the Chain's foot reports. The editor gathers it
// from the processor and the audio device each frame; the bar only draws it.
struct StatusReport {
    // Latency in samples at `rate`. With an audio device of our own (the
    // standalone app) the round trip is its input and output, buffers
    // included, plus every stage. In a DAW only the stages are ours to know,
    // and the DAW compensates them.
    bool device=false;
    juce::String deviceName;
    double rate=0;
    int buffer=0,input=0,output=0;
    // Per stage, in signal order: (Guitar,) Lifeblood, Monolith, Revenant, Spectre, Aftermath.
    std::array<int,chain_stages::count> stages{};
    std::array<bool,chain_stages::count> stageOn{};
    // Per stage, in milliseconds now: the delay of a shifted voice that is
    // not reported to the host, as hardware does not (Monolith's LOW LAT
    // transpose, Spectre's DOPPEL). It moves as the shifter splices, so the
    // bar shows its five-second mean. 0 while the feature is off.
    std::array<float,chain_stages::count> pitchMs{};
    std::array<float,chain_stages::count> stageLoad{};
    // Share of each block's real-time budget the chain used, 0 to 1, and the
    // blocks that missed their deadline since the device or chain started.
    float load=0;
    int dropouts=0;
    juce::String version;
};

// The Chain's status bar: live latency on the left, the DSP load graph in the
// middle, and on the right the edition: free, with the way to its source
// code and new versions.
class StatusBar final : public juce::Component, public juce::SettableTooltipClient {
public:
    static constexpr float nativeHeight=62.f;   // 3.6: 52 before; it took the plugins' empty foot strip
#if JEDIPALM_CHAIN_INSTRUMENT
    static constexpr std::array<const char*,chain_stages::count> stageNames{"Guitar","Lifeblood","Monolith","Revenant","Spectre","Aftermath"};
#else
    static constexpr std::array<const char*,chain_stages::count> stageNames{"Lifeblood","Monolith","Revenant","Spectre","Aftermath"};
#endif
    StatusBar();
    void report(const StatusReport&);
    const StatusReport& current() const { return now; }
    std::function<void()> onAudioSetup, onProject;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover=-1; }
    // Each value pushed to the load graph, oldest first; for checks.
    std::vector<float> loadHistory() const;
    // The load and peak the readout shows: the mean and the highest moment of
    // the last five seconds, refreshed every five, so the number holds still.
    float shownLoad() const { return shown; }
    // The pitch delays the latency readout adds, in ms, per stage: the mean
    // of the last five seconds, refreshed every five, and at once when a
    // shifter switches on or off.
    const std::array<float,chain_stages::count>& shownPitch() const { return pitchShown; }
    int shownTotal() const;   // samples: the readout's whole figure
    float shownPeak() const { return shownHigh; }
    static constexpr int readoutReports=100;   // five seconds of 20 Hz reports
    // Dropouts show (the red count and the marks on the graph) only while five
    // or more fell within the last five minutes; a single one draws nothing.
    static constexpr int dropoutWindow=20*300,dropoutsToShow=5;
    int recentDropouts() const;   // within the last five minutes, since the last click
    bool dropoutsShown() const { return recentDropouts()>=dropoutsToShow; }
    void clearDropouts();
    juce::String projectButtonText() const { return project.getButtonText(); }
    juce::String editionLine() const;
private:
    class Key final : public juce::TextButton {
    public:
        using juce::TextButton::TextButton;
    private:
        void paintButton(juce::Graphics&,bool over,bool down) override;
    };
    StatusReport now;
    std::array<float,160> history{};
    std::array<bool,160> dropped{};
    std::deque<std::pair<int,int>> recentDrops;   // (report, how many) for each report that brought dropouts
    int written=0,lastDropouts=-1,hover=-1;
    float shown=0,shownHigh=0;
    std::array<double,chain_stages::count> pitchSum{};int pitchCount=0;std::array<float,chain_stages::count> pitchShown{};
    int pitchSamples() const;
    Key project{"SOURCE & UPDATES"};
    juce::Rectangle<float> zone(int) const;
    int zoneAt(juce::Point<float>) const;
    float peak() const;
    juce::String tip(int) const;
    void drawLatency(juce::Graphics&,juce::Rectangle<float>,float) const;
    void drawLoad(juce::Graphics&,juce::Rectangle<float>,float) const;
    void drawEdition(juce::Graphics&,juce::Rectangle<float>,float) const;
};
}
