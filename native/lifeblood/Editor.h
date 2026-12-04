#pragma once
#include "../ui/SectionHeader.h"
#include "../ui/PresetComboBox.h"
#include "../ui/ScreenFit.h"
#include "../ui/TempoWindow.h"
#include "Layout.h"
#include "Processor.h"
#include "EqDisplay.h"
// A page turner, or the computer keyboard, plays the looper's stomps: RIGHT
// or PAGE DOWN is REC / PLAY, LEFT or PAGE UP is STOP, BACKSPACE is
// UNDO, and 1 to 4 are the loop pads. A key held down acts once, never on
// the keyboard's repeat. The Complete Chain answers the same keys on every tab.
// SPACE is never the looper's, in the standalone app or a DAW: it stays the
// transport's, or does nothing.
class LooperKeys {
public:
 bool pressed(LifebloodProcessor&,const juce::KeyPress&);
 void released();
 // A key let go in another window never reports its release here: forget
 // every key while the window is not the one being typed into.
 void reset(){held.clear();}
private:
 std::vector<int> held;
};
// Lifeblood V3, built as Revenant V3 is. One 1000 x 1194 surface for the
// standalone and the Complete Chain alike. The static board is one image;
// every lamp, bar and ring that shows a state is a cell of a second image laid
// over it while that state is on; pointers, arcs, thumbs and screens are drawn
// live. All of it is placed by Layout.h, generated from the same page as the art.
class LifebloodLook:public juce::LookAndFeel_V4 {
public:
 LifebloodLook();
 void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&)override;
 void drawLinearSlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider::SliderStyle,juce::Slider&)override;
 int getSliderThumbRadius(juce::Slider&)override{return 7;}
 void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool)override;
 void drawButtonText(juce::Graphics&,juce::TextButton&,bool,bool)override;
 void drawComboBox(juce::Graphics&,int,int,bool,int,int,int,int,juce::ComboBox&)override{}
 juce::Font getComboBoxFont(juce::ComboBox&)override;
 void positionComboBoxText(juce::ComboBox&,juce::Label&)override;
 juce::Image thumb;
};
class LifebloodEditor final:public juce::AudioProcessorEditor,private juce::Timer {
public:
 explicit LifebloodEditor(LifebloodProcessor&);~LifebloodEditor()override;
 void paint(juce::Graphics&)override;void resized()override;
 bool keyPressed(const juce::KeyPress&)override;bool keyStateChanged(bool)override;
 void advanceVisualsForTesting(){timerCallback();}
 void expandEqForTesting(bool b){showEq(b);}
 void showSetupForTesting(bool b){showSetup(b);}
 // What LOOP LENGTH's menu does with its answer: 1 to 5 the usual lengths,
 // 101 to 116 CUSTOM's, 0 nothing chosen.
 void chooseLoopLengthForTesting(int id){chooseLoopLength(id);}
 LifebloodEqDisplay& equalizerForTesting(){return eqDisplay;}
 std::function<void()> chainSetup;
private:
 // A loop pad: a press records, or mutes and unmutes; holding it, or a
 // right-click, clears that loop.
 class Pad final:public juce::Component,public juce::SettableTooltipClient,private juce::Timer {
 public:
  std::function<void()> onPress,onClear;
  bool hitTest(int x,int y)override{return getLocalBounds().toFloat().getCentre().getDistanceFrom({float(x),float(y)})<=getWidth()*.5f;}
  void mouseDown(const juce::MouseEvent& e)override{if(e.mods.isPopupMenu()){if(onClear)onClear();return;}if(onPress)onPress();startTimer(800);}
  void mouseUp(const juce::MouseEvent&)override{stopTimer();}
 private:
  void timerCallback()override{stopTimer();if(isMouseButtonDown()&&onClear)onClear();}
 };
 // LOOP LENGTH's window: its menu lists the usual lengths, and CUSTOM with
 // every length from 1 to 16 bars.
 class MenuBox final:public juce::ComboBox {
 public:
  std::function<void()> popup;
  void showPopup()override{if(popup)popup();else juce::ComboBox::showPopup();}
 };
 // SETUP: the settings a board does not show, and the audio device.
 class SetupPanel final:public juce::Component {
 public:
  void paint(juce::Graphics&)override;
  juce::Slider floor;juce::ToggleButton guard{"PEAK GUARD"},bypass{"BYPASS THE BOARD"};jedipalm::PresetActionButton audio{"AUDIO SETUP"},close{"CLOSE"};
  juce::Typeface::Ptr face;
 };
 void refreshPresets();void loadUserPreset(const juce::File&);void presetFile(bool);void loopLengthMenu();void chooseLoopLength(int);void exportLoops();
 void timerCallback()override;void set(const char*,float);void attachKnob(size_t,int);void selectBand(int);void showEq(bool);void showSetup(bool);void showBoard();
 bool on(const char* id)const;bool powered(int pedal)const;int choice(const char* id)const;bool loopPointAfter()const;
 void sprite(juce::Graphics&,std::string_view id,float alpha=1)const;
 void paintLooper(juce::Graphics&)const;void paintTuner(juce::Graphics&)const;void paintDynamics(juce::Graphics&)const;void paintLoopScreen(juce::Graphics&)const;void paintFooter(juce::Graphics&)const;void paintOverlay(juce::Graphics&)const;
 void updateMeters();void repaintSurface(juce::Rectangle<float>);
 LifebloodProcessor& processor;LifebloodLook look;juce::Component surface;jedipalm::ScreenFit screenFit;
 LifebloodSpectrum spectrum;LifebloodEqDisplay eqDisplay,expandedEq;
 juce::Image plate,lit,scaledPlate;std::array<juce::Image,std::size(lifeblood::layout::sprites)> cells;
 std::array<juce::Slider,std::size(lifeblood::layout::knobs)> knobs;std::array<juce::Label,std::size(lifeblood::layout::knobs)> readouts;std::array<int,std::size(lifeblood::layout::knobs)> knobParameter{};
 std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,std::size(lifeblood::layout::knobs)> knobAttachments;
 juce::Slider muteSwitch;
 std::array<juce::TextButton,std::size(lifeblood::layout::stomps)> stomps;
 std::array<juce::TextButton,std::size(lifeblood::layout::lamps)> lamps;
 std::array<juce::TextButton,std::size(lifeblood::layout::buttons)> buttons;
 std::array<Pad,std::size(lifeblood::layout::pads)> pads;
 jedipalm::TempoWindow tempo;juce::ComboBox countIn;MenuBox loopLength;juce::TextButton closeEq{"CLOSE"};SetupPanel setupPanel;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> toggles;
 std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> choices;
 std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> floorAttachment;
 std::vector<juce::File> userPresets;
 jedipalm::PresetComboBox presets;jedipalm::PresetActionButton save{"SAVE"},setupButton{"SETUP"};
 std::unique_ptr<juce::FileChooser> chooser;juce::TooltipWindow tips{this,500};LooperKeys keys;
 float in=0,out=0,gr=0,lift=0,dynamics=0;double clock=0,lastTick=0,exportedAt=-10;int lastCustomBars=-1;
 int selectedBand=2,lastProgram=-1;bool eqLarge=false,setup=false,focused=false;int idleFrames=0;juce::int64 lastState=-1;juce::String lastUserPreset;
};
