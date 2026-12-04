#include "Editor.h"
#include "../ui/Readable.h"
#include <LifebloodArt.h>
#include <cmath>

namespace {
const juce::Colour lime(0xffc4f477),teal(0xff75dfda),muted(0xff96b3b0),ink(0xffe6efe9),amber(0xffffb347),violet(0xffb9a2ff),sky(0xff9ad9ff);
constexpr std::array<const char*,12> articulationNames{"VELOCITY","OPEN","PM TIGHT","PM MEDIUM","PM OPEN","DEAD","PINCH","HARMONIC","LEGATO","SLIDE","RE-PICK","FRETLESS"};
constexpr std::array<const char*,7> zoneNames{"DEAD","PM TIGHT","PM MED","PM OPEN","SOFT","HARD","PINCH"};
constexpr std::array<int,7> zoneArticulation{guitar::Dead,guitar::MuteTight,guitar::MuteMedium,guitar::MuteOpen,guitar::Open,guitar::Open,guitar::Pinch};
juce::String noteName(int note){return juce::MidiMessage::getMidiNoteName(note,true,true,3);}   // C3 = 60
juce::Font font(float h,bool bold=false){return juce::Font(juce::FontOptions(h,bold?juce::Font::bold:juce::Font::plain));}
float scaleOf(const juce::Component& c){return float(c.getWidth())/968.f;}
// Where fret f sits across the board: real fret spacing, two octaves in the width.
float fretX(int f,juce::Rectangle<float> board){
    const float full=1.f-std::pow(2.f,-24.f/12.f);
    return board.getX()+board.getWidth()*(1.f-std::pow(2.f,-float(f)/12.f))/full;
}
// A bay sunk into the brushed graphite: dark inside, shadowed under its top
// edge, its lower lip catching the light.
void panelBox(juce::Graphics& g,juce::Rectangle<float> r,float s){
    const float radius=8*s;
    g.setColour(juce::Colours::white.withAlpha(.06f));g.fillRoundedRectangle(r.translated(0,1.2f*s),radius);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff0d1a1d),0,r.getY(),juce::Colour(0xff081113),0,r.getBottom(),false));
    g.fillRoundedRectangle(r,radius);
    {juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(r,radius);g.reduceClipRegion(clip);
     g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(.5f),0,r.getY(),juce::Colours::transparentBlack,0,r.getY()+16*s,false));g.fillRect(r.withHeight(16*s));}
    g.setColour(juce::Colours::black.withAlpha(.75f));g.drawRoundedRectangle(r,radius,1.f*s);
    g.setColour(teal.withAlpha(.09f));g.drawRoundedRectangle(r.reduced(1.2f*s),radius-1.2f*s,.8f*s);
}
// A raised tile of dark glass: a soft gloss over its top, a fine bright edge
// along it, a shadow below.
void glassTile(juce::Graphics& g,juce::Rectangle<float> r,float s,bool over){
    const float radius=7*s;
    g.setColour(juce::Colours::black.withAlpha(.5f));g.fillRoundedRectangle(r.translated(0,2.5f*s),radius);
    g.setGradientFill(juce::ColourGradient(juce::Colour(over?0xff18302f:0xff142729),0,r.getY(),juce::Colour(0xff091517),0,r.getBottom(),false));
    g.fillRoundedRectangle(r,radius);
    {juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(r,radius);g.reduceClipRegion(clip);
     juce::ColourGradient gloss(juce::Colours::white.withAlpha(.07f),0,r.getY(),juce::Colours::transparentWhite,0,r.getY()+r.getHeight()*.45f,false);
     g.setGradientFill(gloss);g.fillRect(r);}
    juce::ColourGradient rim(juce::Colours::white.withAlpha(.2f),0,r.getY(),teal.withAlpha(.08f),0,r.getBottom(),false);rim.addColour(.15,teal.withAlpha(.14f));
    g.setGradientFill(rim);g.drawRoundedRectangle(r.reduced(.5f*s),radius,1.f*s);
}
// Deterministic noise for the wood and the pearl: the same on every paint and
// machine, so nothing crawls when a layer is rebuilt.
std::uint32_t mixBits(std::uint32_t n){n*=0x9e3779b1u;n^=n>>15;n*=0x85ebca77u;n^=n>>13;n*=0xc2b2ae35u;n^=n>>16;return n;}
float lattice(int x,int y,std::uint32_t seed){return float(mixBits(std::uint32_t(x)*0x8da6b343u^std::uint32_t(y)*0xd8163841u^seed)&0xffffu)/65535.f;}
float noise2(float x,float y,std::uint32_t seed){
    const float fx=std::floor(x),fy=std::floor(y);const int ix=int(fx),iy=int(fy);
    float tx=x-fx,ty=y-fy;tx=tx*tx*(3-2*tx);ty=ty*ty*(3-2*ty);
    const float a=lattice(ix,iy,seed),b=lattice(ix+1,iy,seed),c=lattice(ix,iy+1,seed),d=lattice(ix+1,iy+1,seed);
    return a+(b-a)*tx+(c-a)*ty+(a-b-c+d)*tx*ty;
}
float fbm(float x,float y,std::uint32_t seed,int octaves){
    float sum=0,amp=.5f,norm=0;
    for(int o=0;o<octaves;++o){sum+=amp*noise2(x,y,seed+std::uint32_t(o)*101u);norm+=amp;x*=2.03f;y*=2.03f;amp*=.5f;}
    return sum/norm;
}
// The fingerboard: ebony with a rosewood warmth, its grain running the neck's
// length in long streaks that wander a little, dark growth lines and open
// pores. Written pixel by pixel at the screen's resolution; `unit` is pixels
// per design pixel, so the grain keeps its size at any window size. Only the
// streaks' profile across the neck is sampled finely; how far they wander
// along it changes slowly, so it is sampled on a coarse grid.
juce::Image woodImage(int width,int height,float unit){
    width=juce::jmax(1,width);height=juce::jmax(1,height);
    juce::Image image(juce::Image::ARGB,width,height,false);
    juce::Image::BitmapData data(image,juce::Image::BitmapData::writeOnly);
    constexpr float margin=24,step=8;
    const int rows=int((float(height)/unit+2*margin)*step)+2;
    std::vector<float> tone(static_cast<size_t>(rows)),line(static_cast<size_t>(rows));
    for(int i=0;i<rows;++i){
        const float y=float(i)/step-margin;
        tone[size_t(i)]=.55f*fbm(y*.055f,.37f,11u,4)+.27f*noise2(y*.38f,1.3f,12u)+.18f*noise2(y*1.5f,2.1f,15u);
        const float phase=y*.23f+1.8f*noise2(y*.035f,.5f,13u),near=std::abs(phase-std::round(phase));
        line[size_t(i)]=juce::jmax(0.f,1.f-near/.08f)*(.3f+.7f*lattice(int(std::round(phase)),7,14u));
    }
    const int gx=16,gy=4,cols=width/gx+2,lines=height/gy+2;
    std::vector<float> warp(static_cast<size_t>(cols*lines)),broad(static_cast<size_t>(cols*lines));
    for(int j=0;j<lines;++j)for(int i=0;i<cols;++i){
        const float X=float(i*gx)/unit,Y=float(j*gy)/unit;
        warp[size_t(j*cols+i)]=7.f*(fbm(X*.0032f,Y*.013f,21u,3)-.5f)+1.4f*(noise2(X*.021f,Y*.05f,22u)-.5f);
        broad[size_t(j*cols+i)]=fbm(X*.003f,Y*.022f,23u,3);
    }
    const float dark[3]{14,9,6},light[3]{104,64,40};
    for(int py=0;py<height;++py){
        const int j=py/gy;const float ty=float(py%gy)/float(gy),Y=float(py)/unit;
        for(int px=0;px<width;++px){
            const int i=px/gx;const float tx=float(px%gx)/float(gx);
            const auto at=[&](const std::vector<float>& v){
                const size_t a=size_t(j*cols+i),b=a+size_t(cols);
                const float top=v[a]+(v[a+1]-v[a])*tx,foot=v[b]+(v[b+1]-v[b])*tx;return top+(foot-top)*ty;};
            const float X=float(px)/unit,yy=Y+at(warp);
            const float pos=juce::jlimit(0.f,float(rows-2),(yy+margin)*step);const int k=int(pos);const float f=pos-float(k);
            const float t=tone[size_t(k)]+(tone[size_t(k)+1]-tone[size_t(k)])*f,l=line[size_t(k)]+(line[size_t(k)+1]-line[size_t(k)])*f;
            float v=juce::jlimit(0.f,1.f,(.55f*t+.45f*at(broad)-.32f)*2.1f);v=v*v*(3-2*v);
            float shade=1.f-.62f*l;
            // Pores: short dark dashes along the grain, one in a few cells.
            const float cw=5.f,ch=1.15f;const int cx=int(std::floor(X/cw)),cy=int(std::floor(yy/ch));
            const auto h=mixBits(std::uint32_t(cx)*0x27d4eb2du^std::uint32_t(cy)*0x165667b1u^0x5bd1e995u);
            if((h&255u)<44u){
                const float centre=(float(cx)+.2f+.6f*float((h>>8)&255u)/255.f)*cw,half=.4f+1.3f*float((h>>16)&255u)/255.f;
                const float dx=std::abs(X-centre)/half,dy=std::abs(yy/ch-float(cy)-.5f)/.26f;
                if(dx<1&&dy<1)shade*=1.f-.55f*(1-dx*dx)*(1-dy*dy);
            }
            shade*=.95f+.1f*float(mixBits(std::uint32_t(px)*7919u+std::uint32_t(py)*104729u)&255u)/255.f;
            const auto channel=[&](int c){return juce::uint8(juce::jlimit(0.f,255.f,(dark[c]+(light[c]-dark[c])*v)*shade));};
            reinterpret_cast<juce::PixelARGB*>(data.getPixelPointer(px,py))->setARGB(255,channel(0),channel(1),channel(2));
        }
    }
    return image;
}
// Mother of pearl set in the wood: a dark seam, the shell's milky white with
// pink, aqua, violet and gold lights moving through it, a faint flame and a
// gloss. Each dot's lights fall differently.
void pearl(juce::Graphics& g,juce::Point<float> c,float r,int seed){
    const auto dot=juce::Rectangle<float>(2*r,2*r).withCentre(c);
    g.setColour(juce::Colour(0xff040201).withAlpha(.85f));g.fillEllipse(dot.expanded(r*.14f));
    juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addEllipse(dot);g.reduceClipRegion(clip);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe9e5da),c.x-r*.5f,c.y-r*.6f,juce::Colour(0xffb3aea2),c.x+r*1.6f,c.y+r*1.6f,true));g.fillRect(dot);
    static constexpr std::array<juce::uint32,4> hues{0xfff1aecb,0xff8fe0d6,0xffbdaef4,0xfff0d9a0};
    const auto h=mixBits(std::uint32_t(seed)*2654435761u+17u);
    for(int i=0;i<4;++i){
        const float a=float((h>>(i*8))&255u)/255.f*juce::MathConstants<float>::twoPi;
        const auto at=c+juce::Point<float>(std::cos(a),std::sin(a))*r*.55f;const juce::Colour hue(hues[size_t(i)]);
        g.setGradientFill(juce::ColourGradient(hue.withAlpha(.7f),at.x,at.y,hue.withAlpha(0.f),at.x+r*1.05f,at.y,true));g.fillRect(dot);
    }
    juce::Path flame;
    for(int i=0;i<2;++i){const float a=float((h>>(3+i*11))&1023u)/1023.f*juce::MathConstants<float>::twoPi;
        flame.addCentredArc(c.x+std::cos(a)*r*1.5f,c.y+std::sin(a)*r*1.5f,r*1.25f,r*1.25f,0,0,juce::MathConstants<float>::twoPi,true);}
    g.setColour(juce::Colours::white.withAlpha(.3f));g.strokePath(flame,juce::PathStrokeType(r*.1f));
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(.5f),c.x-r*.35f,c.y-r*.45f,juce::Colours::transparentWhite,c.x+r*.1f,c.y-r*.45f,true));g.fillRect(dot);
}
// A nickel fret: a rounded crown with a dark edge each side, a bright line of
// studio light along it, hottest where the board's radius faces the light.
void fretWire(juce::Graphics& g,float x,float top,float bottom,float s){
    const auto r=juce::Rectangle<float>(x-1.4f*s,top,2.8f*s,bottom-top);
    juce::ColourGradient crown(juce::Colour(0xff1d2123),r.getX(),0,juce::Colour(0xff15181a),r.getRight(),0,false);
    crown.addColour(.18,juce::Colour(0xff5d666a));crown.addColour(.36,juce::Colour(0xffd9dfe0));crown.addColour(.46,juce::Colour(0xffffffff));
    crown.addColour(.58,juce::Colour(0xff9da6a9));crown.addColour(.82,juce::Colour(0xff3b4346));
    g.setGradientFill(crown);g.fillRoundedRectangle(r,1.5f*s);
    juce::ColourGradient hot(juce::Colours::black.withAlpha(.3f),0,top,juce::Colours::black.withAlpha(.4f),0,bottom,false);
    hot.addColour(.16,juce::Colours::transparentBlack);hot.addColour(.34,juce::Colours::white.withAlpha(.35f));hot.addColour(.55,juce::Colours::transparentBlack);
    g.setGradientFill(hot);g.fillRoundedRectangle(r,1.5f*s);
}
// Cream binding along an edge of the board, rounded over: lit along the top
// of the neck, shaded along its foot, a black purfling line inside it.
void binding(juce::Graphics& g,juce::Rectangle<float> r,bool upper,float s){
    juce::ColourGradient c(juce::Colour(upper?0xfffbf5e4:0xffe9dcbd),0,r.getY(),juce::Colour(upper?0xffd9c9a4:0xff7d6f55),0,r.getBottom(),false);
    c.addColour(upper?.4:.35,juce::Colour(upper?0xfff0e5ca:0xffd7c8a5));
    g.setGradientFill(c);g.fillRect(r);
    g.setColour(juce::Colour(0xff0b0604));g.fillRect(upper?r.withY(r.getBottom()).withHeight(.9f*s):r.withY(r.getY()-.9f*s).withHeight(.9f*s));
}
// A string by its gauge: plain strings bright steel, wound strings warmer
// nickel with the winding's fine diagonal ridges. A cylinder lit from above.
void stringBody(juce::Graphics& g,float x0,float x1,float y,float w,bool wound,float s){
    const auto r=juce::Rectangle<float>(x0,y-w*.5f,x1-x0,w);
    juce::ColourGradient c(juce::Colour(wound?0xff5c5345:0xff737c80),0,r.getY(),juce::Colour(wound?0xff2a251e:0xff353c3f),0,r.getBottom(),false);
    c.addColour(.32,juce::Colour(wound?0xfff6ecd6:0xffffffff));c.addColour(.62,juce::Colour(wound?0xffa89a80:0xffc4cbce));
    g.setGradientFill(c);g.fillRect(r);
    if(!wound)return;
    juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRectangle(r);g.reduceClipRegion(clip);
    juce::Path ridges;const float pitch=juce::jmax(1.25f*s,w*.42f),lean=w*.5f;
    for(float x=x0-lean;x<x1;x+=pitch){ridges.startNewSubPath(x,r.getY());ridges.lineTo(x+lean,r.getBottom());}
    g.setColour(juce::Colours::black.withAlpha(.32f));g.strokePath(ridges,juce::PathStrokeType(pitch*.34f));
    g.setColour(juce::Colours::white.withAlpha(.13f));g.strokePath(ridges,juce::PathStrokeType(pitch*.2f),juce::AffineTransform::translation(pitch*.42f,0));
}
// A fretting finger: a cut stone in a bright steel setting, glowing in the
// articulation's colour, the fret on its face.
void jewel(juce::Graphics& g,juce::Point<float> c,float r,juce::Colour colour,float glow,const juce::String& text,float s){
    g.setGradientFill(juce::ColourGradient(colour.withAlpha(.55f*glow),c.x,c.y,colour.withAlpha(0.f),c.x+r*2.7f,c.y,true));
    g.fillEllipse(juce::Rectangle<float>(r*5.4f,r*5.4f).withCentre(c));
    const auto body=juce::Rectangle<float>(2*r,2*r).withCentre(c);
    g.setColour(juce::Colours::black.withAlpha(.6f));g.fillEllipse(body.expanded(1.7f*s).translated(0,1.6f*s));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff4f8f8),c.x,body.getY()-1.6f*s,juce::Colour(0xff353d40),c.x,body.getBottom()+1.6f*s,false));
    g.fillEllipse(body.expanded(1.6f*s));
    juce::ColourGradient stone(colour.brighter(.9f),c.x-r*.3f,c.y-r*.4f,colour.darker(1.2f),c.x+r*.95f,c.y+r*.95f,true);
    stone.addColour(.5,colour);
    g.setGradientFill(stone);g.fillEllipse(body);
    g.setGradientFill(juce::ColourGradient(colour.brighter(.9f).withAlpha(.75f),c.x,c.y+r*.8f,colour.withAlpha(0.f),c.x,c.y,false));g.fillEllipse(body.reduced(r*.14f));
    const auto gloss=juce::Rectangle<float>(r*1.3f,r*.72f).withCentre({c.x,c.y-r*.5f});
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(.8f),c.x,gloss.getY(),juce::Colours::white.withAlpha(0.f),c.x,gloss.getBottom(),false));g.fillEllipse(gloss);
    g.setColour(juce::Colours::black.withAlpha(.55f));g.drawEllipse(body,.7f*s);
    const bool light=colour.getPerceivedBrightness()<.62f;
    g.setFont(font(r*.98f,true));
    if(light){g.setColour(juce::Colours::black.withAlpha(.6f));g.drawText(text,body.translated(0,1.3f*s),juce::Justification::centred);}
    g.setColour(light?juce::Colour(0xfff4fbf4):juce::Colour(0xff07120c).withAlpha(.92f));
    g.drawText(text,body.translated(0,.5f*s),juce::Justification::centred);
}
// String gauges on screen, highest first: an 8-string set's .010 to .080 drawn
// 1.3 to 4.2 design pixels wide; the top three plain steel, the rest wound.
float gauge(int i){static constexpr std::array<float,8> w{1.3f,1.6f,1.95f,2.4f,2.85f,3.3f,3.75f,4.2f};return w[size_t(juce::jlimit(0,7,i))];}
bool wound(int i){return i>=3;}
float physicalScale(juce::Graphics& g){return juce::jlimit(.5f,4.f,g.getInternalContext().getPhysicalPixelScaleFactor());}
// A key lit from within: the colour rising through smoked steel, and a bar along its foot.
void lightKey(juce::Graphics& g,juce::Rectangle<float> r,juce::Colour c,float s){
    juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(r,4*s);g.reduceClipRegion(clip);
    g.setGradientFill(juce::ColourGradient(c.withAlpha(.1f),0,r.getY(),c.withAlpha(.3f),0,r.getBottom(),false));g.fillRect(r);
    g.setColour(c);g.fillRoundedRectangle(r.getX()+8*s,r.getBottom()-5.5f*s,r.getWidth()-16*s,2.5f*s,1.2f*s);
    g.setColour(c.withAlpha(.35f));g.fillRoundedRectangle(r.getX()+4*s,r.getBottom()-8*s,r.getWidth()-8*s,6*s,3*s);
}
bool held(const GuitarProcessor& p,int key){return key>=0&&key<128&&((p.engine.keysDown[size_t(key>>5)].load()>>(key&31))&1u);}
int keyBaseOf(const GuitarProcessor& p){return int(p.state.getRawParameterValue("keyswitchOctave")->load())*12;}
const guitar::Tuning& tuningOf(const GuitarProcessor& p){return guitar::tuning(int(p.state.getRawParameterValue("tuning")->load()));}
int scaleIndex(const GuitarProcessor& p){return int(p.state.getRawParameterValue("scale")->load());}
int rootOf(const GuitarProcessor& p){return int(p.state.getRawParameterValue("scaleRoot")->load());}
double now(){return juce::Time::getMillisecondCounterHiRes();}
}

