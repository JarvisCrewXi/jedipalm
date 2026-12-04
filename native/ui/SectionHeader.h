#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "Readable.h"
namespace jedipalm {
struct SectionHeader {
 inline static juce::Typeface::Ptr heading;
 inline static int owners=0;
 static void place(juce::Component& c,juce::Rectangle<int> bounds,float scale=1){c.setTransform({});c.setBounds(bounds);c.setTransform(juce::AffineTransform::scale(scale));}
 static void controls(juce::Component& preset,juce::Component& save,juce::Component& action,float scale=1){
  preset.setComponentID("section-preset");save.setComponentID("section-save");action.setComponentID("section-action");
  place(preset,{270,30,270,34},scale);place(save,{552,30,64,34},scale);place(action,{882,30,96,34},scale);
 }
 static void paint(juce::Graphics& g,const juce::String& name,float input,float output,float width=1000,float height=80){
  juce::Graphics::ScopedSaveState state(g);g.addTransform(juce::AffineTransform::scale(width/1000.f));
  g.setGradientFill(juce::ColourGradient(juce::Colour(0xff102428),0,0,juce::Colour(0xff081518),1000,height,false));g.fillRect(0.f,0.f,1000.f,height);
  const juce::Colour teal(0xff75dfda),muted(0xff96b3b0);
  g.setColour(teal);g.setFont(readable(juce::Font(juce::FontOptions(10))));g.drawText("J E D I P A L M",20,9,230,14,juce::Justification::centredLeft);
  g.setColour(juce::Colour(0xffe7efe5));g.setFont(juce::Font(heading?juce::FontOptions(heading).withHeight(48):juce::FontOptions(30,juce::Font::bold)));g.drawText(name,20,23,240,49,juce::Justification::centredLeft);
  g.setColour(muted);g.setFont(readable(juce::Font(juce::FontOptions(9))));g.drawText("PRESET",270,10,270,15,juce::Justification::centredLeft);
  for(int lane=0;lane<2;++lane){const float peak=lane?output:input,db=juce::Decibels::gainToDecibels(peak,-60.f);const int x=634+lane*118;
   g.setColour(muted);g.drawText(lane?"OUTPUT":"INPUT",x,12,104,14,juce::Justification::centred);
   for(int i=0;i<26;++i){g.setColour((i>23?juce::Colour(0xffff7866):teal).withAlpha(db>=-60+(i+1)*60.f/26?.95f:.15f));g.fillRect(float(x+i*4),34.f,2.8f,8.f);}
   g.setColour(muted);g.drawText(peak>1e-5f?juce::String(db,1)+" dBFS":"-inf dBFS",x,48,104,15,juce::Justification::centred);
  }
  g.setColour(teal.withAlpha(.22f));g.drawHorizontalLine(int(height-1),0,1000);
 }
};
}
