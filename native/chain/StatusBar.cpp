#include "StatusBar.h"
#include "../ui/Project.h"
namespace chain_ui {
namespace {
const juce::Colour lime(0xffc4f477),teal(0xff75dfda),muted(0xff8fabaa),ink(0xffe6efe9),dim(0xff4c6566),
                   amber(0xffffce57),red(0xffff635b),blue(0xff86c8f2);
const juce::String dot=juce::String::fromUTF8(" \xc2\xb7 ");
juce::Font sans(float h){return juce::Font(juce::FontOptions(h));}
juce::Font caps(float h){return juce::Font(juce::FontOptions(h).withKerningFactor(.12f));}
juce::Font mono(float h,bool bold=false){return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(),h,bold?juce::Font::bold:juce::Font::plain));}
float width(const juce::Font& f,const juce::String& t){return juce::GlyphArrangement::getStringWidth(f,t);}
void text(juce::Graphics& g,const juce::String& t,juce::Rectangle<float> r,const juce::Font& f,juce::Colour c,juce::Justification j=juce::Justification::centredLeft){
    g.setColour(c);g.setFont(f);g.drawFittedText(t,r.toNearestInt(),j,1,.85f);
}
juce::String ms(int samples,double rate){return rate>0?juce::String(1000.*samples/rate,1):juce::String("--");}
juce::String khz(double rate){return juce::String(rate/1000.,std::fmod(rate,1000.)==0?0:1)+" kHz";}
juce::Colour loadColour(float v){return v<.5f?lime:v<.8f?amber:red;}
// A recessed window, as the screens on the V3 hardware.
void screen(juce::Graphics& g,juce::Rectangle<float> r,float s){
    g.setColour(juce::Colour(0xff010405));g.fillRoundedRectangle(r,4*s);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a6064),0,r.getY(),juce::Colour(0xff101c1f),0,r.getBottom(),false));
    g.drawRoundedRectangle(r.reduced(.75f*s),3.5f*s,1.2f*s);
    const auto glass=r.reduced(2.f*s);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0a191c),0,glass.getY(),juce::Colour(0xff030a0b),0,glass.getBottom(),false));
    g.fillRoundedRectangle(glass,2.5f*s);
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(.05f),0,glass.getY(),juce::Colours::transparentWhite,0,glass.getY()+glass.getHeight()*.45f,false));
    g.fillRoundedRectangle(glass,2.5f*s);
}
void lamp(juce::Graphics& g,juce::Point<float> c,float s,juce::Colour colour,bool lit){
    g.setColour(juce::Colour(0xff020607));g.fillEllipse(juce::Rectangle<float>(11*s,11*s).withCentre(c));
    if(lit){g.setColour(colour.withAlpha(.22f));g.fillEllipse(juce::Rectangle<float>(16*s,16*s).withCentre(c));}
    g.setColour(lit?colour:colour.withAlpha(.25f));g.fillEllipse(juce::Rectangle<float>(7*s,7*s).withCentre(c));
    g.setColour(juce::Colours::white.withAlpha(lit?.55f:.12f));g.fillEllipse(juce::Rectangle<float>(2.2f*s,2.2f*s).withCentre(c.translated(-1.2f*s,-1.2f*s)));
}
}

void StatusBar::Key::paintButton(juce::Graphics& g,bool over,bool down){
    const float s=float(getHeight())/26.f;const auto r=getLocalBounds().toFloat().reduced(.5f);
    jedipalm::steel::cap(g,r.reduced(0,1.f*s),3.5f*s,over,down);
    jedipalm::steel::legend(g,getButtonText(),getLocalBounds().reduced(juce::roundToInt(6*s),0),jedipalm::steel::caps(11.f*s));
}

StatusBar::StatusBar(){
    setComponentID("chain-status-bar");
    addAndMakeVisible(project);project.setWantsKeyboardFocus(false);project.setMouseClickGrabsKeyboardFocus(false);
    project.onClick=[this]{if(onProject)onProject();};
    project.setTooltip("Open the JediPalm project page in your browser: the source code and new versions");
    report({});written=0;lastDropouts=-1;dropped.fill(false);recentDrops.clear();
}

