#pragma once
#include "../ui/SectionHeader.h"
#include "../ui/ScreenFit.h"
#include "../ui/PresetComboBox.h"
#include "Processor.h"
#include <functional>
class AftermathLook final:public juce::LookAndFeel_V4 {
public:AftermathLook();void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&)override;void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool)override;void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool)override;
};
struct AftermathSpectrum {
 static constexpr int size=8192;juce::dsp::FFT fft{13};std::array<std::array<float,size>,6> history{};std::array<std::array<float,size/2>,3> power{};std::array<float,size*2> scratch{};int at=0;bool ready=false;bool frozen=false;
 void push(const aftermath::Frame&);void update();float dbAt(float,double,int)const;
};
class AftermathEQ final:public juce::Component {
public:AftermathEQ(AftermathProcessor&,AftermathSpectrum&);void paint(juce::Graphics&)override;void resized()override;void refresh();void choose(int);bool addBand(float hz=0,float gain=0);void mouseDown(const juce::MouseEvent&)override;void mouseDrag(const juce::MouseEvent&)override;void mouseUp(const juce::MouseEvent&)override;void mouseDoubleClick(const juce::MouseEvent&)override;void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&)override;bool keyPressed(const juce::KeyPress&)override;juce::Point<float> node(int)const;int selected=2;bool large=false;std::function<void(int)> selection;std::function<void()> expand;
private:AftermathProcessor& processor;AftermathSpectrum& spectrum;bool dragging=false;juce::Point<float> dragStart;float startHz=1000,startGain=0;
 std::array<juce::TextButton,aftermath::maxBands> selectors;
 std::array<juce::Slider,6> controls;
 std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,6> controlLinks;
 juce::ComboBox shape,slope;juce::TextButton add{"+ ADD BAND"},remove{"REMOVE"},bandActive{"BAND ON"},bandDynamic{"DYNAMIC"},freeze{"FREEZE"};
 std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> activeLink,dynamicLink;
 int bound=-1;juce::Rectangle<float> plot()const;void contextMenu();
};
class AftermathEditor final:public juce::AudioProcessorEditor,private juce::Timer {
public:explicit AftermathEditor(AftermathProcessor&);
 void useChainLevel(std::function<bool()> get,std::function<void(bool)> set);   // LEVEL MATCH becomes the Complete Chain's AUTO LEVEL
~AftermathEditor()override;void paint(juce::Graphics&)override;void resized()override;void visibilityChanged()override;void advanceForTesting(){timerCallback();}AftermathEQ& graphForTesting(){return eq;}void expandForTesting(bool b){showEQ(b);}bool keyPressed(const juce::KeyPress&)override;
private:
 AftermathProcessor& processor;AftermathLook look;juce::TooltipWindow tips{this,650};juce::Component surface;juce::Image background,lit;std::vector<juce::Image> cells;
 AftermathSpectrum spectrum;AftermathEQ eq,largeEq;
 std::array<juce::Slider,aftermath::Count> knobs;std::array<juce::Label,aftermath::Count> values;
 std::array<juce::Slider,3> bandKnobs;std::array<juce::Label,3> bandValues;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;
 std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,3> bandAttachments;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttons;
 std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> dynAttachment,matchAttachment;
 std::function<bool()> chainLevel;std::function<void(bool)> setChainLevel;
 std::array<juce::TextButton,6> engage;std::array<juce::TextButton,5> bandButtons;std::array<juce::TextButton,3> voices;
 void refreshDestruction();
 juce::TextButton dynamic{"DYNAMIC"},mono{"MONO CHECK"},stereo{"STEREO"},autoRelease{"AUTO RELEASE"},match{"LEVEL MATCH"},bypass{"BYPASS"},close{juce::String::fromUTF8("\xc3\x97")+"  CLOSE EQ"},openSculpt{"OPEN EQ"};jedipalm::PresetActionButton save{"SAVE"},load{"LOAD"},expand{"OPEN EQ"};juce::Slider dynThreshold;std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> thresholdAttachment;
 jedipalm::PresetComboBox presets;juce::Label hint;std::unique_ptr<juce::FileChooser> chooser;std::vector<juce::File> userPresets;
 int selected=2,lastProgram=-1,idle=0;bool expanded=false;float in=0,out=0,compIn=0,compOut=0,gr=0,limit=0,tp=0;
 std::array<juce::Point<float>,256> scope{};size_t scopeAt=0;std::array<float,180> levelHistory{};
 static juce::Point<float> point(int,float,float);static juce::Rectangle<float> screen(int);
 void timerCallback()override;void setupKnob(juce::Slider&,juce::Label&,int,int,float,float,float,const juce::String&);void selectBand(int);void showEQ(bool);void meters(juce::Graphics&);void presetFile(bool);void refreshPresets();void loadPreset(const juce::File&);static juce::File presetFolder();
    juce::String lastUserPreset;
    jedipalm::ScreenFit screenFit;
};
