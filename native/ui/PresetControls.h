#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Steel.h"
namespace jedipalm {
// Controls given the "steel" property are brushed steel under an epoxy coat:
// keys are raised smoked steel with light lettering, menus dark glass in
// bright steel trim.
inline void presetFace(juce::Graphics& g,juce::Rectangle<float> r,bool hover,bool down,bool menu=false,bool physical=false){
 if(physical){
  auto face=r.reduced(1);g.setColour(juce::Colour(0xff020607));g.fillRoundedRectangle(r.reduced(.5f),4);
  const auto top=juce::Colour(menu?0xff071114:down?0xff122326:0xff3c5256),bottom=juce::Colour(menu?0xff020809:0xff112124);
  g.setGradientFill(juce::ColourGradient(top,0,face.getY(),bottom,0,face.getBottom(),false));g.fillRoundedRectangle(face,3);
  g.setColour(juce::Colour(hover?0xff86eee4:0xff526a6e));g.drawRoundedRectangle(face,3,1);
  g.setColour(juce::Colours::white.withAlpha(menu?.06f:down?.04f:.19f));g.drawHorizontalLine(juce::roundToInt(face.getY()+1),face.getX()+3,face.getRight()-3);return;
 }
 g.setColour(juce::Colour(menu?0xff071315:down?0xff25413f:0xff162b2e));g.fillRoundedRectangle(r.reduced(.5f),4);
 g.setColour(juce::Colour(hover?0xff72dcd3:0xff31595a));g.drawRoundedRectangle(r.reduced(.5f),4,1);
}
class PresetLook : public juce::LookAndFeel_V4 {
public:
 PresetLook(){setColour(juce::ComboBox::textColourId,juce::Colour(0xffe1ede6));setColour(juce::PopupMenu::backgroundColourId,juce::Colour(0xff071315));setColour(juce::PopupMenu::textColourId,juce::Colour(0xffe1ede6));setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff214742));}
 juce::Font getComboBoxFont(juce::ComboBox&)override{return juce::Font(juce::FontOptions(14));}
 void positionComboBoxText(juce::ComboBox& box,juce::Label& label)override{
  label.setBounds(10,0,box.getWidth()-44,box.getHeight());label.setBorderSize(juce::BorderSize<int>(0));label.setFont(getComboBoxFont(box));label.setJustificationType(juce::Justification::centredLeft);
 }
 void drawLabel(juce::Graphics& g,juce::Label& label)override{
  g.setColour(juce::Colour(0xffe1ede6));g.setFont(juce::Font(juce::FontOptions(14)));g.drawFittedText(label.getText(),label.getLocalBounds(),juce::Justification::centredLeft,1);
 }
 juce::Font getPopupMenuFont()override{return juce::Font(juce::FontOptions(16));}
 void drawComboBox(juce::Graphics& g,int w,int h,bool down,int,int,int,int,juce::ComboBox& box)override{
  if(bool(box.getProperties()["steel"])){steel::field(g,juce::Rectangle<float>(0,0,float(w),float(h)).reduced(.5f,1.f),box.isMouseOverOrDragging(),down);return;}
  presetFace(g,{0,0,float(w),float(h)},box.isMouseOverOrDragging(),down,true);arrow(g,float(w),float(h));
 }
 static void arrow(juce::Graphics& g,float w,float h){juce::Path p;p.startNewSubPath(w-24,h*.43f);p.lineTo(w-18,h*.59f);p.lineTo(w-12,h*.43f);g.setColour(juce::Colour(0xffd4e7e3));g.strokePath(p,juce::PathStrokeType(1.8f));}
};
class PresetActionButton : public juce::TextButton {
public:using juce::TextButton::TextButton;
 // Its words and the room they get, at the scale it is drawn (Steel.h scaleOf).
 juce::Font legendFont() const{return steel::caps(13.f*steel::scaleOf(*this));}
 juce::Rectangle<int> legendArea() const{return getLocalBounds().reduced(juce::roundToInt(6.f*steel::scaleOf(*this)),0);}
private:void paintButton(juce::Graphics& g,bool over,bool down)override{
 const float k=steel::scaleOf(*this);
 if(bool(getProperties()["steel"])){steel::cap(g,getLocalBounds().toFloat().reduced(1.f*k,2.f*k),4.f*k,(over||hasKeyboardFocus(true))&&isEnabled(),down);steel::legend(g,getButtonText(),legendArea(),legendFont(),isEnabled());return;}
 presetFace(g,getLocalBounds().toFloat(),over||hasKeyboardFocus(true),down,false,bool(getProperties()["physicalMonolith"]));g.setFont(juce::Font(juce::FontOptions(13*k)));g.setColour(juce::Colour(0xffd4e7e3));g.drawFittedText(getButtonText(),getLocalBounds().reduced(juce::roundToInt(6*k)),juce::Justification::centred,1);}
};
class PresetMenuButton : public juce::TextButton {
public:PresetMenuButton(){setLookAndFeel(&look);}
 ~PresetMenuButton()override{setLookAndFeel(nullptr);}
private:void paintButton(juce::Graphics& g,bool over,bool down)override{
 // A long preset name may still end in "..." here; the menu shows it whole.
 if(bool(getProperties()["steel"])){const float k=steel::scaleOf(*this);const auto text=steel::field(g,getLocalBounds().toFloat().reduced(.5f,1.f),over||hasKeyboardFocus(true),down);g.setFont(juce::Font(juce::FontOptions(14*k)));g.setColour(juce::Colour(0xffe8f0ec));g.drawFittedText(getButtonText(),text.reduced(9.f*k,0).toNearestInt(),juce::Justification::centredLeft,1);return;}
 presetFace(g,getLocalBounds().toFloat(),over||hasKeyboardFocus(true),down,true,bool(getProperties()["physicalMonolith"]));g.setFont(juce::Font(juce::FontOptions(14)));g.setColour(juce::Colour(0xffe1ede6));g.drawFittedText(getButtonText(),juce::Rectangle<int>(10,0,getWidth()-44,getHeight()),juce::Justification::centredLeft,1);PresetLook::arrow(g,float(getWidth()),float(getHeight()));}
 PresetLook look;
};
}
