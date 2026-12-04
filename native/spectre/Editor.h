#pragma once
#include "../ui/SectionHeader.h"
#include "../ui/PresetComboBox.h"
#include "../ui/ScreenFit.h"
#include "Layout.h"
#include "Processor.h"
// Spectre V3. The same 1000 x 1194 surface as Revenant and Lifeblood: the
// static board is one image, every lamp, ladder cell and ring that shows a
// state is a cell of a second image laid over it while that state is on, and
// pointers, arcs, screens and the treadle's rock are drawn live. All of it is
// placed by Layout.h, generated from the same page as the art.
class SpectreLook:public juce::LookAndFeel_V4 {
public:
 SpectreLook();
 void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&)override;
 void drawLinearSlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider::SliderStyle,juce::Slider&)override;
 int getSliderThumbRadius(juce::Slider&)override{return 7;}
 juce::Image thumb;
 void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool)override;
 void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool)override{}
};
class SpectreEditor final:public juce::AudioProcessorEditor,private juce::Timer {
public:explicit SpectreEditor(SpectreProcessor&);~SpectreEditor()override;void paint(juce::Graphics&)override;void resized()override;void advanceVisualsForTesting(){timerCallback();}
 std::function<void()> chainSetup;
private:
 class Bypass:public juce::TextButton {public:Bypass():juce::TextButton("BYPASS"){}void paintButton(juce::Graphics&,bool,bool)override;};
 // The treadle: drag up to rock toward the toe, down for the heel; the wheel
 // nudges it; a double-click drops it to the heel.
 class Treadle:public juce::Component {
 public:explicit Treadle(SpectreProcessor& p):processor(p){setMouseCursor(juce::MouseCursor::UpDownResizeCursor);}
  void mouseDown(const juce::MouseEvent&)override;void mouseDrag(const juce::MouseEvent&)override;void mouseUp(const juce::MouseEvent&)override;
  void mouseDoubleClick(const juce::MouseEvent&)override;void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&)override;
 private:SpectreProcessor& processor;float startValue=0;void set(float percent);juce::RangedAudioParameter* parameter()const;
 };
 void refreshPresets();void loadUserPreset(const juce::File&);
 void timerCallback()override;void presetFile(bool);void set(const char*,float);
 bool on(const char* id)const;bool powered(int pedal)const;int choice(const char* id)const;float value(const char* id)const;
 void sprite(juce::Graphics&,std::string_view id,float alpha=1)const;
 void paintBanshee(juce::Graphics&)const;void paintDoppel(juce::Graphics&)const;void paintPhantom(juce::Graphics&)const;void paintFooter(juce::Graphics&)const;
 void repaintSurface(juce::Rectangle<float>);
 SpectreProcessor& processor;SpectreLook look;juce::Component surface;jedipalm::ScreenFit screenFit;
 juce::Image plate,lit,scaledPlate;std::array<juce::Image,std::size(spectre::layout::sprites)> cells;
 std::array<juce::Slider,spectre::Count> knobs;std::array<juce::Label,spectre::Count> readouts;
 juce::Slider dial;std::array<juce::TextButton,spectre::modeCount> modeLamps;
 std::array<juce::TextButton,std::size(spectre::layout::stomps)> stomps;
 Treadle treadle{processor};juce::TextButton expression;   // expression: the footer's EXP key
 // AUTO: the SHAPE dial, the source keys, SYNC and TAP, and the screen's trace of the treadle.
 juce::Slider shapeDial;std::array<juce::TextButton,std::size(spectre::layout::keys)> keys;
 std::array<float,96> trace{};size_t traceAt=0;unsigned lastPicks=0;double pickLit=-1,tapLit=-1;
 void paintAuto(juce::Graphics&)const;
 // LAG on the screens: the average of the last five seconds while shifting, so it reads steady.
 std::array<float,150> lagHistory{};size_t lagAt=0;float lagShown=0;
 std::array<juce::Slider,std::size(spectre::layout::sliders)> modeSwitches;std::array<juce::TextButton,std::size(spectre::layout::buttons)> pushes;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliders;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttons;
 std::vector<juce::File> userPresets;
 jedipalm::PresetComboBox presets;jedipalm::PresetActionButton save{"SAVE"},setupButton{"SETUP"};Bypass bypass;
 std::unique_ptr<juce::FileChooser> chooser;juce::TooltipWindow tips{this,500};
 double clock=0,lastTick=0;int lastProgram=-1;juce::int64 lastState=-1;
};
