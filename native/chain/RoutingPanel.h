#pragma once
#include "Processor.h"
#include "../ui/PresetControls.h"
#include "../ui/SectionHeader.h"
#include "../ui/Steel.h"

// The ROUTING key's panel: the amp and every Revenant and Spectre pedal in
// the order the sound meets them, a row of chrome-rimmed keys patched
// together left to right. Drag one (or pick it and use LEFT and RIGHT) to
// move it; GUITAR, Lifeblood and Aftermath stay where they are. The boards
// look the same whatever the order. It covers the whole window, dimming it,
// until DONE, ESCAPE or a click outside it.
class RoutingPanel final : public juce::Component, private juce::Timer {
public:
    static constexpr float panelWidth=960.f,panelHeight=356.f;
    explicit RoutingPanel(ChainProcessor& p):processor(p),route(p.route()){
        for(auto* b:{&standardKey,&olderKey,&doneKey}){b->getProperties().set("steel",true);b->setWantsKeyboardFocus(false);addAndMakeVisible(b);}
        standardKey.setTooltip("Velvet in front of the amp and every other pedal after it, as a pedalboard into an amp");
        olderKey.setTooltip("The order every chain had before 3.5: the amp first, Velvet between Delay and Tremolo");
        doneKey.setTooltip("Close (the order is already playing and is saved with the chain)");
        standardKey.onClick=[this]{commit(chain_routing::standard);};
        olderKey.onClick=[this]{commit(chain_routing::before35);};
        doneKey.onClick=[this]{close();};
        shown.fill(-1.f);
        setWantsKeyboardFocus(true);
        startTimerHz(60);
    }
    ~RoutingPanel() override { stopTimer(); }
    std::function<void()> onClose;
    // The checks move blocks as a drag would, and press the keys.
    void moveForTesting(int block,int place){picked=block;commit(moved(route,block,place));}
    void pressForTesting(int which){auto& key=which==0?standardKey:which==1?olderKey:doneKey;if(key.onClick)key.onClick();}
    void settleForTesting(){for(int i=0;i<200;++i)timerCallback();}