juce::Colour GuitarEditor::colourOf(int articulation){
    switch(articulation){
        case guitar::Open: return lime;
        case guitar::MuteOpen: return juce::Colour(0xff8fd18a);
        case guitar::MuteMedium: return juce::Colour(0xff5fb3a6);
        case guitar::MuteTight: return juce::Colour(0xff4593a0);
        case guitar::Dead: return juce::Colour(0xff7d8e90);
        case guitar::Pinch: return amber;
        default: return sky;
    }
}

// The neck: an ebony board in cream binding, a bone nut, nickel frets, pearl
// dots and the tuning's strings by gauge, the board as wide across as a real
// neck with that many. A sounding string swings, blurred, between its fret
// and the bridge, a jewel where the finger is in its articulation's colour; a
// bracket marks where the hand is. With a SCALE, its notes are marked (the
// key's own in lime) and the rest are under smoked glass and cannot be played.
// Click to play exactly that string and fret; drag along a string to slide or
// hammer to the next fret, across to change string. AUDIENCE VIEW turns the
// neck round, as you see a guitarist on stage: the nut on the right, the
// lowest string on top, fret 24 at the left; its lettering still reads.
class GuitarEditor::Fretboard final : public juce::Component {
    // AUDIENCE VIEW: a steel key in the corner by the nut, under the strings'
    // names. It stays down, lit teal, while the neck is turned round, and
    // moves with the nut.
    struct FlipKey final : juce::Button {
        FlipKey():juce::Button("AUDIENCE"){   // the key says AUDIENCE; its tooltip says the rest
            setComponentID("guitar-neck-flip");setToggleable(true);
            setTooltip("AUDIENCE VIEW: the neck turned round, as you see a guitarist on stage. The nut and the open strings on the right, "
                       "the lowest string on top, fret 24 at the left. Click again for the player's own view.");
        }
        bool lit=false;float unit=1;
        void paintButton(juce::Graphics& g,bool over,bool down) override {
            const float s=unit;const auto r=getLocalBounds().toFloat().withTrimmedBottom(2*s);
            jedipalm::steel::cap(g,r,3.5f*s,over,down||lit);
            if(lit){juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(r,3.5f*s);g.reduceClipRegion(clip);
                g.setGradientFill(juce::ColourGradient(teal.withAlpha(.06f),0,r.getY(),teal.withAlpha(.28f),0,r.getBottom(),false));g.fillRect(r);
                g.setColour(teal);g.fillRoundedRectangle(r.getX()+7*s,r.getBottom()-2.4f*s,r.getWidth()-14*s,1.4f*s,.7f*s);}
            jedipalm::steel::legend(g,getButtonText(),r.reduced(4*s,0).withTrimmedBottom(lit?1.5f*s:0.f).toNearestInt(),jedipalm::readable(jedipalm::steel::caps(9.f*s),s));
        }
    };
public:
    explicit Fretboard(GuitarProcessor& p):processor(p){
        setComponentID("guitar-fretboard");
        flip.onClick=[this]{processor.setAudienceView(!flip.lit);hover={-1,-1};placeFlip();repaint();};
        addAndMakeVisible(flip);
    }
    void resized() override {placeFlip();}
    // The wood, frets, strings and the SCALE's marks are drawn once into a
    // layer at the screen's resolution; each frame adds only what moves.
    void paint(juce::Graphics& g) override {
        if(flip.lit!=flipped())placeFlip();   // a session loaded under the open tab turns it too
        const float s=scaleOf(*this);
        const auto& t=tuningOf(processor);
        const auto board=bounds();const auto wood=fingerboard(board);
        refresh(physicalScale(g));
        g.drawImageTransformed(layer,juce::AffineTransform::scale(1.f/layerScale));
        // The open strings' names beside the nut; the one a key forces is lime.
        g.setFont(jedipalm::readable(font(11.f*s,true),s));
        const int forced=processor.engine.forcedString.load();
        for(int i=0;i<t.strings;++i){
            const float y=stringY(i,board);
            g.setColour(i==forced?lime:ink.withAlpha(.85f));
            g.drawText(noteName(t.open[size_t(i)]),onScreen(juce::Rectangle<float>(0,y-8*s,board.getX()-34*s,16*s)),flipped()?juce::Justification::centredLeft:juce::Justification::centredRight);
        }
        // The hand's reach: the index finger's fret and the three above it,
        // washed in teal and framed by corner marks just off the board.
        const float hand=processor.engine.hand.load();
        if(hand>.5f){juce::Graphics::ScopedSaveState keep(g);g.addTransform(mirror());
            const int from=juce::jlimit(1,guitar::maxFret-3,int(std::floor(hand))),to=from+3;
            const float x0=fretX(from-1,board),x1=fretX(to,board);
            const auto reach=juce::Rectangle<float>(x0,wood.getY(),x1-x0,wood.getHeight());
            juce::ColourGradient wash(teal.withAlpha(.08f),0,reach.getY(),teal.withAlpha(.08f),0,reach.getBottom(),false);wash.addColour(.5,teal.withAlpha(.015f));
            g.setGradientFill(wash);g.fillRect(reach);
            juce::Path marks;const float arm=10*s,rise=6*s,top=reach.getY()-4*s,foot=reach.getBottom()+4*s;
            marks.startNewSubPath(x0,top+rise);marks.lineTo(x0,top);marks.lineTo(x0+arm,top);
            marks.startNewSubPath(x1-arm,top);marks.lineTo(x1,top);marks.lineTo(x1,top+rise);
            marks.startNewSubPath(x0,foot-rise);marks.lineTo(x0,foot);marks.lineTo(x0+arm,foot);
            marks.startNewSubPath(x1-arm,foot);marks.lineTo(x1,foot);marks.lineTo(x1,foot-rise);
            g.setColour(teal.withAlpha(.2f));g.strokePath(marks,juce::PathStrokeType(4.f*s,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
            g.setColour(teal.withAlpha(.9f));g.strokePath(marks,juce::PathStrokeType(1.5f*s,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));}
        // What is sounding: a pool of light where the finger is, the string
        // blurred where it swings, then the fingers themselves.
        const double ms=now();
        for(int pass=0;pass<3;++pass)for(int i=0;i<t.strings;++i){
            const auto& v=processor.engine.view[size_t(i)];const int note=v.note.load();
            if(note<0)continue;
            const int f=juce::jlimit(0,guitar::maxFret,note-t.open[size_t(i)]);
            const int articulation=v.articulation.load();const auto colour=colourOf(articulation);
            const float level=juce::jlimit(0.f,1.f,v.level.load());
            const auto c=spot(i,f,board);
            if(pass==0){g.setGradientFill(juce::ColourGradient(colour.withAlpha(.38f*(.35f+.65f*level)),c.x,c.y,colour.withAlpha(0.f),c.x+34*s,c.y,true));
                g.fillEllipse(juce::Rectangle<float>(68*s,68*s).withCentre(c));}
            else if(pass==1){juce::Graphics::ScopedSaveState keep(g);g.addTransform(mirror());vibrate(g,i,f,level,colour,articulation,ms);}
            else jewel(g,c,9.5f*s,colour,juce::jlimit(.3f,1.f,level*1.6f+.3f),juce::String(f),s);
        }
        // Where the mouse would play: a ring, and the note on a glass tag.
        if(hover.x>=0&&hover.x<t.strings){
            const auto c=spot(hover.x,hover.y,board);
            g.setColour(ink.withAlpha(.12f));g.fillEllipse(juce::Rectangle<float>(22*s,22*s).withCentre(c));
            g.setColour(ink.withAlpha(.8f));g.drawEllipse(juce::Rectangle<float>(20*s,20*s).withCentre(c),1.2f*s);
            const auto tag=juce::Rectangle<float>(44*s,16*s).withCentre(c.translated(0,-22*s));
            g.setColour(juce::Colours::black.withAlpha(.5f));g.fillRoundedRectangle(tag.translated(0,1.5f*s),4*s);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xf0182a2d),0,tag.getY(),juce::Colour(0xf0060d0f),0,tag.getBottom(),false));g.fillRoundedRectangle(tag,4*s);
            g.setColour(ink.withAlpha(.3f));g.drawRoundedRectangle(tag,4*s,.8f*s);
            g.setFont(jedipalm::readable(font(10.f*s,true),s));g.setColour(ink);
            g.drawText(noteName(t.open[size_t(hover.x)]+hover.y),tag,juce::Justification::centred);
        }
    }
    void mouseMove(const juce::MouseEvent& e) override {const auto h=at(e.position);if(h!=hover){hover=h;repaint();}}
    void mouseExit(const juce::MouseEvent&) override {hover={-1,-1};repaint();}
    void mouseDown(const juce::MouseEvent& e) override {
        const auto p=at(e.position);if(p.x<0)return;
        // Shift is a pinch harmonic, option a palm mute: velocities in their zones.
        velocity=e.mods.isShiftDown()?127:e.mods.isAltDown()?40:100;
        play(p);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        const auto p=at(e.position);hover=p;
        if(p.x<0||p==playing)return;
        // Along a string, the next note overlaps this one: a hammer, pull or slide.
        play(p);
    }
    void mouseUp(const juce::MouseEvent&) override {stop();repaint();}
