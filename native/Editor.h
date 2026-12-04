#pragma once
#include "ui/SectionHeader.h"
#include "ui/ScreenFit.h"
#include "ui/PresetControls.h"
#include "Processor.h"
#include "AmpArtwork.h"
#include "InteractiveAmpLayout.h"
#include "UserPresets.h"
#include "EngineMode.h"
#include <juce_gui_extra/juce_gui_extra.h>
class MonolithLook final : public juce::LookAndFeel_V4 {
    juce::Image knobFace;
public:
    MonolithLook();
    void drawLinearSlider(juce::Graphics&,int,int,int,int,float,float,float,const juce::Slider::SliderStyle,juce::Slider&) override;
    void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&) override;
    void drawToggleButton(juce::Graphics&,juce::ToggleButton&,bool,bool) override;
    void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
    void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool) override;
    juce::Font getTextButtonFont(juce::TextButton&,int) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    juce::Rectangle<int> getTooltipBounds(const juce::String&,juce::Point<int>,juce::Rectangle<int>) override;
    void drawTooltip(juce::Graphics&,const juce::String&,int,int) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
    void drawComboBox(juce::Graphics&,int,int,bool,int,int,int,int,juce::ComboBox&) override;
};
// The MODE drop-down, set in its glass well on the MODE plate, and its menu:
// smoked glass, each mode named with a line on what it does (the item's
// shortcutKeyDescription).
class ModeLook final : public juce::LookAndFeel_V4 {
public:
    ModeLook();
    void drawComboBox(juce::Graphics&,int,int,bool,int,int,int,int,juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&,juce::Label&) override;
    void drawPopupMenuBackgroundWithOptions(juce::Graphics&,int,int,const juce::PopupMenu::Options&) override;
    void drawPopupMenuItemWithOptions(juce::Graphics&,const juce::Rectangle<int>&,bool,const juce::PopupMenu::Item&,const juce::PopupMenu::Options&) override;
    void getIdealPopupMenuItemSizeWithOptions(const juce::String&,bool,int,int&,int&,const juce::PopupMenu::Options&) override;
    int getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&) override;
};
class MonolithEditor final : public juce::AudioProcessorEditor,private juce::Timer {
public:
    explicit MonolithEditor(MonolithProcessor&);
    ~MonolithEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    std::function<void()> chainSetup;
    void advanceVisualsForTesting(){timerCallback();}
private:
    void timerCallback() override;
    void selectCompare(int);
    void presetMenu();
    void presetFiles(bool);
    void loadUserPreset(const juce::File&);
    monolith::UserPresets userPresets;
    void applyFactory(int);
    void drawPanel(juce::Graphics&);
    MonolithProcessor& processor;
    MonolithLook look;
    juce::Component surface;
    AmpArtwork ampArtwork;
    std::array<juce::Slider,monolith::Count> knobs;
    std::array<juce::Label,monolith::Count> labels;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;
    std::array<juce::ToggleButton,7> toggles;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;
    std::array<juce::ComboBox,4> choices;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> choiceAttachments;
    juce::Label status,channelStatus;
    juce::ComboBox channelChoice;
    std::array<juce::TextButton,3> reverbButtons;
    std::array<juce::TextButton,2> loadButtons,clearButtons,compareButtons;
    std::array<juce::TextButton,4> voiceButtons;
    std::array<juce::Label,2> irLabels;
    jedipalm::PresetMenuButton presetButton;
    jedipalm::PresetActionButton saveButton,loadButton,setupButton{"SETUP"};
    juce::TextButton copyButton,settingsButton;
    ModeLook modeLook;
    juce::ComboBox modeBox;   // Quality, Balanced, CPU Efficiency; and Plugin info, as the Chain hides the "i" button
    std::array<juce::MemoryBlock,2> compareStates;
    int activeCompare=0;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips{this,600};
    juce::Image backdrop,marble;
    std::array<monolith::IRWaveform,monolith::factoryCabs> factoryWaves;
    std::array<monolith::IRWaveform,2> irWaves;
    double previewRate=0;
    float in=0,out=0;

    juce::TextButton pitchStatus,pitchModeButton;   // PITCH on/off with its delay; LOW LAT / HI-RES
    float pitchDelayShown=0;double lastPitchTick=0;   // LOW LATENCY's delay, averaged over about five seconds
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MonolithEditor)
    jedipalm::ScreenFit screenFit;
};
