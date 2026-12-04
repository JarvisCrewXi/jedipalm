#pragma once
#include "Processor.h"
#include "HardwareTabs.h"
#include "StatusBar.h"
#include "RoutingPanel.h"
#include "../ui/PresetControls.h"
#include "../ui/ScreenFit.h"
#include "../lifeblood/Editor.h"
class ChainEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    // The window at 100%: toolbar, the selected plugin, then the status bar.
    // Since 3.6 the plugins' header strips are not shown in the Chain, so the
    // window is 80 px shorter; the instrument keeps its height for GUITAR,
    // whose header holds its own controls.
#if JEDIPALM_CHAIN_INSTRUMENT
    static constexpr int nativeWidth=1000,nativeHeight=1348;
#else
    static constexpr int nativeWidth=1000,nativeHeight=1268;
#endif
    explicit ChainEditor(ChainProcessor&);
    ~ChainEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void select(int);
    void setNativeSizing(bool);
    void advanceVisualsForTesting(){timerCallback();}
    // The looper's keys work on every tab, as a page turner would expect.
    bool keyPressed(const juce::KeyPress&) override;
    bool keyStateChanged(bool) override;
private:
    ChainProcessor& processor;
    // Opening the window, or any click in it (its panels included), gives this
    // chain the footswitch when several share a host (Footswitch.h).
    struct PedalClaim final:juce::MouseListener{ChainProcessor& chain;explicit PedalClaim(ChainProcessor& c):chain(c){}void mouseDown(const juce::MouseEvent&)override{chain.claimFootswitch();}} pedalClaim{processor};
    juce::LookAndFeel_V4 look;
    std::array<std::unique_ptr<juce::AudioProcessorEditor>,ChainProcessor::stageCount> editors;
    // Holds the selected plugin between the toolbar and the status bar, and
    // clips it there: its header strip above and its empty foot below.
    juce::Component stage;
    std::array<chain_ui::HardwareTab,ChainProcessor::stageCount> tabs;
    std::array<chain_ui::PowerSwitch,ChainProcessor::stageCount> enabled;
    jedipalm::PresetActionButton audio{"AUDIO"}, sizing{"FIXED WINDOW"};
    jedipalm::PresetActionButton save{"SAVE"}, importPreset{"LOAD"}, pedalKey{"FOOTSWITCH"}, routingKey{"ROUTING"};
    std::unique_ptr<RoutingPanel> routing;
    // The wordmark opens About (About.h): the version and, in the Windows
    // standalone, the ASIO notice Steinberg asks for.
    struct WordmarkKey final:juce::Component,juce::SettableTooltipClient{
        std::function<void()> onClick;
        WordmarkKey(){setComponentID("chain-about");setTitle("About");setTooltip("About");setMouseCursor(juce::MouseCursor::PointingHandCursor);}
        void mouseUp(const juce::MouseEvent& e)override{if(onClick&&getLocalBounds().contains(e.getPosition()))onClick();}
    } wordmarkKey;
    // FOOTSWITCH's panel, which JUCE's callout deletes a message-loop pass
    // after the editor: the editor releases it first, before the host can
    // delete the plugin it reads.
    juce::Component::SafePointer<juce::Component> footswitchPanel;
    bool standaloneKeys=false;   // AUDIO shown: the keys share the toolbar seven ways
    jedipalm::PresetMenuButton load;
    chain_ui::BypassButton bypass;
    chain_ui::BypassShade bypassShade;
    juce::Label preset;
    chain_ui::StatusBar statusBar;
    std::unique_ptr<juce::FileChooser> chooser;
    jedipalm::ScreenFit fit;
    int selected=1;
    LooperKeys keys;bool focused=false;
    juce::Rectangle<int> content;
    void timerCallback() override;
    chain_ui::StatusReport statusReport() const;
    void presetFile(bool);
    void saveChain(const juce::File&);
    void writeChain(const juce::File&,bool replaceSameName);
    void presetMenu();
    void openAbout();
public:
    void openFootswitch();   // the FOOTSWITCH key's panel; public for the checks
    juce::Component* footswitchPanelForTesting() const { return footswitchPanel.getComponent(); }
    void openRouting();      // the ROUTING key's panel, over the whole window
    RoutingPanel* routingPanel() const { return routing.get(); }
};
