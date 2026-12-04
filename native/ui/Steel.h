#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdint>
#include "Readable.h"
// Brushed steel under an epoxy coat: the keys, dropdowns and trim, and the
// standalone apps' Audio Setup window. The metal is the V3 faceplates'
// brushed titanium (v3/parts.js), brushed along each key's length as the rack
// panels are, under a thicker and glossier coat than theirs.
//
// Keys are smoked: their coat is tinted, so the steel shows dark through it
// and the lettering on it is light, readable at a glance. Each key's edge is
// a polished chamfer cut through the coat to bright steel. Trim and small
// parts (dropdown bezels, tab rims, switch levers, scroll thumbs) are bright
// steel.
namespace jedipalm::steel {
enum class Metal { smoked, bright };
// Light at the top and deepening evenly toward the foot, never darker across
// the middle. `lift` brightens (hover) or darkens (pressed) the whole face.
inline juce::ColourGradient face(juce::Rectangle<float> r,float lift=0,Metal metal=Metal::smoked){
    const auto c=[lift](juce::uint32 argb){const juce::Colour col(argb);return lift>=0?col.brighter(lift):col.darker(-lift);};
    const bool smoked=metal==Metal::smoked;
    juce::ColourGradient g(c(smoked?0xff5b676c:0xffbcc2c5),r.getX(),r.getY(),c(smoked?0xff1d2427:0xff5f676b),r.getX()+r.getHeight()*.4f,r.getBottom(),false);
    g.addColour(.5,c(smoked?0xff343d41:0xff8a9195));
    return g;
}
// The grain: each row of device pixels a touch lighter or darker, in streaks
// about 40 px long that swell and fade along it. It depends only on the row,
// so it never crawls while a key repaints.
inline void brush(juce::Graphics& g,juce::Rectangle<float> r,float strength=1.f){
    const auto noise=[](std::uint32_t n){n*=0x9e3779b1u;n^=n>>15;n*=0x85ebca77u;n^=n>>13;n*=0xc2b2ae35u;n^=n>>16;return float(n&0xffffu)/32767.5f-1.f;};
    const auto tone=[strength](float v){return v>0?juce::Colours::white.withAlpha(juce::jmin(1.f,v*.11f*strength)):juce::Colours::black.withAlpha(juce::jmin(1.f,-v*.06f*strength));};
    const int stops=juce::jlimit(2,24,juce::roundToInt(r.getWidth()/40.f));
    const float step=1.f/juce::jmax(1.f,g.getInternalContext().getPhysicalPixelScaleFactor());
    std::uint32_t row=0;
    for(float y=r.getY();y<r.getBottom();y+=step,++row){
        // Gentle bands a few rows wide under the fine grain of each row, never
        // strong enough to read as a stripe across the key.
        const float t=float(row%5)/5.f,band=juce::jmap(t*t*(3-2*t),noise(row/5),noise(row/5+1))*.25f;
        const auto at=[&](int i){return tone(band+noise(row*32u+std::uint32_t(i)+7000u)*.85f);};
        juce::ColourGradient streak(at(0),r.getX(),0,at(stops),r.getRight(),0,false);
        for(int i=1;i<stops;++i)streak.addColour(double(i)/stops,at(i));
        g.setGradientFill(streak);g.fillRect(juce::Rectangle<float>(r.getX(),y,r.getWidth(),juce::jmin(step,r.getBottom()-y)));
    }
}
// The epoxy coat over the brushed face: a soft light reflected across the top
// of the dome, the faint diagonal glare of the pedals' clear coat, light
// caught in the resin along the foot, and the coat deepening toward the
// bottom. Pressed, the reflections dim.
inline void coat(juce::Graphics& g,juce::Rectangle<float> r,float radius,bool down=false,Metal metal=Metal::smoked){
    juce::Graphics::ScopedSaveState keep(g);
    juce::Path clip;clip.addRoundedRectangle(r,radius);g.reduceClipRegion(clip);
    const bool smoked=metal==Metal::smoked;
    const float k=down?.4f:1.f,h=r.getHeight();
    g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack,0,r.getY()+h*.55f,juce::Colours::black.withAlpha(smoked?.2f:.24f),0,r.getBottom(),false));g.fillRect(r);
    const auto dome=r.reduced(juce::jmax(2.f,radius*.6f),juce::jmax(1.f,h*.06f)).withHeight(h*.5f);
    juce::ColourGradient gloss(juce::Colours::white.withAlpha((smoked?.24f:.5f)*k),0,dome.getY(),juce::Colours::transparentWhite,0,dome.getBottom(),false);
    gloss.addColour(.45,juce::Colours::white.withAlpha((smoked?.07f:.2f)*k));
    g.setGradientFill(gloss);g.fillRoundedRectangle(dome,juce::jmin(radius,dome.getHeight()*.5f));
    juce::Path glare;glare.startNewSubPath(r.getX(),r.getY());glare.lineTo(r.getX()+juce::jmin(r.getWidth()*.3f,h*1.6f),r.getY());
    glare.lineTo(r.getX()+juce::jmin(r.getWidth()*.18f,h),r.getBottom());glare.lineTo(r.getX(),r.getBottom());glare.closeSubPath();
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha((smoked?.07f:.12f)*k),r.getX(),r.getY(),juce::Colours::transparentWhite,r.getX()+h*1.2f,r.getBottom(),false));g.fillPath(glare);
    g.setColour(juce::Colours::white.withAlpha((smoked?.1f:.2f)*k));
    g.fillRect(juce::Rectangle<float>(r.getX()+radius,r.getBottom()-juce::jmax(1.6f,h*.07f),r.getWidth()-2*radius,juce::jmax(.8f,h*.035f)));
}
// The key's edge, then its outline. Smoked, a polished chamfer: bright along
// the top where it faces the light, dimmer down the sides, a thin catch-light
// along the foot. Bright, the coat's rounded edge: lit at the top and dark at
// the foot. Pressed, either turns from the light.
inline void edge(juce::Graphics& g,juce::Rectangle<float> r,float radius,bool down=false,Metal metal=Metal::smoked){
    const auto white=juce::Colours::white;
    if(metal==Metal::smoked){
        juce::ColourGradient chamfer(white.withAlpha(down?.3f:.72f),0,r.getY(),white.withAlpha(down?.26f:.2f),0,r.getBottom(),false);
        chamfer.addColour(.2,white.withAlpha(down?.16f:.34f));
        chamfer.addColour(.55,white.withAlpha(down?.1f:.12f));
        g.setGradientFill(chamfer);g.drawRoundedRectangle(r.reduced(.7f),juce::jmax(0.f,radius-.7f),1.1f);
    }else{
        const auto lit=white.withAlpha(.6f),shade=juce::Colours::black.withAlpha(.55f);
        juce::ColourGradient bevel(down?shade:lit,0,r.getY(),down?lit.withMultipliedAlpha(.4f):shade,0,r.getBottom(),false);
        bevel.addColour(.12,(down?shade:lit).withMultipliedAlpha(.25f));
        bevel.addColour(.85,juce::Colours::transparentBlack);
        g.setGradientFill(bevel);g.drawRoundedRectangle(r.reduced(.8f),juce::jmax(0.f,radius-.8f),1.2f);
    }
    g.setColour(juce::Colour(0xff050a0b).withAlpha(.95f));g.drawRoundedRectangle(r,radius,1.f);
}
// A raised key on its shadow, smoked unless asked for bright steel. Pressed,
// it sinks onto the shadow and its face darkens; under the pointer it lifts.
inline void cap(juce::Graphics& g,juce::Rectangle<float> r,float radius,bool over=false,bool down=false,Metal metal=Metal::smoked){
    const bool smoked=metal==Metal::smoked;
    g.setColour(juce::Colours::black.withAlpha(.55f));g.fillRoundedRectangle(r.translated(0,down?.5f:1.3f),radius);
    {
        juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(r,radius);g.reduceClipRegion(clip);
        g.setGradientFill(face(r,down?(smoked?-.3f:-.22f):over?(smoked?.22f:.07f):0.f,metal));g.fillRect(r);
        brush(g,r,smoked?.8f:1.f);
    }
    coat(g,r,radius,down,metal);
    edge(g,r,radius,down,metal);
}
// Bright steel trim around a recess, bright along its top edge.
inline void bezel(juce::Graphics& g,juce::Rectangle<float> r,float radius,float width=2.f){
    g.setColour(juce::Colours::black.withAlpha(.5f));g.fillRoundedRectangle(r.translated(0,1.f),radius);
    const float inner=juce::jmax(0.f,radius-width*.7f);
    juce::Path ring;ring.addRoundedRectangle(r,radius);ring.addRoundedRectangle(r.reduced(width),inner);ring.setUsingNonZeroWinding(false);
    g.setGradientFill(face(r,0,Metal::bright));g.fillPath(ring);
    g.setColour(juce::Colours::white.withAlpha(.6f));g.drawLine(r.getX()+radius,r.getY()+.9f,r.getRight()-radius,r.getY()+.9f,.8f);
    g.setColour(juce::Colour(0xff0d1416).withAlpha(.9f));g.drawRoundedRectangle(r,radius,1.f);
    g.setColour(juce::Colours::black.withAlpha(.55f));g.drawRoundedRectangle(r.reduced(width),inner,.8f);
}
// Dark glass, as the screens on the V3 hardware.
inline void glass(juce::Graphics& g,juce::Rectangle<float> r,float radius){
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0b181b),0,r.getY(),juce::Colour(0xff020708),0,r.getBottom(),false));g.fillRoundedRectangle(r,radius);
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(.07f),0,r.getY(),juce::Colours::transparentWhite,0,r.getY()+r.getHeight()*.5f,false));g.fillRoundedRectangle(r,radius);
    g.setColour(juce::Colours::black.withAlpha(.7f));g.drawRoundedRectangle(r.reduced(.5f),radius,1.f);
}
// The lettering on a smoked key: light, on its own shadow.
inline const juce::Colour ink{0xffeef3ef};
inline juce::Font caps(float height){return juce::Font(juce::FontOptions(height,juce::Font::bold).withKerningFactor(.06f));}
// The scale a key's lettering is drawn at. The Chain sets "scale" on its
// toolbar keys to the window's, so the keys and their words shrink together
// on a short screen instead of the words outgrowing the keys. A template, not
// juce::Component: JUCE's Mac plugin wrappers #define Component as
// juce::Component, which would make that juce::juce::Component here.
template<class Any> float scaleOf(const Any& c){return float(double(c.getProperties().getWithDefault("scale",1.0)));}
// A legend's font, smaller rather than cut short: drawFittedText squeezes a
// line to 80% and past that ends it with "...", which hides what a key does.
inline juce::Font fitted(const juce::Font& f,const juce::String& t,float width){
    const float squeezed=juce::GlyphArrangement::getStringWidth(f,t)*.8f;
    return width>0&&squeezed>width?f.withHeight(f.getHeight()*width/squeezed*.98f):f;
}
inline void legend(juce::Graphics& g,const juce::String& t,juce::Rectangle<int> r,const juce::Font& f,bool enabled=true,juce::Justification j=juce::Justification::centred){
    g.setFont(fitted(f,t,float(r.getWidth())));
    g.setColour(juce::Colours::black.withAlpha(enabled?.75f:.35f));g.drawFittedText(t,r.translated(0,1),j,1,.8f);
    g.setColour(ink.withAlpha(enabled?1.f:.35f));g.drawFittedText(t,r,j,1,.8f);
}
inline void chevron(juce::Graphics& g,juce::Rectangle<float> r,juce::Colour colour,float thickness=1.8f){
    juce::Path p;const auto c=r.getCentre();const float w=std::min(r.getWidth(),r.getHeight())*.32f;
    p.startNewSubPath(c.x-w,c.y-w*.45f);p.lineTo(c.x,c.y+w*.45f);p.lineTo(c.x+w,c.y-w*.45f);
    g.setColour(colour);g.strokePath(p,juce::PathStrokeType(thickness,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}
// A dropdown: dark glass in bright steel trim, its arrow on a small smoked
// key. Returns the glass area left for the text.
inline juce::Rectangle<float> field(juce::Graphics& g,juce::Rectangle<float> r,bool over,bool down){
    const float radius=std::min(5.f,r.getHeight()*.16f);
    bezel(g,r,radius);
    auto inside=r.reduced(2.f);glass(g,inside,radius*.7f);
    auto key=inside.removeFromRight(std::min(inside.getHeight()*1.1f,inside.getWidth()*.3f)).reduced(3.f);
    cap(g,key,radius*.6f,over,down);
    chevron(g,key.translated(0,1.f),juce::Colours::black.withAlpha(.6f));chevron(g,key,ink);
    return inside;
}
}