private:
    GuitarProcessor& processor;
    juce::Point<int> hover{-1,-1},playing{-1,-1};int key=-1,force=-1,velocity=100;
    FlipKey flip;
    bool flipped() const {return processor.audienceView();}
    // The neck is laid out as the player sees it. Turned round for the
    // audience it is mirrored left to right with its strings in the other
    // order, the light still falling from above; lettering is placed by
    // onScreen() and drawn upright.
    juce::AffineTransform mirror() const {return flipped()?juce::AffineTransform(-1.f,0,float(getWidth()),0,1.f,0):juce::AffineTransform();}
    float onScreen(float x) const {return flipped()?float(getWidth())-x:x;}
    juce::Rectangle<float> onScreen(juce::Rectangle<float> r) const {return flipped()?r.withX(float(getWidth())-r.getRight()):r;}
    // The board an eight-string fills, the nut end left: room beside the nut
    // for the open strings' names, below the board for the fret numbers.
    juce::Rectangle<float> fullBoard() const {const float s=scaleOf(*this);return getLocalBounds().toFloat().withTrimmedLeft(84*s).withTrimmedRight(14*s).withTrimmedTop(16*s).withTrimmedBottom(28*s);}
    // The board for the tuning's strings, as wide across as a real neck with
    // that many (a seven-string's 90% of an eight's, a six's 80%), centred
    // where the eight's is: every string a little wider apart on fewer.
    juce::Rectangle<float> bounds() const {
        const auto full=fullBoard();const int n=strings();
        return full.withSizeKeepingCentre(full.getWidth(),full.getHeight()*(n>=8?1.f:n==7?.9f:.8f));}
    int strings() const {return juce::jlimit(1,guitar::maxStrings,tuningOf(processor).strings);}
    float lane(juce::Rectangle<float> board) const {return board.getHeight()/float(strings());}
    // String 1 on top as the player looks down at it; the lowest on top turned round.
    float stringY(int i,juce::Rectangle<float> board) const {const int row=flipped()?strings()-1-i:i;return board.getY()+lane(board)*(float(row)+.5f);}
    juce::Point<float> centre(int string,int f,juce::Rectangle<float> board) const {
        const float s=scaleOf(*this);
        return {f==0?board.getX()-18*s:(fretX(f-1,board)+fretX(f,board))*.5f,stringY(string,board)};
    }
    juce::Point<float> spot(int string,int f,juce::Rectangle<float> board) const {const auto c=centre(string,f,board);return {onScreen(c.x),c.y};}
    // AUDIENCE VIEW's key: under the open strings' names, below the neck and
    // short of the nut, so it never meets the hand's bracket; with the nut,
    // it changes sides.
    void placeFlip(){
        const float s=scaleOf(*this);
        flip.lit=flipped();flip.unit=s;flip.setToggleState(flip.lit,juce::dontSendNotification);
        flip.setBounds(onScreen(juce::Rectangle<float>(4*s,float(getHeight())-19*s,76*s,18*s)).toNearestInt());
        flip.repaint();
    }
    // The painted layer and what it was painted for; the wood on its own, as
    // only a new size needs it again.
    juce::Image layer,woodTexture;float layerScale=1;
    std::array<int,7> layerKey{};
    // The fingerboard's wood: the board, a little above and below the outer
    // strings for the binding, and just past the last fret.
    juce::Rectangle<float> fingerboard(juce::Rectangle<float> board) const {
        const float s=scaleOf(*this);return {board.getX(),board.getY()-7*s,board.getWidth()+5*s,board.getHeight()+14*s};}
    void refresh(float ps){
        const std::array<int,7> wanted{getWidth(),getHeight(),juce::roundToInt(ps*100),int(processor.state.getRawParameterValue("tuning")->load()),scaleIndex(processor),rootOf(processor),flipped()?1:0};
        if(layer.isValid()&&wanted==layerKey)return;
        layerKey=wanted;layerScale=ps;
        layer=juce::Image(juce::Image::ARGB,juce::jmax(1,juce::roundToInt(float(getWidth())*ps)),juce::jmax(1,juce::roundToInt(float(getHeight())*ps)),true);
        {juce::Graphics g(layer);
         const auto wood=paintWood(g,ps);
         {juce::Graphics::ScopedSaveState keep(g);g.reduceClipRegion(wood);g.addTransform(mirror().scaled(ps));lightWood(g);}
         g.addTransform(mirror().scaled(ps));paintNeck(g);}
        fadeEnds(ps);
        {juce::Graphics g(layer);g.addTransform(juce::AffineTransform::scale(ps));paintMarks(g);}
    }
    // The wood, on past the nut onto the headstock's face.
    juce::Rectangle<float> woodArea(juce::Rectangle<float> board) const {
        const float s=scaleOf(*this);return fingerboard(board).withLeft(board.getX()-36*s);}
    // Made once for each size, as an eight-string's (a narrower neck shows
    // the middle of it), and laid pixel for pixel into the layer before it is
    // scaled: the pixels it covers, for the light that falls on it.
    juce::Rectangle<int> paintWood(juce::Graphics& g,float ps){
        const auto pixels=[ps](juce::Rectangle<float> r){
            const int x=juce::roundToInt(r.getX()*ps),y=juce::roundToInt(r.getY()*ps);
            return juce::Rectangle<int>(x,y,juce::roundToInt(r.getRight()*ps)-x,juce::roundToInt(r.getBottom()*ps)-y);};
        const auto full=pixels(onScreen(woodArea(fullBoard()))),area=pixels(onScreen(woodArea(bounds())));
        if(woodTexture.getWidth()!=full.getWidth()||woodTexture.getHeight()!=full.getHeight())woodTexture=woodImage(full.getWidth(),full.getHeight(),scaleOf(*this)*ps);
        juce::Graphics::ScopedSaveState keep(g);g.reduceClipRegion(area);
        g.drawImageAt(woodTexture,full.getX(),full.getY());
        return area;
    }
    void lightWood(juce::Graphics& g) const {
        const float s=scaleOf(*this);const auto board=bounds();const auto wood=fingerboard(board);
        // The headstock's face is under a darker coat.
        g.setColour(juce::Colours::black.withAlpha(.45f));g.fillRect(woodArea(board).withRight(board.getX()-8*s));
        g.reduceClipRegion(wood.getSmallestIntegerContainer());
        // The board's radius: light across its crown, falling away to both edges.
        juce::ColourGradient radius(juce::Colours::black.withAlpha(.42f),0,wood.getY(),juce::Colours::black.withAlpha(.5f),0,wood.getBottom(),false);
        radius.addColour(.1,juce::Colours::black.withAlpha(.16f));radius.addColour(.3,juce::Colours::white.withAlpha(.04f));
        radius.addColour(.5,juce::Colours::transparentBlack);radius.addColour(.86,juce::Colours::black.withAlpha(.18f));
        g.setGradientFill(radius);g.fillRect(wood);
        // Studio light: a broad soft pool up the neck, and both ends in shadow.
        juce::FillType pool(juce::ColourGradient(juce::Colours::white.withAlpha(.075f),wood.getX()+wood.getWidth()*.36f,wood.getY()+wood.getHeight()*.32f,
                                                 juce::Colours::transparentWhite,wood.getX()+wood.getWidth()*.8f,wood.getY()+wood.getHeight()*.32f,true));
        pool.transform=juce::AffineTransform::scale(1.f,.42f,wood.getX()+wood.getWidth()*.36f,wood.getY()+wood.getHeight()*.32f);
        g.setFillType(pool);g.fillRect(wood);
        juce::ColourGradient ends(juce::Colours::black.withAlpha(.35f),wood.getX(),0,juce::Colours::black.withAlpha(.4f),wood.getRight(),0,false);
        ends.addColour(.07,juce::Colours::transparentBlack);ends.addColour(.82,juce::Colours::transparentBlack);
        g.setGradientFill(ends);g.fillRect(wood);
    }
    void paintNeck(juce::Graphics& g){
        const float s=scaleOf(*this);const auto& t=tuningOf(processor);
        const int scale=scaleIndex(processor),root=rootOf(processor);
        const auto board=bounds();const auto wood=fingerboard(board);
        const float nut=board.getX()-8*s,headstock=board.getX()-36*s,bind=3.2f*s,cell=lane(board);
        // The neck's shadow on the bay: deep under its foot, slight over its
        // top and off its end.
        {const auto shade=[&](juce::Rectangle<float> r,float alpha,bool down){
             g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(alpha),0,down?r.getY():r.getBottom(),juce::Colours::transparentBlack,0,down?r.getBottom():r.getY(),false));g.fillRect(r);};
         shade(juce::Rectangle<float>(nut,wood.getBottom(),wood.getRight()-nut,14*s),.62f,true);
         shade(juce::Rectangle<float>(nut,wood.getY()-5*s,wood.getRight()-nut,5*s),.35f,false);
         g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(.45f),wood.getRight(),0,juce::Colours::transparentBlack,wood.getRight()+8*s,0,false));
         g.fillRect(juce::Rectangle<float>(wood.getRight(),wood.getY(),8*s,wood.getHeight()+8*s));}
        // Pearl dots down the middle of the board; two at the octaves, a
        // string or two either side of it, between strings as on a real neck.
        const auto mid=[&](int f){return (fretX(f-1,board)+fretX(f,board))*.5f;};
        for(int f:{3,5,7,9,15,17,19,21})pearl(g,{mid(f),board.getCentreY()},6.f*s,f);
        for(int f:{12,24})for(int k=0;k<2;++k)pearl(g,{mid(f),board.getCentreY()+(k?.5f:-.5f)*float(strings()-4)*cell},6.f*s,f*7+k);
        // SCALE: what is out of it is under smoked glass, a pane over each run
        // of strings at a fret.
        if(scale>0)for(int f=1;f<=guitar::maxFret;++f){
            const float x0=fretX(f-1,board)+2.4f*s,x1=fretX(f,board)-1.6f*s;
            for(int i=0;i<t.strings;){
                if(guitar::inScale(t.open[size_t(i)]+f,root,scale)){++i;continue;}
                int j=i;while(j+1<t.strings&&!guitar::inScale(t.open[size_t(j+1)]+f,root,scale))++j;
                const float y0=std::min(stringY(i,board),stringY(j,board)),y1=std::max(stringY(i,board),stringY(j,board));
                const auto r=juce::Rectangle<float>(x0,y0-cell*.5f+2.5f*s,x1-x0,y1-y0+cell-5*s);
                g.setGradientFill(juce::ColourGradient(juce::Colour(0xff010202).withAlpha(.7f),0,r.getY(),juce::Colour(0xff010202).withAlpha(.6f),0,r.getBottom(),false));
                g.fillRoundedRectangle(r,3.5f*s);
                g.setColour(juce::Colours::white.withAlpha(.045f));g.drawRoundedRectangle(r.reduced(.5f*s),3.5f*s,.8f*s);
                i=j+1;
            }
        }
        // The frets, each throwing its shadow toward the bridge, away from the light.
        const float top=wood.getY()+bind*.5f,foot=wood.getBottom()-bind*.5f;
        for(int f=1;f<=guitar::maxFret;++f){
            const float x=fretX(f,board);
            g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(.6f),x+1.2f*s,0,juce::Colours::transparentBlack,x+7*s,0,false));
            g.fillRect(juce::Rectangle<float>(x+1.2f*s,top,5.8f*s,foot-top));
            g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(.3f),x-1.3f*s,0,juce::Colours::transparentBlack,x-3.8f*s,0,false));
            g.fillRect(juce::Rectangle<float>(x-3.8f*s,top,2.5f*s,foot-top));
            fretWire(g,x,top,foot,s);
        }
        // Binding along both edges and round the board's end.
        binding(g,wood.withHeight(bind),true,s);
        binding(g,wood.withTrimmedTop(wood.getHeight()-bind),false,s);
        // Side dots in the binding on the bass side, the edge a guitarist
        // looks down at: the foot as the player sees it, the top turned round.
        {const float y=flipped()?wood.getY()+bind*.5f:wood.getBottom()-bind*.5f;
         const auto side=[&](float x){g.setColour(juce::Colour(0xff15100b));g.fillEllipse(juce::Rectangle<float>(2.2f*s,2.2f*s).withCentre({x,y}));};
         for(int f:{3,5,7,9,15,17,19,21})side(mid(f));
         for(int f:{12,24})for(float dx:{-2.2f,2.2f})side(mid(f)+dx*s);}
        {const auto end=wood.withTrimmedLeft(wood.getWidth()-2.6f*s).reduced(0,bind);
         g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe9dcbd),end.getX(),0,juce::Colour(0xff8a7b5f),end.getRight(),0,false));g.fillRect(end);
         g.setColour(juce::Colour(0xff0b0604));g.fillRect(end.withX(end.getX()-.9f*s).withWidth(.9f*s));}
        // The bone nut, its shadow on the board, a slot for each string.
        const auto bone=juce::Rectangle<float>(nut,wood.getY()-1.5f*s,board.getX()-nut+.5f*s,wood.getHeight()+3*s);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(.6f),board.getX(),0,juce::Colours::transparentBlack,board.getX()+8*s,0,false));
        g.fillRect(juce::Rectangle<float>(board.getX(),wood.getY(),8*s,wood.getHeight()));
        {juce::ColourGradient c(juce::Colour(0xffb9ae94),bone.getX(),0,juce::Colour(0xff8d826a),bone.getRight(),0,false);
         c.addColour(.28,juce::Colour(0xfff7f1e2));c.addColour(.62,juce::Colour(0xffe2d8c1));
         g.setGradientFill(c);g.fillRoundedRectangle(bone,1.6f*s);
         juce::ColourGradient shade(juce::Colours::white.withAlpha(.25f),0,bone.getY(),juce::Colours::black.withAlpha(.35f),0,bone.getBottom(),false);
         shade.addColour(.15,juce::Colours::transparentWhite);shade.addColour(.8,juce::Colours::transparentBlack);
         g.setGradientFill(shade);g.fillRoundedRectangle(bone,1.6f*s);
         for(int i=0;i<90;++i){const auto n=mixBits(std::uint32_t(i)*977u+5u);
             g.setColour(juce::Colour(0xff6b5c44).withAlpha(.12f+.1f*float(n&7u)/7.f));
             g.fillRect(bone.getX()+bone.getWidth()*float((n>>4)&255u)/255.f,bone.getY()+bone.getHeight()*float((n>>12)&1023u)/1023.f,.7f*s,(.6f+float((n>>22)&3u)*.5f)*s);}
         g.setColour(juce::Colours::black.withAlpha(.5f));g.drawRoundedRectangle(bone,1.6f*s,.7f*s);}
        for(int i=0;i<t.strings;++i){const float y=stringY(i,board),wd=gauge(i)*s;
            g.setColour(juce::Colour(0xff3d3325).withAlpha(.8f));g.fillRoundedRectangle(juce::Rectangle<float>(bone.getX()+.8f*s,y-wd*.5f-.7f*s,bone.getWidth()-1.6f*s,wd+1.4f*s),.8f*s);}
        // The strings, by gauge, each with its soft shadow on the board below.
        const float from=headstock,to=float(getWidth());
        for(int i=0;i<t.strings;++i){
            const float y=stringY(i,board),wd=gauge(i)*s;
            juce::ColourGradient shadow(juce::Colours::transparentBlack,0,y,juce::Colours::transparentBlack,0,y+wd+6*s,false);
            shadow.addColour(.42,juce::Colours::black.withAlpha(.6f));
            g.setGradientFill(shadow);g.fillRect(juce::Rectangle<float>(from,y,to-from,wd+6*s));
            stringBody(g,from,to,y,wd,wound(i),s);
        }
    }
    // The headstock and the strings past the board's end fade into the bay.
    void fadeEnds(float ps){
        const float s=scaleOf(*this);const auto board=bounds();
        juce::Image::BitmapData data(layer,juce::Image::BitmapData::readWrite);
        const auto fade=[&](float clear,float solid){
            const int a=juce::jlimit(0,data.width,int(std::floor(std::min(clear,solid)*ps))),b=juce::jlimit(0,data.width,int(std::ceil(std::max(clear,solid)*ps)));
            for(int x=a;x<b;++x){
                float k=juce::jlimit(0.f,1.f,((float(x)+.5f)/ps-clear)/(solid-clear));k=k*k*(3-2*k);
                for(int y=0;y<data.height;++y)reinterpret_cast<juce::PixelARGB*>(data.getPixelPointer(x,y))->multiplyAlpha(k);
            }
        };
        fade(onScreen(board.getX()-36*s),onScreen(board.getX()-15*s));
        fade(onScreen(float(getWidth())),onScreen(fingerboard(board).getRight()+1*s));
    }
    // The SCALE's notes (the key's own in a lime ring), the strings' numbers
    // and the fret numbers along the foot, all upright in either view.
    void paintMarks(juce::Graphics& g){
        const float s=scaleOf(*this);const auto& t=tuningOf(processor);
        const int scale=scaleIndex(processor),root=rootOf(processor);
        const auto board=bounds();
        if(scale>0)for(int i=0;i<t.strings;++i)for(int f=0;f<=guitar::maxFret;++f){
            const int pitch=t.open[size_t(i)]+f;if(!guitar::inScale(pitch,root,scale))continue;
            const auto c=spot(i,f,board);
            if(guitar::pitchClassAbove(pitch,root)==0){
                g.setColour(lime.withAlpha(.16f));g.drawEllipse(juce::Rectangle<float>(15*s,15*s).withCentre(c),3.5f*s);
                g.setColour(juce::Colours::black.withAlpha(.5f));g.drawEllipse(juce::Rectangle<float>(13*s,13*s).withCentre(c.translated(0,.8f*s)),1.6f*s);
                g.setColour(lime.withAlpha(.1f));g.fillEllipse(juce::Rectangle<float>(12*s,12*s).withCentre(c));
                g.setColour(lime);g.drawEllipse(juce::Rectangle<float>(13*s,13*s).withCentre(c),1.6f*s);
            } else {
                g.setGradientFill(juce::ColourGradient(teal.withAlpha(.32f),c.x,c.y,teal.withAlpha(0.f),c.x+6.5f*s,c.y,true));g.fillEllipse(juce::Rectangle<float>(13*s,13*s).withCentre(c));
                g.setColour(juce::Colours::black.withAlpha(.55f));g.fillEllipse(juce::Rectangle<float>(6.4f*s,6.4f*s).withCentre(c.translated(0,.7f*s)));
                g.setGradientFill(juce::ColourGradient(teal.brighter(.7f),c.x-1*s,c.y-1.2f*s,teal.darker(.5f),c.x+2.6f*s,c.y+2.6f*s,true));g.fillEllipse(juce::Rectangle<float>(5.4f*s,5.4f*s).withCentre(c));
            }
        }
        g.setFont(jedipalm::readable(font(9.f*s,true),s));g.setColour(muted.withAlpha(.45f));
        for(int i=0;i<t.strings;++i)
            g.drawText(juce::String(i+1),onScreen(juce::Rectangle<float>(4*s,stringY(i,board)-7*s,18*s,14*s)),flipped()?juce::Justification::centredRight:juce::Justification::centredLeft);
        for(int f:{3,5,7,9,12,15,17,19,21,24}){const float x=onScreen((fretX(f-1,board)+fretX(f,board))*.5f);const bool octave=f%12==0;
            g.setFont(jedipalm::readable(font(10.f*s,octave),s));g.setColour(octave?ink.withAlpha(.8f):muted.withAlpha(.65f));
            g.drawText(juce::String(f),juce::Rectangle<float>(x-12*s,board.getBottom()+12*s,24*s,14*s),juce::Justification::centred);}
    }
    // A sounding string swings between the fret it is stopped at and the
    // bridge (off the screen, a scale length from the nut): a translucent
    // lens, as a camera sees a string ring, as wide as it is loud, its edges
    // a little brighter and a ghost of the string moving inside it. Drawn as
    // the player sees it, so turned round it runs off to the left.
    void vibrate(juce::Graphics& g,int i,int f,float level,juce::Colour colour,int articulation,double ms) const {
        if(level<.004f)return;
        const float s=scaleOf(*this);const auto board=bounds();
        const float y=stringY(i,board),x0=f==0?board.getX():fretX(f,board);
        const float bridge=board.getX()+board.getWidth()/(1.f-std::pow(2.f,-2.f)),end=float(getWidth()),length=bridge-x0;
        // A muted string barely swings; a lower one swings wider.
        static constexpr std::array<float,7> swing{1.f,.7f,.5f,.36f,.22f,.9f,.6f};
        const float amp=lane(board)*.27f*std::sqrt(level)*swing[size_t(juce::jlimit(0,6,articulation))]*(.7f+.3f*float(i)/float(juce::jmax(1,strings()-1)));
        const float phase=float(std::fmod(ms*.001*(9.0+1.3*double(i)),1.0))*juce::MathConstants<float>::twoPi;
        juce::Path lens,edges,ghost;
        const int n=juce::jmax(24,int((end-x0)/(4*s)));
        std::vector<float> spread(size_t(n+1));
        for(int k=0;k<=n;++k){
            const float x=x0+(end-x0)*float(k)/float(n),u=(x-x0)/length;
            const float a=amp*std::sin(juce::MathConstants<float>::pi*u),a2=amp*.16f*std::sin(juce::MathConstants<float>::twoPi*u);
            spread[size_t(k)]=a;
            const juce::Point<float> at{x,y+a*.82f*std::cos(phase)+a2*std::cos(2*phase+1.f)};
            if(k==0){ghost.startNewSubPath(at);lens.startNewSubPath(x,y-a);edges.startNewSubPath(x,y-a);}else{ghost.lineTo(at);lens.lineTo(x,y-a);edges.lineTo(x,y-a);}
        }
        for(int k=n;k>=0;--k)lens.lineTo(x0+(end-x0)*float(k)/float(n),y+spread[size_t(k)]);
        lens.closeSubPath();
        for(int k=0;k<=n;++k){const float x=x0+(end-x0)*float(k)/float(n);if(k==0)edges.startNewSubPath(x,y+spread[0]);else edges.lineTo(x,y+spread[size_t(k)]);}
        // Each layer fades out over the last stretch before the window's edge.
        const auto along=[&](juce::Colour c){juce::ColourGradient grad(c,x0,0,c.withAlpha(0.f),end,0,false);grad.addColour(.92,c);return grad;};
        const float k=.45f+.55f*level;
        const auto haze=colour.interpolatedWith(juce::Colours::white,.15f);
        g.setGradientFill(along(colour.withAlpha(.09f*k)));g.strokePath(lens,juce::PathStrokeType(8.f*s,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        g.setGradientFill(along(haze.withAlpha(.2f*k)));g.fillPath(lens);
        g.setGradientFill(along(haze.brighter(.4f).withAlpha(.34f*k)));g.strokePath(edges,juce::PathStrokeType(.8f*s));
        g.setGradientFill(along((wound(i)?juce::Colour(0xfff4ead2):juce::Colour(0xffffffff)).interpolatedWith(colour,.3f).withAlpha(.6f*k)));
        g.strokePath(ghost,juce::PathStrokeType(juce::jmax(.8f,gauge(i)*.6f)*s));
    }
    // The string and fret under a point, or {-1,-1} (off the strings, or out of the SCALE).
    juce::Point<int> at(juce::Point<float> p) const {
        const float s=scaleOf(*this);const auto& t=tuningOf(processor);const auto board=bounds();
        p.x=onScreen(p.x);   // as the player sees the neck, where it is laid out
        if(p.y<board.getY()-8*s||p.y>board.getBottom()+8*s||p.x<board.getX()-40*s)return {-1,-1};
        int string=0;float best=1e9f;for(int i=0;i<t.strings;++i){const float d=std::abs(p.y-stringY(i,board));if(d<best){best=d;string=i;}}
        int fret=0;if(p.x>board.getX())for(int f=1;f<=guitar::maxFret;++f)if(p.x<=fretX(f,board)){fret=f;break;}
        if(p.x>fretX(guitar::maxFret,board))return {-1,-1};
        if(!guitar::inScale(t.open[size_t(string)]+fret,rootOf(processor),scaleIndex(processor)))return {-1,-1};
        return {string,fret};
    }
    // Exactly where the mouse is: the string's force key, held, then the note's
    // key in the current map. A DAW recording the clicks records both.
    void play(juce::Point<int> p){
        const auto s=processor.settings();
        const auto& t=guitar::tuning(s.tuning);
        if(p.x>=t.strings)return;
        const int nextForce=s.keyBase+guitar::keys::forceString+guitar::maxStrings-1-p.x;
        const int nextKey=guitar::keyOfPitch(t.open[size_t(p.x)]+p.y,s);
        if(nextKey<0||nextKey>127)return;
        const double time=now();
        const int oldKey=key,oldForce=force;
        if(nextForce!=oldForce)processor.press(juce::MidiMessage::noteOn(1,nextForce,juce::uint8(100)),time);
        processor.press(juce::MidiMessage::noteOn(1,nextKey,juce::uint8(velocity)),time);
        if(oldKey>=0&&oldKey!=nextKey)processor.press(juce::MidiMessage::noteOff(1,oldKey),time);
        if(oldForce>=0&&oldForce!=nextForce)processor.press(juce::MidiMessage::noteOff(1,oldForce),time);
        key=nextKey;force=nextForce;playing=p;
    }
    void stop(){
        const double time=now();
        if(key>=0)processor.press(juce::MidiMessage::noteOff(1,key),time);
        if(force>=0)processor.press(juce::MidiMessage::noteOff(1,force),time);
        key=force=-1;playing={-1,-1};
    }
};

// A row of twelve steel keys, each sending a MIDI key as the keyboard would.
// `latch` keys stay down when clicked and come up on the next click, so one
// mouse can hold a technique while it plays the neck. Clicked while nothing
// rings, a key plays itself on the last note played (demo), so every key on
// the screen is heard at once and not only on the next note.
class KeyRow : public juce::Component {
public:
    struct Key { const char* name; int key; bool latch; juce::Colour colour; };
    explicit KeyRow(GuitarProcessor& p):processor(p){}
    std::function<int()> lastNote;        // the last key played on the neck or the keyboard
    std::function<int(int)> above;        // the next key up from a key that the tuning and SCALE can play
    void paint(juce::Graphics& g) override {
        const float s=scaleOf(*this);
        for(int i=0;i<12;++i){
            const auto k=keyAt(i);const auto r=rect(i);
            jedipalm::steel::cap(g,r,4.f*s,hover==i,down==i||latched[size_t(i)]);
            if(lit(i))lightKey(g,r,k.colour,s);
            jedipalm::steel::legend(g,k.name,r.toNearestInt().withTrimmedBottom(juce::roundToInt(5*s)),jedipalm::readable(jedipalm::steel::caps(10.5f*s),s));
            g.setColour(muted.withAlpha(.7f));g.setFont(jedipalm::readable(font(9.5f*s),s));
            if(k.key>=0)g.drawText(noteName(k.key),r.withY(r.getBottom()+2*s).withHeight(13*s),juce::Justification::centred);
        }
    }
    void mouseMove(const juce::MouseEvent& e) override {const int h=index(e.position);if(h!=hover){hover=h;repaint();}}
    void mouseExit(const juce::MouseEvent&) override {hover=-1;repaint();}
    void mouseDown(const juce::MouseEvent& e) override {
        const int i=index(e.position);if(i<0)return;
        const auto k=keyAt(i);if(k.key<0)return;
        const bool on=!k.latch||!latched[size_t(i)];
        // The key's own press waits for a demo's note when it acts on one.
        const double lead=on&&quiet()?demo(i,note()):0;
        if(k.latch){
            latched[size_t(i)]=!latched[size_t(i)];
            send(latched[size_t(i)]?juce::MidiMessage::noteOn(1,k.key,juce::uint8(100)):juce::MidiMessage::noteOff(1,k.key),lead);
            if(latched[size_t(i)])latchedNow(i);
        } else {down=i;sent=k.key;sentAt=now()+lead;send(juce::MidiMessage::noteOn(1,k.key,juce::uint8(velocityFor(i))),lead);}
        clicked(i);repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {
        if(down>=0&&sent>=0)send(juce::MidiMessage::noteOff(1,sent),std::max(0.,sentAt+90-now()));
        down=-1;sent=-1;repaint();
    }
    // Sends what is due (the editor's timer).
    virtual void tick(){
        const double t=now();
        for(auto it=queue.begin();it!=queue.end();){if(it->first<=t){processor.press(it->second,t);it=queue.erase(it);}else ++it;}
    }
    // Lets go of anything latched or waiting (the editor closing).
    void release(){
        for(auto& [t,m]:queue)if(m.isNoteOff())processor.press(m,now());
        queue.clear();
        for(int i=0;i<12;++i)if(latched[size_t(i)]){latched[size_t(i)]=false;processor.press(juce::MidiMessage::noteOff(1,keyAt(i).key),now());}
    }
protected:
    GuitarProcessor& processor;
    std::array<bool,12> latched{};
    void unlatch(int i){if(latched[size_t(i)]){latched[size_t(i)]=false;processor.press(juce::MidiMessage::noteOff(1,keyAt(i).key),now());repaint();}}
    virtual void latchedNow(int){}
    virtual void clicked(int){}
    // Plays key i's demo on `note` and returns how long its own press waits (ms).
    virtual double demo(int,int){return 0;}
    virtual Key keyAt(int i) const=0;
    virtual bool lit(int i) const {return held(processor,keyAt(i).key);}
    virtual int velocityFor(int) const {return 100;}
    // `ms` from now, in order with everything else sent.
    void send(const juce::MidiMessage& m,double ms){
        if(ms<=0&&queue.empty()){processor.press(m,now());return;}
        queue.push_back({now()+std::max(0.,ms),m});
        std::stable_sort(queue.begin(),queue.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    }
    void play(int key,double at,double length,int velocity=100){
        if(key<0||key>127)return;
        send(juce::MidiMessage::noteOn(1,key,juce::uint8(velocity)),at);send(juce::MidiMessage::noteOff(1,key),at+length);
    }
    int note() const {
        const int k=lastNote?lastNote():-1;
        return k>=0?k:guitar::keyOfPitch(57,processor.settings());
    }
    // Nothing rings and no note is held: a click may play.
    bool quiet() const {
        if(!queue.empty())return false;
        for(const auto& v:processor.engine.view)if(v.level.load()>.02f)return false;
        return true;
    }
private:
    int hover=-1,down=-1,sent=-1;double sentAt=0;
    std::vector<std::pair<double,juce::MidiMessage>> queue;
    juce::Rectangle<float> rect(int i) const {const float s=scaleOf(*this),w=(968.f-11.f*6.f)/12.f;return {float(i)*(w+6.f)*s,0,w*s,38*s};}
    int index(juce::Point<float> p) const {for(int i=0;i<12;++i)if(rect(i).contains(p))return i;return -1;}
};

// The twelve latching keyswitches, lit as they are chosen. An overlap key is
// the session's OVERLAP too, so it is saved with it.
class GuitarEditor::Articulations final : public KeyRow {
public:
    explicit Articulations(GuitarProcessor& p):KeyRow(p){setComponentID("guitar-articulations");}
protected:
    Key keyAt(int i) const override {return {articulationNames[size_t(i)],keyBaseOf(processor)+i,false,i<guitar::keys::legato?lime:teal};}
    bool lit(int i) const override {
        return i<guitar::keys::legato?i==processor.engine.articulationKey.load():i-guitar::keys::legato==processor.engine.overlapMode.load();}
    void clicked(int i) override {
        if(i<guitar::keys::legato)return;
        if(auto* p=processor.state.getParameter("overlap"))p->setValueNotifyingHost(p->convertTo0to1(float(i-guitar::keys::legato)));
    }
    // An articulation: the last note in it. An overlap: two notes a tone
    // apart, the second caught while the first still rings.
    double demo(int i,int key) override {
        if(i<guitar::keys::legato){play(key,30,520,i==guitar::keys::pinch?118:100);return 0;}
        play(key,30,420);play(above?above(key):key+2,330,700);return 0;
    }
};

// Techniques and the right hand: BEND, VIBRATO, HAMMER, SLIDE IN latch; SLIDE
// OUT and the muted strums act on the click; DOWN and UP force the pick's
// direction; CHOKE and SCRAPE.
class GuitarEditor::Techniques final : public KeyRow {
public:
    explicit Techniques(GuitarProcessor& p):KeyRow(p){setComponentID("guitar-techniques");}
protected:
    Key keyAt(int i) const override {
        namespace k=guitar::keys;
        const int t=k::techniques,b=keyBaseOf(processor);
        static const std::array<std::tuple<const char*,int,bool,bool>,12> keys{{
            {"BEND 1/2",k::bendHalf,true,true},{"BEND 1",k::bendWhole,true,true},{"VIBRATO",k::vibrato,true,true},{"HAMMER",k::hammer,true,true},
            {"SLIDE IN",k::slideIn,true,true},{"SLIDE OUT",k::slideOut,false,true},{"MUTED DOWN",k::mutedDown,false,true},{"MUTED UP",k::mutedUp,false,true},
            {"PICK DOWN",k::forceDown,true,false},{"PICK UP",k::forceUp,true,false},{"CHOKE",k::choke,false,false},{"SCRAPE",k::scrape,false,false}}};
        const auto& [name,offset,latch,technique]=keys[size_t(i)];
        return {name,(technique?t:b)+offset,latch,technique?violet:amber};
    }
    int velocityFor(int i) const override {return i==6||i==7?104:100;}
    // A bend, the vibrato, SLIDE OUT and CHOKE act on a ringing note: the note
    // first, the key once it rings. HAMMER, SLIDE IN and the pick's direction
    // shape the next note: the key, then the note.
    double demo(int i,int key) override {
        switch(i){
            case 0:case 1:play(key,0,1300);return 260;
            case 2:play(key,0,1500);return 120;
            case 5:play(key,0,900);return 380;
            case 10:play(key,0,900);return 420;
            case 3:case 4:case 8:case 9:play(key,60,700);return 0;
            default:return 0;
        }
    }
public:
    // HAMMER and SLIDE IN are one-shot from the screen: they shape the next
    // note played, then let go, so a click can never leave every note hammered.
    void tick() override {
        KeyRow::tick();
        const int picks=processor.engine.picks.load();
        for(const int i:{3,4})if(latched[size_t(i)]&&picks!=armedAt[size_t(i)])unlatch(i);
    }
protected:
    void latchedNow(int i) override {armedAt[size_t(i)]=processor.engine.picks.load();}
private:
    std::array<int,12> armedAt{};
};

// The keyboard, C-2 to G7: the keyswitches, the pick and string keys, the
// tuning's notes in the current map and the techniques, each zone in its
// colour along the top. With a SCALE the notes out of it are dark and cannot
// be played. Higher on a key is softer.
class GuitarEditor::Keyboard final : public juce::Component {
public:
    static constexpr int first=0,last=115;
    explicit Keyboard(GuitarProcessor& p):processor(p){setComponentID("guitar-keyboard");}
    enum Zone { none,articulation,overlap,pick,string,playable,blocked,technique };
    Zone zoneOf(int key) const {
        const auto s=processor.settings();const auto& t=guitar::tuning(s.tuning);
        const int rel=key-s.keyBase;
        if(key>=guitar::keys::techniques&&key<guitar::keys::techniques+guitar::keys::techniqueCount)return technique;
        if(rel>=0&&rel<guitar::keys::legato)return articulation;
        if(rel>=guitar::keys::legato&&rel<guitar::keys::articulationKeys)return overlap;
        if(rel>=guitar::keys::forceDown&&rel<guitar::keys::forceString)return pick;
        if(rel>=guitar::keys::forceString&&rel<guitar::keys::zone)return rel-guitar::keys::forceString>=guitar::maxStrings-t.strings?string:none;
        if(rel<guitar::keys::zone)return none;
        const int pitch=guitar::pitchOfKey(key,s);
        if(pitch<guitar::lowestNote(t)||pitch>guitar::highestNote(t))return none;
        return guitar::inScale(pitch,s.scaleRoot,s.scale)?playable:blocked;
    }
    // The keys at rest are drawn once into a layer, again only when a zone
    // moves; each frame adds the keys held down, lit in their zone's colour.
    void paint(juce::Graphics& g) override {
        const auto settings=processor.settings();
        std::vector<int> zones(size_t(last+1));
        for(int k=first;k<=last;++k){
            const auto z=zoneOf(k);
            const bool tonic=z==playable&&settings.scale>0&&guitar::pitchClassAbove(guitar::pitchOfKey(k,settings),settings.scaleRoot)==0;
            zones[size_t(k)]=int(z)|(tonic?16:0);
        }
        const float ps=physicalScale(g);
        if(!bed.isValid()||zones!=bedZones||bedSize!=getLocalBounds()||!juce::approximatelyEqual(bedScale,ps)){
            bedZones=zones;bedSize=getLocalBounds();bedScale=ps;
            bed=juce::Image(juce::Image::ARGB,juce::jmax(1,juce::roundToInt(float(getWidth())*ps)),juce::jmax(1,juce::roundToInt(float(getHeight())*ps)),true);
            juce::Graphics b(bed);b.addTransform(juce::AffineTransform::scale(ps));paintBed(b);
        }
        g.drawImageTransformed(bed,juce::AffineTransform::scale(1.f/bedScale));
        const float s=scaleOf(*this);
        for(int pass=0;pass<2;++pass)for(int k=first;k<=last;++k){
            if(black(k)!=(pass==1)||!held(processor,k))continue;
            const int z=bedZones[size_t(k)];
            if(!black(k)){
                whiteKey(g,k,z,true);
                for(int n:{k-1,k+1})if(n>=first&&n<=last&&black(n))blackKey(g,n,bedZones[size_t(n)],held(processor,n));
            } else blackKey(g,k,z,true);
            // Its lamp flares.
            const auto c=litColour(Zone(z&15));const auto r=rectOf(k);
            const auto lamp=juce::Rectangle<float>(r.getCentreX()-4*s,2.6f*s,8*s,3*s);
            g.setColour(c.withAlpha(.35f));g.fillRoundedRectangle(lamp.expanded(3*s,2*s),3*s);
            g.setColour(c.brighter(.4f));g.fillRoundedRectangle(lamp,1.2f*s);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {play(e.position);}
    void mouseDrag(const juce::MouseEvent& e) override {const int k=keyAt(e.position);if(k!=sounding)play(e.position);}
    void mouseUp(const juce::MouseEvent&) override {if(sounding>=0)processor.press(juce::MidiMessage::noteOff(1,sounding),now());sounding=-1;}
private:
    GuitarProcessor& processor;int sounding=-1;
    juce::Image bed;std::vector<int> bedZones;juce::Rectangle<int> bedSize;float bedScale=1;
    static juce::Colour litColour(Zone z){return z==playable||z==blocked||z==none?lime:colourOf(z);}
    // The lamps along the top in each zone's colour, dark over what does not
    // play, then the keys, the shadow of the strip over them, and the C names.
    void paintBed(juce::Graphics& g) const {
        const float s=scaleOf(*this);const auto area=keys();
        const auto channel=juce::Rectangle<float>(area.getX(),.5f*s,area.getWidth(),area.getY()-1.f*s);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff010304),0,channel.getY(),juce::Colour(0xff081013),0,channel.getBottom(),false));g.fillRect(channel);
        const auto lamp=[&](float x0,float x1,int z){
            const auto zone=Zone(z&15);const auto led=juce::Rectangle<float>(x0,2.4f*s,x1-x0,3.2f*s);
            if(zone==none||zone==blocked){g.setColour(juce::Colour(0xff142023));g.fillRoundedRectangle(led,1.2f*s);return;}
            const auto c=colourOf(zone).withMultipliedAlpha(zone==playable?.62f:1.f);
            g.setColour(c.withAlpha(c.getFloatAlpha()*.22f));g.fillRoundedRectangle(led.expanded(1.6f*s,1.5f*s),2.5f*s);
            g.setColour(c);g.fillRoundedRectangle(led,1.2f*s);
            g.setColour(juce::Colours::white.withAlpha(zone==playable?.18f:.32f));g.fillRoundedRectangle(led.withHeight(1.f*s).translated(0,.5f*s).reduced(.8f*s,0),.5f*s);
        };
        for(int k=first;k<=last;++k)if(!black(k)){const auto r=rectOf(k);lamp(r.getX()+1.2f*s,r.getRight()-1.2f*s,bedZones[size_t(k)]);}
        // A black key whose zone is not its neighbour's gets a lamp of its own.
        for(int k=first+1;k<=last;++k)if(black(k)&&(bedZones[size_t(k)]&15)!=(bedZones[size_t(k-1)]&15)){const auto r=rectOf(k);lamp(r.getX()+.5f*s,r.getRight()-.5f*s,bedZones[size_t(k)]);}
        g.setColour(juce::Colour(0xff030606));g.fillRect(area.withHeight(1.f*s).translated(0,-1.f*s));
        for(int k=first;k<=last;++k)if(!black(k))whiteKey(g,k,bedZones[size_t(k)],false);
        for(int k=first;k<=last;++k)if(black(k))blackKey(g,k,bedZones[size_t(k)],false);
        g.setColour(juce::Colours::black.withAlpha(.7f));g.drawRect(area.expanded(.5f*s,0),1.f*s);
        g.setFont(jedipalm::readable(font(8.5f*s,true),s));
        for(int k=first;k<=last;k+=12){const auto r=rectOf(k);g.setColour(muted.withAlpha(.8f));g.drawText(noteName(k),juce::Rectangle<float>(r.getX(),area.getBottom()+1*s,30*s,11*s),juce::Justification::centredLeft);}
    }
    // Under the strip, a key lies in its shadow.
    void slipShadow(juce::Graphics& g,juce::Rectangle<float> r,float depth) const {
        const float s=scaleOf(*this);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(depth),0,r.getY(),juce::Colours::transparentBlack,0,r.getY()+11*s,false));g.fillRect(r.withHeight(11*s));
    }
    // A white key: ivory brightening toward the top under a soft gloss, its
    // rounded front edge catching the light; a zone's keys warmed by its
    // colour toward the foot. Where nothing plays, matte graphite.
    void whiteKey(juce::Graphics& g,int k,int z,bool down) const {
        const float s=scaleOf(*this);const auto zone=Zone(z&15);
        const auto r=rectOf(k).reduced(.55f*s,0).withTrimmedBottom(.6f*s);
        const bool dark=zone==none||zone==blocked;
        if(dark){
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3d4447),0,r.getY(),juce::Colour(0xff25292b),0,r.getBottom(),false));g.fillRect(r);
            g.setColour(juce::Colours::white.withAlpha(.06f));g.fillRect(r.withWidth(.8f*s));
            g.setColour(juce::Colours::black.withAlpha(.25f));g.fillRect(r.withTop(r.getBottom()-3*s));
        } else {
            juce::ColourGradient ivory(juce::Colour(0xfffdfbf6),0,r.getY(),juce::Colour(0xffd5cfc0),0,r.getBottom(),false);
            ivory.addColour(.5,juce::Colour(0xfff2eee5));ivory.addColour(.9,juce::Colour(0xffe5dfd1));
            g.setGradientFill(ivory);g.fillRect(r);
            if(zone!=playable){const auto c=colourOf(zone);
                g.setGradientFill(juce::ColourGradient(c.withAlpha(0.f),0,r.getY()+r.getHeight()*.38f,c.withAlpha(.42f),0,r.getBottom(),false));g.fillRect(r);
                g.setColour(c.darker(.25f));g.fillRect(r.withTop(r.getBottom()-7.5f*s).withHeight(1.6f*s).reduced(2.f*s,0));}
            g.setColour(juce::Colours::white.withAlpha(.75f));g.fillRect(r.withTop(r.getBottom()-4.6f*s).withHeight(.8f*s));
            g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.f),0,r.getBottom()-3.8f*s,juce::Colours::black.withAlpha(.2f),0,r.getBottom(),false));
            g.fillRect(r.withTop(r.getBottom()-3.8f*s));
            g.setColour(juce::Colours::white.withAlpha(.7f));g.fillRect(r.withWidth(.7f*s));
            g.setColour(juce::Colours::black.withAlpha(.12f));g.fillRect(r.withLeft(r.getRight()-.8f*s));
        }
        if(down){const auto c=litColour(zone);
            g.setGradientFill(juce::ColourGradient(c.withAlpha(.5f),0,r.getY(),c.withAlpha(.97f),0,r.getBottom(),false));g.fillRect(r);
            g.setColour(juce::Colours::white.withAlpha(.45f));g.fillRect(r.withTop(r.getBottom()-4.6f*s).withHeight(.8f*s));}
        slipShadow(g,r,down?.6f:dark?.55f:.42f);
        if(z&16){const auto c=juce::Point<float>(r.getCentreX(),r.getBottom()-10*s);
            g.setColour(juce::Colour(0xff17240e));g.fillEllipse(juce::Rectangle<float>(7.5f*s,7.5f*s).withCentre(c));
            g.setColour(lime);g.fillEllipse(juce::Rectangle<float>(4.6f*s,4.6f*s).withCentre(c));
            g.setColour(juce::Colours::white.withAlpha(.6f));g.fillEllipse(juce::Rectangle<float>(1.8f*s,1.8f*s).withCentre(c.translated(-.6f*s,-.7f*s)));}
    }
    // A black key: ebony, its top face narrower than its foot and sloping
    // toward you at the front; glossy where it plays, matte where it does not.
    void blackKey(juce::Graphics& g,int k,int z,bool down) const {
        const float s=scaleOf(*this);const auto zone=Zone(z&15);const auto r=rectOf(k);
        const bool dark=zone==none||zone==blocked;
        g.setColour(juce::Colours::black.withAlpha(.22f));g.fillRoundedRectangle(r.translated(2.f*s,2.5f*s).expanded(.8f*s,0),2.f*s);
        g.setColour(juce::Colours::black.withAlpha(.45f));g.fillRoundedRectangle(r.translated(.9f*s,1.2f*s),1.4f*s);
        g.setColour(juce::Colour(0xff040505));g.fillRoundedRectangle(r,1.3f*s);
        const float slope=juce::jmin(7.f*s,r.getHeight()*.11f);
        const auto face=r.reduced(1.2f*s,0).withTrimmedBottom(slope);
        const auto front=r.reduced(.7f*s,0).withTop(face.getBottom()).withTrimmedBottom(.7f*s);
        if(dark){
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff141618),0,face.getY(),juce::Colour(0xff0e1011),0,face.getBottom(),false));g.fillRect(face);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff17191b),0,front.getY(),juce::Colour(0xff0b0c0d),0,front.getBottom(),false));g.fillRect(front);
        } else {
            juce::ColourGradient top(juce::Colour(0xff4a5458),0,face.getY(),juce::Colour(0xff15181a),0,face.getBottom(),false);top.addColour(.45,juce::Colour(0xff262c2f));
            g.setGradientFill(top);g.fillRect(face);
            g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(.26f),0,face.getY(),juce::Colours::white.withAlpha(0.f),0,face.getY()+face.getHeight()*.8f,false));
            g.fillRect(face.withWidth(face.getWidth()*.28f).translated(face.getWidth()*.14f,0));
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff6a7579),0,front.getY(),juce::Colour(0xff181c1e),0,front.getBottom(),false));g.fillRect(front);
            g.setColour(juce::Colours::white.withAlpha(.38f));g.fillRect(front.withHeight(.7f*s));
            if(zone!=playable){const auto c=colourOf(zone);
                g.setGradientFill(juce::ColourGradient(c.withAlpha(0.f),0,face.getY()+face.getHeight()*.3f,c.withAlpha(.5f),0,face.getBottom(),false));g.fillRect(face);
                g.setColour(c.withAlpha(.55f));g.fillRect(front);}
        }
        if(down){const auto c=litColour(zone);
            g.setGradientFill(juce::ColourGradient(c.withAlpha(.55f),0,face.getY(),c,0,face.getBottom(),false));g.fillRect(face);
            g.setColour(c.darker(.3f));g.fillRect(front);}
        slipShadow(g,r,.5f);
        if(z&16){const auto c=juce::Point<float>(r.getCentreX(),face.getBottom()-6*s);
            g.setColour(lime.withAlpha(.3f));g.fillEllipse(juce::Rectangle<float>(9*s,9*s).withCentre(c));
            g.setColour(lime);g.fillEllipse(juce::Rectangle<float>(4.6f*s,4.6f*s).withCentre(c));
            g.setColour(juce::Colours::white.withAlpha(.6f));g.fillEllipse(juce::Rectangle<float>(1.8f*s,1.8f*s).withCentre(c.translated(-.6f*s,-.7f*s)));}
    }
    static bool black(int k){const int c=k%12;return c==1||c==3||c==6||c==8||c==10;}
    static int whiteIndex(int k){static constexpr std::array<int,12> w{0,0,1,1,2,3,3,4,4,5,5,6};return k/12*7+w[size_t(k%12)];}
    static juce::Colour colourOf(Zone z){
        switch(z){case articulation:return lime;case overlap:return teal;case pick:return amber;case string:return sky;case technique:return violet;case playable:return ink;case none:case blocked:break;}return muted;
    }
    juce::Rectangle<float> keys() const {const float s=scaleOf(*this);return getLocalBounds().toFloat().withTrimmedTop(9*s).withTrimmedBottom(13*s);}
    float whiteWidth() const {return keys().getWidth()/float(whiteIndex(last)-whiteIndex(first)+1);}
    juce::Rectangle<float> rectOf(int k) const {
        const auto area=keys();const float w=whiteWidth();
        const float x=area.getX()+float(whiteIndex(k)-whiteIndex(first))*w;
        if(!black(k))return {x,area.getY(),w,area.getHeight()};
        return {x+w*.68f,area.getY(),w*.64f,area.getHeight()*.6f};
    }
    int keyAt(juce::Point<float> p) const {
        for(int k=first;k<=last;++k)if(black(k)&&rectOf(k).contains(p))return k;
        for(int k=first;k<=last;++k)if(!black(k)&&rectOf(k).contains(p))return k;
        return -1;
    }
    void play(juce::Point<float> p){
        const int k=keyAt(p);const double time=now();
        if(sounding>=0){processor.press(juce::MidiMessage::noteOff(1,sounding),time);sounding=-1;}
        if(k<0)return;
        const auto z=zoneOf(k);if(z==none||z==blocked)return;
        const auto r=rectOf(k);
        const int velocity=juce::jlimit(1,127,juce::roundToInt(30.f+97.f*(p.y-r.getY())/r.getHeight()));
        processor.press(juce::MidiMessage::noteOn(1,k,juce::uint8(velocity)),time);sounding=k;
    }
};

