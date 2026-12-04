#include "Editor.h"
#include "ui/Readable.h"
#include "BinaryData.h"
#include "MonolithControlArt.h"
using namespace monolith;
namespace {
const juce::Colour accent(0xffd6ef92),muted(0xffa0aa97),line(0xff3d4636),ink(0xffebeee6);
juce::Colour meterColour(float db) {
    return db>=-3.f?juce::Colour(0xffff635b):db>=-12.f?juce::Colour(0xffffce57):juce::Colour(0xff98e96c);
}
constexpr int meterSegments=91;
constexpr float meterTop=166.f,meterBottom=706.f,meterStep=6.f;
float segmentDb(int segment) { return -60.f+60.f*float(segment)/float(meterSegments-1); }
juce::Font sans(float size,bool bold=false) {return jedipalm::readable(juce::Font(juce::FontOptions("Avenir Next",size*1.15f+2.f,bold?juce::Font::bold:juce::Font::plain)));}
juce::Font mono(float size) {return jedipalm::readable(juce::Font(juce::FontOptions("Menlo",size*1.18f+2.f,juce::Font::plain)));}
void text(juce::Graphics& g,const juce::String& s,float x,float y,float w,float h,float size,juce::Colour colour=ink,bool fixed=false,int align=juce::Justification::left) {
    g.setColour(colour);g.setFont(fixed?mono(size):sans(size));g.drawText(s,juce::Rectangle<float>(x,y,w,h),align);
}
juce::TextLayout tooltipLayout(const juce::String& tip,juce::Colour colour) {
    juce::AttributedString text; text.setJustification(juce::Justification::centred);
    text.append(tip,juce::Font(juce::FontOptions(15.f,juce::Font::bold)),colour);
    juce::TextLayout layout;layout.createLayoutWithBalancedLineLengths(text,440.f);return layout;
}
void rule(juce::Graphics& g,float x,float y,float w,juce::Colour c=line) {g.setColour(c);g.drawHorizontalLine(juce::roundToInt(y),x,x+w);}
void box(juce::Graphics& g,float x,float y,float w,float h,juce::Colour c,float r=4) {g.setColour(c);g.fillRoundedRectangle(x,y,w,h,r);g.setColour(line);g.drawRoundedRectangle(x+.5f,y+.5f,w-1,h-1,r,1);}
// Cached artwork supplies the material; only a few inexpensive arcs follow the parameter.
void valueRing(juce::Graphics& g,juce::Point<float> centre,float rx,float ry,float start,float end,float pos,juce::Colour colour,float opacity=1.f) {
    juce::Path track;track.addCentredArc(centre.x,centre.y,rx,ry,0,start,end,true);
    g.setColour(juce::Colour(0xff061416).withAlpha(opacity));g.strokePath(track,juce::PathStrokeType(3.6f));
    g.setColour(colour.withAlpha(.13f*opacity));g.strokePath(track,juce::PathStrokeType(2.f));
    if(pos<=0.f)return;
    juce::Path fill;fill.addCentredArc(centre.x,centre.y,rx,ry,0,start,start+juce::jlimit(0.f,1.f,pos)*(end-start),true);
    for(auto layer: {std::pair<float,float>{5.f,.10f},{3.2f,.24f},{1.6f,.95f}}){g.setColour(colour.withAlpha(layer.second*opacity));g.strokePath(fill,juce::PathStrokeType(layer.first,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));}
}

}
MonolithLook::MonolithLook() {
    knobFace=juce::Image(juce::Image::ARGB,256,256,true);
    juce::Image::BitmapData pixels(knobFace,juce::Image::BitmapData::writeOnly);
    for(int y=0;y<256;++y)for(int x=0;x<256;++x){
        const float dx=(x-127.5f)/127.f,dy=(y-127.5f)/127.f;
        const float radius=std::sqrt(dx*dx+dy*dy),angle=std::atan2(dx,-dy);
        const float light=juce::jlimit(0.f,1.f,(.48f+.23f*std::cos(angle-.6f)+.20f*std::cos(2*angle+.4f))*(.85f+.15f*radius));
        pixels.setPixelColour(x,y,juce::Colour(0xff11150f).interpolatedWith(juce::Colour(0xff363e2f),light).withAlpha(juce::jlimit(0.f,1.f,(1.f-radius)*127.f)));
    }
    setColour(juce::Slider::textBoxTextColourId,accent);setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId,juce::Colours::transparentBlack);
    setColour(juce::ComboBox::backgroundColourId,juce::Colour(0xff171d14));setColour(juce::ComboBox::textColourId,ink);
    setColour(juce::ComboBox::outlineColourId,juce::Colours::transparentBlack);
    setColour(juce::PopupMenu::backgroundColourId,juce::Colour(0xff20271b));setColour(juce::PopupMenu::textColourId,ink);
    setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff3b492d));
    setColour(juce::TextButton::textColourOffId,muted);setColour(juce::TextButton::textColourOnId,accent);
    setColour(juce::Label::textColourId,ink);setColour(juce::TooltipWindow::backgroundColourId,juce::Colour(0xff252e20));
    setColour(juce::TooltipWindow::textColourId,ink);setColour(juce::TooltipWindow::outlineColourId,line);
}
void MonolithLook::drawButtonText(juce::Graphics& g,juce::TextButton& b,bool over,bool down) {
    if(b.getName().startsWith("Amp channel ")) {
        const auto lamp=b.findColour(juce::TextButton::textColourOnId);
        g.setColour(b.getToggleState()?lamp:muted);
        const float cx=b.getWidth()*.5f,cy=10.f;
        juce::Path arc;arc.addCentredArc(cx,cy,5.f,5.f,0,.65f,juce::MathConstants<float>::twoPi-.65f,true);
        g.strokePath(arc,juce::PathStrokeType(1.5f));g.drawLine(cx,cy-6.f,cx,cy-.5f,1.5f);
        g.setFont(mono(8));g.drawText(b.getButtonText(),0,20,b.getWidth(),12,juce::Justification::centred);return;
    }
    if(b.getName()=="Tone preset") {
        text(g,"PRESET",17,5,280,13,6,muted,true);
        text(g,b.getButtonText(),17,18,290,22,10,ink);
        text(g,"v",306,18,18,22,8,muted,true);
    }else LookAndFeel_V4::drawButtonText(g,b,over,down);
}
juce::Font MonolithLook::getPopupMenuFont() {auto f=LookAndFeel_V4::getPopupMenuFont();return f.withHeight(f.getHeight()+2.f);}
juce::Font MonolithLook::getAlertWindowTitleFont() {auto f=LookAndFeel_V4::getAlertWindowTitleFont();return f.withHeight(f.getHeight()+2.f);}
juce::Font MonolithLook::getAlertWindowMessageFont() {auto f=LookAndFeel_V4::getAlertWindowMessageFont();return f.withHeight(f.getHeight()+2.f);}
juce::Font MonolithLook::getAlertWindowFont() {auto f=LookAndFeel_V4::getAlertWindowFont();return f.withHeight(f.getHeight()+2.f);}
juce::Rectangle<int> MonolithLook::getTooltipBounds(const juce::String& tip,juce::Point<int> pos,juce::Rectangle<int> area) {
    const auto layout=tooltipLayout(tip,ink);const int w=juce::roundToInt(layout.getWidth())+18,h=juce::roundToInt(layout.getHeight())+12;
    return juce::Rectangle<int>(pos.x>area.getCentreX()?pos.x-w-12:pos.x+24,pos.y>area.getCentreY()?pos.y-h-6:pos.y+6,w,h).constrainedWithin(area);
}
void MonolithLook::drawTooltip(juce::Graphics& g,const juce::String& tip,int w,int h) {
    const juce::Rectangle<float> bounds(0,0,float(w),float(h));g.setColour(findColour(juce::TooltipWindow::backgroundColourId));g.fillRoundedRectangle(bounds,5);
    g.setColour(line);g.drawRoundedRectangle(bounds.reduced(.5f),5,1);tooltipLayout(tip,ink).draw(g,bounds.reduced(9,6));
}
juce::Font MonolithLook::getTextButtonFont(juce::TextButton&,int) {return mono(8);}
juce::Font MonolithLook::getComboBoxFont(juce::ComboBox&) {return sans(10,true);}
juce::Label* MonolithLook::createSliderTextBox(juce::Slider& slider) {
    auto* label=LookAndFeel_V4::createSliderTextBox(slider);label->setFont(mono(bool(slider.getProperties()["ampHardware"])?9.f:slider.getName()=="Drive"?16.f:9.f));
    label->setJustificationType(juce::Justification::centred);label->setBorderSize(juce::BorderSize<int>(0));return label;
}
void MonolithLook::drawComboBox(juce::Graphics& g,int w,int h,bool,int,int,int,int,juce::ComboBox&) {
    g.setColour(muted);juce::Path p;p.startNewSubPath(float(w-14),h*.43f);p.lineTo(float(w-10),h*.60f);p.lineTo(float(w-6),h*.43f);g.strokePath(p,juce::PathStrokeType(1.4f));
}
ModeLook::ModeLook() {
    setColour(juce::ComboBox::textColourId,ink);setColour(juce::ComboBox::outlineColourId,juce::Colours::transparentBlack);
    setColour(juce::PopupMenu::backgroundColourId,juce::Colour(0xff0a1112));setColour(juce::PopupMenu::textColourId,ink);
}
void ModeLook::drawComboBox(juce::Graphics& g,int w,int h,bool down,int,int,int,int,juce::ComboBox& box) {
    // The well is in the art; this is its lit pilot, the hover and the chevron.
    const juce::Rectangle<float> r(0,0,float(w),float(h));
    if(box.isMouseOver(true)||down){g.setColour(juce::Colour(0xff63d2d6).withAlpha(down?.12f:.07f));g.fillRoundedRectangle(r.reduced(1.f),5.f);}
    const float cy=h*.5f;
    g.setColour(accent.withAlpha(.22f));g.fillEllipse(9.f,cy-5.f,10.f,10.f);
    g.setColour(accent);g.fillEllipse(11.5f,cy-2.5f,5.f,5.f);
    juce::Path p;p.startNewSubPath(float(w-20),cy-2.5f);p.lineTo(float(w-15),cy+2.5f);p.lineTo(float(w-10),cy-2.5f);
    g.setColour(box.isPopupActive()?accent:muted);g.strokePath(p,juce::PathStrokeType(1.6f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.setColour(juce::Colours::white.withAlpha(.06f));g.drawVerticalLine(w-30,5.f,float(h-5));
}
juce::Font ModeLook::getComboBoxFont(juce::ComboBox&) {return sans(10.5f,true).withExtraKerningFactor(.12f);}
void ModeLook::positionComboBoxText(juce::ComboBox& box,juce::Label& label) {
    label.setBounds(24,0,box.getWidth()-58,box.getHeight());label.setFont(getComboBoxFont(box));label.setBorderSize(juce::BorderSize<int>(0));
    label.setJustificationType(juce::Justification::centredLeft);
}
void ModeLook::drawPopupMenuBackgroundWithOptions(juce::Graphics& g,int w,int h,const juce::PopupMenu::Options&) {
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff142123),0,0,juce::Colour(0xff070c0d),0,float(h),false));g.fillAll();
    g.setColour(juce::Colour(0xff2b6a6c));g.drawRect(0,0,w,h,1);
    g.setColour(juce::Colours::white.withAlpha(.07f));g.drawHorizontalLine(1,1.f,float(w-1));
}
int ModeLook::getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&) {return 5;}
void ModeLook::getIdealPopupMenuItemSizeWithOptions(const juce::String& text,bool separator,int,int& w,int& h,const juce::PopupMenu::Options&) {
    w=juce::GlyphArrangement::getStringWidthInt(sans(10.5f,true),text)+60;h=separator?11:text=="PLUGIN INFO"?30:44;
}
void ModeLook::drawPopupMenuItemWithOptions(juce::Graphics& g,const juce::Rectangle<int>& area,bool highlighted,const juce::PopupMenu::Item& item,const juce::PopupMenu::Options&) {
    auto r=area.toFloat().reduced(4.f,2.f);
    if(item.isSeparator){g.setColour(juce::Colour(0xff2b3b3c));g.drawHorizontalLine(area.getCentreY(),r.getX()+6.f,r.getRight()-6.f);return;}
    if(highlighted&&item.isEnabled){g.setColour(juce::Colour(0xff63d2d6).withAlpha(.13f));g.fillRoundedRectangle(r,5.f);g.setColour(juce::Colour(0xff63d2d6).withAlpha(.35f));g.drawRoundedRectangle(r.reduced(.5f),5.f,1.f);}
    if(item.isTicked){g.setColour(accent);g.fillRoundedRectangle(r.getX()+6.f,r.getCentreY()-8.f,3.f,16.f,1.5f);}
    const float x=r.getX()+18.f;const bool info=item.shortcutKeyDescription.isEmpty();
    g.setFont(info?sans(9.f,true).withExtraKerningFactor(.12f):sans(10.5f,true).withExtraKerningFactor(.12f));
    g.setColour(item.isTicked?accent:info?muted:ink);
    if(info){g.drawText(item.text,juce::Rectangle<float>(x,r.getY(),r.getRight()-x-8.f,r.getHeight()),juce::Justification::centredLeft);return;}
    g.drawText(item.text,juce::Rectangle<float>(x,r.getY()+4.f,r.getRight()-x-8.f,18.f),juce::Justification::centredLeft);
    g.setFont(sans(8.5f));g.setColour(muted.withAlpha(highlighted?1.f:.8f));
    g.drawText(item.shortcutKeyDescription,juce::Rectangle<float>(x,r.getY()+21.f,r.getRight()-x-8.f,15.f),juce::Justification::centredLeft);
}
void MonolithLook::drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour&,bool over,bool down) {
    if(b.getName().startsWith("Amp channel ")) {
        const auto lamp=b.findColour(juce::TextButton::textColourOnId);g.setGradientFill(juce::ColourGradient(juce::Colour(0xff304044),0,0,juce::Colour(0xff071012),0,20,false));g.fillEllipse(b.getWidth()*.5f-10.f,0.f,20.f,20.f);g.setColour(b.getToggleState()?lamp:juce::Colour(0xff536365));g.drawEllipse(b.getWidth()*.5f-10.f,0.f,20.f,20.f,b.getToggleState()?1.6f:.8f);if(over||down){g.setColour(juce::Colours::white.withAlpha(.08f));g.fillEllipse(b.getWidth()*.5f-10.f,0.f,20.f,20.f);}return;
    }
    auto r=b.getLocalBounds().toFloat().reduced(1.f);
    const auto selected=b.findColour(juce::TextButton::textColourOnId);
    g.setColour(juce::Colour(0xff020708));g.fillRoundedRectangle(r.translated(0,1),3);
    auto top=juce::Colour(down?0xff132124:0xff34474b),bottom=juce::Colour(down?0xff1d3033:0xff101d20);
    if(b.getToggleState()){top=top.interpolatedWith(selected,.14f);bottom=bottom.interpolatedWith(selected,.06f);}
    if(over)top=top.brighter(.15f);
    g.setGradientFill(juce::ColourGradient(top,0,r.getY(),bottom,0,r.getBottom(),false));g.fillRoundedRectangle(r,3);
    g.setColour(b.getToggleState()?selected.withAlpha(.7f):juce::Colour(0xff52676a));g.drawRoundedRectangle(r.reduced(.5f),3,1);
    g.setColour(juce::Colours::white.withAlpha(down?.04f:.19f));g.drawHorizontalLine(juce::roundToInt(r.getY()+1),r.getX()+3,r.getRight()-3);
    g.setColour(juce::Colours::black.withAlpha(.55f));g.drawHorizontalLine(juce::roundToInt(r.getBottom()-1),r.getX()+3,r.getRight()-3);
}
void MonolithLook::drawToggleButton(juce::Graphics& g,juce::ToggleButton& b,bool over,bool) {
    auto r=b.getLocalBounds().toFloat().reduced(2);auto c=r.getCentre();
    const bool on=b.getName()=="Bypass"?!b.getToggleState():b.getToggleState();
    g.setColour(over?accent:line.brighter(.15f));g.drawEllipse(r,1);
    if(b.getName()=="Bypass") {
        juce::Path arc;arc.addCentredArc(c.x,c.y,r.getWidth()*.27f,r.getHeight()*.27f,0,.65f,juce::MathConstants<float>::twoPi-.65f,true);
        g.setColour(on?accent:muted);g.strokePath(arc,juce::PathStrokeType(1.3f));g.drawLine(c.x,c.y-r.getHeight()*.32f,c.x,c.y,1.3f);
    }else if(b.getName().startsWith("Invert")) {
        text(g,juce::String::fromUTF8("ø"),0,0,float(b.getWidth()),float(b.getHeight()),17,on?accent:muted,false,juce::Justification::centred);
    }else {g.setColour(on?accent:muted.darker(.5f));g.fillEllipse(c.x-3,c.y-3,6,6);}
}
void MonolithLook::drawLinearSlider(juce::Graphics& g,int x,int y,int w,int h,float position,float,float,const juce::Slider::SliderStyle,juce::Slider&) {
    const float centre=y+h*.5f;g.setColour(line);g.drawLine(float(x),centre,float(x+w),centre,2);
    g.setColour(accent);g.drawLine(float(x),centre,position,centre,2);g.fillEllipse(position-3,centre-3,6,6);
}
void MonolithLook::drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float start,float end,juce::Slider& slider) {
    // V3 knobs (art/v3/board.html): the socket, groove and fluted body are
    // in the hardware, so only the lit value arc and pointer follow the
    // parameter, drawn as the Lifeblood and Revenant V3 knobs draw theirs.
    if(slider.getProperties().contains("v3Radius")) {
        const auto& props=slider.getProperties();
        const float r=float(props["v3Radius"]),glow=slider.isEnabled()?1.f:.35f,angle=start+pos*(end-start);
        const auto c=juce::Point<float>(float(x)+float(w)*.5f,float(y)+float(h)*.5f+float(props.getWithDefault("v3Drop",0.f)));
        const auto colour=slider.findColour(juce::Slider::rotarySliderFillColourId);
        const auto curved=juce::PathStrokeType::curved;const auto round=juce::PathStrokeType::rounded;
        if(pos>.004f){juce::Path arc;arc.addCentredArc(c.x,c.y,r+6,r+6,0,start,angle,true);
            g.setColour(colour.withAlpha(.12f*glow));g.strokePath(arc,{6.f,curved,round});
            g.setColour(colour.withAlpha(.24f*glow));g.strokePath(arc,{4.f,curved,round});
            g.setColour(colour.withAlpha(.35f+.65f*glow));g.strokePath(arc,{2.f,curved,round});}
        const juce::Point<float> u(std::sin(angle),-std::cos(angle));juce::Path pointer;pointer.startNewSubPath(c+u*(r*.16f));pointer.lineTo(c+u*(r*.64f));
        g.setColour(juce::Colours::black.withAlpha(.8f));g.strokePath(pointer,{r*.16f,curved,round});
        g.setColour(colour.withAlpha(.16f*glow));g.strokePath(pointer,{r*.32f,curved,round});
        g.setColour(colour.withAlpha(.3f*glow));g.strokePath(pointer,{r*.2f,curved,round});
        g.setColour(colour.withAlpha(.45f+.55f*glow));g.strokePath(pointer,{r*.085f,curved,round});
        g.setColour(juce::Colours::white.withAlpha(.55f*glow));g.strokePath(pointer,{r*.03f,curved,round});
        return;
    }

    if(bool(slider.getProperties()["ampHardware"])) {
        const auto& p=slider.getProperties();const float angle=start+pos*(end-start);
        const float cx=float(p["ampCx"]),cy=float(p["ampCy"]),rx=float(p["ampRx"]),ry=float(p["ampRy"]);
        const auto colour=slider.findColour(juce::Slider::rotarySliderFillColourId);
        const auto point=[&](float radius){return juce::Point<float>(cx+std::sin(angle)*rx*radius,cy-std::cos(angle)*ry*radius);};
        // Cover the baked full halo with a dim track, then illuminate to the pointer.
        g.setColour(juce::Colour(0xff0a2023));g.drawEllipse(cx-rx*1.04f,cy-ry*1.04f,rx*2.08f,ry*2.08f,5.5f);
        valueRing(g,{cx,cy},rx*1.12f,ry*1.12f,start,end,pos,colour,slider.isEnabled()?1.f:.35f);
        g.setColour(colour);g.drawLine(juce::Line<float>(point(.52f),point(.86f)),2.2f);
        return;
    }

    const float diameter=juce::jmin(float(w),float(h))-8.f;
    const auto c=juce::Point<float>(float(x)+float(w)*.5f,float(y)+float(h)*.5f);
    const float radius=diameter*.5f,face=radius*(diameter>90?.80f:.76f);
    const float opacity=slider.isEnabled()?1.f:.35f;
    juce::Path track;track.addCentredArc(c.x,c.y,radius,radius,0,start,end,true);
    g.setColour(juce::Colour(0xff515a48).withAlpha(opacity));g.strokePath(track,juce::PathStrokeType(1.2f));
    juce::Path fill;fill.addCentredArc(c.x,c.y,radius,radius,0,start,start+pos*(end-start),true);
    g.setColour(accent.withAlpha(opacity));g.strokePath(fill,juce::PathStrokeType(diameter>90?1.8f:1.2f));
    juce::Path shadow;shadow.addEllipse(c.x-face,c.y-face,face*2,face*2);
    juce::DropShadow(juce::Colours::black.withAlpha(.75f),5,{0,3}).drawForPath(g,shadow);
    g.drawImage(knobFace,juce::Rectangle<float>(c.x-face,c.y-face,face*2,face*2));
    g.setColour(juce::Colour(0xff070b06));g.drawEllipse(c.x-face,c.y-face,face*2,face*2,1.2f);
    g.setColour(juce::Colour(0xff778867).withAlpha(.25f));g.drawEllipse(c.x-face+2,c.y-face+2,face*2-4,face*2-4,1);
    const float a=start+pos*(end-start);auto direction=juce::Point<float>(std::sin(a),-std::cos(a));
    const auto p1=c+direction*(face*.57f),p2=c+direction*(face*.90f);
    g.setColour(accent.withAlpha(.12f*opacity));g.drawLine({p1,p2},5);
    g.setColour(juce::Colour(0xffe0f4b2).withAlpha(opacity));g.drawLine({p1,p2},diameter>90?2.8f:1.6f);
}
MonolithEditor::MonolithEditor(MonolithProcessor& p):AudioProcessorEditor(p),processor(p) {
    for(auto* button:std::array<juce::Button*,4>{&presetButton,&saveButton,&loadButton,&setupButton})button->getProperties().set("physicalMonolith",true);
    marble=juce::ImageCache::getFromMemory(BinaryData::volcanicteal_png,BinaryData::volcanicteal_pngSize);
    setLookAndFeel(&look);addAndMakeVisible(surface);surface.setInterceptsMouseClicks(false,true);surface.addAndMakeVisible(ampArtwork);
    for(int i=0;i<Count;++i) {
        auto& k=knobs[i];const auto& spec=parameters[i];surface.addAndMakeVisible(k);surface.addAndMakeVisible(labels[i]);
        k.setName(spec.name);k.setSliderStyle(juce::Slider::RotaryVerticalDrag);k.setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);
        k.setTextBoxStyle(juce::Slider::TextBoxBelow,false,i==Drive?90:76,i==Drive?27:21);
        k.setRange(spec.lo,spec.hi,spec.step);k.setValue(spec.initial);k.setDoubleClickReturnValue(true,p.state.getParameter(spec.id)->convertFrom0to1(p.state.getParameter(spec.id)->getDefaultValue()));k.setMouseDragSensitivity(180);k.setVelocityModeParameters(.25,1,0,true,juce::ModifierKeys::shiftModifier);
        k.setTooltip(juce::String(spec.name)+": drag to adjust; Shift for precision; double-click to reset. Click the value to type.");k.setEnabled(MonolithProcessor::supported(i));
        labels[i].setFont(i==Drive?mono(11):sans(10));labels[i].setText(i==Input?"Trim":i==Output?"Level":spec.name,juce::dontSendNotification);labels[i].setJustificationType(juce::Justification::centred);
        if(MonolithProcessor::supported(i))attachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state,spec.id,k));
        else {k.setTooltip("Pitch / Space is still in development.");labels[i].setColour(juce::Label::textColourId,muted);}
        k.textFromValueFunction=[i](double value){
            if(i==Focus || i==LowCut)return juce::String(juce::roundToInt(value))+" Hz";
            if(i==AirCut && value>=15999)return juce::String("Off");
            if(i==HighCut || i==AirCut)return juce::String(value/1000.,1)+" kHz";
            if(i==Transpose)return juce::String(juce::roundToInt(value))+" st";
            if(i==Input||i==Output)return juce::String(value,1)+"dB";
            if(i==Drive||i==ReverbAmount)return juce::String(value,1);
            if(i==Boost||i==Input||i==Output||i==Gate||i==Bass||i==Mid||i==Treble)return juce::String(value,1)+" dB";
            return juce::String(juce::roundToInt(value))+"%";
        };
        k.valueFromTextFunction=[i](const juce::String& s){if(i==AirCut&&s.equalsIgnoreCase("off"))return 16000.;return s.getDoubleValue()*((i==HighCut||i==AirCut)&&s.containsIgnoreCase("k")?1000.:1.);};
        k.updateText();
    }
    for(int i:{Blend,ReverbAmount}){knobs[i].setTextBoxStyle(juce::Slider::TextBoxBelow,false,76,18);labels[i].setFont(mono(8));}
    for(int i:{Drive,Bass,Mid,Treble,Depth,Presence,Bite,Boost}) {
        knobs[i].getProperties().set("ampHardware",true);
        knobs[i].setTextBoxStyle(juce::Slider::TextBoxBelow,false,70,16);
        labels[i].setVisible(false);
    }
    const int upperControls[][3]={{Gate,Tight,Attack},{Impact,Body,Focus},{Transpose,Width,AirCut}};
    // Everything around the amp is V3 hardware (art/v3/board.html), which
    // prints these knobs' bodies and legends: the editor lights their arcs.
    const auto v3Knob=[this](int param,float radius,float drop,juce::Colour colour){
        auto& props=knobs[param].getProperties();props.set("v3Radius",radius);props.set("v3Drop",drop);
        knobs[param].setRotaryParameters(juce::degreesToRadians(230.f),juce::degreesToRadians(490.f),true);
        knobs[param].setColour(juce::Slider::rotarySliderFillColourId,colour);labels[param].setVisible(false);
    };
    for(int panel=0;panel<3;++panel)for(int param:upperControls[panel])v3Knob(param,20.f,4.f,panel==0?accent:juce::Colour(0xff7fe9ed));
    for(int param:{Blend,ReverbAmount})v3Knob(param,17.f,4.f,juce::Colour(0xff7fe9ed));
    for(int param:{Input,Output,LowCut,HighCut})v3Knob(param,15.f,0.f,accent);
    knobs[Sag].setVisible(false);labels[Sag].setVisible(false);
    labels[ReverbAmount].setText("REVERB",juce::dontSendNotification);
    knobs[ReverbAmount].onValueChange=[this]{repaint(juce::Rectangle<int>(590,1041,326,87).transformedBy(surface.getTransform()));};
    knobs[ReverbAmount].setTooltip("0: dry. 1-2: a trace of space. 4-5: natural ambience. 6-10: a deeper effect, with your dry guitar preserved.");
    knobs[Boost].setTooltip("Pushes the amp with up to 18 dB of extra preamp gain and mid emphasis. Start at +9 dB.");
    knobs[Bite].setTooltip("Parallel upper-mid harmonic exciter. Adds pick edge and metal grind before the cabinet.");
    knobs[Impact].setTooltip("Post-amp low-end punch: increases sustain weight and pick-transient thump.");
    knobs[Body].setTooltip("Parallel low-band saturation after the amp. Focus selects the affected low-frequency band.");
    knobs[Transpose].setTooltip("Transpose -12 to +12 semitones before the amplifier. Adjusting this knob enables PITCH; -2 takes Drop D down to Drop C. Switch PITCH OFF below to restore normal low latency.");
    knobs[Width].setTooltip("Adds a complementary stereo side signal above 300 Hz. Cancels in mono; requires stereo output.");
    knobs[AirCut].setTooltip("Post-cabinet air filter. Turn fully clockwise for Off.");
    surface.addAndMakeVisible(pitchStatus);pitchStatus.setName("Transpose enabled");pitchStatus.setClickingTogglesState(true);
    pitchStatus.setTooltip("Enable transposition before playing. LOW LAT adds about 10 to 20 ms while shifting and none at 0 st; HI-RES adds 53 ms at 48 kHz. Off restores normal low latency.");
    surface.addAndMakeVisible(pitchModeButton);pitchModeButton.setName("Transpose mode");pitchModeButton.setComponentID("pitchMode");
    pitchModeButton.setTooltip("LOW LAT: a time-domain transposer, about 10 to 20 ms, like hardware; it plays as you pick. HI-RES: 3.1.0's spectral transposer, 53 ms, for dense full chords far from the original pitch. Logic compensates either for playback.");
    pitchModeButton.onClick=[this]{auto* mode=processor.state.getParameter("pitchMode");mode->beginChangeGesture();mode->setValueNotifyingHost(mode->getValue()>.5f?0.f:1.f);mode->endChangeGesture();};
    buttonAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"pitchOn",pitchStatus));
    knobs[Transpose].onDragStart=[this]{auto* enabled=processor.state.getParameter("pitchOn");if(enabled->getValue()<.5f){enabled->beginChangeGesture();enabled->setValueNotifyingHost(1);enabled->endChangeGesture();}};
    const char* ids[]={"conditionOn","weightOn","ampOn","cabOn","bypass","phaseA","phaseB"};
    const char* names[]={"Condition","Weight","Amplifier","Cabinets","Bypass","Invert A","Invert B"};
    for(int i=0;i<7;++i){surface.addAndMakeVisible(toggles[i]);toggles[i].setName(names[i]);toggles[i].setTooltip(names[i]);buttonAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,ids[i],toggles[i]));}
    const char* choiceIds[]={"cabA","cabB","voice"};
    for(int i=0;i<3;++i){
        // Factory cabinets first, then Custom IR and No IR. Item IDs are the
        // cabinet choice + 1, and No IR's is one past the last choice.
        surface.addChildComponent(choices[i]);if(i<2){choices[i].setVisible(true);for(int f=0;f<factoryCabs;++f)choices[i].addItem(cabNames[size_t(cabChoice(f))],cabChoice(f)+1);
            choices[i].addItem(cabNames[size_t(customCab)],customCab+1);choices[i].addItem("No IR",cabChoices+1);}else choices[i].addItemList({"Fracture","Saturated"},1);
        choices[i].setName(i==0?"Cabinet A":i==1?"Cabinet B":"Voice");if(i==2)choiceAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.state,choiceIds[i],choices[i]));
        else {
            choices[i].setTooltip("No IR passes the unfiltered amp signal through this slot. Blend works normally: 0% is A, 100% is B. Your custom IR remains stored.");
            choices[i].onChange=[this,i]{const int id=choices[i].getSelectedId();if(id<=0)return;
                if(id<=cabChoices){auto* cab=processor.state.getParameter(i==0?"cabA":"cabB");cab->beginChangeGesture();cab->setValueNotifyingHost(cab->convertTo0to1(float(id-1)));cab->endChangeGesture();}
                auto* off=processor.state.getParameter(i==0?"cabOffA":"cabOffB");off->beginChangeGesture();off->setValueNotifyingHost(id>cabChoices?1.f:0.f);off->endChangeGesture();};
        }
    }
    surface.addChildComponent(choices[3]);choices[3].addItemList({"Room","Plate","Church"},1);
    choiceAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.state,"reverbType",choices[3]));
    surface.addChildComponent(channelChoice);channelChoice.addItemList({"Gain CH2","Clean CH1","Breakup CH1.5","High Gain CH3"},1);
    choiceAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.state,"ampChannel",channelChoice));
    channelStatus.setTooltip("CH3: your captured high-gain amp channel, before the cabinet. Drive 10 and Boost 0 use its recorded input gain; lower Drive cleans it up. Tone controls shape the captured sound.");
    surface.addAndMakeVisible(channelStatus);channelStatus.setName("Channel readiness");channelStatus.setFont(mono(6.5f));
    channelStatus.setJustificationType(juce::Justification::centred);
    const char* reverbNames[]={"ROOM","PLATE","CHURCH"};
    const char* reverbTips[]={"Short, warm room reflections.","Dense steel-plate character, with a smooth damped tail.","Spacious church character, with softened highs and clear pick attacks."};
    for(int i=0;i<3;++i){auto& b=reverbButtons[i];surface.addAndMakeVisible(b);b.setButtonText(reverbNames[i]);b.setName(reverbNames[i]);b.setTooltip(reverbTips[i]);b.onClick=[this,i]{choices[3].setSelectedItemIndex(i,juce::sendNotificationSync);};}
    for(int slot=0;slot<2;++slot) {
        surface.addAndMakeVisible(loadButtons[slot]);surface.addAndMakeVisible(clearButtons[slot]);surface.addAndMakeVisible(irLabels[slot]);
        loadButtons[slot].setButtonText("LOAD IR");clearButtons[slot].setButtonText("CLEAR");irLabels[slot].setFont(mono(6));irLabels[slot].setColour(juce::Label::textColourId,muted);
        loadButtons[slot].setTooltip("Load a cabinet IR up to 500 ms. Embedded in your Logic project.");
        loadButtons[slot].onClick=[this,slot]{
            chooser=std::make_unique<juce::FileChooser>("Choose cabinet IR",juce::File{},"*.wav;*.aif;*.aiff;*.flac");auto safe=juce::Component::SafePointer<MonolithEditor>(this);
            chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe,slot](const juce::FileChooser& c){if(safe&&c.getResult().existsAsFile())safe->processor.loadIR(slot,c.getResult());});
        };clearButtons[slot].onClick=[this,slot]{processor.clearIR(slot);};
        surface.addAndMakeVisible(compareButtons[slot]);compareButtons[slot].setButtonText(slot==0?"A":"B");compareButtons[slot].setName(slot==0?"A":"B");compareButtons[slot].onClick=[this,slot]{selectCompare(slot);};
        compareButtons[slot].setTooltip("Compare tones. A/B snapshots last while this editor is open; Logic saves the active tone.");
    }
    const char* channelNames[]={"CH2","CH3","CH1","CH1.5"};
    const juce::Colour channelColours[]={juce::Colour(0xffd6ef92),juce::Colour(0xffff7bbd),juce::Colour(0xffeefaff),juce::Colour(0xffffd675)};
    for(int slot=0;slot<4;++slot){auto& button=voiceButtons[slot];surface.addAndMakeVisible(button);
        button.setButtonText(channelNames[slot]);button.setName("Amp channel "+juce::String(slot==0?"2":slot==1?"3":slot==2?"1":"1.5"));
        button.setColour(juce::TextButton::textColourOnId,channelColours[slot]);
        button.setTooltip(slot==0?"Original Monolith CH2.":"Captured amp channel. Drive 10 and Boost 0 reproduce the recorded input gain. Cabinet and tone settings stay unchanged.");
        button.onClick=[this,slot]{if(!processor.captureReady(slot)){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Channel unavailable",processor.captureError(slot),"OK",this);return;}channelChoice.setSelectedItemIndex(slot==1?3:slot==0?0:slot-1,juce::sendNotificationSync);timerCallback();};
    }
    processor.getStateInformation(compareStates[0]);compareStates[1]=compareStates[0];compareButtons[0].setToggleState(true,juce::dontSendNotification);
    for(auto* button:std::array<juce::TextButton*,5>{&presetButton,&saveButton,&loadButton,&copyButton,&settingsButton})surface.addAndMakeVisible(*button);
    presetButton.setName("Tone preset");presetButton.setButtonText("Session tone");presetButton.onClick=[this]{presetMenu();};
    loadButton.setButtonText("LOAD");loadButton.onClick=[this]{presetFiles(false);};
    saveButton.setButtonText("SAVE");saveButton.onClick=[this]{presetFiles(true);};saveButton.setTooltip("Save your tone to User Presets or export it elsewhere. Custom IRs are included.");
    copyButton.setButtonText("A > B");copyButton.onClick=[this]{processor.getStateInformation(compareStates[1-activeCompare]);};copyButton.setTooltip("Copy the current tone to the other comparison slot.");
    auto about=[this]{juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,"JEDIPALM / MONOLITH","Modern guitar amplifier by JediPalm.\n\n4x oversampling. Two blendable cabinet slots: five built-in cabinets, or your own IRs.\n\nPolyphonic transpose: -12 to +12 semitones before distortion. Enable PITCH in section 03. Its on/off switch preserves low-latency playing when you do not need transposition.\n\nBoost and Bite add gain and upper-mid harmonics. Cabinet displays show the selected impulse response waveform.\n\nRoom, Plate and Church reverb: warm damping, restrained amount, and gentle ducking to preserve pick attacks.\nA/B comparison lasts while the editor is open; save a preset to keep both tones.","BACK TO PLAYING",this);};
    // The Mode menu. Plugin info sits at its foot, because the Chain hides the
    // small "i" button.
    enum {modePluginInfo=100};
    modeBox.setName("Monolith mode");
    modeBox.setLookAndFeel(&modeLook);
    modeBox.addItem("QUALITY",1+monolith::QualityMode);
    modeBox.addItem("BALANCED",1+monolith::BalancedMode);
    modeBox.addItem("CPU EFFICIENCY",1+monolith::EfficiencyMode);
    modeBox.addSeparator();modeBox.addItem("PLUGIN INFO",modePluginInfo);
    for(juce::PopupMenu::MenuItemIterator item(*modeBox.getRootMenu());item.next();) {
        auto& i=item.getItem();
        i.shortcutKeyDescription=i.itemID==1+monolith::QualityMode?"The most detailed captures"
            :i.itemID==1+monolith::BalancedMode?"Clean when soft, smooth when pushed"
            :i.itemID==1+monolith::EfficiencyMode?"Lighter captures, less CPU":"";
    }
    modeBox.setTooltip("Mode, for the captured channels CH1, CH1.5 and CH3 (CH2 is the same in all three).\n"
        "QUALITY: the most detailed captures, close to the real amplifier.\n"
        "BALANCED: captures that stay clean when you play softly and level off smoothly when pushed hard, as accurate as Quality.\n"
        "CPU EFFICIENCY: lighter captures, about a quarter less CPU for the whole amp, with a little less top-end detail.\n"
        "Latency is the same in every mode. It applies to every Monolith on this computer and is not saved in presets.");
    modeBox.setSelectedId(1+monolith::engineMode(),juce::dontSendNotification);
    modeBox.onChange=[this,about]{
        const int id=modeBox.getSelectedId();
        if(id==modePluginInfo){modeBox.setSelectedId(1+monolith::engineMode(),juce::dontSendNotification);about();return;}
        if(id>0)monolith::setEngineMode(id-1);
    };
    surface.addAndMakeVisible(modeBox);
    settingsButton.setButtonText("i");settingsButton.onClick=about;settingsButton.setTooltip("About Monolith and current capabilities");
    surface.addAndMakeVisible(status);status.setFont(mono(7));status.setColour(juce::Label::textColourId,muted);
    if(processor.isHostedInChain()){surface.addAndMakeVisible(setupButton);setupButton.onClick=[this]{if(chainSetup)chainSetup();};}
    screenFit.initialise(*this,1000./1194.,{900,1075},{550,657},{1500,1791},processor.isHostedInChain());timerCallback();startTimerHz(30);
}
MonolithEditor::~MonolithEditor(){stopTimer();modeBox.setLookAndFeel(nullptr);setLookAndFeel(nullptr);}
void MonolithEditor::selectCompare(int slot) {
    if(slot==activeCompare)return;
    processor.getStateInformation(compareStates[activeCompare]);processor.setStateInformation(compareStates[slot].getData(),int(compareStates[slot].getSize()));activeCompare=slot;
    for(int i=0;i<2;++i)compareButtons[i].setToggleState(i==slot,juce::dontSendNotification);copyButton.setButtonText(slot==0?"A > B":"B > A");
}
void MonolithEditor::applyFactory(int index) {
    processor.applyFactoryPreset(index);
    presetButton.setButtonText(factoryPresets()[static_cast<size_t>(index)].name);
}
void MonolithEditor::presetMenu() {
    juce::PopupMenu m;m.addSectionHeader("JEDIPALM PRESETS");
    for(size_t i=0;i<factoryPresets().size();++i)m.addItem(static_cast<int>(i)+1,juce::String(factoryPresets()[i].name)+(i==0?" / Main":""),true,processor.currentFactoryPreset()==int(i));
    auto files=userPresets.list();
    juce::PopupMenu users;
    for(int i=0;i<files.size();++i)users.addItem(2000+i,files[i].getFileNameWithoutExtension(),true,processor.currentFactoryPreset()<0&&processor.currentPresetName()==files[i].getFileNameWithoutExtension());
    if(files.isEmpty())users.addItem(-1,"No user presets yet — save or import a tone",false);
    users.addSeparator();users.addItem(1000,"Import preset...");users.addItem(1001,"Open User Presets folder");
    m.addSeparator();m.addSubMenu("User Presets",users);
    auto safe=juce::Component::SafePointer<MonolithEditor>(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetButton),[safe,files](int id){
        if(!safe)return;
        if(id>=1&&id<=static_cast<int>(factoryPresets().size()))safe->applyFactory(id-1);
        else if(id==1000)safe->presetFiles(false);
        else if(id==1001){auto folder=safe->userPresets.directory();auto result=folder.createDirectory();if(result.wasOk())folder.revealToUser();}
        else if(id>=2000&&id-2000<files.size())safe->loadUserPreset(files[id-2000]);
    });
}
void MonolithEditor::loadUserPreset(const juce::File& source) {
    juce::MemoryBlock data;auto result=monolith::UserPresets::read(source,data);
    juce::File stored;
    if(result.wasOk())result=userPresets.remember(source,data,stored);
    if(result.failed()) {juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Preset not imported",result.getErrorMessage());return;}
    processor.setStateInformation(data.getData(),int(data.getSize()));
    processor.setUserPresetName(stored.getFileNameWithoutExtension());
    presetButton.setButtonText(processor.currentPresetName());
}
void MonolithEditor::presetFiles(bool save) {
    const auto ready=userPresets.directory().createDirectory();
    if(ready.failed()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Preset folder unavailable",ready.getErrorMessage());return;}
    auto start=userPresets.directory().getChildFile(juce::File::createLegalFileName(processor.currentPresetName())+".monolith");
    chooser=std::make_unique<juce::FileChooser>(save?"Save Monolith tone":"Import Monolith tone",start,"*.monolith");auto safe=juce::Component::SafePointer<MonolithEditor>(this);
    chooser->launchAsync((save?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting:juce::FileBrowserComponent::openMode)|juce::FileBrowserComponent::canSelectFiles,[safe,save](const juce::FileChooser& c){
        if(!safe||c.getResult()==juce::File{})return;
        if(!save){safe->loadUserPreset(c.getResult());return;}
        const auto target=jedipalm::withExtension(c.getResult(),"monolith");
        juce::MemoryBlock data;safe->processor.getStateInformation(data);
        // Give the saved file its own identity without changing the live tone
        // until the write has succeeded.
        auto xml=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        xml->setAttribute("factoryPreset","");xml->setAttribute("userPresetName",target.getFileNameWithoutExtension());
        juce::AudioProcessor::copyXmlToBinary(*xml,data);
        auto result=monolith::UserPresets::write(target,data);juce::File stored;
        if(result.failed()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Preset not saved",result.getErrorMessage());return;}
        result=safe->userPresets.remember(target,data,stored);
        safe->processor.setUserPresetName(result.wasOk()?stored.getFileNameWithoutExtension():target.getFileNameWithoutExtension());
        safe->presetButton.setButtonText(safe->processor.currentPresetName());
        if(result.failed())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Tone exported, library copy failed",result.getErrorMessage()+"\nYour exported preset is safe at "+target.getFullPathName());
    });
}
void MonolithEditor::resized() {
    surface.setBounds(0,0,1000,1194);surface.setTransform(juce::AffineTransform::scale(float(getWidth())/1000.f,float(getHeight())/1194.f));
    auto place=[&](int param,int x,int y,int w=80,int h=84){labels[param].setBounds(x,y,w,18);knobs[param].setBounds(x,y+18,w,h);};
    place(Input,0,749,56,81);place(Output,944,749,56,81);
    for(int i=0;i<3;++i){place(Gate+i,82+i*88,322);place(Impact+i,370+i*88,322);place(Transpose+i,658+i*88,322);}
    ampArtwork.setBounds(70,476,858,429);
    constexpr int params[]={Drive,Bass,Mid,Treble,Depth,Presence,Bite,Boost};
    for(size_t slot=0;slot<ampControlPositions.size();++slot) {
        const auto p=ampControlPositions[slot];const int param=params[slot];
        const float cx=70+p.x*858,cy=476+p.y*429;
        const int left=juce::roundToInt(cx)-35,top=juce::roundToInt(cy)-26;
        knobs[param].setBounds(left,top,70,63);
        auto& props=knobs[param].getProperties();props.set("ampCx",cx-left);props.set("ampCy",cy-top);
        props.set("ampRx",p.rx*858);props.set("ampRy",p.ry*429);
    }
    channelStatus.setVisible(false);
    pitchStatus.setBounds(757,440,103,21);pitchModeButton.setBounds(863,440,55,21);
    place(Blend,455,937,88,73);place(LowCut,0,885,56,81);place(HighCut,944,885,56,81);
    toggles[0].setBounds(320,273,22,22);toggles[1].setBounds(608,273,22,22);toggles[2].setBounds(900,473,22,22);toggles[3].setBounds(900,920,22,22);toggles[4].setBounds(950,24,34,34);
    toggles[5].setBounds(376,951,22,22);toggles[6].setBounds(884,951,22,22);
    choices[0].setBounds(116,953,254,24);choices[1].setBounds(624,953,254,24);
    for(int i=0;i<2;++i){int x=i==0?82:590;irLabels[i].setBounds(x+9,1008,180,15);loadButtons[i].setBounds(x+195,1008,66,17);clearButtons[i].setBounds(x+267,1008,49,17);compareButtons[i].setBounds(812+i*27,28,27,27);}
    for(int i=0;i<4;++i)voiceButtons[i].setBounds(juce::roundToInt(70+ampChannelPositions[size_t(i)][0]*858)-21,juce::roundToInt(476+ampChannelPositions[size_t(i)][1]*429),42,32);
    presetButton.setBounds(299,30,260,34);saveButton.setBounds(569,30,60,34);loadButton.setBounds(639,30,60,34);copyButton.setBounds(872,29,42,25);settingsButton.setBounds(922,29,23,25);modeBox.setBounds(662,152,250,28);
    for(int i=0;i<3;++i)reverbButtons[i].setBounds(94+i*103,1074,96,30);
    place(ReverbAmount,455,1037,88,73);
    status.setBounds(166,1158,686,20);
    // The Chain shows no header strip: its toolbar has the preset, SAVE and AUDIO.
    if(processor.isHostedInChain()){presetButton.setVisible(false);saveButton.setVisible(false);setupButton.setVisible(false);loadButton.setVisible(false);copyButton.setVisible(false);settingsButton.setVisible(false);toggles[4].setVisible(false);for(auto& b:compareButtons)b.setVisible(false);}
    if(!backdrop.isNull())return;backdrop=juce::Image(juce::Image::RGB,2000,2388,true);juce::Graphics g(backdrop);g.addTransform(juce::AffineTransform::scale(2.f));drawPanel(g);
}
void MonolithEditor::drawPanel(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff102024));
    // 3.6: the stone runs to the window's foot; the footer bar is gone.
    g.drawImage(marble,juce::Rectangle<float>(0,81,1000,1113),juce::RectanglePlacement::stretchToFit);
    g.setColour(juce::Colour(0xff061314).withAlpha(.10f));g.fillRect(0,81,1000,1113);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff293b3e),0,0,juce::Colour(0xff101b1e),0,81,false));g.fillRect(0,0,1000,81);rule(g,0,81,1000);
    // JediPalm wordmark; legacy host identifiers remain stable for saved sessions.
    auto wordmark=juce::Drawable::parseSVGPath("M 2 31 C 4 41 11 43 21 43 H 48 C 65 43 70 35 70 22 V 3 M 89 3 H 153 M 153 23 H 102 C 82 23 82 43 102 43 H 153 M 172 3 H 214 C 244 3 244 43 214 43 H 172 M 258 3 V 43 M 279 3 H 327 C 345 3 345 23 327 23 H 281 V 43 M 349 43 L 372 6 Q 377 -2 382 6 L 405 43 M 426 3 V 27 Q 426 43 442 43 H 474 M 493 43 V 8 Q 493 -1 499 5 L 521 34 Q 525 40 529 34 L 551 5 Q 557 -1 557 8 V 43");
    wordmark.applyTransform(juce::AffineTransform::scale(.38f,.43f).translated(24,27));
    g.setGradientFill(juce::ColourGradient(accent,24,27,juce::Colour(0xffa5e9e9),236,47,false));
    g.strokePath(wordmark,juce::PathStrokeType(1.1f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.setFont(sans(55,true));g.setColour(ink);g.drawText("MONOLITH",69,123,340,54,juce::Justification::left);
    g.setColour(line.brighter(.5f));g.drawRect(344,134,21,26);text(g,"I",344,134,21,26,11,accent,true,juce::Justification::centred);
    box(g,70,218,858,31,juce::Colour(0xff111710));
    const char* stages[]={"DI","Lifeblood","Monolith","Revenant","Aftermath"};
    for(int i=0;i<5;++i) {
        const float x=82.f+float(i)*167.f;
        text(g,stages[i],x,225,156,17,8,i==2?accent:muted,true,juce::Justification::centred);
        if(i<4)text(g,"|",x+156,225,11,17,8,muted,true,juce::Justification::centred);
    }
    // The V3 hardware around the amplifier (art/v3/board.html): plates,
    // rails, screens, knob bodies and legends. Values, readouts, meters and
    // the amplifier itself are drawn live over it.
    const auto hardware=juce::ImageCache::getFromMemory(MonolithControlArt::hardware_png,MonolithControlArt::hardware_pngSize);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);g.drawImage(hardware,juce::Rectangle<float>(0,0,1000,1194));
    text(g,"PRESET",299,10,260,15,9,muted,false,juce::Justification::centred);
    for(int k=0;k<2;++k){float x=k?944.f:0.f;
        for(int n=0;n<=5;++n)text(g,n==0?"0":juce::String(-n*12),x+(k?30:4),meterTop-7.f+n*108.f,22,15,6.2f,ink,true,juce::Justification::centred);
        for(int rail=0;rail<2;++rail){float mx=x+(k?8:31)+rail*10;
            for(int segment=0;segment<meterSegments;++segment){g.setColour(meterColour(segmentDb(segment)).withAlpha(.22f));g.fillRoundedRectangle(mx,meterBottom-segment*meterStep,6.f,3.5f,.6f);}}
    }
    g.setColour(line);g.drawRoundedRectangle(.5f,.5f,999,1193,10,1);
}
void MonolithEditor::paint(juce::Graphics& g) {
    g.addTransform(juce::AffineTransform::scale(float(getWidth())/1000.f,float(getHeight())/1194.f));g.drawImage(backdrop,juce::Rectangle<float>(0,0,1000,1194));
    for(int slot=0;slot<2;++slot){const float x=slot==0?82.f:590.f;const auto colour=slot==0?accent:juce::Colour(0xff53dbc8);const auto& wave=irWaves[size_t(slot)];
        g.setColour(colour.withAlpha(.15f));
        // Without an IR the baseline breaks around its caption rather than striking it through.
        if(wave.channels==0){g.drawHorizontalLine(987,x+10,x+112);g.drawHorizontalLine(987,x+212,x+316);text(g,"UNFILTERED AMP",x+10,979,304,13,6.f,muted,true,juce::Justification::centred);continue;}
        g.drawHorizontalLine(987,x+10,x+316);
        g.setColour(colour.withAlpha(.85f));
        for(int i=0;i<256;++i){const float px=x+10+306.f*i/255.f;g.drawVerticalLine(juce::roundToInt(px),987.f-wave.high[size_t(i)]*9.f,987.f-wave.low[size_t(i)]*9.f);}
        text(g,"LOG TIME",x+10,995,80,10,5.5f,muted,true);
        text(g,juce::String(wave.durationMs,0)+" ms",x+265,995,49,10,5.7f,muted,true,juce::Justification::right);
    }
    const auto reverbColour=juce::Colour(0xff53dbc8);const float amount=float(knobs[ReverbAmount].getValue());
    text(g,juce::String(amount,1)+" / 10",604,1068,174,29,20,reverbColour,true);
    text(g,choices[3].getText().toUpperCase(),780,1075,122,20,10,ink,true,juce::Justification::right);
    for(int segment=0;segment<40;++segment){g.setColour(reverbColour.withAlpha(float(segment)<amount*4.f?.85f:.12f));g.fillRoundedRectangle(604.f+float(segment)*7.45f,1110,5.5f,6.f,.7f);}
    for(int k=0;k<2;++k){const float value=k?out:in,db=juce::Decibels::gainToDecibels(value,-60.f);
        for(int rail=0;rail<2;++rail)for(int segment=0;segment<meterSegments;++segment)if(db>-60.f&&segmentDb(segment)<=db){
            g.setColour(meterColour(segmentDb(segment)));g.fillRoundedRectangle(float(k?952:31)+rail*10,meterBottom-segment*meterStep,6.f,3.5f,.6f);
        }
        if(value>=1.f){g.setColour(meterColour(0));g.fillEllipse(float(k?944:0)+25,137,6,6);}
        text(g,db<=-60?"-inf":juce::String(db,1),k?944.f:0.f,725,56,20,8,db>-60?meterColour(db):muted,true,juce::Justification::centred);
    }
}
void MonolithEditor::timerCallback() {
    if(!modeBox.isPopupActive())modeBox.setSelectedId(1+monolith::engineMode(),juce::dontSendNotification);   // another Monolith may have changed it
    presetButton.setButtonText(processor.currentPresetName());
    in=juce::jmax(processor.inputMeter.exchange(0.f),in*.83f);out=juce::jmax(processor.outputMeter.exchange(0.f),out*.83f);
    processor.ampMeter.exchange(0.f);
    {const double now=juce::Time::getMillisecondCounterHiRes()*.001,dt=lastPitchTick>0?juce::jlimit(0.,.5,now-lastPitchTick):0.;lastPitchTick=now;
     const float delay=processor.pitchDelayMs();
     if(delay>.5f)pitchDelayShown=pitchDelayShown<=0?delay:pitchDelayShown+float(dt/5.)*(delay-pitchDelayShown);
     const bool hires=processor.pitchMode()==1;
     pitchModeButton.setButtonText(hires?"HI-RES":"LOW LAT");pitchModeButton.setToggleState(hires,juce::dontSendNotification);
     pitchStatus.setButtonText(pitchStatus.getToggleState()?"PITCH ON / "+juce::String(juce::roundToInt(hires?processor.transposeLatency.load()*1000./juce::jmax(1.,processor.currentRate.load()):pitchDelayShown))+" ms":"PITCH OFF");}
    knobs[Width].setEnabled(processor.getTotalNumOutputChannels()==2);
    const double sr=processor.currentRate.load()>0?processor.currentRate.load():48000;
    if(previewRate!=sr){previewRate=sr;for(int i=0;i<factoryCabs;++i)factoryWaves[size_t(i)]=Engine::syntheticWaveform(i,sr);}
    for(int slot=0;slot<2;++slot){const auto name=processor.irName(slot);
        const bool off=processor.state.getRawParameterValue(slot==0?"cabOffA":"cabOffB")->load()>.5f;
        const int selected=juce::jlimit(0,cabChoices-1,int(processor.state.getRawParameterValue(slot==0?"cabA":"cabB")->load()));
        choices[slot].setSelectedId(off?cabChoices+1:selected+1,juce::dontSendNotification);
        const bool custom=selected==customCab;
        auto wave=off?IRWaveform{}:custom?processor.irWaveform(slot):factoryWaves[size_t(factoryCab(selected))];
        const bool fallback=custom&&wave.channels==0;if(fallback)wave=factoryWaves[0];
        if(!(wave==irWaves[size_t(slot)])){irWaves[size_t(slot)]=wave;repaint(juce::Rectangle<int>(slot==0?90:598,977,312,29).transformedBy(surface.getTransform()));}
        // A factory cabinet shows its kind ("SYNTHETIC", "4X12 CLOSED"); an empty custom slot plays Obelisk.
        const auto kind=juce::String(cabNames[size_t(fallback?0:selected)]).fromFirstOccurrenceOf(" / ",false,false).toUpperCase();
        irLabels[slot].setText(off?"NO IR / AMP DIRECT":custom&&!fallback?"IR WAVEFORM / "+name:"IR WAVEFORM / "+kind,juce::dontSendNotification);
        irLabels[slot].setTooltip(off?"This slot passes the unfiltered amp signal into Blend. Custom IR data is retained; choose Custom IR to use it again.":"Selected impulse response, peak-normalized for display. Logarithmic time expands early detail and includes the full tail; min/max envelope across "+juce::String(wave.channels)+" channel(s). Does not move with guitar audio.");
        clearButtons[slot].setEnabled(name.isNotEmpty());
    }
    knobs[Blend].setTooltip("Blend between A (0%) and B (100%). A No IR slot contributes the unfiltered amp signal.");
    for(int i=0;i<3;++i)reverbButtons[i].setToggleState(choices[3].getSelectedItemIndex()==i,juce::dontSendNotification);
    repaint(juce::Rectangle<int>(590,1041,326,87).transformedBy(surface.getTransform()));
    const int channelIndex=juce::jlimit(0,3,channelChoice.getSelectedItemIndex());
    const int selectedChannel=channelIndex==3?1:channelIndex==0?0:channelIndex+1;
    const bool highGain=selectedChannel==1;
    for(int i=0;i<4;++i)voiceButtons[i].setToggleState(selectedChannel==i,juce::dontSendNotification);
    ampArtwork.setChannel(selectedChannel);
    const auto tubeLevel=[this](int index) {
        const auto& parameter=parameters[index];
        return (processor.state.getRawParameterValue(parameter.id)->load()-parameter.lo)/(parameter.hi-parameter.lo);
    };
    ampArtwork.setTubeLevels(tubeLevel(Drive),tubeLevel(Boost));
    for(int param:{Drive,Bass,Mid,Treble,Depth,Presence,Bite,Boost}) {
        const auto colour=selectedChannel>=2?voiceButtons[selectedChannel].findColour(juce::TextButton::textColourOnId):highGain||param==Boost?juce::Colour(0xffff7bbd):accent;
        knobs[param].setColour(juce::Slider::rotarySliderFillColourId,colour);
        knobs[param].setColour(juce::Slider::textBoxTextColourId,colour);
    }
    channelStatus.setColour(juce::Label::textColourId,highGain?juce::Colour(0xffff7bbd):muted);
    channelStatus.setText(processor.captureReady(selectedChannel)?(selectedChannel==2?"CH1 / CAPTURED CLEAN":selectedChannel==3?"CH1.5 / CAPTURED BREAKUP":highGain?"CH3 / CAPTURED HIGH GAIN":"CH2 / CURRENT AMP"):"CAPTURE UNAVAILABLE / CH2 AUDIO",juce::dontSendNotification);
    status.setText(processor.assetError(),juce::dontSendNotification);   // only a missing asset is reported here
    for(int x:{0,944})repaint(juce::Rectangle<int>(x,130,56,620).transformedBy(surface.getTransform()));
}