void StatusBar::report(const StatusReport& r){
    now=r;
    const auto slot=size_t(written)%history.size();
    history[slot]=juce::jlimit(0.f,1.f,r.load);dropped[slot]=lastDropouts>=0&&r.dropouts>lastDropouts;
    // A device that restarts counts its dropouts from zero again; the count
    // the window opened on is history, not news.
    if(dropped[slot])recentDrops.emplace_back(written,r.dropouts-lastDropouts);
    while(!recentDrops.empty()&&recentDrops.front().first<=written-dropoutWindow)recentDrops.pop_front();
    lastDropouts=r.dropouts;++written;
    // The readout moves once every five seconds, to the mean and the peak of
    // those five seconds; the graph keeps every moment.
    if(written==1||written%readoutReports==0){
        const int count=std::min({written,readoutReports,int(history.size())});double sum=0;shownHigh=0;
        for(int i=0;i<count;++i){const float v=history[size_t(written-1-i)%history.size()];sum+=v;shownHigh=std::max(shownHigh,v);}
        shown=float(sum/std::max(1,count));
    }
    // The shifters' delay: averaged like the load, but a shifter switched on
    // or off shows at once, so the figure always matches what is engaged.
    {
        bool changed=false;
        for(size_t i=0;i<pitchShown.size();++i){
            const float v=std::isfinite(r.pitchMs[i])?std::max(0.f,r.pitchMs[i]):0.f;
            pitchSum[i]+=v;changed|=(v>0)!=(pitchShown[i]>0);
        }
        ++pitchCount;
        if(changed||written==1||written%readoutReports==0){
            for(size_t i=0;i<pitchShown.size();++i){
                const float v=std::isfinite(r.pitchMs[i])?std::max(0.f,r.pitchMs[i]):0.f;
                pitchShown[i]=v>0?(changed?v:float(pitchSum[i]/std::max(1,pitchCount))):0.f;
            }
            pitchSum.fill(0);pitchCount=0;
        }
    }
    if(hover>=0)setTooltip(tip(hover));
    repaint();
}

// Three windows: latency, load, edition. The edition window is the widest. The outer margins never shrink
// below the host's 18-pixel resize corner.
juce::Rectangle<float> StatusBar::zone(int i) const {
    const float s=float(getWidth())/1000.f,margin=std::max(16*s,20.f),gap=6*s,middle=204*s;
    const float sides=float(getWidth())-2*margin-2*gap-middle,left=sides*328.f/744.f,right=sides-left;
    const std::array<float,3> x{margin,margin+left+gap,margin+left+gap+middle+gap},w{left,middle,right};
    const auto k=size_t(juce::jlimit(0,2,i));
    return {x[k],5*s,w[k],float(getHeight())-10*s};
}
int StatusBar::recentDropouts() const {int sum=0;for(const auto& d:recentDrops)sum+=d.second;return sum;}
void StatusBar::clearDropouts(){recentDrops.clear();dropped.fill(false);repaint();}
int StatusBar::zoneAt(juce::Point<float> p) const {for(int i=0;i<3;++i)if(zone(i).contains(p))return i;return -1;}
float StatusBar::peak() const {float p=0;for(float v:history)p=std::max(p,v);return p;}
std::vector<float> StatusBar::loadHistory() const {
    const int count=std::min(written,int(history.size()));std::vector<float> out;
    for(int i=0;i<count;++i)out.push_back(history[size_t(written-count+i)%history.size()]);
    return out;
}

void StatusBar::resized(){
    const float s=float(getWidth())/1000.f;const auto r=zone(2);const float h=30*s,y=r.getCentreY()-h*.5f;
    project.setBounds(juce::Rectangle<float>(r.getRight()-8*s-128*s,y,128*s,h).toNearestInt());
}