// Velocity mode's zones across 1 to 127: drag a boundary to move it; the
// white line is the last velocity played.
class GuitarEditor::ZoneBar final : public juce::Component {
public:
    explicit ZoneBar(GuitarProcessor& p):processor(p){setComponentID("guitar-zones");}
    void paint(juce::Graphics& g) override {
        const float s=scaleOf(*this);const auto bar=barBounds();const auto z=processor.zones();
        // The zones behind glass in a bright steel rim, each lit in its articulation's colour.
        jedipalm::steel::bezel(g,bar.expanded(3*s),6*s,2.f*s);
        jedipalm::steel::glass(g,bar.expanded(1*s),4*s);
        {juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(bar,3.5f*s);g.reduceClipRegion(clip);
         int from=1;
         for(int i=0;i<7;++i){
            const int to=i<6?z.top[size_t(i)]:127;
            const float x0=xOf(float(from)-.5f),x1=xOf(float(to)+.5f);
            const auto r=juce::Rectangle<float>(x0,bar.getY(),x1-x0,bar.getHeight());
            const auto c=colourOf(zoneArticulation[size_t(i)]).withMultipliedAlpha(i==4?.6f:1.f);
            g.setGradientFill(juce::ColourGradient(c.withMultipliedAlpha(.62f),0,r.getY(),c.withMultipliedAlpha(.28f),0,r.getBottom(),false));g.fillRect(r.reduced(.5f*s,0));
            g.setColour(c.withMultipliedAlpha(.9f));g.fillRect(r.reduced(.5f*s,0).withTop(r.getBottom()-2.5f*s));
            g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(.16f),0,r.getY(),juce::Colours::transparentWhite,0,r.getY()+r.getHeight()*.5f,false));g.fillRect(r.reduced(.5f*s,0));
            jedipalm::steel::legend(g,zoneNames[size_t(i)],r.toNearestInt().reduced(2,0).withTrimmedBottom(juce::roundToInt(2*s)),jedipalm::steel::caps(juce::jmin(10.5f*s,r.getWidth()*.2f)));
            from=to+1;
         }}
        // The boundaries: steel lines with a grip, to drag.
        g.setFont(jedipalm::readable(font(10.f*s,true),s));
        for(int i=0;i<6;++i){
            const float x=xOf(float(z.top[size_t(i)])+.5f);const bool on=i==dragging;
            g.setColour(juce::Colours::black.withAlpha(.5f));g.fillRect(x-.6f*s,bar.getY()-6*s,2.4f*s,bar.getHeight()+12*s);
            g.setColour(on?lime:ink.withAlpha(.9f));g.fillRect(x-1.2f*s,bar.getY()-6*s,2.4f*s,bar.getHeight()+12*s);
            const auto grip=juce::Rectangle<float>(7*s,14*s).withCentre({x,bar.getCentreY()});
            jedipalm::steel::cap(g,grip,2.5f*s,false,on,on?jedipalm::steel::Metal::smoked:jedipalm::steel::Metal::bright);
            if(on){g.setColour(lime);g.fillRect(grip.reduced(2.5f*s,4*s));}
            g.setColour(on?lime:muted);g.drawText(juce::String(z.top[size_t(i)]),juce::Rectangle<float>(x-16*s,bar.getBottom()+7*s,32*s,13*s),juce::Justification::centred);
        }
        const int velocity=processor.engine.lastVelocity.load();
        if(velocity>0){const float x=xOf(float(velocity));
            g.setColour(juce::Colours::white.withAlpha(.25f));g.fillRect(x-3.f*s,bar.getY()-2*s,6*s,bar.getHeight()+4*s);
            g.setColour(juce::Colours::white);g.fillRect(x-1.f*s,bar.getY()-2*s,2*s,bar.getHeight()+4*s);
            juce::Path p;p.addTriangle(x-5*s,bar.getY()-9*s,x+5*s,bar.getY()-9*s,x,bar.getY()-2*s);g.fillPath(p);}
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const auto z=processor.zones();dragging=-1;float best=14.f*scaleOf(*this);
        for(int i=0;i<6;++i){const float d=std::abs(e.position.x-xOf(float(z.top[size_t(i)])+.5f));if(d<best){best=d;dragging=i;}}
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if(dragging<0)return;
        auto z=processor.zones();
        const int lo=dragging==0?1:z.top[size_t(dragging-1)]+1,hi=dragging==5?126:z.top[size_t(dragging+1)]-1;
        z.top[size_t(dragging)]=juce::jlimit(lo,hi,juce::roundToInt(velocityAt(e.position.x)-.5f));
        processor.setZones(z);repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {dragging=-1;repaint();}
    void mouseDoubleClick(const juce::MouseEvent&) override {processor.setZones(guitar::Zones{});repaint();}
