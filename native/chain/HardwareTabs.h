#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../ui/Steel.h"

namespace chain_ui {
// Fixed studio lighting: changing selection never rotates the metal highlights.
inline void metal(juce::Graphics& g, juce::Rectangle<float> r, float radius) {
    juce::ColourGradient face(juce::Colour(0xff33494d),0,r.getY(),juce::Colour(0xff132529),0,r.getBottom(),false);
    face.addColour(.18,juce::Colour(0xff293c40));
    face.addColour(.46,juce::Colour(0xff2b4044));
    face.addColour(.52,juce::Colour(0xff243a3e));
    face.addColour(.82,juce::Colour(0xff1a3034));
    g.setGradientFill(face);g.fillRoundedRectangle(r,radius);
    {juce::Graphics::ScopedSaveState clip(g);juce::Path p;p.addRoundedRectangle(r,radius);g.reduceClipRegion(p);
     for(int row=0;row<int(r.getHeight());++row){
        const float alpha=row%3==0?.025f:.009f;
        g.setColour((row%2==0?juce::Colours::white:juce::Colours::black).withAlpha(alpha));
        g.drawHorizontalLine(juce::roundToInt(r.getY())+row,r.getX()+1,r.getRight()-1);
     }}
    g.setColour(juce::Colour(0xff111c20));g.drawRoundedRectangle(r,radius,1.f);
    g.setColour(juce::Colours::white.withAlpha(.12f));
    g.drawLine(r.getX()+radius,r.getY()+1,r.getRight()-radius,r.getY()+1,1.f);
}

// Matches the raised Room / Plate / Church faces in Monolith.
inline void housingButton(juce::Graphics& g, juce::Rectangle<float> r, bool selected, bool over, bool down) {
    const juce::Colour accent(0xffc4f477);
    g.setColour(juce::Colour(0xff020708));g.fillRoundedRectangle(r.translated(0,1),3);
    auto top=juce::Colour(down?0xff132124:0xff34474b);
    auto bottom=juce::Colour(down?0xff1d3033:0xff101d20);
    if(selected){top=top.interpolatedWith(accent,.14f);bottom=bottom.interpolatedWith(accent,.06f);}
    if(over)top=top.brighter(.15f);
    g.setGradientFill(juce::ColourGradient(top,0,r.getY(),bottom,0,r.getBottom(),false));
    g.fillRoundedRectangle(r,3);
    g.setColour(selected?accent.withAlpha(.7f):juce::Colour(0xff52676a));g.drawRoundedRectangle(r,3,1);
    g.setColour(juce::Colours::white.withAlpha(down?.04f:.19f));
    g.drawHorizontalLine(juce::roundToInt(r.getY()+1),r.getX()+3,r.getRight()-3);
    g.setColour(juce::Colours::black.withAlpha(.55f));
    g.drawHorizontalLine(juce::roundToInt(r.getBottom()-1),r.getX()+3,r.getRight()-3);
}

class HardwareTab final : public juce::TextButton {
public:
    bool isLit()const{return lit;}
    void setLit(bool value){if(lit!=value){lit=value;repaint();}}
private:
    bool lit=true;
    void paintButton(juce::Graphics& g,bool over,bool down) override {
        const float s=float(getHeight())/32.f;
        // A smoked steel key set in bright steel trim, as the preset fields
        // are. The selected tab's coat takes on the lime of its lamp.
        const auto rim=getLocalBounds().toFloat().reduced(1.f,2.f);
        jedipalm::steel::bezel(g,rim,4.f*s,1.8f*s);
        const auto face=rim.reduced(1.8f*s);const bool selected=getToggleState();
        const juce::Colour lime(0xffc6ff64);
        jedipalm::steel::cap(g,face,3.f*s,over||hasKeyboardFocus(true),down);
        if(selected){
            juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(face,3.f*s);g.reduceClipRegion(clip);
            g.setGradientFill(juce::ColourGradient(lime.withAlpha(.07f),0,face.getY(),lime.withAlpha(.16f),0,face.getBottom(),false));g.fillRect(face);
        }
        juce::GlyphArrangement glyphs;
        glyphs.addFittedText(jedipalm::steel::caps(13.f*s),getButtonText(),face.getX()+5*s,face.getY()+1*s,face.getWidth()-10*s,face.getHeight()-4*s,juce::Justification::centred,1);
        juce::Path letters;glyphs.createPath(letters);
        g.setColour(juce::Colours::black.withAlpha(.75f));g.fillPath(letters,juce::AffineTransform::translation(0,1.f*s));
        g.setColour(selected?jedipalm::steel::ink:lit?juce::Colour(0xffb4c8c4):juce::Colour(0xff6a8584));g.fillPath(letters);
        const auto indicator=lit?lime:juce::Colour(0xff233538);
        if(lit){g.setColour(lime.withAlpha(.25f));g.fillRoundedRectangle(face.getX()+11*s,face.getBottom()-4*s,face.getWidth()-22*s,4*s,2*s);}
        g.setColour(indicator);g.fillRoundedRectangle(face.getX()+12*s,face.getBottom()-3*s,face.getWidth()-24*s,2*s,1*s);
    }
};
class BypassButton final:public juce::TextButton {
public:BypassButton(){setButtonText("BYPASS ALL");setClickingTogglesState(true);}
 // Its words and the room right of the lamp, at the toolbar's scale.
 juce::Font legendFont() const{return jedipalm::steel::caps(12.5f*jedipalm::steel::scaleOf(*this));}
 juce::Rectangle<int> legendArea() const{return getLocalBounds().withTrimmedLeft(juce::roundToInt(18.f*jedipalm::steel::scaleOf(*this)));}
 juce::String legendText() const{return getToggleState()?"BYPASSED":"BYPASS ALL";}
private:void paintButton(juce::Graphics& g,bool over,bool down)override{
 // A smoked steel key that stays pressed while the chain is bypassed, its lamp red.
 const float k=jedipalm::steel::scaleOf(*this);
 const bool on=getToggleState();const auto r=getLocalBounds().toFloat().reduced(1.f*k,2.f*k);
 jedipalm::steel::cap(g,r,4.f*k,over||hasKeyboardFocus(true),down||on);
 const auto led=juce::Rectangle<float>(7.f*k,7.f*k).withCentre({r.getX()+15.f*k,r.getCentreY()});
 g.setColour(juce::Colour(0xff0b1214));g.fillEllipse(led.expanded(1.6f*k));
 if(on){g.setColour(juce::Colour(0xffff5a4e).withAlpha(.35f));g.fillEllipse(led.expanded(3.5f*k));}
 g.setColour(on?juce::Colour(0xffff5a4e):juce::Colour(0xff40292a));g.fillEllipse(led);
 jedipalm::steel::legend(g,legendText(),legendArea(),legendFont());
 }
};
// A smoked steel key that stays down while it is on, its lamp lime.
class LampKey:public juce::TextButton {
public:explicit LampKey(const juce::String& text){setButtonText(text);setClickingTogglesState(true);}
private:void paintButton(juce::Graphics& g,bool over,bool down)override{
 const bool on=getToggleState();const auto r=getLocalBounds().toFloat().reduced(1.f,2.f);
 jedipalm::steel::cap(g,r,4.f,over||hasKeyboardFocus(true),down||on);
 const auto led=juce::Rectangle<float>(7.f,7.f).withCentre({r.getX()+12.f,r.getCentreY()});
 g.setColour(juce::Colour(0xff0b1214));g.fillEllipse(led.expanded(1.6f));
 if(on){g.setColour(juce::Colour(0xffc4f477).withAlpha(.35f));g.fillEllipse(led.expanded(3.5f));}
 g.setColour(on?juce::Colour(0xffc4f477):juce::Colour(0xff2f3a26));g.fillEllipse(led);
 const auto text=getLocalBounds().withTrimmedLeft(23).withTrimmedRight(5);
 auto font=jedipalm::steel::caps(12.5f);const float wide=juce::GlyphArrangement::getStringWidth(font,getButtonText());
 if(wide>float(text.getWidth())-4)font=jedipalm::steel::caps(12.5f*(float(text.getWidth())-4)/wide);
 jedipalm::steel::legend(g,getButtonText(),text,font);
 }
};
class BypassShade final:public juce::Component {
public:BypassShade(){setInterceptsMouseClicks(false,false);setComponentID("chain-bypass-shade");}
 void paint(juce::Graphics& g)override{g.fillAll(juce::Colours::black.withAlpha(.65f));auto box=juce::Rectangle<float>(getWidth()*.64f,64.f).withCentre(getLocalBounds().toFloat().getCentre());g.setColour(juce::Colour(0xff142427).withAlpha(.96f));g.fillRoundedRectangle(box,8);g.setColour(juce::Colour(0xffe3ebde));g.setFont(juce::FontOptions(16.f,juce::Font::bold));g.drawText("CHAIN BYPASSED",box.removeFromTop(34),juce::Justification::centred);g.setColour(juce::Colour(0xffaabbb5));g.setFont(juce::FontOptions(12.f));g.drawText("Dry signal - Click BYPASSED to restore effects",box,juce::Justification::centred);}
};
class PowerSwitch final : public juce::ToggleButton {
private:
    void paintButton(juce::Graphics& g,bool over,bool down) override {
        const float s=float(getHeight())/36.f;
        auto track=juce::Rectangle<float>(getWidth()*.5f-7*s,3*s,14*s,getHeight()-6*s);
        g.setColour(juce::Colour(0xff020709));g.fillRoundedRectangle(track,4*s);
        g.setColour(juce::Colour(0xff52646a));g.drawRoundedRectangle(track,4*s,1*s);
        g.setColour(juce::Colour(0xffa5b5b9));
        g.fillRect(track.getX()-3*s,track.getY()+4*s,1*s,4*s);
        g.drawEllipse(track.getX()-4*s,track.getBottom()-8*s,3*s,3*s,.7f*s);
        auto lever=juce::Rectangle<float>(track.getX()+1*s,getToggleState()?track.getY()+2*s:track.getBottom()-14*s,track.getWidth()-2*s,12*s);
        g.setColour(juce::Colours::black.withAlpha(.8f));g.fillRoundedRectangle(lever.translated(0,2*s),2*s);
        jedipalm::steel::cap(g,lever,2*s,over,down,jedipalm::steel::Metal::bright);
        for(int i=0;i<3;++i){g.setColour(juce::Colour(0xff4a565c));g.drawLine(lever.getX()+3*s,lever.getY()+(4.f+float(i)*2)*s,lever.getRight()-3*s,lever.getY()+(4.f+float(i)*2)*s,.7f*s);}
        if(over||down||hasKeyboardFocus(true)){g.setColour(juce::Colours::white.withAlpha(.7f));g.drawRoundedRectangle(lever,2*s,1*s);}
    }
};
}
