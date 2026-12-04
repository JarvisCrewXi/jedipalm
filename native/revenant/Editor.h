#pragma once
#include "../ui/SectionHeader.h"
#include "../ui/PresetComboBox.h"
#include "../ui/ScreenFit.h"
#include "../ui/TempoWindow.h"
#include "Layout.h"
#include "Processor.h"
// Revenant V3. One 1000 x 1194 surface for the standalone and the Complete
// Chain alike. The static board is one image; every lamp, bar and ring that
// shows a state is a cell of a second image laid over it while that state is
// on; pointers, arcs, thumbs and screens are drawn live. All of it is placed
// by Layout.h, which is generated from the same page as the art.
class RevenantLook:public juce::LookAndFeel_V4 {
public:
 RevenantLook();
 void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&)override;
 void drawLinearSlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider::SliderStyle,juce::Slider&)override;
 int getSliderThumbRadius(juce::Slider&)override{return 7;}
 void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool)override;
 void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool)override{}
 void drawComboBox(juce::Graphics&,int,int,bool,int,int,int,int,juce::ComboBox&)override{}
 juce::Font getComboBoxFont(juce::ComboBox&)override;
 void positionComboBoxText(juce::ComboBox&,juce::Label&)override;
 juce::Image thumb;
};
class RevenantEditor final:public juce::AudioProcessorEditor,private juce::Timer {
public:explicit RevenantEditor(RevenantProcessor&);~RevenantEditor()override;void paint(juce::Graphics&)override;void resized()override;void advanceVisualsForTesting(){timerCallback();}
 std::function<void()> chainSetup;
private:
 struct Mote {float x=0,y=0,size=1,glow=1,phase=0,speed=1,spin=0;bool bright=false;};
 class Bypass:public juce::TextButton {public:Bypass():juce::TextButton("BYPASS"){}void paintButton(juce::Graphics&,bool,bool)override;};
 void refreshPresets();void loadUserPreset(const juce::File&);void spawn(Mote&,bool below);
 void timerCallback()override;void presetFile(bool);void set(const char*,float);
 bool on(const char* id)const;bool powered(int pedal)const;int choice(const char* id)const;
 void sprite(juce::Graphics&,std::string_view id,float alpha=1)const;
 void paintDelayScreen(juce::Graphics&)const;void paintWraithScreen(juce::Graphics&)const;void paintFooter(juce::Graphics&)const;
 void repaintSurface(juce::Rectangle<float>);
 RevenantProcessor& processor;RevenantLook look;juce::Component surface;jedipalm::ScreenFit screenFit;
 juce::Image plate,lit,scaledPlate;std::array<juce::Image,std::size(revenant::layout::sprites)> cells;
 std::array<juce::Slider,revenant::Count> knobs;std::array<juce::Label,revenant::Count> readouts;
 std::array<juce::Slider,std::size(revenant::layout::sliders)> modeSwitches;
 std::array<juce::TextButton,std::size(revenant::layout::stomps)> stomps;
 std::array<juce::TextButton,std::size(revenant::layout::lamps)> lamps;
 std::array<juce::TextButton,std::size(revenant::layout::buttons)> syncs;
 juce::ComboBox tremDiv,delayDiv;jedipalm::TempoWindow tempo;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliders;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttons;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> choices;
 std::vector<juce::File> userPresets;
 jedipalm::PresetComboBox presets;jedipalm::PresetActionButton save{"SAVE"},setupButton{"SETUP"};Bypass bypass;
 std::unique_ptr<juce::FileChooser> chooser;juce::TooltipWindow tips{this,500};
 std::array<Mote,190> motes{};juce::Random random{0x5eed};
 float chorusLfo=0,flangeLfo=0,trem=1,echo=0,velvet=0,wraith=0,shownWraith=0;
 double clock=0,lastTick=0,tapOrigin=0;int lastProgram=-1;juce::int64 lastState=-1;
};