private:
    GuitarProcessor& processor;int dragging=-1;
    juce::Rectangle<float> barBounds() const {const float s=scaleOf(*this);return getLocalBounds().toFloat().withTrimmedTop(10*s).withHeight(40*s);}
    float xOf(float velocity) const {const auto b=barBounds();return b.getX()+b.getWidth()*(velocity-.5f)/127.f;}
    float velocityAt(float x) const {const auto b=barBounds();return (x-b.getX())/b.getWidth()*127.f+.5f;}
};

// The pages, as five steel keys.
class GuitarEditor::Tabs final : public juce::Component {
public:
    explicit Tabs(GuitarEditor& e):editor(e){setComponentID("guitar-pages");}
    void paint(juce::Graphics& g) override {
        const float s=scaleOf(*this);
        static constexpr std::array<const char*,pageCount> names{"PERFORMANCE","VELOCITY & KEYS","DI TONE","PATTERNS","STEREO & FEEL"};
        for(int i=0;i<pageCount;++i){
            const auto r=rect(i);const bool on=editor.currentPage()==i;
            jedipalm::steel::cap(g,r,4.f*s,hover==i,on);
            if(on)lightKey(g,r,lime,s);
            jedipalm::steel::legend(g,names[size_t(i)],r.toNearestInt().withTrimmedBottom(juce::roundToInt(4*s)),jedipalm::readable(jedipalm::steel::caps(11.f*s),s));
        }
    }
    void mouseMove(const juce::MouseEvent& e) override {const int h=index(e.position);if(h!=hover){hover=h;repaint();}}
    void mouseExit(const juce::MouseEvent&) override {hover=-1;repaint();}
    void mouseDown(const juce::MouseEvent& e) override {const int i=index(e.position);if(i>=0)editor.showPage(i);}
private:
    GuitarEditor& editor;int hover=-1;
    juce::Rectangle<float> rect(int i) const {const float s=scaleOf(*this);return {float(i)*195.2f*s,0,187.2f*s,30.f*s};}
    int index(juce::Point<float> p) const {for(int i=0;i<pageCount;++i)if(rect(i).contains(p))return i;return -1;}
};