    void resized() override {
        const auto r=panel();const float k=scale();
        const auto at=[&](juce::Component& c,float x,float w){c.setBounds(juce::Rectangle<float>(r.getX()+x*k,r.getY()+(panelHeight-54)*k,w*k,34*k).toNearestInt());};
        at(standardKey,26,180);at(olderKey,216,200);at(doneKey,panelWidth-26-132,132);
    }
    void paint(juce::Graphics& g) override {
        namespace steel=jedipalm::steel;
        const float k=scale();const auto r=panel();
        g.fillAll(juce::Colours::black.withAlpha(.62f));
        // The panel: brushed smoked steel in a bright chrome rim.
        g.setColour(juce::Colours::black.withAlpha(.5f));g.fillRoundedRectangle(r.translated(0,6*k).expanded(4*k),14*k);
        steel::bezel(g,r,12*k,5*k);
        const auto inside=r.reduced(5*k);
        {juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(inside,9*k);g.reduceClipRegion(clip);
         g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a383c),0,inside.getY(),juce::Colour(0xff0c1517),0,inside.getBottom(),false));g.fillRect(inside);
         steel::brush(g,inside,.55f);
         g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(.08f),0,inside.getY(),juce::Colours::transparentWhite,0,inside.getY()+60*k,false));g.fillRect(inside);}
        // Four chrome screws, as on the boards.
        for(const auto c:{inside.getTopLeft().translated(11*k,11*k),inside.getTopRight().translated(-11*k,11*k),inside.getBottomLeft().translated(11*k,-11*k),inside.getBottomRight().translated(-11*k,-11*k)})screw(g,c);
        // Heading.
        const auto heading=jedipalm::SectionHeader::heading;
        g.setFont(heading?juce::Font(juce::FontOptions(heading).withHeight(30*k)):steel::caps(24*k));
        g.setColour(juce::Colours::black.withAlpha(.6f));g.drawText("SIGNAL ROUTING",juce::Rectangle<float>(r.getX()+26*k,r.getY()+15*k+1.5f*k,400*k,36*k),juce::Justification::centredLeft);
        g.setColour(steel::ink);g.drawText("SIGNAL ROUTING",juce::Rectangle<float>(r.getX()+26*k,r.getY()+15*k,400*k,36*k),juce::Justification::centredLeft);
        g.setColour(muted);g.setFont(jedipalm::readable(steel::caps(10.5f*k),k));
        g.drawText(processor.presetName().toUpperCase(),juce::Rectangle<float>(r.getRight()-420*k,r.getY()+22*k,394*k,22*k),juce::Justification::centredRight);
        g.setFont(juce::Font(juce::FontOptions(13.5f*k)));
        g.drawText(juce::String(chain_stages::instrument?"Drag a pedal or the amp to move it, or pick one and use the arrow keys. GUITAR, LIFEBLOOD and AFTERMATH stay put."
                                                        :"Drag a pedal or the amp to move it, or pick one and use the arrow keys. LIFEBLOOD and AFTERMATH stay put."),
                   juce::Rectangle<float>(r.getX()+26*k,r.getY()+52*k,panelWidth*k-52*k,20*k),juce::Justification::centredLeft);
        // The row, its brackets, its cables, then its keys (the one in hand last, lifted).
        const auto order=drawnOrder();const auto places=layout(order);
        brackets(g,order,places);
        for(size_t i=0;i+1<places.size();++i)cable(g,tileRect(places[i],tileShown(order[i],places[i])),tileRect(places[i+1],tileShown(order[i+1],places[i+1])));
        for(size_t i=0;i<order.size();++i)if(order[i]<0||order[i]!=holding)tile(g,order[i],tileRect(places[i],tileShown(order[i],places[i])),false);
        if(holding>=0){const auto i=size_t(std::find(order.begin(),order.end(),holding)-order.begin());auto t=tileRect(places[i],heldX-grab);tile(g,holding,t.translated(0,-7*k),true);}
        // What the order means for the sound.
        notes(g);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const auto p=native(e.position);
        if(!panel().contains(e.position)){close();return;}
        const auto order=drawnOrder();const auto places=layout(order);
        for(size_t i=0;i<order.size();++i)if(order[i]>=0&&tileRect(places[i],places[i].x).contains(e.position)){
            holding=order[i];picked=holding;grab=p.x-places[i].x;heldX=p.x;preview=route;repaint();return;
        }
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if(holding<0)return;
        heldX=native(e.position).x;
        // The place whose slot centre is nearest the key in hand.
        float best=1e9f;
        for(int place=0;place<chain_routing::count;++place){
            const auto candidate=moved(route,holding,place);const auto order=sequence(candidate);const auto places=layout(order);
            const auto at=size_t(std::find(order.begin(),order.end(),holding)-order.begin());
            const float distance=std::abs(places[at].x+places[at].w*.5f-(heldX-grab+places[at].w*.5f));
            if(distance<best){best=distance;preview=candidate;}
        }
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {
        if(holding<0)return;
        shown[size_t(holding)]=heldX-grab;   // glides into its place from where it was let go
        holding=-1;commit(preview);
    }
    bool keyPressed(const juce::KeyPress& key) override {
        if(key==juce::KeyPress::escapeKey||key==juce::KeyPress::returnKey){close();return true;}
        if(picked>=0&&(key==juce::KeyPress::leftKey||key==juce::KeyPress::rightKey)){
            const int at=place(route,picked);
            commit(moved(route,picked,juce::jlimit(0,chain_routing::count-1,at+(key==juce::KeyPress::leftKey?-1:1))));return true;
        }
        // Over the whole window, the panel keeps its keys: passed up, they ran
        // the looper behind it (REC, STOP, UNDO) while pedals were being moved.
        // SPACE and the DAW's own shortcuts still reach the host.
        const auto mods=key.getModifiers();
        return key!=juce::KeyPress::spaceKey&&!mods.isCommandDown()&&!mods.isCtrlDown()&&!mods.isAltDown();
    }
