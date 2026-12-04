#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Steel.h"
// JUCE's plug-in wrappers define Component as juce::Component for Apple's
// headers; this file is also read inside the standalone wrapper.
#pragma push_macro("Component")
#undef Component
namespace jedipalm {
// The standalone apps' Audio Setup window: smoked steel keys with light
// lettering, dark glass fields, boxes and lists in bright steel trim, lime
// ticks and a segmented input meter.
class SteelLook final : public juce::LookAndFeel_V4 {
public:
    inline static const juce::Colour lime{0xffc4f477},ink{0xffe6efe9},muted{0xffa9bbba},panel{0xff0d181b};
    SteelLook() {
        setColour(juce::ResizableWindow::backgroundColourId,panel);
        setColour(juce::Label::textColourId,muted);
        setColour(juce::ComboBox::textColourId,ink);setColour(juce::ComboBox::backgroundColourId,juce::Colour(0xff061012));
        setColour(juce::ComboBox::outlineColourId,juce::Colour(0xff6c7a7e));setColour(juce::ComboBox::arrowColourId,ink);
        setColour(juce::PopupMenu::backgroundColourId,juce::Colour(0xff091416));setColour(juce::PopupMenu::textColourId,ink);
        setColour(juce::PopupMenu::highlightedTextColourId,steel::ink);
        setColour(juce::ListBox::backgroundColourId,juce::Colour(0xff061012));setColour(juce::ListBox::outlineColourId,juce::Colour(0xff76858a));
        setColour(juce::ListBox::textColourId,ink);
        setColour(juce::TextButton::textColourOffId,steel::ink);setColour(juce::TextButton::textColourOnId,steel::ink);
        setColour(juce::ToggleButton::textColourId,ink);setColour(juce::ToggleButton::tickColourId,lime);
        setColour(juce::ScrollBar::thumbColourId,juce::Colour(0xffb9c3c7));
    }
    // Brushed graphite, lit from above.
    static void paintPanel(juce::Graphics& g,juce::Rectangle<int> bounds) {
        const auto r=bounds.toFloat();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff152326),0,r.getY(),juce::Colour(0xff081012),0,r.getBottom(),false));g.fillRect(r);
        steel::brush(g,r,.3f);
        g.setColour(juce::Colours::white.withAlpha(.1f));g.drawHorizontalLine(bounds.getY(),r.getX(),r.getRight());
    }
    juce::Font getTextButtonFont(juce::TextButton&,int height) override { return juce::Font(juce::FontOptions(std::min(14.f,float(height)*.52f),juce::Font::bold)); }
    void drawButtonBackground(juce::Graphics& g,juce::Button& b,const juce::Colour&,bool over,bool down) override {
        steel::cap(g,b.getLocalBounds().toFloat().reduced(1.f,1.5f),4.f,over&&b.isEnabled(),down||b.getToggleState());
    }
    void drawButtonText(juce::Graphics& g,juce::TextButton& b,bool,bool) override {
        steel::legend(g,b.getButtonText(),b.getLocalBounds().reduced(5,0),getTextButtonFont(b,b.getHeight()),b.isEnabled());
    }
    void drawToggleButton(juce::Graphics& g,juce::ToggleButton& b,bool over,bool down) override {
        const float box=std::min(18.f,float(b.getHeight())-4.f);
        drawTickBox(g,b,2.f,(float(b.getHeight())-box)*.5f,box,box,b.getToggleState(),b.isEnabled(),over,down);
        g.setColour(b.findColour(juce::ToggleButton::textColourId).withMultipliedAlpha(b.isEnabled()?1.f:.5f));
        g.setFont(juce::FontOptions(std::min(15.f,float(b.getHeight())*.72f)));
        g.drawFittedText(b.getButtonText(),b.getLocalBounds().withTrimmedLeft(juce::roundToInt(box)+10).withTrimmedRight(2),juce::Justification::centredLeft,1);
    }
    // A glass well in bright steel trim, as the fields are; ticked, a lime
    // check glows in it.
    void drawTickBox(juce::Graphics& g,juce::Component&,float x,float y,float w,float h,bool ticked,bool enabled,bool over,bool down) override {
        const juce::Rectangle<float> r(x,y,w,h);const float rim=std::max(2.f,w*.13f);
        steel::bezel(g,r.reduced(.5f),3.f,rim);
        const auto well=r.reduced(.5f+rim);steel::glass(g,well,2.f);
        if((over&&enabled)||down){g.setColour(juce::Colours::white.withAlpha(down?.04f:.08f));g.fillRoundedRectangle(well,2.f);}
        if(!ticked)return;
        juce::Path tick;tick.startNewSubPath(well.getX()+well.getWidth()*.2f,well.getY()+well.getHeight()*.52f);
        tick.lineTo(well.getX()+well.getWidth()*.42f,well.getY()+well.getHeight()*.74f);tick.lineTo(well.getX()+well.getWidth()*.8f,well.getY()+well.getHeight()*.26f);
        const auto colour=enabled?lime:lime.withAlpha(.4f);
        g.setColour(colour.withAlpha(.3f));g.strokePath(tick,juce::PathStrokeType(4.f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        g.setColour(colour);g.strokePath(tick,juce::PathStrokeType(1.8f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    }
    void drawComboBox(juce::Graphics& g,int width,int height,bool down,int,int,int,int,juce::ComboBox& box) override {
        steel::field(g,juce::Rectangle<float>(0,0,float(width),float(height)).reduced(.5f),box.isMouseOver(true)&&box.isEnabled(),down);
    }
    juce::Font getComboBoxFont(juce::ComboBox& box) override { return juce::Font(juce::FontOptions(std::min(15.f,float(box.getHeight())*.6f))); }
    void positionComboBoxText(juce::ComboBox& box,juce::Label& label) override {
        const int key=juce::roundToInt(std::min(float(box.getHeight()-4)*1.1f,float(box.getWidth()-4)*.3f));
        label.setBounds(4,1,box.getWidth()-key-10,box.getHeight()-2);label.setFont(getComboBoxFont(box));
    }
    void drawPopupMenuBackground(juce::Graphics& g,int width,int height) override {
        const auto r=juce::Rectangle<float>(0,0,float(width),float(height));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0d1a1d),0,0,juce::Colour(0xff050c0d),0,r.getBottom(),false));g.fillRect(r);
        g.setColour(juce::Colour(0xff8a989c));g.drawRect(r,1.f);
    }
    juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(15.f)); }
    // The highlighted item is a smoked steel key; the chosen one carries a lime tick.
    void drawPopupMenuItem(juce::Graphics& g,const juce::Rectangle<int>& area,bool isSeparator,bool isActive,bool isHighlighted,bool isTicked,bool hasSubMenu,
                           const juce::String& text,const juce::String& shortcutKeyText,const juce::Drawable*,const juce::Colour*) override {
        if(isSeparator){g.setColour(juce::Colours::white.withAlpha(.12f));g.fillRect(area.toFloat().reduced(8.f,0).withSizeKeepingCentre(float(area.getWidth())-16.f,1.f));return;}
        const auto r=area.toFloat().reduced(3.f,1.f);const bool lit=isHighlighted&&isActive;
        if(lit)steel::cap(g,r,3.f);
        const float tickArea=float(area.getHeight());
        if(isTicked){
            const auto t=juce::Rectangle<float>(tickArea,tickArea).withPosition(r.getX(),r.getY()).reduced(tickArea*.3f);
            juce::Path p;p.startNewSubPath(t.getX(),t.getCentreY());p.lineTo(t.getX()+t.getWidth()*.4f,t.getBottom());p.lineTo(t.getRight(),t.getY());
            g.setColour(lime);g.strokePath(p,juce::PathStrokeType(2.f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        }
        auto textArea=area.withTrimmedLeft(juce::roundToInt(tickArea)).withTrimmedRight(10);
        const auto font=getPopupMenuFont();
        if(lit)steel::legend(g,text,textArea,font,true,juce::Justification::centredLeft);
        else{g.setFont(font);g.setColour(isActive?ink:ink.withAlpha(.4f));g.drawFittedText(text,textArea,juce::Justification::centredLeft,1);}
        if(shortcutKeyText.isNotEmpty()){g.setFont(font.withHeight(font.getHeight()*.8f));g.setColour(muted);g.drawText(shortcutKeyText,textArea,juce::Justification::centredRight,true);}
        if(hasSubMenu){
            const auto a=area.toFloat().removeFromRight(tickArea).reduced(tickArea*.32f);juce::Path p;
            p.startNewSubPath(a.getX()+a.getWidth()*.3f,a.getY());p.lineTo(a.getRight()-a.getWidth()*.3f,a.getCentreY());p.lineTo(a.getX()+a.getWidth()*.3f,a.getBottom());
            g.setColour(ink);g.strokePath(p,juce::PathStrokeType(1.6f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        }
    }
    // The input meter: lime, amber and red segments behind glass in steel trim.
    void drawLevelMeter(juce::Graphics& g,int width,int height,float level) override {
        const auto r=juce::Rectangle<float>(0,0,float(width),float(height)).reduced(.5f);
        steel::bezel(g,r,3.f,1.5f);const auto well=r.reduced(2.f);steel::glass(g,well,2.f);
        const int segments=std::max(6,juce::roundToInt(well.getWidth()/6.f));const float step=well.getWidth()/float(segments);
        for(int i=0;i<segments;++i){
            const float at=float(i)/float(segments);
            const auto colour=at<.7f?lime:at<.88f?juce::Colour(0xffffce57):juce::Colour(0xffff635b);
            g.setColour(colour.withAlpha(level>at?.95f:.12f));
            g.fillRoundedRectangle(well.getX()+float(i)*step+1.f,well.getY()+2.f,step-2.f,well.getHeight()-4.f,1.f);
        }
    }
    void drawScrollbar(juce::Graphics& g,juce::ScrollBar&,int x,int y,int width,int height,bool vertical,int thumbStart,int thumbSize,bool over,bool down) override {
        juce::Rectangle<float> thumb=vertical?juce::Rectangle<float>(float(x),float(thumbStart),float(width),float(thumbSize)):juce::Rectangle<float>(float(thumbStart),float(y),float(thumbSize),float(height));
        if(thumbSize<=0)return;
        thumb=thumb.reduced(vertical?float(width)*.25f:1.f,vertical?1.f:float(height)*.25f);
        steel::cap(g,thumb,std::min(thumb.getWidth(),thumb.getHeight())*.5f,over,down,steel::Metal::bright);
    }
};

// JUCE labels each buffer size with one buffer's length. What a player hears
// is the round trip: the buffer on the way in and again on the way out, the
// interface's own converters and safety margins, and the plug-in's delay.
// This relabels the buffer sizes with that whole trip, as the Complete
// Chain's status bar reports it.
class RoundTripLabels final : private juce::Timer {
public:
    RoundTripLabels(juce::Component& selector,juce::AudioDeviceManager& manager,juce::AudioProcessor* processor)
        :selector(selector),manager(manager),processor(processor){timerCallback();startTimerHz(8);}
    static juce::String text(int buffer,double rate,int fixed){return juce::String(buffer)+" samples"+juce::String::fromUTF8("  \xc2\xb7  ")+juce::String(1000.*(2*buffer+fixed)/rate,1)+" ms round trip";}
private:
    juce::Component& selector;juce::AudioDeviceManager& manager;juce::AudioProcessor* processor;
    void timerCallback() override {
        auto* device=manager.getCurrentAudioDevice();if(device==nullptr)return;
        const double rate=device->getCurrentSampleRate();const int current=device->getCurrentBufferSizeSamples();
        if(rate<=0||current<=0)return;
        // The interface's own share does not change with the buffer size.
        const int fixed=std::max(0,device->getInputLatencyInSamples()+device->getOutputLatencyInSamples()-2*current)+(processor!=nullptr?processor->getLatencySamples():0);
        relabel(selector,rate,fixed,current);
    }
    static void relabel(juce::Component& c,double rate,int fixed,int current){
        for(auto* child:c.getChildren()){
            if(auto* box=dynamic_cast<juce::ComboBox*>(child)){
                bool buffers=box->getNumItems()>0;
                for(int i=0;i<box->getNumItems()&&buffers;++i)buffers=box->getItemId(i)>0&&box->getItemText(i).startsWith(juce::String(box->getItemId(i))+" samples");
                if(buffers){
                    for(int i=0;i<box->getNumItems();++i){const int id=box->getItemId(i);const auto label=text(id,rate,fixed);if(box->getItemText(i)!=label)box->changeItemText(id,label);}
                    if(box->indexOfItemId(current)>=0&&box->getText()!=text(current,rate,fixed)&&!box->isPopupActive())box->setText(text(current,rate,fixed),juce::dontSendNotification);
                }
            }
            relabel(*child,rate,fixed,current);
        }
    }
};
// The strip under a standalone app's plug-in: the interface, sample rate,
// buffer size and round trip, live. A click opens Audio Setup. The Complete
// Chain has its own status bar and leaves this out; AU/VST3 never show it.
class AudioFooter final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer {
public:
    static constexpr int height = 26;
    void attach(juce::AudioDeviceManager& m, juce::AudioProcessor* p, std::function<void()> open) {
        manager = &m; processor = p; onOpen = std::move(open);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTooltip("Audio Setup: interface, sample rate and buffer size");
        timerCallback(); startTimerHz(2);
    }
    ~AudioFooter() override { stopTimer(); }
    juce::String text() const { return line; }
    void paint(juce::Graphics& g) override {
        SteelLook::paintPanel(g, getLocalBounds());
        auto r = getLocalBounds().reduced(14, 0);
        g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
        g.setColour(hover ? SteelLook::lime : SteelLook::ink.withAlpha(.82f));
        g.drawText("AUDIO SETUP", r.removeFromRight(100), juce::Justification::centredRight);
        g.setColour(hover ? SteelLook::ink : SteelLook::muted);
        g.drawText(line, r, juce::Justification::centredLeft, true);
    }
    void mouseEnter(const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseUp(const juce::MouseEvent& e) override { if (onOpen && getLocalBounds().contains(e.getPosition())) onOpen(); }
private:
    juce::AudioDeviceManager* manager = nullptr;
    juce::AudioProcessor* processor = nullptr;
    std::function<void()> onOpen;
    juce::String line;
    bool hover = false;
    void timerCallback() override {
        const auto dot = juce::String::fromUTF8("  \xc2\xb7  ");
        juce::String next = "NO AUDIO DEVICE" + dot + "CLICK TO CHOOSE ONE";
        if (auto* d = manager != nullptr ? manager->getCurrentAudioDevice() : nullptr) {
            const double rate = d->getCurrentSampleRate();
            const int buffer = d->getCurrentBufferSizeSamples();
            if (rate > 0 && buffer > 0) {
                const int trip = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples() + (processor != nullptr ? processor->getLatencySamples() : 0);
                next = d->getName().toUpperCase() + dot + juce::String(rate / 1000., std::fmod(rate, 1000.) == 0 ? 0 : 1) + " kHz" + dot
                     + juce::String(buffer) + " SAMPLES" + dot + juce::String(1000. * trip / rate, 1) + " ms ROUND TRIP";
            }
        }
        if (next != line) { line = next; repaint(); }
    }
};
}
#pragma pop_macro("Component")