// DI TONE's pickup switch, as a guitar's: three steel keys, the bridge
// humbucker, both together, the neck one.
class GuitarEditor::PickupSwitch final : public juce::Component {
public:
    explicit PickupSwitch(GuitarProcessor& p):processor(p){setComponentID("guitar-pickup");}
    void paint(juce::Graphics& g) override {
        const float s=scale();const int on=current();
        g.setColour(muted);g.setFont(jedipalm::readable(font(10.5f*s,true),s));
        g.drawText("PICKUP",juce::Rectangle<float>(0,4*s,float(getWidth()),16*s),juce::Justification::centred);
        static constexpr std::array<const char*,3> names{"BRIDGE","BOTH","NECK"};
        for(int i=0;i<3;++i){
            const auto r=rect(i);
            jedipalm::steel::cap(g,r,4.f*s,hover==i,on==i);
            if(on==i)lightKey(g,r,lime,s);
            jedipalm::steel::legend(g,names[size_t(i)],r.toNearestInt().withTrimmedBottom(juce::roundToInt(4*s)),jedipalm::readable(jedipalm::steel::caps(11.f*s),s));
        }
        static constexpr std::array<const char*,3> heard{"Bridge humbucker","Both humbuckers","Neck humbucker"};
        g.setColour(ink);g.setFont(jedipalm::readable(font(12.f*s),s));
        g.drawText(heard[size_t(on)],juce::Rectangle<float>(0,104*s,float(getWidth()),18*s),juce::Justification::centred);
    }
    void mouseMove(const juce::MouseEvent& e) override {const int h=index(e.position);if(h!=hover){hover=h;repaint();}}
    void mouseExit(const juce::MouseEvent&) override {hover=-1;repaint();}
    void mouseDown(const juce::MouseEvent& e) override {
        const int i=index(e.position);if(i<0)return;
        auto* p=processor.state.getParameter("pickup");
        p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(float(i)));p->endChangeGesture();repaint();
    }
private:
    GuitarProcessor& processor;int hover=-1;
    float scale() const {const auto* parent=getParentComponent();return parent?float(parent->getWidth())/float(GuitarEditor::nativeWidth):1.f;}
    int current() const {return juce::jlimit(0,2,juce::roundToInt(processor.state.getRawParameterValue("pickup")->load()));}
    juce::Rectangle<float> rect(int i) const {const float s=scale(),w=88.f,gap=8.f,left=(float(getWidth())/s-3*w-2*gap)*.5f;return {(left+float(i)*(w+gap))*s,40*s,w*s,40*s};}
    int index(juce::Point<float> p) const {for(int i=0;i<3;++i)if(rect(i).contains(p))return i;return -1;}
};

// PATTERNS: the library, a category at a time. Click a tile to hear it (again
// to stop); drag it into the DAW to drop it in as MIDI, in this tuning and map.
class GuitarEditor::Patterns final : public juce::Component {
public:
    static constexpr std::array<const char*,4> categories{"Chugs","Strums","Leads","Techniques"};
    explicit Patterns(GuitarProcessor& p):processor(p){setComponentID("guitar-patterns");}
    void paint(juce::Graphics& g) override {
        const float s=scaleOf(*this);
        for(int c=0;c<4;++c){
            const auto r=chip(c);const bool on=c==category;
            jedipalm::steel::cap(g,r,4.f*s,hoverChip==c,on);if(on)lightKey(g,r,teal,s);
            jedipalm::steel::legend(g,juce::String(categories[size_t(c)]).toUpperCase(),r.toNearestInt().withTrimmedBottom(juce::roundToInt(3*s)),jedipalm::readable(jedipalm::steel::caps(10.5f*s),s));
        }
        const auto all=folderButton();
        jedipalm::steel::cap(g,all,4.f*s,hoverChip==4,false);
        jedipalm::steel::legend(g,"SAVE ALL AS MIDI FILES",all.toNearestInt(),jedipalm::readable(jedipalm::steel::caps(10.f*s),s));
        g.setColour(saved.isEmpty()?muted:lime);g.setFont(jedipalm::readable(font(10.5f*s),s));
        g.drawFittedText(saved.isEmpty()?juce::String("CLICK TO HEAR  /  DRAG INTO YOUR DAW"):saved,chip(3).withX(chip(3).getRight()+14*s).withRight(all.getX()-10*s).toNearestInt(),juce::Justification::centredLeft,1,.8f);
        const int playing=processor.previewing();
        const auto items=inCategory();
        for(int i=0;i<int(items.size())&&i<8;++i){
            const auto& p=processor.phrases[size_t(items[size_t(i)])];
            const auto r=tile(i);const bool on=playing==items[size_t(i)];
            glassTile(g,r,s,hoverTile==i);
            if(on){g.setColour(lime.withAlpha(.18f));g.drawRoundedRectangle(r.expanded(1.5f*s),8.5f*s,3.f*s);g.setColour(lime.withAlpha(.7f));g.drawRoundedRectangle(r,7*s,1.3f*s);}
            // Play / stop, on a small round steel key.
            const auto button=juce::Rectangle<float>(r.getX()+10*s,r.getY()+12*s,24*s,24*s);
            jedipalm::steel::cap(g,button.reduced(1*s),11.f*s,hoverTile==i,on);
            if(on){g.setColour(lime.withAlpha(.3f));g.fillRoundedRectangle(button.reduced(5*s),2.5f*s);g.setColour(lime);g.fillRoundedRectangle(button.reduced(7.5f*s),1.5f*s);}
            else{juce::Path tri;tri.addTriangle(button.getX()+9.5f*s,button.getY()+7*s,button.getX()+9.5f*s,button.getBottom()-7*s,button.getRight()-7*s,button.getCentreY());
                g.setColour(juce::Colours::black.withAlpha(.6f));g.fillPath(tri,juce::AffineTransform::translation(0,1*s));g.setColour(jedipalm::steel::ink);g.fillPath(tri);}
            g.setColour(ink);g.setFont(jedipalm::readable(font(12.5f*s,true),s).withExtraKerningFactor(.04f));
            g.drawFittedText(p.name.toUpperCase(),juce::Rectangle<float>(r.getX()+42*s,r.getY()+8*s,r.getWidth()-50*s,16*s).toNearestInt(),juce::Justification::centredLeft,1,.8f);
            g.setColour(on?lime.withAlpha(.9f):teal.withAlpha(.8f));g.setFont(jedipalm::readable(font(10.f*s,true),s));
            g.drawFittedText(juce::String(juce::roundToInt(p.bpm))+" BPM  /  "+juce::String(juce::roundToInt(p.beats/4))+(p.beats>4?" BARS":" BAR"),
                             juce::Rectangle<float>(r.getX()+42*s,r.getY()+24*s,r.getWidth()-50*s,13*s).toNearestInt(),juce::Justification::centredLeft,1,.8f);
            g.setColour(ink.withAlpha(.6f));g.setFont(jedipalm::readable(font(9.5f*s),s));
            g.drawFittedText(p.about,juce::Rectangle<float>(r.getX()+10*s,r.getY()+40*s,r.getWidth()-20*s,24*s).toNearestInt(),juce::Justification::topLeft,2,.85f);
            // The phrase as a roll behind glass: beats and bars ruled, the
            // keyswitches and techniques along the top in their keys' colours.
            const auto roll=juce::Rectangle<float>(r.getX()+10*s,r.getY()+66*s,r.getWidth()-20*s,r.getBottom()-72*s-r.getY());
            jedipalm::steel::glass(g,roll,3*s);
            for(int b=1;b<int(std::ceil(p.beats));++b){const float x=roll.getX()+roll.getWidth()*float(b/p.beats);
                g.setColour(ink.withAlpha(b%4==0?.12f:.045f));g.fillRect(x-.5f*s,roll.getY()+1*s,1.f*s,roll.getHeight()-2*s);}
            int lo=127,hi=0;for(const auto& n:p.notes)if(n.kind==guitar::phrases::Note::offset||n.kind==guitar::phrases::Note::pitch){const int v=n.kind==guitar::phrases::Note::offset?n.value+30:n.value;lo=std::min(lo,v);hi=std::max(hi,v);}
            if(hi<lo){lo=40;hi=52;}
            for(const auto& n:p.notes){
                const float x0=roll.getX()+roll.getWidth()*float(n.beat/p.beats),x1=roll.getX()+roll.getWidth()*float(std::min(p.beats,n.beat+n.length)/p.beats);
                if(n.kind==guitar::phrases::Note::offset||n.kind==guitar::phrases::Note::pitch){
                    const int v=n.kind==guitar::phrases::Note::offset?n.value+30:n.value;
                    const float y=roll.getBottom()-5*s-(roll.getHeight()-13*s)*float(v-lo)/float(std::max(1,hi-lo));
                    const auto c=(on?lime:teal).withAlpha(.4f+.6f*float(n.velocity)/127.f);
                    const auto bar=juce::Rectangle<float>(x0,y-1.6f*s,std::max(2.f*s,x1-x0-1*s),3.2f*s);
                    g.setColour(c.withMultipliedAlpha(.22f));g.fillRoundedRectangle(bar.expanded(1.2f*s),2.f*s);
                    g.setColour(c);g.fillRoundedRectangle(bar,1.2f*s);
                    g.setColour(juce::Colours::white.withAlpha(.3f*c.getFloatAlpha()));g.fillRect(bar.withHeight(.8f*s).reduced(.8f*s,0));
                } else {
                    namespace k=guitar::keys;
                    const auto c=n.kind==guitar::phrases::Note::technique?violet:n.value<k::legato?lime:n.value<k::articulationKeys?teal:n.value<k::forceString?amber:sky;
                    g.setColour(c.withAlpha(.85f));g.fillRoundedRectangle(x0,roll.getY()+2*s,std::max(2.f*s,x1-x0-.5f*s),2.4f*s,1.f*s);
                }
            }
            if(on){const float x=roll.getX()+roll.getWidth()*float(processor.previewProgress());
                g.setColour(lime.withAlpha(.25f));g.fillRect(x-2.f*s,roll.getY()+1*s,4.f*s,roll.getHeight()-2*s);g.setColour(ink);g.fillRect(x-.6f*s,roll.getY()+1*s,1.2f*s,roll.getHeight()-2*s);}
        }
    }
    void mouseMove(const juce::MouseEvent& e) override {
        int c=-1;for(int i=0;i<4;++i)if(chip(i).contains(e.position))c=i;if(folderButton().contains(e.position))c=4;
        const int t=tileAt(e.position);if(c!=hoverChip||t!=hoverTile){hoverChip=c;hoverTile=t;repaint();}
    }
    void mouseExit(const juce::MouseEvent&) override {hoverChip=hoverTile=-1;repaint();}
    void mouseDown(const juce::MouseEvent& e) override {
        dragged=false;pressed=tileAt(e.position);
        for(int i=0;i<4;++i)if(chip(i).contains(e.position)){category=i;repaint();return;}
        if(folderButton().contains(e.position))saveAll();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if(dragged||pressed<0||e.getDistanceFromDragStart()<6)return;
        dragged=true;
        const auto items=inCategory();const auto& p=processor.phrases[size_t(items[size_t(pressed)])];
        const auto file=guitar::phrases::fileFor(p);
        if(guitar::phrases::write(p,processor.settings(),file))
            juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()},false,this);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if(dragged||pressed<0||tileAt(e.position)!=pressed)return;
        const int index=inCategory()[size_t(pressed)];
        processor.preview(processor.previewing()==index?-1:index);repaint();
    }
    void stopPreview(){processor.preview(-1);}
