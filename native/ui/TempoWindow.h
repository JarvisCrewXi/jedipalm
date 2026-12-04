#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
namespace jedipalm {
// A board's TEMPO window. A click taps the tempo, a drag or the wheel moves
// it (Shift for fine steps), and a right-click (Control-click) opens it to
// type one, to a tenth of a BPM: Return sets it, Escape or clicking away
// leaves it as it was. The owner draws the digits under it, and says through
// canSet when the tempo is not the board's to set (a host's, or the loops').
class TempoWindow final : public juce::Component, public juce::SettableTooltipClient {
public:
 std::function<void()> onTap,onBegin,onEnd;
 std::function<void(float)> onMove;   // by this many BPM
 std::function<void(float)> onType;   // to this BPM, already within lowest and highest
 std::function<float()> current;
 std::function<bool()> canSet;
 float lowest=40,highest=240;

 TempoWindow(){
  entry.setJustification(juce::Justification::centred);
  entry.setInputRestrictions(5,"0123456789.");
  entry.setSelectAllWhenFocused(true);
  entry.setColour(juce::TextEditor::backgroundColourId,juce::Colour(0xff050908));
  entry.setColour(juce::TextEditor::outlineColourId,juce::Colours::transparentBlack);
  entry.setColour(juce::TextEditor::focusedOutlineColourId,juce::Colours::transparentBlack);
  entry.setColour(juce::TextEditor::highlightColourId,juce::Colours::white.withAlpha(.18f));
  colour(juce::Colour(0xff9ee86b));
  entry.onReturnKey=[this]{finish(true);};
  entry.onEscapeKey=[this]{finish(false);};
  entry.onFocusLost=[this]{finish(false);};
  addChildComponent(entry);
 }
 // The lettering of the board's digits, for the typed tempo.
 void colour(juce::Colour c){entry.setColour(juce::TextEditor::textColourId,c);entry.setColour(juce::TextEditor::highlightedTextColourId,c);entry.setColour(juce::CaretComponent::caretColourId,c);entry.applyColourToAllText(c);}
 bool isTyping() const noexcept {return entry.isVisible();}
 // Opens the window for a typed tempo, as a right-click does.
 void type(){
  if(canSet&&!canSet())return;
  entry.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(),float(getHeight())*.56f,juce::Font::bold)));
  entry.setText(juce::String(current?current():120.f,1),juce::dontSendNotification);
  entry.setVisible(true);entry.grabKeyboardFocus();entry.selectAll();
 }

 // Tests: opens it as a right-click does, types `text` and finishes as
 // Return (or Escape) does. The editor posts those keys to the message loop,
 // which a check does not run, so this finishes directly.
 void typeForTesting(const juce::String& text,bool enter){
  type();if(!entry.isVisible())return;
  entry.setText(text,juce::dontSendNotification);finish(enter);
 }

 void resized() override {entry.setBounds(getLocalBounds().reduced(3));}
 void mouseDown(const juce::MouseEvent& e) override {dragged=false;menu=e.mods.isPopupMenu();if(menu)type();}
 void mouseDrag(const juce::MouseEvent& e) override {
  if(menu||(!dragged&&e.getDistanceFromDragStart()<3))return;
  if(!dragged){dragged=true;if(onBegin)onBegin();}
  const float dy=float(e.getDistanceFromDragStartY()-last);last=e.getDistanceFromDragStartY();
  if(onMove)onMove(-dy*(e.mods.isShiftDown()?.05f:.25f));
 }
 void mouseUp(const juce::MouseEvent&) override {
  if(dragged){if(onEnd)onEnd();}else if(!menu&&onTap)onTap();
  dragged=menu=false;last=0;
 }
 void mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& w) override {
  const float step=e.mods.isShiftDown()?.1f:1.f;
  if(onBegin)onBegin();if(onMove)onMove(w.deltaY>0?step:w.deltaY<0?-step:0.f);if(onEnd)onEnd();
 }

private:
 void finish(bool set){
  if(!entry.isVisible())return;
  entry.setVisible(false);
  if(!set)return;
  const auto text=entry.getText().trim();
  if(text.isEmpty()||!text.containsAnyOf("0123456789"))return;
  const float bpm=juce::jlimit(lowest,highest,std::round(text.getFloatValue()*10.f)*.1f);
  if(canSet&&!canSet())return;
  if(onType)onType(bpm);
 }
 juce::TextEditor entry;
 bool dragged=false,menu=false;int last=0;
};
}
