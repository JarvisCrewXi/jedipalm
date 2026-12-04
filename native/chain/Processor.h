#pragma once
#include "../Processor.h"
#include "../ui/StandaloneControls.h"
#include "../lifeblood/Processor.h"
#include "../aftermath/Processor.h"
#include "../revenant/Processor.h"
#include "../spectre/Processor.h"
#include "Footswitch.h"
#include "Routing.h"
#include "AutoLevel.h"
#include "Stages.h"
#if JEDIPALM_CHAIN_INSTRUMENT
#include "../guitar/Processor.h"
#endif
#include <limits>
#include <optional>

class ChainParameter;
class ChainProcessor final : public juce::AudioProcessor, public jedipalm::StandaloneControls, private juce::Timer, private juce::AudioProcessorParameter::Listener {
public:
    ChainProcessor();
    juce::AudioDeviceManager* deviceManager=nullptr;
    std::function<void()> audioSettings;
    void attachAudioDevice(juce::AudioDeviceManager* d,std::function<void()> settings) override { deviceManager=d;audioSettings=std::move(settings); }
    ~ChainProcessor() override;
    LifebloodProcessor lifeblood{true};
    MonolithProcessor monolith{true};
    AftermathProcessor aftermath{true};
    RevenantProcessor revenant{true};
    SpectreProcessor spectre{true};
#if JEDIPALM_CHAIN_INSTRUMENT
    // The instrument's source: the host's MIDI played as a DI guitar.
    GuitarProcessor guitar;
#endif
    // Stable storage/automation order (new stages are appended), and the tabs'
    // order. The sound runs GUITAR (the instrument's) > Lifeblood > the route
    // (the amp and every Revenant and Spectre pedal, in the player's order;
    // Routing.h) > Aftermath, the finishing stage last.
    static constexpr int stageCount=chain_stages::count;
#if JEDIPALM_CHAIN_INSTRUMENT
    std::array<juce::AudioProcessor*, stageCount> stages{&lifeblood, &monolith, &aftermath, &revenant, &spectre, &guitar};
    inline static constexpr std::array<int,stageCount> signalOrder{5,0,1,3,4,2};
    static constexpr int defaultTab=chain_stages::guitarIndex;
#else
    std::array<juce::AudioProcessor*, stageCount> stages{&lifeblood, &monolith, &aftermath, &revenant, &spectre};
    inline static constexpr std::array<int,stageCount> signalOrder{0,1,3,4,2};
    static constexpr int defaultTab=1;
#endif
    std::atomic<float> inputPeak{0}, outputPeak{0};
    std::atomic<int> selectedTab{defaultTab};
    std::atomic<double> rate{0};
    std::atomic<int> blockSize{0};
    // How much of each block's real-time budget the chain spends, in total
    // and per stage (storage order; the looper counts toward Lifeblood).
    juce::AudioProcessLoadMeasurer load;
    std::array<juce::AudioProcessLoadMeasurer,stageCount> stageLoad;
    const juce::String getName() const override { return "The Complete Chain"; }
    // The instrument plays the host's notes; the effect takes no MIDI from the
    // host (its footswitch opens its own MIDI devices).
    bool acceptsMidi() const override { return chain_stages::instrument; }
    bool producesMidi() const override { return false; }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // Every stage's tail, end to end; while loops play there is no end.
    double getTailLengthSeconds() const override {
        if(lifeblood.holdingLoops()) return wrapperType==wrapperType_VST3 ? std::numeric_limits<double>::infinity() : 3600.;
        double total=0; for(auto* p : stages) total+=p->getTailLengthSeconds(); return total;
    }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::Result loadPreset(const juce::File&,const juce::File& libraryRoot={});
    juce::Result savePreset(const juce::File&,const juce::File& libraryRoot={},bool replaceSameName=false);
    juce::String presetName() const;
    bool applyFactoryPreset(int);
    juce::MemoryBlock factoryPresetData(int) const;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Complete Chain"; }
    void changeProgramName(int, const juce::String&) override {}
    void updateLatency();
    // The route between Lifeblood and Aftermath. Set from any thread; the
    // audio dips out over 8 ms, changes and comes back, so moving a pedal
    // while playing never clicks.
    chain_routing::Route route() const noexcept { return chain_routing::unpack(routeWanted.load()); }
    void setRoute(const chain_routing::Route& r) noexcept { if(chain_routing::valid(r)) routeWanted=chain_routing::pack(r); }
    chain_routing::Route routePlaying() const noexcept { return chain_routing::unpack(routeHeard.load()); }
    // AUTO LEVEL (AutoLevel.h): saved with each chain, on unless a chain was
    // saved with it off. Aftermath holds one steady gain for the settings
    // playing, learned once from the playing and remembered on this Mac.
    bool autoLevel() const noexcept { return autoLevelOn.load(); }
    void setAutoLevel(bool on) { autoLevelOn=on; aftermath.autoLevel().on=on; }
    float autoLevelGain() const noexcept { return aftermath.autoLevel().gainDb.load(); }
    bool autoLevelKnown() const noexcept { return aftermath.autoLevel().known.load(); }
    std::uint64_t settingsPrint();   // what AUTO LEVEL knows these settings by (message thread)
    void useLevelStore(const juce::File& f) { levelStore.use(f); updateLevel(true); }   // tests and tools: not the player's
    void updateLevel(bool switched);   // any thread but the audio's: the settings now, and what is known of them
    void saveLevels() { levelStore.save(); }
    // The footswitch (Footswitch.h), all on the message thread. Presets go by
    // name, in the PRESETS menu's order: each channel's factory chains, then
    // the player's own chains filed under that channel.
    struct PresetEntry { int factory=-1; juce::File file; juce::String name; int group=0; };
    std::vector<PresetEntry> presetMenuOrder() const;
    bool recallPreset(const juce::String& name);
    void setAmpChannel(int group);            // 0..3: CH1, CH1.5, CH2, CH3
    int ampChannelGroup() const;
    void footswitchMessage(const juce::MidiMessage&, double nowMs);
    void footswitchHolds(double nowMs);       // a held switch's preset loads once it has been held long enough
    const chain_footswitch::Settings& footswitchSettings() const { return pedal; }
    void setFootswitchSettings(const chain_footswitch::Settings&);
    void useFootswitchFile(const juce::File&);   // tests: settings somewhere other than the player's
    void learnFootswitch(int index) { learning=juce::jlimit(-1,3,index); }   // -1 stops learning
    int footswitchLearning() const { return learning; }
    bool footswitchConnected() const { return footswitch.connected(); }
    // Several chains in one host: the pedal plays the one whose window was
    // opened or clicked last, and any set to follow it always (Footswitch.h).
    // The setting is the session's: a preset never moves it.
    void claimFootswitch() { footswitch.claim(); }                       // message thread
    bool footswitchListening() const { return footswitch.listening(); }
    bool footswitchFollowsAlways() const { return footswitch.followsAlways(); }
    void setFootswitchFollowsAlways(bool on) { footswitch.setFollowAlways(on); footswitch.rescan(); }   // message thread
    // LOOPER MODE: the pedal is on bank 11 (display 040-043) and its four
    // switches run Lifeblood's looper. B and C together, on any bank, toggle it.
    bool footswitchLooperMode() const { return looperMode.load(); }
    static constexpr double comboMs = 120;   // B and C closer than this are pressed together
    juce::String footswitchDevice() const { return footswitch.deviceName(); }
    juce::File presetLibraryRoot;   // empty: the player's preset folder (tests use their own)
private:
    static BusesProperties chainBuses();
    void parameterValueChanged(int,float) override;
    void parameterGestureChanged(int,bool) override {}
    void timerCallback() override { updateLatency(); footswitchHolds(juce::Time::getMillisecondCounterHiRes()); updateLevel(false); if(++levelTicks%30==0) levelStore.save(); }
    void run(juce::AudioBuffer<float>&, juce::MidiBuffer&, bool);
    bool restore(const void*, int, bool session=false);   // session: the host's, not a preset
    void moveAmbienceToRevenant(const juce::MemoryBlock& lifebloodState);
    juce::AudioParameterBool* bypass = nullptr;
    std::vector<ChainParameter*> forwarded;
    juce::MemoryBlock defaultRevenantState,defaultSpectreState;
    // Spectre's ears hear the chain's dry DI, not the delays and reverb in
    // front of it: the input is kept in a line and read back as late as the
    // stages before Spectre delay the sound, so a pick lands where it is heard.
    juce::AudioBuffer<float> keyLine,spectreKey;int keyWrite=0;
    std::atomic<std::uint64_t> routeWanted{chain_routing::pack(chain_routing::standard)},routeHeard{chain_routing::pack(chain_routing::standard)};
    chain_routing::Route routeNow=chain_routing::standard;
    float routeGain=1;int routeStage=0,routeFadeLength=384;bool routeFresh=true;   // stage: 0 steady, 1 dipping out, 2 coming back
    void runRoute(juce::AudioBuffer<float>&,juce::MidiBuffer&,bool off,std::array<double,chain_stages::count>& spent);
    // The host's controllers, for Spectre's treadle (CC11 by default): the
    // only MIDI any stage after GUITAR hears.
    juce::MidiBuffer spectreMidi;
#if JEDIPALM_CHAIN_INSTRUMENT
    juce::MemoryBlock defaultGuitarState;
#else
    // A chain saved by the instrument keeps its GUITAR settings through the
    // effect: held here, unused, and written back when the chain is saved.
    juce::MemoryBlock guitarState;
#endif
public:
    int spectreKeyDelay() const;   // samples: the latency of everything in front of Spectre's first pedal
private:
    std::atomic<bool> autoLevelOn{true},levelHeldBack{false};
    chain_level::Store levelStore;
    std::vector<chain_level::Watched> levelWatched;
    std::mutex levelLock;
    std::uint64_t levelPrint=0;int levelEpoch=0,levelTicks=0;
    juce::CriticalSection nameLock;
    juce::String name{"My Complete Chain"};
    chain_footswitch::Settings pedal;
    juce::File pedalFile{chain_footswitch::Settings::defaultFile()};
    int learning=-1;
    std::array<double,4> downAt{};
    std::array<bool,4> holding{};
    std::atomic<bool> looperMode{false};
    std::array<double,4> pressedAt{-1e9,-1e9,-1e9,-1e9};   // each switch's last press
    std::array<double,4> pendingAt{};                      // B or C waiting out the combo window (0: none)
    std::array<int,4> pendingProgram{-1,-1,-1,-1};          // ...its bank program, or -1 for the looper
    int channelBeforePair=-1;                              // the channel before an amp B or C, put back if it was B+C
    int lastBank=0;                                        // the last bank played before the looper (0: the amp channels)
    int overrideBank=-1,overrideFrom=-1;                   // B+C's bank for the switches while the pedal stays on overrideFrom
    void looperSwitch(int index);
    void loadBankProgram(int program);
    // Last, so it is the first to go: nothing from the pedal can arrive once
    // the chain has started coming apart.
    chain_footswitch::Link footswitch;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChainProcessor)
};