private:
    GuitarProcessor& processor;
    int category=0,hoverChip=-1,hoverTile=-1,pressed=-1;bool dragged=false;juce::String saved;
    std::vector<int> inCategory() const {
        std::vector<int> v;for(int i=0;i<int(processor.phrases.size());++i)if(processor.phrases[size_t(i)].category==categories[size_t(category)])v.push_back(i);return v;}
    juce::Rectangle<float> chip(int i) const {const float s=scaleOf(*this);return {float(i)*118.f*s,0,110.f*s,28.f*s};}
    juce::Rectangle<float> folderButton() const {const float s=scaleOf(*this);return {968.f*s-196.f*s,0,196.f*s,28.f*s};}
    juce::Rectangle<float> tile(int i) const {
        const float s=scaleOf(*this),w=(968.f-3*10.f)/4.f;
        return {float(i%4)*(w+10.f)*s,(40.f+float(i/4)*130.f)*s,w*s,120.f*s};
    }
    int tileAt(juce::Point<float> p) const {const int n=int(inCategory().size());for(int i=0;i<n&&i<8;++i)if(tile(i).contains(p))return i;return -1;}
    void saveAll(){
        const auto s=processor.settings();int written=0;
        for(const auto& p:processor.phrases)written+=guitar::phrases::write(p,s,guitar::phrases::fileFor(p));
        saved="SAVED "+juce::String(written)+" FILES TO MUSIC / JEDIPALM / GUITAR PATTERNS";
        guitar::phrases::folder().revealToUser();repaint();
    }
};