private:
    ChainProcessor& processor;
    chain_routing::Route route,preview{};
    jedipalm::PresetActionButton standardKey{"STANDARD ORDER"},olderKey{"ORDER BEFORE 3.5"},doneKey{"DONE"};
    std::array<float,chain_routing::count> shown{};   // each block's drawn x, gliding to its place
    int holding=-1,picked=-1;float grab=0,heldX=0;
    const juce::Colour muted{0xff96b3b0},lime{0xffc4f477},teal{0xff75dfda},violet{0xffb79cff},amber{0xffe8b45a};
    // Fixed blocks: GUITAR (the instrument's), Lifeblood, Aftermath.
    static constexpr int guitarTile=-3,lifebloodTile=-2,aftermathTile=-1;
    struct Place {float x=0,w=0;};

    float scale() const {return float(getWidth())/1000.f;}
    juce::Rectangle<float> panel() const {const float k=scale();return {(1000.f-panelWidth)*.5f*k,(float(getHeight())-panelHeight*k)*.5f,panelWidth*k,panelHeight*k};}
    juce::Point<float> native(juce::Point<float> p) const {const auto r=panel();return {(p.x-r.getX())/scale(),(p.y-r.getY())/scale()};}
    static int place(const chain_routing::Route& r,int block){for(int i=0;i<chain_routing::count;++i)if(r[size_t(i)]==block)return i;return 0;}
    static chain_routing::Route moved(const chain_routing::Route& r,int block,int to){
        std::vector<int> rest;for(int b:r)if(b!=block)rest.push_back(b);
        rest.insert(rest.begin()+juce::jlimit(0,int(rest.size()),to),block);
        chain_routing::Route out{};for(size_t i=0;i<out.size();++i)out[i]=rest[i];return out;
    }
    // The whole row: the fixed blocks around the route.
    static std::vector<int> sequence(const chain_routing::Route& r){
        std::vector<int> s;if(chain_stages::instrument)s.push_back(guitarTile);s.push_back(lifebloodTile);
        for(int b:r)s.push_back(b);s.push_back(aftermathTile);return s;
    }
    std::vector<int> drawnOrder() const {return sequence(holding>=0?preview:route);}
    // Fixed keys are narrower, the amp wider; 10 between keys for the patch cables.
    std::vector<Place> layout(const std::vector<int>& order) const {
        constexpr float row=panelWidth-52,gap=10;
        float units=0;for(int b:order)units+=b<0?.94f:b==chain_routing::amp?1.42f:1.f;
        const float unit=(row-gap*float(order.size()-1))/units;
        std::vector<Place> out;float x=26;
        for(int b:order){const float w=unit*(b<0?.94f:b==chain_routing::amp?1.42f:1.f);out.push_back({x,w});x+=w+gap;}
        return out;
    }
    float tileShown(int block,Place p) const {return block<0||shown[size_t(block)]<0?p.x:shown[size_t(block)];}
    juce::Rectangle<float> tileRect(Place p,float x) const {const auto r=panel();const float k=scale();return {r.getX()+x*k,r.getY()+122*k,p.w*k,104*k};}
    void timerCallback() override {
        // A preset recalled while the panel is open brings its own order.
        if(holding<0&&processor.route()!=route)route=processor.route();
        const auto order=drawnOrder();const auto places=layout(order);bool moving=false;
        for(size_t i=0;i<order.size();++i)if(order[i]>=0&&order[i]!=holding){
            float& x=shown[size_t(order[i])];
            if(x<0){x=places[i].x;continue;}
            const float to=places[i].x,step=(to-x)*.32f;
            if(std::abs(to-x)<.25f)x=to;else{x+=step;moving=true;}
        }
        if(moving||holding>=0||++lampTicks%6==0)repaint();
    }
    int lampTicks=0;
    void commit(const chain_routing::Route& r){if(!chain_routing::valid(r))return;route=r;processor.setRoute(r);repaint();}
    void close(){if(onClose)onClose();}

    struct Face {juce::String name,board;juce::Colour lamp;bool lit=false;};
    bool on(juce::AudioProcessorValueTreeState& state,const char* id) const {auto* v=state.getRawParameterValue(id);return v!=nullptr&&v->load()>.5f;}
    bool powered(juce::AudioProcessor& stage) const {auto* b=stage.getBypassParameter();return b==nullptr||b->getValue()<.5f;}
    Face face(int block) const {
        using namespace chain_routing;
        auto& rev=processor.revenant;auto& spe=processor.spectre;
        const bool revenantOn=powered(rev),spectreOn=powered(spe);
        switch(block){
            case guitarTile:return {"GUITAR","MIDI IN",lime,true};
            case lifebloodTile:return {"LIFEBLOOD","PREAMP",lime,powered(processor.lifeblood)};
            case aftermathTile:return {"AFTERMATH","FINISH",lime,powered(processor.aftermath)};
            case amp:return {"MONOLITH","AMP + CAB",amber,powered(processor.monolith)};
            case chorus:return {"CHORUS","REVENANT",teal,revenantOn&&on(rev.state,"chorusOn")};
            case flanger:return {"FLANGER","REVENANT",teal,revenantOn&&on(rev.state,"flangerOn")};
            case delay:return {"DELAY","REVENANT",teal,revenantOn&&on(rev.state,"delayOn")};
            case velvet:return {"VELVET","REVENANT",teal,revenantOn&&on(rev.state,"velvetOn")};
            case tremolo:return {"TREMOLO","REVENANT",teal,revenantOn&&on(rev.state,"tremOn")};
            case wraith:return {"WRAITH","REVENANT",teal,revenantOn&&on(rev.state,"wraithOn")};
            case doppel:return {"DOPPEL","SPECTRE",violet,spectreOn&&on(spe.state,"shiftOn")};
            case phantom:return {"PHANTOM","SPECTRE",violet,spectreOn&&on(spe.state,"filterOn")};
            case banshee:return {"BANSHEE","SPECTRE",violet,spectreOn&&on(spe.state,"swellOn")};
            default:return {};
        }
    }
    // A key in a chrome rim: the pedal's lamp, its name, its board. Fixed
    // keys sit lower in their rims and carry a small padlock.
    void tile(juce::Graphics& g,int block,juce::Rectangle<float> r,bool lifted) const {
        namespace steel=jedipalm::steel;
        const float k=scale();const auto f=face(block);const bool fixed=block<0;
        g.setColour(juce::Colours::black.withAlpha(lifted?.55f:.4f));g.fillRoundedRectangle(r.translated(0,(lifted?9.f:3.f)*k).expanded(lifted?3*k:0),8*k);
        steel::bezel(g,r,8*k,3.2f*k);
        const auto key=r.reduced(4.5f*k);
        steel::cap(g,key,5*k,false,fixed);
        if(block==picked&&!fixed){g.setColour(lime.withAlpha(.85f));g.drawRoundedRectangle(r.expanded(2.5f*k),9.5f*k,1.6f*k);}
        // The lamp.
        const auto lamp=juce::Rectangle<float>(8.f*k,8.f*k).withCentre({key.getCentreX(),key.getY()+15*k});
        g.setColour(juce::Colour(0xff070d0f));g.fillEllipse(lamp.expanded(2*k));
        if(f.lit){g.setColour(f.lamp.withAlpha(.32f));g.fillEllipse(lamp.expanded(4.5f*k));}
        g.setColour(f.lit?f.lamp:f.lamp.withMultipliedBrightness(.3f).withMultipliedSaturation(.6f));g.fillEllipse(lamp);
        g.setColour(juce::Colours::white.withAlpha(f.lit?.6f:.15f));g.fillEllipse(lamp.reduced(2.4f*k).translated(-.8f*k,-1.1f*k));
        // Name and board.
        const auto name=key.withTrimmedTop(30*k).withHeight(24*k).toNearestInt();
        // Names shrink to fit their keys rather than lose letters.
        auto font=jedipalm::readable(steel::caps((fixed?9.5f:block==chain_routing::amp?12.f:10.5f)*k),k);
        const float room=float(name.getWidth())-6*k,wide=juce::GlyphArrangement::getStringWidth(font,f.name);
        if(wide>room)font=steel::caps(font.getHeight()*room/wide);
        steel::legend(g,f.name,name.reduced(int(3*k),0),font,!fixed||f.lit);
        g.setColour((block<0?muted:f.lamp).withAlpha(.82f));g.setFont(jedipalm::readable(steel::caps(7.6f*k),k));
        g.drawFittedText(f.board,key.withTrimmedTop(56*k).withHeight(14*k).toNearestInt().reduced(int(2*k),0),juce::Justification::centred,1,.7f);
        if(fixed){
            // A small padlock under the board's name.
            const auto c=juce::Point<float>(key.getCentreX(),key.getBottom()-15*k);
            juce::Path shackle;shackle.addCentredArc(c.x,c.y-3.2f*k,3.2f*k,3.4f*k,0,-juce::MathConstants<float>::halfPi,juce::MathConstants<float>::halfPi,true);
            g.setColour(muted.withAlpha(.8f));g.strokePath(shackle,juce::PathStrokeType(1.3f*k));
            g.fillRoundedRectangle(juce::Rectangle<float>(9*k,7*k).withCentre(c.translated(0,1.5f*k)),1.4f*k);
        } else {
            // Grip lines, as on a key meant to be moved.
            g.setColour(juce::Colours::white.withAlpha(.13f));
            for(int line=0;line<3;++line)g.fillRect(juce::Rectangle<float>(key.getCentreX()-9*k,key.getBottom()-17*k+float(line)*3.4f*k,18*k,1.f*k));
        }
    }
    // A chrome screw head with a slot.
    void screw(juce::Graphics& g,juce::Point<float> c) const {
        const float k=scale();const auto head=juce::Rectangle<float>(7*k,7*k).withCentre(c);
        g.setColour(juce::Colours::black.withAlpha(.55f));g.fillEllipse(head.translated(0,1*k).expanded(.8f*k));
        g.setGradientFill(jedipalm::steel::face(head,0,jedipalm::steel::Metal::bright));g.fillEllipse(head);
        g.setColour(juce::Colour(0xff0a1012).withAlpha(.8f));g.drawEllipse(head,.6f*k);
        juce::Path slot;slot.addRectangle(-2.6f*k,-.45f*k,5.2f*k,.9f*k);
        g.fillPath(slot,juce::AffineTransform::rotation(.6f).translated(c.x,c.y));
    }
    // A short patch cable between two keys: black rubber, chrome plugs.
    void cable(juce::Graphics& g,juce::Rectangle<float> a,juce::Rectangle<float> b) const {
        namespace steel=jedipalm::steel;
        const float k=scale(),y=a.getY()+a.getHeight()*.62f;
        const float from=a.getRight()-1*k,to=b.getX()+1*k;
        if(to<=from)return;
        juce::Path wire;wire.startNewSubPath(from,y);wire.cubicTo(from+(to-from)*.4f,y+5*k,to-(to-from)*.4f,y+5*k,to,y);
        g.setColour(juce::Colours::black.withAlpha(.6f));g.strokePath(wire,juce::PathStrokeType(5.2f*k,juce::PathStrokeType::curved,juce::PathStrokeType::rounded),juce::AffineTransform::translation(0,1.5f*k));
        g.setColour(juce::Colour(0xff11181a));g.strokePath(wire,juce::PathStrokeType(4.2f*k,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        g.setColour(juce::Colours::white.withAlpha(.14f));g.strokePath(wire,juce::PathStrokeType(1.f*k),juce::AffineTransform::translation(0,-1.2f*k));
        for(float x:{from-1.5f*k,to+1.5f*k}){
            const auto plug=juce::Rectangle<float>(5.5f*k,8.5f*k).withCentre({x,y});
            g.setGradientFill(steel::face(plug,0,steel::Metal::bright));g.fillRoundedRectangle(plug,1.6f*k);
            g.setColour(juce::Colours::white.withAlpha(.55f));g.fillRect(plug.withHeight(1.f*k).translated(0,1.f*k).reduced(1.f*k,0));
            g.setColour(juce::Colour(0xff0a1012));g.drawRoundedRectangle(plug,1.6f*k,.8f*k);
        }
    }
    // IN FRONT OF THE AMP over the pedals before Monolith, AFTER THE AMP over the rest.
    void brackets(juce::Graphics& g,const std::vector<int>& order,const std::vector<Place>& places) const {
        const float k=scale();const auto r=panel();
        size_t first=0;while(first<order.size()&&order[first]<0)++first;
        size_t amp=first;while(amp<order.size()&&order[amp]!=chain_routing::amp)++amp;
        const size_t last=order.size()-1;
        const auto span=[&](size_t from,size_t to,const char* label,juce::Colour colour){
            const float x0=r.getX()+places[from].x*k,x1=r.getX()+(places[to].x+places[to].w)*k,y=r.getY()+111*k;
            g.setColour(colour.withAlpha(.6f));
            g.fillRect(juce::Rectangle<float>(x0,y,x1-x0,1.2f*k));g.fillRect(juce::Rectangle<float>(x0,y,1.2f*k,6*k));g.fillRect(juce::Rectangle<float>(x1-1.2f*k,y,1.2f*k,6*k));
            g.setColour(colour);g.setFont(jedipalm::readable(jedipalm::steel::caps(8.4f*k),k));
            // The label may run past a short bracket rather than squeeze.
            const float wide=juce::jmax(x1-x0,150*k);
            g.drawFittedText(label,juce::Rectangle<float>((x0+x1-wide)*.5f,y-15*k,wide,13*k).toNearestInt(),juce::Justification::centred,1,.6f);
        };
        if(amp>first&&amp<order.size())span(first,amp-1,"IN FRONT OF THE AMP",lime);
        if(amp+1<last)span(amp+1,last-1,"AFTER THE AMP",teal);
    }
    void notes(juce::Graphics& g) const {
        const float k=scale();const auto r=panel();
        const auto& now=holding>=0?preview:route;const int amp=chain_routing::ampAt(now);
        bool widens=false,trails=false;
        for(int i=0;i<amp;++i){widens|=chain_routing::widens(now[size_t(i)]);trails|=chain_routing::trails(now[size_t(i)]);}
        juce::StringArray front;for(int i=0;i<amp;++i)front.add(chain_routing::names[size_t(now[size_t(i)])]);
        const auto line=[&](int row,const juce::String& text,juce::Colour colour){
            g.setColour(colour);g.setFont(juce::Font(juce::FontOptions(13.5f*k)));
            g.drawFittedText(text,juce::Rectangle<float>(r.getX()+26*k,r.getY()+(244+row*22)*k,panelWidth*k-52*k,20*k).toNearestInt(),juce::Justification::centredLeft,1,.8f);
        };
        line(0,front.isEmpty()?juce::String("Nothing in front of the amp: every pedal hears Monolith's sound.")
                              :"In front of the amp, as on the floor: "+front.joinIntoString(", ")+". Everything after it, as in the amp's effects loop.",juce::Colour(0xffdfe9e4));
        if(trails)line(1,"Echoes and rooms in front of a dirty amp are distorted into each other.",amber);
        else if(widens)line(1,"A stereo pedal in front of the amp makes it run a model for each side: about 6% more CPU.",amber);
    }
};
