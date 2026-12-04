#pragma once
#include "Processor.h"
#include "Presets.h"
#include "../ui/PresetControls.h"
#include "../ui/SteelLook.h"
#include <map>

// The GUITAR tab: the neck and a keyboard to play, the articulation and
// technique keys, then pages for the performance, the velocity zones and
// keys, the DI's tone, the pattern library, and the stereo and feel.
class GuitarEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    static constexpr int nativeWidth=1000,nativeHeight=1194;
    enum Page { performance,keysPage,tone,patterns,feel,pageCount };
    explicit GuitarEditor(GuitarProcessor&);
    ~GuitarEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void advanceVisualsForTesting(){timerCallback();}
    void showPage(int);
    int currentPage() const noexcept {return page;}

    // PRESET: a factory or saved preset onto the tab, the tab saved as one.
    void loadPreset(const guitar::presets::Preset&);
    juce::File presetRoot;   // the presets' folder; the player's own unless a check points it elsewhere

    // Articulation colours, shared by the fretboard dots and the zone bar.
    static juce::Colour colourOf(int articulation);

    class Fretboard;class Articulations;class Techniques;class Keyboard;class ZoneBar;class Tabs;class Patterns;class PickupSwitch;
private:
    struct KnobLook final : juce::LookAndFeel_V4 {
        void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&) override;
    };
    struct Knob {
        juce::Slider slider;juce::Label name,value;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Choice {
        juce::ComboBox box;juce::Label name;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };
    GuitarProcessor& processor;
    jedipalm::SteelLook look;KnobLook knobLook;
    juce::Typeface::Ptr heading;
    std::unique_ptr<Fretboard> fretboard;
    std::unique_ptr<Articulations> articulations;
    std::unique_ptr<Techniques> techniques;
    std::unique_ptr<Keyboard> keyboard;
    std::unique_ptr<ZoneBar> zoneBar;
    std::unique_ptr<Tabs> tabs;
    std::unique_ptr<Patterns> patternPage;
    std::unique_ptr<PickupSwitch> pickupSwitch;
    std::map<juce::String,std::unique_ptr<Knob>> knobs;
    std::map<juce::String,std::unique_ptr<Choice>> choices;
    juce::Label presetLabel;jedipalm::PresetMenuButton presetMenu;jedipalm::PresetActionButton presetSave{"SAVE"};
    void showPresetMenu();void askPresetName();void savePreset(const juce::String&);
    juce::String shownPreset() const;
    int page=performance;
    juce::String status;int lastRejected=0,lastHeading=-1;double rejectedAt=-1e9;
    int lastPlayed=-1;std::array<bool,128> wasDown{};
    void timerCallback() override;
    Knob& knob(const juce::String& id);
    Choice& choice(const juce::String& id,const juce::String& name);
    juce::Font headingFont(float h) const;
    int headingKey() const;
};