void StatusBar::paint(juce::Graphics& g){
    const float s=float(getWidth())/1000.f,w=float(getWidth());
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1f3134),0,0,juce::Colour(0xff0a1416),0,float(getHeight()),false));g.fillAll();
    for(int row=2;row<getHeight();++row){g.setColour((row%2==0?juce::Colours::white:juce::Colours::black).withAlpha(row%3==0?.022f:.008f));g.drawHorizontalLine(row,0,w);}
    g.setColour(teal.withAlpha(.35f));g.drawHorizontalLine(0,0,w);
    g.setColour(juce::Colours::black.withAlpha(.55f));g.drawHorizontalLine(1,0,w);
    drawLatency(g,zone(0),s);drawLoad(g,zone(1),s);drawEdition(g,zone(2),s);
}

int StatusBar::pitchSamples() const {
    double sum=0;for(float v:pitchShown)sum+=v;
    return int(std::lround(sum*.001*now.rate));
}
int StatusBar::shownTotal() const {
    int chain=0;for(int v:now.stages)chain+=v;
    const bool device=now.device&&now.deviceName.isNotEmpty();
    return chain+pitchSamples()+(device?now.input+now.output:0);
}
void StatusBar::drawLatency(juce::Graphics& g,juce::Rectangle<float> r,float s) const {
    screen(g,r,s);
    const auto& n=now;int reported=0;for(int v:n.stages)reported+=v;
    const int pitch=pitchSamples(),chain=reported+pitch;
    const bool device=n.device&&n.deviceName.isNotEmpty();
    const int total=shownTotal();
    const float x=r.getX()+12*s,y=r.getY(),inner=r.getWidth()-24*s;
    // 3.6: a taller bar with larger lettering throughout, and it says less.
    const auto label=caps(10.5f*s);
    text(g,"LATENCY",{x,y+5*s,inner,15*s},label,muted);
    if(n.device&&!device){
        text(g,"NO AUDIO DEVICE",{x,y+21*s,inner,26*s},mono(17*s,true),amber);
        text(g,"CLICK FOR AUDIO SETUP",{x,y+21*s,inner,26*s},mono(11*s),muted,juce::Justification::centredRight);
        return;
    }
    const auto setup=(device?n.deviceName.toUpperCase()+dot:juce::String("BUFFER "))+(n.buffer>0?juce::String(n.buffer)+" @ ":juce::String())+(n.rate>0?khz(n.rate).toUpperCase():juce::String());
    text(g,setup,{x+96*s,y+5*s,inner-96*s,15*s},label,muted,juce::Justification::centredRight);
    const auto value=ms(total,n.rate);const auto big=mono(23*s,true);
    text(g,value,{x,y+20*s,92*s,30*s},big,lime);
    text(g,"ms",{x+width(big,value)+3*s,y+30*s,24*s,16*s},mono(12*s),muted);
    // The whole trip as one strip: the device's input, each stage, the
    // device's output. A stage switched off still delays its sound by the
    // same amount, so timing never jumps; it is drawn dimmer, not removed.
    const float bx=r.getX()+108*s,bw=r.getRight()-12*s-bx,by=y+24*s,bh=7*s;
    juce::Path track;track.addRoundedRectangle(bx,by,bw,bh,2*s);
    g.setColour(juce::Colour(0xff10272a));g.fillPath(track);
    {
        juce::Graphics::ScopedSaveState keep(g);g.reduceClipRegion(track);
        struct Part{int samples;juce::Colour colour;};std::vector<Part> parts;
        if(device)parts.push_back({n.input,teal.withAlpha(.8f)});
        for(size_t i=0;i<stageNames.size();++i){
            parts.push_back({n.stages[i],lime.withAlpha(n.stageOn[i]?1.f:.45f)});
            parts.push_back({int(std::lround(pitchShown[i]*.001*n.rate)),amber});   // a shifted voice
        }
        if(device)parts.push_back({n.output,teal.withAlpha(.8f)});
        const float unit=bw/float(std::max(1,total));float px=bx;
        for(const auto& p:parts)if(p.samples>0){
            const float pw=std::max(2.f*s,unit*float(p.samples));
            g.setColour(p.colour);g.fillRect(px,by,pw,bh);px+=pw;
            g.setColour(juce::Colour(0xff030a0b));g.fillRect(px-.7f*s,by,.7f*s,bh);
        }
    }
    const auto small=mono(11.5f*s);const float ly=y+34*s,lh=15*s;float lx=bx;
    if(device){
        const auto item=[&](juce::Colour c,const juce::String& t){
            g.setColour(c);g.fillRoundedRectangle(lx,ly+lh*.5f-3*s,6*s,6*s,1*s);lx+=10*s;
            text(g,t,{lx,ly,width(small,t)+2,lh},small,muted);lx+=width(small,t)+10*s;
        };
        item(teal.withAlpha(.8f),"IN "+ms(n.input,n.rate));item(lime,"CHAIN "+ms(chain,n.rate));item(teal.withAlpha(.8f),"OUT "+ms(n.output,n.rate));
    }else text(g,pitch>0?"PITCH +"+ms(pitch,n.rate)+" ms":juce::String("YOUR DAW COMPENSATES"),{lx,ly,bw,lh},small,muted);
}