void GuitarEditor::KnobLook::drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float position,float start,float end,juce::Slider&){
    const auto r=juce::Rectangle<float>(float(x),float(y),float(w),float(h)).reduced(2);
    const float d=juce::jmin(r.getWidth(),r.getHeight()),radius=d*.5f;const auto c=r.getCentre();
    const float angle=start+position*(end-start);
    // The track sunk in the panel and its lime arc glowing, then a smoked
    // steel cap, brushed under its coat, its chamfer bright at the top, with a
    // light pointer on its shadow.
    juce::Path track;track.addCentredArc(c.x,c.y,radius-2,radius-2,0,start,end,true);
    g.setColour(juce::Colour(0xff020a0b));g.strokePath(track,juce::PathStrokeType(d*.08f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.setColour(juce::Colours::white.withAlpha(.05f));g.strokePath(track,juce::PathStrokeType(d*.08f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded),juce::AffineTransform::translation(0,1.f));
    g.setColour(juce::Colour(0xff020a0b));g.strokePath(track,juce::PathStrokeType(d*.075f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    juce::Path arc;arc.addCentredArc(c.x,c.y,radius-2,radius-2,0,start,angle,true);
    g.setColour(lime.withAlpha(.2f));g.strokePath(arc,juce::PathStrokeType(d*.11f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.setColour(lime.withAlpha(.95f));g.strokePath(arc,juce::PathStrokeType(d*.045f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    const auto cap=juce::Rectangle<float>(d*.68f,d*.68f).withCentre(c);
    g.setColour(juce::Colours::black.withAlpha(.35f));g.fillEllipse(cap.expanded(d*.03f).translated(0,d*.05f));
    g.setColour(juce::Colours::black.withAlpha(.6f));g.fillEllipse(cap.translated(0,d*.025f));
    {juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addEllipse(cap);g.reduceClipRegion(clip);
     g.setGradientFill(jedipalm::steel::face(cap));g.fillRect(cap);
     jedipalm::steel::brush(g,cap,.7f);
     juce::ColourGradient gloss(juce::Colours::white.withAlpha(.22f),c.x,cap.getY(),juce::Colours::transparentWhite,c.x,cap.getCentreY(),false);
     g.setGradientFill(gloss);g.fillEllipse(cap.reduced(cap.getWidth()*.1f,cap.getHeight()*.04f).withHeight(cap.getHeight()*.52f));}
    juce::ColourGradient chamfer(juce::Colours::white.withAlpha(.7f),c.x,cap.getY(),juce::Colours::white.withAlpha(.12f),c.x,cap.getBottom(),false);chamfer.addColour(.35,juce::Colours::white.withAlpha(.2f));
    g.setGradientFill(chamfer);g.drawEllipse(cap.reduced(.6f),1.1f);
    g.setColour(juce::Colour(0xff050a0b).withAlpha(.9f));g.drawEllipse(cap,1.f);
    juce::Path pointer;pointer.addRoundedRectangle(-d*.022f,-cap.getHeight()*.44f,d*.044f,cap.getHeight()*.26f,d*.02f);
    const auto turn=juce::AffineTransform::rotation(angle).translated(c.x,c.y);
    g.setColour(juce::Colours::black.withAlpha(.6f));g.fillPath(pointer,turn.translated(0,1.f));
    g.setColour(jedipalm::steel::ink);g.fillPath(pointer,turn);
}

namespace {
// Which page each control lives on, and where: rows of slots.
struct Slot { const char* id; int page,row,column,columns; };
constexpr std::array<Slot,26> slots{{
    {"chordMs",GuitarEditor::performance,0,0,4},{"strum",GuitarEditor::performance,0,1,4},{"ringOut",GuitarEditor::performance,0,2,4},{"pickReset",GuitarEditor::performance,0,3,4},
    {"slideTime",GuitarEditor::performance,1,0,4},{"bendRange",GuitarEditor::performance,1,1,4},{"bendTime",GuitarEditor::performance,1,2,4},{"vibratoRate",GuitarEditor::performance,1,3,4},
    {"keyswitchMode",GuitarEditor::keysPage,1,0,4},{"keyswitchOctave",GuitarEditor::keysPage,1,1,4},{"noteMap",GuitarEditor::keysPage,1,2,4},
    // DI TONE: the pickups (PICKUP is the switch, drawn in its slot), then the DI.
    {"pickupBlend",GuitarEditor::tone,0,1,3},{"tone",GuitarEditor::tone,0,2,3},
    {"pickAttack",GuitarEditor::tone,1,0,3},{"trim",GuitarEditor::tone,1,1,3},{"a4",GuitarEditor::tone,1,2,3},
    // STEREO & FEEL: the two takes and where each sits, then what makes the
    // playing human: the pick, the strings, scoops, timing.
    {"doubleTrack",GuitarEditor::feel,0,0,5},{"panLeft",GuitarEditor::feel,0,1,5},{"panRight",GuitarEditor::feel,0,2,5},{"tightness",GuitarEditor::feel,0,3,5},{"detune",GuitarEditor::feel,0,4,5},
    {"pickNoise",GuitarEditor::feel,1,0,5},{"noise",GuitarEditor::feel,1,1,5},{"scoop",GuitarEditor::feel,1,2,5},
    {"humanVelocity",GuitarEditor::feel,1,3,5},{"humanTiming",GuitarEditor::feel,1,4,5},
}};
constexpr float pageTop=822,rowHeight=146;
}

GuitarEditor::GuitarEditor(GuitarProcessor& p):AudioProcessorEditor(p),processor(p){
    heading=juce::Typeface::createSystemTypefaceFor(LifebloodArt::anton_ttf,LifebloodArt::anton_ttfSize);
    setLookAndFeel(&look);
    fretboard=std::make_unique<Fretboard>(p);articulations=std::make_unique<Articulations>(p);techniques=std::make_unique<Techniques>(p);
    keyboard=std::make_unique<Keyboard>(p);zoneBar=std::make_unique<ZoneBar>(p);tabs=std::make_unique<Tabs>(*this);patternPage=std::make_unique<Patterns>(p);
    for(juce::Component* c:std::initializer_list<juce::Component*>{fretboard.get(),articulations.get(),techniques.get(),keyboard.get(),zoneBar.get(),tabs.get(),patternPage.get()})addAndMakeVisible(*c);
    for(auto* row:std::initializer_list<KeyRow*>{articulations.get(),techniques.get()}){
        row->lastNote=[this]{return lastPlayed;};
        row->above=[this](int key){for(int k=key+2;k<key+8;++k)if(keyboard->zoneOf(k)==Keyboard::playable)return k;return key+2;};
    }
    processor.openPort();
    choice("tuning","TUNING");choice("playstyle","PLAYSTYLE");choice("chord","CHORD");
    choice("scaleRoot","KEY");choice("scale","SCALE");choice("pattern","STRUM PATTERN");
    choice("doubleTrack","DOUBLE TRACK");choice("keyswitchMode","KEYSWITCHES");choice("keyswitchOctave","KEY OCTAVE");choice("noteMap","NOTE MAP");
    // FINE TUNE repeats A4 REFERENCE, and the OVERLAP menu the overlap keys:
    // their parameters stay for old sessions and automation, off the screen.
    for(const auto& k:guitar::parameters::knobs)if(juce::String(k.id)!="fineTune")knob(k.id);
    for(const auto& k:guitar::parameters::moreKnobs)knob(k.id);
    for(const char* id:{"panLeft","panRight"})knob(id);
    pickupSwitch=std::make_unique<PickupSwitch>(p);addChildComponent(*pickupSwitch);
    knobs["pickupBlend"]->slider.setTooltip("How much of the neck pickup is in the mix with the switch on BOTH.");
    knobs["tone"]->slider.setTooltip("The guitar's tone knob: 10 is open, lower takes the top off as a tone capacitor does.");
    knobs["panLeft"]->slider.setTooltip("Where the first take sits. Heard with DOUBLE TRACK on; off, one take plays in the middle.");
    knobs["panRight"]->slider.setTooltip("Where the second take sits. Heard with DOUBLE TRACK on.");
    knobs["tightness"]->slider.setTooltip("How far the second take's picks land from the first's. Heard with DOUBLE TRACK on.");
    knobs["detune"]->slider.setTooltip("How far the second take is tuned from the first. Heard with DOUBLE TRACK on.");
    // PRESET under the name: the factory presets and the player's own, and SAVE.
    presetLabel.setText("PRESET",juce::dontSendNotification);presetLabel.setJustificationType(juce::Justification::centredLeft);presetLabel.setColour(juce::Label::textColourId,muted);
    presetMenu.setComponentID("guitar-preset");presetSave.setComponentID("guitar-preset-save");
    for(juce::Button* b:std::initializer_list<juce::Button*>{&presetMenu,&presetSave}){b->getProperties().set("steel",true);addAndMakeVisible(*b);}
    addAndMakeVisible(presetLabel);
    presetMenu.setButtonText(shownPreset());presetMenu.onClick=[this]{showPresetMenu();};
    presetSave.setTooltip("Save the tab as a preset of your own: every control, the velocity zones and the keys lit. Your keyswitch setup and note map stay as they are.");
    presetSave.onClick=[this]{askPresetName();};
    setSize(nativeWidth,nativeHeight);
    showPage(performance);
    timerCallback();startTimerHz(30);
}
GuitarEditor::~GuitarEditor(){
    stopTimer();patternPage->stopPreview();articulations->release();techniques->release();
    processor.pumpPresses(std::numeric_limits<double>::max());
    for(auto& [id,k]:knobs)k->slider.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

juce::Font GuitarEditor::headingFont(float h) const {return heading?juce::Font(juce::FontOptions(heading).withHeight(h)):font(h,true);}

GuitarEditor::Knob& GuitarEditor::knob(const juce::String& id){
    auto& k=knobs[id];if(k)return *k;
    k=std::make_unique<Knob>();
    const auto* param=processor.state.getParameter(id);
    k->slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);k->slider.setTextBoxStyle(juce::Slider::NoTextBox,true,0,0);
    k->slider.setLookAndFeel(&knobLook);k->slider.setComponentID("guitar-"+id);
    k->slider.setRotaryParameters(juce::MathConstants<float>::pi*1.25f,juce::MathConstants<float>::pi*2.75f,true);
    k->attachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.state,id,k->slider);
    k->name.setText(param->getName(32).toUpperCase(),juce::dontSendNotification);k->name.setJustificationType(juce::Justification::centred);
    k->name.setColour(juce::Label::textColourId,muted);
    k->value.setJustificationType(juce::Justification::centred);k->value.setColour(juce::Label::textColourId,ink);
    k->slider.onValueChange=[this,id]{auto& kk=*knobs[id];kk.value.setText(processor.state.getParameter(id)->getCurrentValueAsText()+" "+processor.state.getParameter(id)->getLabel(),juce::dontSendNotification);};
    k->slider.onValueChange();
    addAndMakeVisible(k->slider);addAndMakeVisible(k->name);addAndMakeVisible(k->value);
    return *k;
}
GuitarEditor::Choice& GuitarEditor::choice(const juce::String& id,const juce::String& name){
    auto& c=choices[id];if(c)return *c;
    c=std::make_unique<Choice>();
    if(auto* p=dynamic_cast<juce::AudioParameterChoice*>(processor.state.getParameter(id)))c->box.addItemList(p->choices,1);
    c->box.setComponentID("guitar-"+id);
    c->attachment=std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.state,id,c->box);
    c->name.setText(name,juce::dontSendNotification);c->name.setJustificationType(juce::Justification::centredLeft);c->name.setColour(juce::Label::textColourId,muted);
    addAndMakeVisible(c->box);addAndMakeVisible(c->name);
    return *c;
}

void GuitarEditor::showPage(int p){
    page=juce::jlimit(0,pageCount-1,p);
    for(const auto& slot:slots){
        const juce::String id(slot.id);if(id.isEmpty())continue;
        const bool on=slot.page==page;
        if(auto it=choices.find(id);it!=choices.end()){it->second->box.setVisible(on);it->second->name.setVisible(on);}
        if(auto it=knobs.find(id);it!=knobs.end()){it->second->slider.setVisible(on);it->second->name.setVisible(on);it->second->value.setVisible(on);}
    }
    zoneBar->setVisible(page==keysPage);patternPage->setVisible(page==patterns);pickupSwitch->setVisible(page==tone);
    if(page!=patterns)patternPage->stopPreview();
    tabs->repaint();repaint();
}

void GuitarEditor::resized(){
    const float s=float(getWidth())/float(nativeWidth);
    const auto place=[s](juce::Component& c,float x,float y,float w,float h){c.setBounds(juce::Rectangle<float>(x*s,y*s,w*s,h*s).toNearestInt());};
    // The header: two rows of choices beside the name.
    const auto header=[&](const char* id,float x,float y,float w){place(choices[id]->name,x,y,w,14);place(choices[id]->box,x,y+15,w,30);};
    header("tuning",340,8,236);header("playstyle",584,8,150);header("chord",742,8,242);
    header("scaleRoot",340,58,76);header("scale",424,58,196);header("pattern",628,58,356);
    // PRESET under the name, level with the second row.
    place(presetLabel,20,58,228,14);place(presetMenu,20,73,228,30);place(presetSave,256,73,76,30);
    presetLabel.setFont(jedipalm::readable(font(10.f*s,true),s));
    place(*fretboard,16,116,968,350);
    place(*articulations,16,484,968,56);
    place(*techniques,16,544,968,56);
    place(*keyboard,16,622,968,136);
    place(*tabs,16,772,968,30);
    place(*zoneBar,16,pageTop+8,968,72);
    place(*patternPage,16,pageTop,968,300);
    place(*pickupSwitch,16,pageTop+12,968.f/3.f,124);
    for(const auto& slot:slots){
        const juce::String id(slot.id);if(id.isEmpty())continue;
        const float width=968.f/float(slot.columns),x=16.f+float(slot.column)*width,y=pageTop+12+(slot.page==keysPage?84.f:float(slot.row)*rowHeight);
        if(auto it=choices.find(id);it!=choices.end()){place(it->second->name,x+14,y+30,width-28,14);place(it->second->box,x+14,y+48,width-28,32);continue;}
        auto& k=*knobs[id];
        place(k.name,x,y+4,width,16);place(k.slider,x+width*.5f-38,y+24,76,76);place(k.value,x,y+104,width,18);
        k.name.setFont(jedipalm::readable(font(10.5f*s,true),s));k.value.setFont(jedipalm::readable(font(12.f*s),s));
    }
    for(auto& [id,c]:choices)c->name.setFont(jedipalm::readable(font(10.f*s,true),s));
}

int GuitarEditor::headingKey() const {
    const auto st=processor.settings();
    return ((st.tuning*2+st.keyBase/12)*14+st.scale)*12+st.scaleRoot+(st.fretMap?100000:0);
}

void GuitarEditor::paint(juce::Graphics& g){
    const float s=float(getWidth())/float(nativeWidth);
    jedipalm::SteelLook::paintPanel(g,getLocalBounds());
    const auto st=processor.settings();const auto& t=guitar::tuning(st.tuning);
    // The name in light steel lettering on its shadow, a lit lime rule under
    // it, what it is beside it; PRESET below.
    const auto name=juce::Rectangle<float>(20*s,2*s,300*s,50*s);
    const auto headingText=headingFont(46*s);g.setFont(headingText);
    g.setColour(juce::Colours::black.withAlpha(.65f));g.drawText("GUITAR",name.translated(0,2.f*s),juce::Justification::centredLeft);
    g.setGradientFill(juce::ColourGradient(juce::Colours::white,0,name.getY()+12*s,juce::Colour(0xffa3b3b1),0,name.getBottom()-9*s,false));
    g.drawText("GUITAR",name,juce::Justification::centredLeft);
    g.setColour(lime.withAlpha(.22f));g.fillRoundedRectangle(juce::Rectangle<float>(19.5f*s,46*s,41*s,6.5f*s),3*s);
    g.setColour(lime);g.fillRoundedRectangle(juce::Rectangle<float>(22*s,48*s,36*s,2.5f*s),1.2f*s);
    const float beside=name.getX()+juce::GlyphArrangement::getStringWidth(headingText,"GUITAR")+14*s;
    g.setColour(muted);g.setFont(jedipalm::readable(font(10.5f*s,true),s).withExtraKerningFactor(.06f));
    g.drawText(juce::String(t.strings)+"-STRING MIDI GUITAR",juce::Rectangle<float>(beside,13*s,330*s-beside,28*s),juce::Justification::centredLeft);
    // The neck's bay, a studio light falling into it from above.
    const auto bay=juce::Rectangle<float>(10*s,108*s,980*s,364*s);
    panelBox(g,bay,s);
    {juce::Graphics::ScopedSaveState keep(g);juce::Path clip;clip.addRoundedRectangle(bay,8*s);g.reduceClipRegion(clip);
     juce::FillType light(juce::ColourGradient(juce::Colour(0xff9ad9d4).withAlpha(.06f),bay.getCentreX(),bay.getY(),juce::Colours::transparentWhite,bay.getCentreX()+bay.getWidth()*.55f,bay.getY(),true));
     light.transform=juce::AffineTransform::scale(1.f,.5f,bay.getCentreX(),bay.getY());
     g.setFillType(light);g.fillRect(bay);}
    // The keyboard's zones, named over it.
    g.setFont(jedipalm::readable(font(9.5f*s,true),s));
    const auto label=[&](const juce::String& text,juce::Colour c,float x,float w){g.setColour(c);g.drawFittedText(text,juce::Rectangle<float>(x*s,608*s,w*s,13*s).toNearestInt(),juce::Justification::centredLeft,1,.7f);};
    const float white=968.f/68.f;   // C-2 to G7
    const auto keyX=[&](int key){static constexpr std::array<int,12> w{0,0,1,1,2,3,3,4,4,5,5,6};return 16.f+float(key/12*7+w[size_t(key%12)])*white;};
    label("KEYSWITCHES",lime,keyX(st.keyBase),120);
    label("PICK",amber,keyX(st.keyBase+12),40);
    label("STRINGS "+juce::String(t.strings)+"-1",sky,keyX(st.keyBase+16),90);
    const int lowKey=guitar::keyOfPitch(guitar::lowestNote(t),st),highKey=guitar::keyOfPitch(guitar::highestNote(t),st);
    label("PLAY  "+noteName(lowKey)+" = "+noteName(guitar::lowestNote(t)).toUpperCase()+(st.fretMap?" (LOWEST STRING OPEN)":"")+(st.scale>0?"  /  "+juce::String(guitar::pitchNames[st.scaleRoot])+" "+juce::String(guitar::scales[size_t(st.scale)].name).toUpperCase():""),
          ink.withAlpha(.8f),keyX(lowKey),keyX(highKey)-keyX(lowKey));
    label("TECHNIQUES",violet,keyX(guitar::keys::techniques),100);
    // An engraved line over the pages.
    g.setColour(juce::Colours::black.withAlpha(.55f));g.fillRect(juce::Rectangle<float>(16*s,810*s,968*s,1*s));
    g.setColour(teal.withAlpha(.14f));g.fillRect(juce::Rectangle<float>(16*s,811*s,968*s,1*s));
    // The page's own headings.
    g.setColour(teal.withAlpha(.85f));g.setFont(jedipalm::readable(font(11.f*s,true),s));
    if(page==keysPage){
        g.drawFittedText("VELOCITY ZONES  /  127 IS A PINCH HARMONIC  /  DRAG A LINE TO MOVE IT, DOUBLE-CLICK FOR THE DEFAULTS",juce::Rectangle<float>(20*s,(pageTop-2)*s,960*s,14*s).toNearestInt(),juce::Justification::centredLeft,1,.8f);
        g.setColour(muted);g.setFont(jedipalm::readable(font(10.5f*s),s));
        const int b=st.keyBase;
        g.drawFittedText("KEYSWITCHES "+noteName(b)+" TO "+noteName(b+11)+"\nPICK DOWN, UP, CHOKE, SCRAPE "+noteName(b+12)+" TO "+noteName(b+15)
                         +"\nFORCE STRING "+juce::String(t.strings)+" TO 1  "+noteName(b+16+guitar::maxStrings-t.strings)+" TO "+noteName(b+23)
                         +"\nTECHNIQUES "+noteName(guitar::keys::techniques)+" TO "+noteName(guitar::keys::techniques+7)
                         +"\nCC1 VIBRATO  /  CC2 PALM MUTE  /  CC64 SUSTAIN",
                         juce::Rectangle<float>(16*s+968*s*.75f,(pageTop+112)*s,230*s,100*s).toNearestInt(),
                         juce::Justification::topLeft,6,.85f);
    }
    // The foot: what the source is, and the last note it played.
    const auto foot=juce::Rectangle<float>(10*s,1142*s,980*s,42*s);
    panelBox(g,foot,s);
    g.setColour(muted);g.setFont(jedipalm::readable(font(10.5f*s),s));
    g.drawFittedText(processor.portOpen()?"Clicks reach your DAW as MIDI input \"JediPalm Guitar\", so they record  /  shift-click a pinch, option-click a palm mute"
                                         :"Modelled strings  /  shift-click a pinch, option-click a palm mute",
                     foot.reduced(12*s,0).withTrimmedRight(380*s).toNearestInt(),juce::Justification::centredLeft,1,.75f);
    const bool flash=juce::Time::getMillisecondCounterHiRes()-rejectedAt<1200;
    g.setColour(flash?juce::Colour(0xffff8a5c):ink);g.setFont(jedipalm::readable(font(11.f*s,true),s));
    g.drawText(flash?"NOTE OUT OF RANGE FOR THIS TUNING":status,foot.reduced(12*s,0).withTrimmedLeft(600*s),juce::Justification::centredRight);
}

void GuitarEditor::timerCallback(){
    processor.pumpPresses(juce::Time::getMillisecondCounterHiRes());
    const auto& t=tuningOf(processor);
    juce::String sounding;
    for(int i=0;i<guitar::maxStrings;++i){const int note=processor.engine.view[size_t(i)].note.load();
        if(note>=0&&i<t.strings){sounding=noteName(note)+"  STRING "+juce::String(i+1)+"  FRET "+juce::String(juce::jmax(0,note-t.open[size_t(i)]));break;}}
    if(sounding.isNotEmpty())status=sounding+"  VELOCITY "+juce::String(processor.engine.lastVelocity.load());
    const int rejected=processor.engine.rejected.load();
    if(rejected!=lastRejected){lastRejected=rejected;rejectedAt=juce::Time::getMillisecondCounterHiRes();}
    // The last key played, for the keys' demos.
    for(int k=0;k<128;++k){
        const bool down=held(processor,k);
        if(down&&!wasDown[size_t(k)]&&keyboard->zoneOf(k)==Keyboard::playable)lastPlayed=k;
        wasDown[size_t(k)]=down;
    }
    if(const auto shown=shownPreset();shown!=presetMenu.getButtonText())presetMenu.setButtonText(shown);   // a chain loaded or saved names it too
    articulations->tick();techniques->tick();
    // The pans and take two's timing and detune only mean something double tracked.
    const float takeTwo=processor.settings().doubleTrack!=0?1.f:.38f;
    for(const char* id:{"panLeft","panRight","tightness","detune"}){auto& k=*knobs[id];k.slider.setAlpha(takeTwo);k.name.setAlpha(takeTwo);k.value.setAlpha(takeTwo);}
    // NECK BLEND is heard with the switch on BOTH.
    const float blend=processor.settings().pickup==1?1.f:.38f;
    {auto& k=*knobs["pickupBlend"];k.slider.setAlpha(blend);k.name.setAlpha(blend);k.value.setAlpha(blend);}
    if(page==tone)pickupSwitch->repaint();
    fretboard->repaint();articulations->repaint();techniques->repaint();keyboard->repaint();
    if(page==keysPage)zoneBar->repaint();
    if(page==patterns)patternPage->repaint();
    // The headings name the strings, the keys and the scale.
    const int key=headingKey();
    if(key!=lastHeading){lastHeading=key;repaint();}
    else repaint(juce::Rectangle<int>(0,juce::roundToInt(1138*float(getWidth())/nativeWidth),getWidth(),getHeight()));
}

// ── PRESET ────────────────────────────────────────────────────────────────
juce::String GuitarEditor::shownPreset() const {
    const auto name=processor.getUserPresetName();
    return name.isEmpty()?juce::String(guitar::presets::sessionName):name;
}
void GuitarEditor::loadPreset(const guitar::presets::Preset& p){
    guitar::presets::apply(processor,p);
    presetMenu.setButtonText(shownPreset());repaint();
}
// Init, the factory presets by what they play, the player's own, then saving.
void GuitarEditor::showPresetMenu(){
    namespace gp=guitar::presets;
    const auto current=processor.getUserPresetName();
    juce::PopupMenu m;m.setLookAndFeel(&look);
    m.addItem(1,gp::factory[0].name,true,current==gp::factory[0].name);
    for(const juce::String group:gp::groups){
        m.addSectionHeader(group);
        for(size_t i=1;i<gp::factory.size();++i)if(group==gp::factory[i].group)m.addItem(int(i)+1,gp::factory[i].name,true,current==gp::factory[i].name);
    }
    const auto files=gp::list(presetRoot);
    m.addSectionHeader("User");
    for(int i=0;i<files.size();++i)m.addItem(1000+i,files[i].getFileNameWithoutExtension(),true,current==files[i].getFileNameWithoutExtension());
    if(files.isEmpty())m.addItem(-1,"Save the tab to add your own",false);
    m.addSeparator();
    m.addItem(900,"Save as...");m.addItem(901,"Open presets folder");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetMenu),[safe=juce::Component::SafePointer<GuitarEditor>(this),files](int id){
        if(!safe)return;
        gp::Preset p;
        if(id>=1&&id<=int(gp::factory.size())){if(gp::factoryPreset(safe->processor.state,id-1,p).wasOk())safe->loadPreset(p);}
        else if(id>=1000&&id-1000<files.size()){
            const auto result=gp::load(files[id-1000],safe->processor.state,p);
            if(result.failed()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"GUITAR preset",result.getErrorMessage()+"\nYour current settings have been kept.","OK",safe.getComponent());return;}
            safe->loadPreset(p);
        }
        else if(id==900)safe->askPresetName();
        else if(id==901){auto folder=gp::directory(safe->presetRoot);if(folder.createDirectory().wasOk())folder.revealToUser();}
    });
}
// SAVE: a name for it, and a question before it replaces one of the same name.
void GuitarEditor::askPresetName(){
    namespace gp=guitar::presets;
    const auto current=processor.getUserPresetName();
    // A factory preset, changed and saved, becomes one of the player's own under a name of its own.
    const juce::String suggested=current.isEmpty()?juce::String("My guitar"):gp::factoryIndex(current)>=0?"My "+current:current;
    auto* w=new juce::AlertWindow("Save GUITAR preset","Name this preset. It keeps every control on the tab, the velocity zones and the articulation and overlap lit; your keyswitch setup and note map stay as they are.",
                                  juce::MessageBoxIconType::NoIcon,this);
    w->addTextEditor("name",suggested);
    w->addButton("Save",1,juce::KeyPress(juce::KeyPress::returnKey));w->addButton("Cancel",0,juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(true,juce::ModalCallbackFunction::create([safe=juce::Component::SafePointer<GuitarEditor>(this),w](int result){
        if(!safe||result!=1)return;
        const auto name=gp::legalName(w->getTextEditorContents("name"));
        if(name.isEmpty())return;
        if(!gp::fileFor(name,safe->presetRoot).existsAsFile()){safe->savePreset(name);return;}
        juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,"GUITAR preset",
            "You already have a GUITAR preset called \""+name+"\".\n\nReplace it with the tab as it is now?","Replace","Cancel",safe.getComponent(),
            juce::ModalCallbackFunction::create([safe,name](int replace){if(safe&&replace==1)safe->savePreset(name);}));
    }),true);
}
void GuitarEditor::savePreset(const juce::String& name){
    namespace gp=guitar::presets;
    const auto result=gp::save(gp::capture(processor,name),gp::fileFor(name,presetRoot));
    if(result.failed()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"GUITAR preset not saved",result.getErrorMessage(),"OK",this);return;}
    processor.setUserPresetName(name);presetMenu.setButtonText(shownPreset());
}
