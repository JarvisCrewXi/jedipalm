#pragma once
#include "Engine.h"
#include "Parameters.h"
#include "Phrases.h"
#include <juce_audio_utils/juce_audio_utils.h>

// The Complete Chain Instrument's first stage: the host's MIDI in, a DI
// guitar out to Lifeblood. It has no input bus; the chain gates it with its
// own license, as it does every stage.
class GuitarProcessor final : public juce::AudioProcessor {
public:
    GuitarProcessor();
    void prepareToPlay(double,int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override {return true;}
    const juce::String getName() const override {return "Guitar";}
    bool acceptsMidi() const override {return true;}
    bool producesMidi() const override {return false;}
    double getTailLengthSeconds() const override {return 0;}
    int getNumPrograms() override {return 1;}
    int getCurrentProgram() override {return 0;}
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override {return "Guitar";}
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;
    // The preset the tab shows: a GUITAR preset's name, the chain's once a
    // chain is loaded or saved, empty for a session that never named one.
    void setUserPresetName(const juce::String& n){juce::ScopedLock l(presetLock);userPresetName=n.substring(0,100);}
    juce::String getUserPresetName() const {juce::ScopedLock l(presetLock);return userPresetName;}
    // The neck on the tab as the player sees it (nut on the left, string 1 on
    // top) or, in AUDIENCE VIEW, turned round as you see a guitarist on stage.
    // The player's preference, not a parameter: a session keeps it (state
    // attribute "neckView", absent in older sessions: the player's view), a
    // preset never moves it. Any thread.
    void setAudienceView(bool on) noexcept {audience.store(on,std::memory_order_relaxed);}
    bool audienceView() const noexcept {return audience.load(std::memory_order_relaxed);}
    // A preset's articulation (0-7) and overlap (0-3): their keyswitches pressed
    // and let go at the start of the next block, after anything else in it. A
    // pattern auditioning on the PATTERNS page puts these back when it stops.
    void latch(int articulation,int overlap) noexcept;

    // The chain's call: this block's DI into the first two channels of `b`,
    // from the host's MIDI and anything auditioned on the screen. Off (the
    // tab's power switch), it plays silence but keeps track of the notes.
    void render(juce::AudioBuffer<float>& b,const juce::MidiBuffer&) noexcept;
    // Velocity mode's zones: edited on the screen, saved with the preset.
    guitar::Zones zones() const noexcept;
    void setZones(const guitar::Zones&) noexcept;
    // A note or keyswitch from the screen (any thread but the audio one),
    // played at the start of the next block.
    void audition(const juce::MidiMessage&) noexcept;

    // Clicks on the GUITAR tab (message thread). On a Mac they leave through a
    // virtual MIDI port, "JediPalm Guitar", which the DAW takes as a keyboard:
    // recording captures them and the DAW plays them back into this
    // instrument. A click the DAW has not sent back within echoMs plays here
    // directly (pumpPresses), so the tab is never silent. Without the port,
    // clicks are auditioned at once.
    static constexpr double echoMs=70;
    void openPort();
    bool portOpen() const noexcept {return port!=nullptr;}
    void press(const juce::MidiMessage&,double nowMs);
    void pumpPresses(double nowMs);
    int fallbacks=0;             // clicks the DAW did not send back, played here instead

    juce::AudioProcessorValueTreeState state;
    guitar::Engine engine;
    guitar::Settings settings() const noexcept;

    // PATTERNS: the phrase library, and the one auditioning (-1 none).
    const std::vector<guitar::phrases::Phrase> phrases;
    void preview(int index) noexcept {previewWanted.store(index,std::memory_order_release);}
    int previewing() const noexcept {return previewWanted.load(std::memory_order_acquire);}
    double previewProgress() const noexcept {return previewPosition.load(std::memory_order_relaxed);}   // 0..1 through the phrase

private:
    std::array<std::atomic<int>,6> zoneTop{};
    std::atomic<float>* bypass=nullptr;
    juce::AbstractFifo fifo{64};
    std::array<std::array<juce::uint8,3>,64> pending{};
    juce::MidiBuffer merged;
    // Clicks sent to the DAW, waiting to come back: 0 free, 1 sent, 2 came back.
    // `key` (note | on << 8) is what the audio thread matches; `bytes` and
    // `sent` belong to the message thread.
    struct Press { std::atomic<int> state{0},key{0}; std::array<juce::uint8,3> bytes{}; double sent=0; };
    std::array<Press,64> presses;int pressWrite=0,pressRead=0;
    std::unique_ptr<juce::MidiOutput> port;
    std::atomic<bool> portLive{false};   // the audio thread's view of `port`
    void matchEchoes(const juce::MidiBuffer&) noexcept;
    std::atomic<int> previewWanted{-1};int previewNow=-1;double previewAt=0;
    std::atomic<double> previewPosition{0};
    std::array<bool,128> previewHeld{};
    int previewArticulation=0,previewOverlap=0;   // the keys latched before a preview, put back after it
    std::atomic<int> latchWanted{-1};             // articulation | overlap << 4, or -1
    void latchInto(int wanted,int keyBase) noexcept;
    void previewInto(guitar::Settings&,int samples) noexcept;
    mutable juce::CriticalSection presetLock;juce::String userPresetName;
    std::atomic<bool> audience{false};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GuitarProcessor)
};