void StatusBar::drawLoad(juce::Graphics& g,juce::Rectangle<float> r,float s) const {
    screen(g,r,s);
    const float x=r.getX()+12*s,y=r.getY(),w=r.getWidth()-24*s;
    const auto label=caps(10.5f*s);const auto colour=loadColour(shown);
    text(g,"DSP LOAD",{x,y+5*s,90*s,15*s},label,muted);
    text(g,juce::String(juce::roundToInt(shown*100.f))+"%",{x+width(label,"DSP LOAD")+7*s,y+1*s,56*s,22*s},mono(18*s,true),colour);
    text(g,"PEAK "+juce::String(juce::roundToInt(shownHigh*100.f))+"%",{x,y+5*s,w,15*s},mono(10.5f*s),muted,juce::Justification::centredRight);
    // The last eight seconds, on a scale that grows from 25% as the load does.
    const juce::Rectangle<float> graph(x,y+25*s,w,21*s);
    float top=.25f;while(top<1.f&&peak()>top*.92f)top*=2.f;
    g.setColour(dim.withAlpha(.3f));g.fillRect(graph.getX(),graph.getY(),graph.getWidth(),.7f*s);
    g.setColour(dim.withAlpha(.15f));g.fillRect(graph.getX(),graph.getCentreY(),graph.getWidth(),.7f*s);
    g.setColour(dim.withAlpha(.55f));g.fillRect(graph.getX(),graph.getBottom()-.7f*s,graph.getWidth(),.7f*s);
    const int count=std::min(written,int(history.size()));const float step=graph.getWidth()/float(history.size()-1);
    const auto at=[&](int i){return graph.getRight()-step*float(count-1-i);};
    if(count>1){
        juce::Path line,area;
        for(int i=0;i<count;++i){
            const float v=history[size_t(written-count+i)%history.size()];
            const float px=at(i),py=graph.getBottom()-graph.getHeight()*juce::jmin(1.f,v/top);
            if(i==0){line.startNewSubPath(px,py);area.startNewSubPath(px,graph.getBottom());area.lineTo(px,py);}
            else{line.lineTo(px,py);area.lineTo(px,py);}
        }
        area.lineTo(graph.getRight(),graph.getBottom());area.closeSubPath();
        g.setGradientFill(juce::ColourGradient(colour.withAlpha(.34f),0,graph.getY(),colour.withAlpha(.03f),0,graph.getBottom(),false));g.fillPath(area);
        g.setColour(colour.withAlpha(.95f));g.strokePath(line,juce::PathStrokeType(1.3f*s,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    }
    // Once five dropouts fall within five minutes, each is marked where it
    // happened and they are counted, until they age out or are clicked away.
    if(!dropoutsShown())return;
    for(int i=0;i<count;++i)if(dropped[size_t(written-count+i)%dropped.size()]){g.setColour(red.withAlpha(.85f));g.fillRect(at(i)-.6f*s,graph.getY(),1.2f*s,graph.getHeight());}
    {const int drops=recentDropouts();
        const auto f=mono(10*s,true);const auto t=juce::String(drops)+" DROPOUTS";
        const juce::Rectangle<float> chip(graph.getRight()-width(f,t)-10*s,graph.getY()+1*s,width(f,t)+8*s,16*s);
        g.setColour(juce::Colour(0xff030a0b).withAlpha(.85f));g.fillRoundedRectangle(chip,2*s);
        text(g,t,chip,f,red,juce::Justification::centred);
    }
}

juce::String StatusBar::editionLine() const { return "FREE EDITION"; }

void StatusBar::drawEdition(juce::Graphics& g,juce::Rectangle<float> r,float s) const {
    screen(g,r,s);
    lamp(g,{r.getX()+16*s,r.getCentreY()},s,lime,true);
    const float x=r.getX()+30*s,w=float(project.getX())-8*s-x;
    text(g,editionLine(),{x,r.getY()+6*s,w,20*s},sans(15.5f*s),ink);
    text(g,"v"+now.version+dot+"no account, no activation",{x,r.getY()+28*s,w,16*s},mono(11*s),muted);
}

juce::String StatusBar::tip(int z) const {
    const auto& n=now;int reported=0;for(int v:n.stages)reported+=v;
    const int pitch=pitchSamples(),chain=reported+pitch;
    juce::String stages;
    for(size_t i=0;i<stageNames.size();++i){
        const int voice=int(std::lround(pitchShown[i]*.001*n.rate));
        stages+=juce::String(i?", ":"")+stageNames[i]+" "+ms(n.stages[i]+voice,n.rate)+" ms"+(voice>0?" (pitch "+ms(voice,n.rate)+")":"")+(n.stageOn[i]?"":" (off)");
    }
    const juce::String shifted=pitch>0?"\nThe pitch shifters (Monolith LOW LAT, Spectre DOPPEL) play as hardware does: their voice runs "+ms(pitch,n.rate)+" ms behind, averaged over five seconds as they splice, and no DAW is told, so it is never compensated.":juce::String();
    if(z==0){
        if(!n.device)return "The chain delays its sound by "+ms(chain,n.rate)+" ms. Your DAW lines up playback for the "+juce::String(reported)+" samples it is told about; playing live through your DAW adds its own buffers as well.\n"+stages+"."+shifted;
        if(n.deviceName.isEmpty())return "No audio device is open. Click to choose one in Audio Setup.";
        return "From your guitar to your ears through "+n.deviceName+": input "+ms(n.input,n.rate)+" ms, the pedals "+ms(chain,n.rate)+" ms, output "+ms(n.output,n.rate)+" ms.\n"
              +stages+". A pedal switched off keeps its delay, so the timing never jumps when you switch it."+shifted+"\n"
              +"The "+juce::String(n.buffer)+"-sample buffer is counted on the way in and again on the way out. Click to open Audio Setup and lower it.";
    }
    if(z==1){
        juce::String loads;for(size_t i=0;i<stageNames.size();++i)loads+=juce::String(i?", ":"")+stageNames[i]+" "+juce::String(juce::roundToInt(n.stageLoad[i]*100.f))+"%";
        return "How much of each audio block's time the chain needs, on the one processor core that runs your audio: the number is the average of the last five seconds and PEAK their highest moment, both updated every five seconds; the graph shows the last eight.\n"+loads+".\nDropouts, audio blocks that missed their deadline, show in red once five fall within five minutes; a single one draws nothing. Click to clear them.";
    }
    if(z==2)return "JediPalm is free. It needs no account, no activation and no internet connection. Its source code is published to read and to build for yourself; see the LICENSE that comes with it.";
    return {};
}

void StatusBar::mouseMove(const juce::MouseEvent& e){
    hover=zoneAt(e.position);setTooltip(tip(hover));
    setMouseCursor((hover==0&&now.device&&onAudioSetup)||hover==1?juce::MouseCursor::PointingHandCursor:juce::MouseCursor::NormalCursor);
}
void StatusBar::mouseUp(const juce::MouseEvent& e){
    if(!e.mouseWasClicked())return;
    const int z=zoneAt(e.position);
    if(z==0&&now.device&&onAudioSetup)onAudioSetup();
    if(z==1)clearDropouts();
}
}
