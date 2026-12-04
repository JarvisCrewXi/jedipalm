#include "Engine.h"
#include <algorithm>
#include <cmath>

namespace guitar {
namespace {
constexpr float pi=3.14159265358979f;
constexpr int mask=Engine::lineSize-1;
constexpr int stiffSections=4;
// Calibrated against the DI the captures were trained on (Samples/CH1_DI.wav,
// whose isolated picks peak around -10 to -15 dBFS and whose loudest reach
// -5): a velocity-100 open pick peaks near -10 dBFS, 127 near -6.
// guitar_check holds it there.
constexpr float outputGain=.375f;
std::uint32_t step(std::uint32_t& s) noexcept {s^=s<<13;s^=s>>17;s^=s<<5;return s;}
float uniform(std::uint32_t& s) noexcept {return float(step(s)>>8)*(1.f/8388608.f)-1.f;}   // -1..1
float unit(std::uint32_t& s) noexcept {return uniform(s)*.5f+.5f;}                        // 0..1
float smooth(float x) noexcept {x=std::clamp(x,0.f,1.f);return x*x*(3.f-2.f*x);}
float lerpLog(float a,float b,float t) noexcept {return std::exp(std::log(a)+(std::log(b)-std::log(a))*t);}
float smoother(float t) noexcept {t=std::clamp(t,0.f,1.f);return t*t*t*(t*(6.f*t-15.f)+10.f);}
// A finger sliding along the neck moves smoothly, but the string sits on one
// fret wire and then the next: the pitch steps a fret at a time, with a
// little bend between as the finger nears the wire.
float fretted(float x) noexcept {const float k=std::floor(x),f=x-k;return .86f*(k+smooth((f-.5f)/.22f+.5f))+.14f*x;}
// The mute each articulation stands for, and how a string decays at each mute.
// Measured on the captures' DI: a palm grips the string, which falls fast for
// a few tens of milliseconds, then leaves a quiet ring that dies slower.
constexpr std::array<float,articulationCount> muteOf{0.f,.4f,.62f,.82f,1.f,0.f,0.f};
constexpr std::array<float,5> mutePoint{0.f,.4f,.62f,.82f,1.f};
constexpr std::array<float,5> muteDecay{0.f,.5f,.26f,.14f,.035f};   // the grip's T60 in seconds; open is the string's own
constexpr std::array<float,5> muteTail{0.f,2.2f,1.2f,.6f,.035f};    // the ring it leaves
constexpr std::array<float,5> muteHold{0.f,.08f,.06f,.045f,0.f};    // how long the grip lasts
constexpr std::array<float,5> muteBright{0.f,.58f,.68f,.76f,.82f};  // the loss filter's pole: more is darker; open is the string's own
// The phase delay of a first-order allpass (a + 1/z)/(1 + a/z) at w.
float allpassDelay(float a,float w) noexcept {const float s=std::sin(w),c=std::cos(w);return -(std::atan2(-s,a+c)-std::atan2(-a*s,1.f+a*c))/w;}
// A string's stiffness, B in f(n) = n f0 sqrt(1 + B n^2): measured on the
// captures' open E2 (1.25e-4), A2 (7.3e-5) and D3 (3.1e-5); the thick low
// strings of an 8-string grow slower; plain strings have a little. A shorter
// (fretted) string is stiffer, by 2^(fret/12), up to 2.2e-4: any more and high
// on the wound strings the overtones run so sharp that a power chord, through
// gain, sounds out of tune.
float stiffnessOf(int open,int fret) noexcept {
    const float b=open<40?1.25e-4f*std::pow(2.f,float(40-open)/10.f):std::max(1.2e-5f,1.25e-4f*std::pow(2.f,-float(open-40)/4.5f));
    return std::min(std::max(b,2.2e-4f),b*std::pow(2.f,float(std::clamp(fret,0,maxFret))/12.f));
}
// Four allpasses in series, the coefficient chosen so the loop's overtones 2,
// 3, 4 and 6 land where the stiffness puts them, counting the loss filter's
// own delay (`bright`, its pole), which stretches them too. A partial sits
// where w (d + D(w)) = 2 pi n, d the fixed delay that tunes the fundamental.
float dispersionFor(float period,float stiffness,float bright) noexcept {
    const float w1=2.f*pi/period;
    const auto delay=[&](float a,float w){return std::atan2(bright*std::sin(w),1.f-bright*std::cos(w))/w+float(stiffSections)*allpassDelay(a,w);};
    const auto error=[&](float a){
        const float d=period-delay(a,w1);float e=0;
        for(const int n:{2,3,4,6}){
            if(w1*float(n)>2.6f)break;
            float w=w1*float(n);
            for(int i=0;i<4;++i)w=2.f*pi*float(n)/(d+delay(a,w));
            const float got=1731.234f*std::log(w/(w1*float(n))),want=865.617f*std::log((1.f+stiffness*float(n*n))/(1.f+stiffness));
            e+=(got-want)*(got-want);
        }
        return e;};
    // Never so much delay that the string's own delay runs short: the
    // allpasses together keep under a quarter of the period.
    const float k=std::max(1.f,period*.25f/float(stiffSections));
    float lo=std::max(-.95f,(1.f-k)/(1.f+k)),hi=.5f;
    constexpr float g=.381966f;
    float m1=lo+(hi-lo)*g,m2=hi-(hi-lo)*g,e1=error(m1),e2=error(m2);
    for(int i=0;i<18;++i){
        if(e1<e2){hi=m2;m2=m1;e2=e1;m1=lo+(hi-lo)*g;e1=error(m1);}
        else{lo=m1;m1=m2;e1=e2;m2=hi-(hi-lo)*g;e2=error(m2);}
    }
    return .5f*(lo+hi);
}
}

void Engine::prepare(double r,int maximumBlock){
    rate=r>0?r:48000;juce::ignoreUnused(maximumBlock);
    lines.assign(size_t(maxVoices)*2*size_t(lineSize),0.f);
    for(int i=0;i<maxVoices;++i){
        voices[size_t(i)].line=lines.data()+size_t(2*i)*size_t(lineSize);
        voices[size_t(i)].twinLine=lines.data()+size_t(2*i+1)*size_t(lineSize);
    }
    // The pickup and its cable: a resonant low-pass near 2.5 kHz, then the
    // cable's own pole, so the top falls away as steeply as a real DI's.
    cable=float(1-std::exp(-2*3.14159265358979*2600./rate));
    tunedPickup=-1;tunePickup();
    reset();
}

// The pickup's resonance with the cable, by the switch: the bridge humbucker
// peaks at 2.2 kHz, the neck one lower and softer (1.9 kHz), so with its
// deeper comb it sounds round and warm; both together, in parallel, halve the
// inductance, so the peak rises to about 3 kHz and flattens, the glassy
// middle position. The tone knob is a
// capacitor across them: open at 10, down to a 350 Hz roll-off at 0.
void Engine::tunePickup() noexcept {
    const int which=std::clamp(settings.pickup,0,2);
    if(which==tunedPickup&&neckShare==tunedShare&&settings.tone==tunedTone)return;
    tunedPickup=which;tunedShare=neckShare;tunedTone=settings.tone;
    const double b=neckShare,both=which==1?1-std::abs(2*b-1):0.;
    const double single=2200-300*b,singleQ=1-.25*b;
    const double fc=std::min(single+(3000-single)*both,rate*.42),q=singleQ+(.8-singleQ)*both;
    const double w=2*3.14159265358979*fc/rate,alpha=std::sin(w)/(2*q),cw=std::cos(w),a0=1+alpha;
    for(auto& p:pickup){p.b0=float((1-cw)/2/a0);p.b1=float((1-cw)/a0);p.b2=p.b0;p.a1=float(-2*cw/a0);p.a2=float((1-alpha)/a0);}
    const double tone=std::clamp(double(settings.tone),0.,1.);
    toneCoef=tone>=.995?1.f:float(1-std::exp(-2*3.14159265358979*std::min(350.*std::pow(20000./350.,std::pow(tone,1.5)),rate*.45)/rate));
}

void Engine::reset() noexcept {
    clock=0;perform.reset();
    for(auto& v:voices){auto* line=v.line;auto* twin=v.twinLine;v=Voice{};v.line=line;v.twinLine=twin;}
    std::fill(lines.begin(),lines.end(),0.f);
    for(auto& take:grains)for(auto& g:take)g=Grain{};
    for(auto& p:pickup)p.z1=p.z2=0;
    dcIn.fill(0);dcOut.fill(0);cableState.fill(0);toneState.fill(0);
    bend=bendTarget=vibrato=vibratoTarget=vibratoNow=vibratoPhase=vibratoWander=0;muteDepth=-1;
    bendFrom.fill(0);bendTo.fill(0);bendPos.fill(1);bendStep.fill(0);stringBend.fill(0);rawDown.fill(false);
    for(auto& k:keysDown)k=0;
    for(auto& s:view){s.note=-1;s.level=0;}
}

// A string has at most one note sounding and one waiting to start (humanized,
// strummed or take 2's late pick); the waiting one is the newer.
Engine::Voice* Engine::sounding(int take,int string,const Voice* except) noexcept {
    auto* pair=&voices[size_t((take*maxStrings+string)*slotsPerString)];
    for(int i=0;i<slotsPerString;++i)if(pair[i].active&&!pair[i].waiting&&!pair[i].cutting&&&pair[i]!=except)return &pair[i];
    return nullptr;
}

Engine::Voice* Engine::queued(int take,int string) noexcept {
    auto* pair=&voices[size_t((take*maxStrings+string)*slotsPerString)];
    for(int i=0;i<slotsPerString;++i)if(pair[i].active&&pair[i].waiting)return &pair[i];
    return nullptr;
}

Engine::Voice* Engine::current(int take,int string) noexcept {
    if(auto* v=queued(take,string))return v;
    return sounding(take,string);
}

Engine::Voice* Engine::fresh(int take,int string) noexcept {
    auto* pair=&voices[size_t((take*maxStrings+string)*slotsPerString)];
    for(int i=0;i<slotsPerString;++i)if(!pair[i].active)return &pair[i];
    // Both busy: the one already fading out makes way.
    for(int i=0;i<slotsPerString;++i)if(pair[i].cutting){pair[i].active=false;return &pair[i];}
    pair[0].active=false;return &pair[0];
}

// The filters are tuned at 48 kHz: a one-pole's pole at another rate, so
// the string sounds the same at any rate.
float Engine::poleAt(float pole) const noexcept {return std::pow(std::clamp(pole,0.f,.9999f),float(48000./rate));}

float Engine::periodFor(const Voice& v,float cents) const noexcept {
    const float semis=float(v.note-69)+(settings.fineCents+cents)*.01f+v.detune+bend+vibratoNow+slideOf(v)+stringBend[size_t(v.string)]+v.glide+v.drift+v.sag;
    const double f=double(settings.a4)*std::pow(2.,double(semis)/12.);
    return float(std::clamp(rate/f,4.,double(lineSize-8)));
}

// A slide steps over the frets; SLIDE OUT's fall is a finger lifting as it
// goes, too light and too fast to catch them, so it glides.
float Engine::slideOf(const Voice& v) const noexcept {
    const float slide=v.slideFrom*(1.f-smoother(v.slidePos)),fall=v.fallDepth*v.fallPos*v.fallPos;
    return (std::abs(slide)<1e-6f?0.f:v.fretless?slide:fretted(slide))+fall;
}

// Each fret wire a sliding string crosses takes a little of its swing and ticks.
void Engine::fretTick(Voice& v) noexcept {
    const float x=v.slideFrom*(1.f-smoother(v.slidePos));
    const int step=int(std::floor(x+.5f));
    if(step==v.fretStep)return;
    v.fretStep=step;
    const int n=std::min(lineSize-1,int(v.period)+4);
    for(int k=1;k<=n;++k){v.line[(v.write-k)&mask]*=.985f;v.twinLine[(v.write-k)&mask]*=.985f;}
    if(v.take<(settings.doubleTrack!=0?2:1))grain(v.take,5,settings.noise*.02f*(.4f+.6f*v.velocity),5.f,v.random^std::uint32_t(step*7919+v.string));
}

float Engine::loopFor(Voice& v) const noexcept {
    // The loss filter and the stiffness allpasses delay the fundamental a
    // little: that much comes off each polarization's delay.
    const auto lagOf=[&](double period){
        const float w=2.f*pi/float(period);
        return std::atan2(v.bright*std::sin(w),1.f-v.bright*std::cos(w))/w+float(stiffSections)*allpassDelay(v.stiff,w);};
    v.lag=lagOf(v.period);v.twinLag=lagOf(v.twinPeriod);
    v.twinLoop=std::pow(10.f,-3.f*float(v.twinPeriod)/(v.decay*v.twinDecay*float(rate)));
    return std::pow(10.f,-3.f*float(v.period)/(v.decay*float(rate)));
}

void Engine::lossFor(Voice& v,float mute) const noexcept {
    const double f=double(settings.a4)*std::pow(2.,double(v.note-69)/12.);
    // Open strings ring for many seconds (the captures' A2 falls about 5.5 dB
    // a second, its fundamental slower still); a fingertip damps a fretted
    // note more than the nut does.
    float open=float(std::clamp(11.*std::pow(110./f,.35),2.2,16.));
    if(v.fret>0)open*=.62f;
    if(v.fretless)open*=2.6f;   // no fret wire, a finger on the wood: the note sings on
    mute=std::clamp(mute,0.f,1.f);
    int k=0;while(k<3&&mute>mutePoint[size_t(k+1)])++k;
    const float t=(mute-mutePoint[size_t(k)])/(mutePoint[size_t(k+1)]-mutePoint[size_t(k)]);
    float decay=lerpLog(k==0?open:muteDecay[size_t(k)],muteDecay[size_t(k+1)],t);
    v.tail=mute>0?lerpLog(k==0?open:muteTail[size_t(k)],muteTail[size_t(k+1)],t):0.f;
    v.hold=mute>0?(k==0?0.f:muteHold[size_t(k)])+((muteHold[size_t(k+1)])-(k==0?0.f:muteHold[size_t(k)]))*t:0.f;
    // Overtones die faster than the fundamental, about as the square of
    // their number (the captures' A2: 3.5 + 0.045 n^2 dB a second).
    const float openPole=float(std::clamp(.26*std::pow(110./f,.3),.1,.45))+(v.soft?.08f:0.f)+(v.fretless?.06f:0.f);
    const float from=k==0?openPole:muteBright[size_t(k)];
    float bright=from+(muteBright[size_t(k+1)]-from)*t;
    if(v.articulation==Natural){decay*=1.6f;bright=.26f;}   // a harmonic rings long and glassy
    if(v.articulation==Pinch)bright=.12f;
    v.decayTarget=decay;v.brightTarget=poleAt(bright);
}

// One period of the pick's shape, written into the string behind its read
// point, so the first sample out is the pick itself: no onset delay at all.
// `add` lays it over what the string already plays (a hammer-on's tap).
void Engine::excite(Voice& v,float amount,int harmonic,bool add,bool pick) noexcept {
    // As long as the delay the loop reads (the period less the filters' own delay).
    const int length=std::max(4,int(std::lround(v.period-double(v.lag))));
    // Where the pick meets the string changes a little every stroke, and with it the tone.
    const float beta=std::clamp(.115f+.035f*uniform(v.random)+(v.up?.012f:0.f),.06f,.2f);
    const float pattern=float(length)/float(std::max(1,harmonic));
    const float noiseMix=v.articulation==Dead?.65f:v.articulation==Natural||v.hammer?0.f:.16f+.12f*v.velocity;
    float coefficient=std::clamp(.2f+.5f*v.velocity+.25f*(settings.pickAttack-.5f),.06f,.95f);
    if(v.soft)coefficient*=.72f;
    if(v.hammer)coefficient*=.45f;   // a fingertip, not a pick
    coefficient*=1.f-.4f*v.mute;
    if(v.articulation==Natural)coefficient=.16f;
    if(v.articulation==Pinch)coefficient=std::min(.97f,coefficient*1.15f);
    coefficient*=(v.up?1.06f:1.f)*(1.f+.1f*uniform(v.random));   // an upstroke's thinner edge; no two picks alike
    coefficient=1.f-poleAt(1.f-std::clamp(coefficient,.04f,.97f));
    // A pick's velocity profile on the string: a zero-mean pulse as wide as
    // the pick's distance from the bridge, some noise, then two poles of
    // brightness (a real DI's attack centres well under 1 kHz).
    struct Low { float a=0,b=0; };
    const auto shape=[&](int n,Low& low,std::uint32_t& random){
        const float phase=std::fmod(float(n),pattern)/pattern;
        float pulse=phase<beta?1.f:-beta/(1.f-beta);
        if(harmonic>1)pulse=.88f*pulse+.12f*(float(n)/float(length)<beta?1.f:-beta/(1.f-beta));   // a little of the fundamental under a harmonic
        const float raw=(1.f-noiseMix)*pulse+noiseMix*uniform(random);
        low.a+=coefficient*(raw-low.a);low.b+=coefficient*(low.a-low.b);return low.b;
    };
    // Once round to settle the filter, once to measure, once to write: the
    // same random sequence each time.
    Low low;for(int n=0;n<length;++n)shape(n,low,v.random);
    const std::uint32_t seed=v.random;const Low settled=low;
    float mean=0,peakValue=1e-9f;
    for(int n=0;n<length;++n){const float x=shape(n,low,v.random);mean+=x;peakValue=std::max(peakValue,std::abs(x));}
    mean/=float(length);
    v.random=seed;low=settled;
    const float scale=amount/std::max(1e-9f,peakValue)*(v.up?-1.f:1.f);
    // The pick's click: the edge scraping off the winding, a few
    // milliseconds of bright noise (the captures' attacks carry 6 dB more
    // above 4 kHz than the ring after them; a muted note's more still).
    const int click=pick?std::min(length,std::max(2,int(rate*(.0012+.0014*double(v.velocity))))):0;
    const float clickAmount=v.articulation==Natural||v.hammer?0.f:(.06f+.4f*settings.pickAttack)*v.velocity*amount*(1.f+1.2f*v.mute)*(harmonic>1?.5f:1.f)*2.f*std::clamp(settings.pickNoise,0.f,1.f);
    const int base=v.write-length;
    // A pinch: the thumb grazes the string just after the pick, on a node of
    // one harmonic, and kills what moves there. What rings is that harmonic,
    // its own overtones and a breath of the rest, a squeal above the note.
    std::array<float,48> squeal{};std::array<float,48> phase{};int partials=0;
    if(harmonic>1){
        partials=std::min(48,std::max(harmonic*4,int(float(length)*.45f)));
        float peakSine=1e-9f;
        for(int m=1;m<=partials;++m){
            const int over=m/harmonic;
            squeal[size_t(m-1)]=m%harmonic==0?std::array<float,5>{1.f,.55f,.3f,.17f,.09f}[size_t(std::min(over,5)-1)]
                                             :(.07f/std::sqrt(float(m)))*(m<harmonic?.6f:1.f);
            phase[size_t(m-1)]=m%harmonic==0?0.f:2.f*pi*unit(v.random);
        }
        for(int n=0;n<length;++n){float x=0;for(int m=1;m<=partials;++m)x+=squeal[size_t(m-1)]*std::sin(2.f*pi*float(m*n)/float(length)+phase[size_t(m-1)]);peakSine=std::max(peakSine,std::abs(x));}
        for(int m=0;m<partials;++m)squeal[size_t(m)]*=amount/peakSine*(v.up?-1.f:1.f);
    }
    float previous=0;
    for(int n=0;n<length;++n){
        float x=0;
        if(partials>0)for(int m=1;m<=partials;++m)x+=squeal[size_t(m-1)]*std::sin(2.f*pi*float(m*n)/float(length)+phase[size_t(m-1)]);
        else x=(shape(n,low,v.random)-mean)*scale;
        if(n<click){const float noise=uniform(v.random);x+=(noise-.6f*previous)*clickAmount*(1.f-float(n)/float(click));previous=noise;}
        auto& slot=v.line[(base+n)&mask];slot=add?slot+x:x;
        auto& twin=v.twinLine[(base+n)&mask];twin=add?twin+x*v.twinLevel:x*v.twinLevel;
    }
}

void Engine::start(Voice& v,const Command& c) noexcept {
    // The string may still be moving from its last note: the new one takes
    // that motion over (a pick meets a ringing string, the fret changes
    // under it) instead of starting from stillness.
    Voice* was=sounding(v.take,v.string,&v);
    v.waiting=false;v.startAt=-1;v.sag=v.sagTarget=0;v.releasing=false;v.cutting=false;v.fade=1;v.fadeStep=0;v.envelope=1e-3f;
    v.note=c.note;v.fret=c.fret;v.articulation=c.articulation;v.up=c.up;v.soft=c.soft;v.fretless=c.fretless;v.velocity=c.velocity;
    v.random=c.seed?c.seed:1u;v.slideFrom=0;v.slidePos=1;v.last=v.twinLast=0;v.hammer=c.hammer;v.onsetLevel=0;v.swell=1;v.swellLeft=0;
    v.fallDepth=0;v.fallPos=1;v.fallStep=0;v.ap.fill(0);v.twinAp.fill(0);
    v.mute=c.muteDepth>=0?c.muteDepth:muteOf[size_t(c.articulation)];
    // SLIDE IN: from a few frets below, quickly, as a finger arrives.
    if(c.slideIn>0){v.slideFrom=-c.slideIn;v.slidePos=0;v.fretStep=int(std::floor(v.slideFrom+.5f));v.slideStep=float(chunk)/std::max(1.f,std::clamp(settings.slideMs*.9f,40.f,140.f)*.001f*float(rate));}
    std::uint32_t r=v.random^0x2c1b3c6du;
    const float hard=v.velocity*v.velocity;
    // A hard pick stretches the string: it starts sharp and settles (the
    // captures' hard A2 +5 cents falling over 100 ms; E2 about +20 over 50).
    const float sharp=c.hammer?0.f:std::max(1.5f,std::clamp(5.f+3.f*float(45-c.note),1.5f,26.f)*hard)*(1.f+.3f*v.mute)*(.8f+.4f*unit(r));
    v.glide=sharp*.01f-c.scoop;
    v.glideFall=std::exp(-float(chunk)/(std::clamp(50.f+10.f*float(c.note-40),40.f,120.f)*.001f*float(rate)));
    // A scoop: the finger presses a little flat and bends into the note.
    if(c.scoop>0)v.glideFall=std::exp(-float(chunk)/((35.f+45.f*unit(r))*.001f*float(rate)));
    // A fretting finger is never quite still, but only by a fraction of a
    // cent, slowly: more and two strings in octaves beat out of tune. An open
    // string has no finger on it at all.
    v.driftDepth=c.fret>0?.0045f*(.6f+.8f*unit(r)):0.f;v.driftRate=.18f+.35f*unit(r);v.driftPhase=2.f*pi*unit(r);v.drift=v.driftDepth*std::sin(v.driftPhase);
    // The two polarizations: the main one in tune, the other a sixth as strong
    // or so and under a tenth of a hertz from it, so they swell over seconds.
    // Further apart they beat like a piano's paired strings, a chorus no
    // guitar has. Under the palm they die together.
    v.twinLevel=v.mute>.9f?0.f:.11f+.09f*unit(r);
    const double f0=double(settings.a4)*std::pow(2.,double(c.note-69)/12.);
    const float spread=float(1200.*std::log2(1.+(.035+.07*double(unit(r)))/f0));
    v.cents=uniform(r)*(c.fret>0?.45f:.15f);v.twinCents=v.cents+(r&1u?spread:-spread);   // a finger never frets quite the same twice
    v.twinDecay=v.mute>.3f?1.f:1.3f;
    v.period=periodFor(v,v.cents);v.twinPeriod=periodFor(v,v.twinCents);v.periodStep=v.twinPeriodStep=0;
    lossFor(v,v.mute);v.decay=v.decayTarget;v.bright=v.brightTarget;
    v.stiff=dispersionFor(float(v.period),stiffnessOf(tuning(settings.tuning).open[size_t(v.string)],c.fret),v.bright);v.loop=loopFor(v);
    v.age=0;v.tailAt=int(double(v.hold)*rate);
    // The attack: a pick's note builds over its first milliseconds (the
    // captures' hard picks start 5 dB down and peak at about 20 ms), and a
    // hard one blooms a little over where it settles.
    v.build=(.44f*hard+.12f)*(c.hammer?.3f:1.f)*(c.articulation==Pinch?.3f:1.f)*(.85f+.3f*unit(r));v.buildFall=std::exp(-float(chunk)/((5.f+6.f*v.velocity)*.001f*float(rate)));
    v.bloom=(v.mute<.3f?.22f:.12f)*hard*(c.articulation==Pinch?.5f:1.f);v.bloomFall=std::exp(-float(chunk)/(.018f*float(rate)));
    if(c.fretless){v.build=std::min(.7f,v.build+.18f);v.buildFall=std::exp(-float(chunk)/(.024f*float(rate)));v.bloom*=.5f;}   // a fingertip on wood: it swells in
    v.attack=(1.f-v.build)*(1.f+v.bloom);v.attackStep=0;
    // Each pickup hears the string where it sits (the bridge humbucker 58 mm
    // from the bridge, the neck one 160), slanted a little toward the bass. A
    // humbucker hears a stretch of string, so its comb is shallow; at the neck,
    // where the swing is wide, the comb's shape tells more. Both are kept, so
    // a ringing note follows the switch.
    const float slant=.03f*float(v.string)/float(maxStrings);
    v.pickupDelay=float(v.period)*(58.f/648.f+slant);v.pickupMix=.38f;
    v.neckDelay=float(v.period)*(160.f/648.f+slant);v.neckMix=.72f;
    // Clear what an old note left where a bent or slid string could read it;
    // a string still ringing hands over what the pick does not stop.
    const int clear=std::min(lineSize,int(std::max(v.period,v.twinPeriod))*4+64);
    int kept=0;
    if(was!=nullptr){
        const float keep=(c.hammer?.8f:.34f)*(1.f-.6f*v.mute)*(was->releasing?.6f:1.f);
        kept=std::min(clear,int(std::max({v.period,v.twinPeriod,was->period,was->twinPeriod}))+16);
        for(int n=1;n<=kept;++n){v.line[(v.write-n)&mask]=was->line[(was->write-n)&mask]*keep;v.twinLine[(v.write-n)&mask]=was->twinLine[(was->write-n)&mask]*keep;}
        for(size_t k=0;k<v.ap.size();++k){v.ap[k]=was->ap[k]*keep;v.twinAp[k]=was->twinAp[k]*keep;}
        v.last=was->last*keep;v.twinLast=was->twinLast*keep;
        v.envelope=std::max(v.envelope,was->envelope*keep);
        was->active=false;
    }
    for(int n=kept+1;n<=clear;++n){v.line[(v.write-n)&mask]=0.f;v.twinLine[(v.write-n)&mask]=0.f;}
    float amount=(.08f+.92f*std::pow(v.velocity,1.5f))/(1.f+.6f*v.twinLevel)*(1.f+.07f*uniform(r));
    if(v.up)amount*=.92f;
    amount*=std::pow(std::max(1.f,float(f0/165.)),.2f);   // the thin strings' sparser overtones peak lower
    amount*=std::pow(std::max(1.f,float(130./f0)),.3f);    // the heavy wound strings drive the pickup harder
    if(v.articulation==Dead)amount*=.5f;
    int harmonic=1;
    // Two octaves up, on every note, so a run of pinches squeals the run's own
    // tune; only the highest notes take a lower one, before it whistles.
    if(v.articulation==Pinch){harmonic=f0*4.<2200.?4:f0*3.<2200.?3:2;amount*=1.15f;}
    if(v.articulation==Natural)amount*=.95f;
    if(v.hammer)amount*=.5f;
    excite(v,amount,harmonic,kept>0,true);
    // The pick's tick: its edge leaving the string, a few milliseconds of
    // bright noise over the note, as loud as PICK NOISE asks.
    if(v.articulation!=Natural&&!v.hammer&&v.take<(settings.doubleTrack!=0?2:1))
        grain(v.take,6,std::clamp(settings.pickNoise,0.f,1.f)*.2f*(.15f+.85f*v.velocity)*(1.f+.5f*v.mute),3.f+5.f*v.velocity,v.random^0x5bd1u);
}

void Engine::release(Voice& v,bool fast) noexcept {
    if(v.releasing&&!fast)return;
    v.releasing=true;v.releaseDelay=-1;v.tail=0;
    // A finger lifting off a fret damps the string within a few tens of
    // milliseconds and lets it sag a few cents flat as the pressure goes.
    // FRETLESS lets a line's notes ring on, so the next can glide out of them.
    const float hold=fast?.02f:v.fretless?.9f:.055f+.04f*unit(v.random);
    if(!fast&&v.fret>0&&!v.fretless)v.sagTarget=-(.05f+.07f*unit(v.random));
    if(v.fretless&&!fast){v.decayTarget=std::min(v.decayTarget,hold);return;}
    v.decayTarget=std::min(v.decayTarget,hold);v.brightTarget=std::max(v.brightTarget,poleAt(.6f));
}

void Engine::legato(Voice& v,const Command& c,bool slide) noexcept {
    const float was=float(v.note)+slideOf(v);
    v.note=c.note;v.fret=c.fret;v.releasing=false;v.releaseDelay=-1;v.fallDepth=0;v.fallPos=1;
    v.sag=v.sagTarget=0;
    if(c.fretless){
        // FRETLESS: the finger glides the whole way, no wires to step over;
        // wider leaps take a little longer, and the note sings on.
        v.fretless=true;v.slideFrom=was-float(c.note);v.slidePos=0;
        v.slideStep=float(chunk)/std::max(1.f,std::clamp(settings.slideMs*(.8f+.07f*std::abs(v.slideFrom)),45.f,420.f)*.001f*float(rate));
        v.period=periodFor(v,v.cents);v.twinPeriod=periodFor(v,v.twinCents);v.periodStep=v.twinPeriodStep=0;
        lossFor(v,v.mute);
        v.stiff=dispersionFor(float(v.period),stiffnessOf(tuning(settings.tuning).open[size_t(v.string)],c.fret),v.brightTarget);v.loop=loopFor(v);
        // The line sings on: over the glide the string swells back toward
        // half the level it was picked at (more for a harder key),
        // the motion it has growing, so no new attack is heard. A breath of
        // the finger's pressure marks the note.
        const float target=v.onsetLevel*(.45f+.2f*c.velocity);
        if(v.envelope>1e-5f&&v.envelope<target){
            const float trips=std::max(1.f,float(std::clamp(settings.slideMs*1.6f,120.f,320.f)*.001*rate/v.period));
            v.swell=std::pow(std::min(3.f,target/v.envelope),1.f/trips);v.swellLeft=int(trips*float(v.period))/chunk+1;
        }
        const bool hammered=v.hammer;v.hammer=true;
        excite(v,(.02f+.04f*c.velocity),1,true,false);
        v.hammer=hammered;
        return;
    }
    if(slide){
        v.slideFrom=was-float(c.note);v.slidePos=0;v.fretStep=int(std::floor(v.slideFrom+.5f));
        // Longer slides take a little longer, as a hand travels further.
        v.slideStep=float(chunk)/std::max(1.f,settings.slideMs*(.75f+.08f*std::min(8.f,std::abs(v.slideFrom)))*.001f*float(rate));
    } else {v.slideFrom=0;v.slidePos=1;}
    v.period=periodFor(v,v.cents);v.twinPeriod=periodFor(v,v.twinCents);v.periodStep=v.twinPeriodStep=0;
    lossFor(v,v.mute);
    v.stiff=dispersionFor(float(v.period),stiffnessOf(tuning(settings.tuning).open[size_t(v.string)],c.fret),v.brightTarget);v.loop=loopFor(v);
    if(!slide){
        // A hammer-on lands a fingertip on the string (soft, and it damps the
        // swing a little); a pull-off plucks it as the finger leaves.
        if(c.up){const int n=std::min(lineSize-1,int(v.period)+4);for(int k=1;k<=n;++k){v.line[(v.write-k)&mask]*=.85f;v.twinLine[(v.write-k)&mask]*=.85f;}}
        const bool was=v.hammer;v.hammer=c.up;
        excite(v,(c.up?.22f:.34f)*(.3f+.7f*c.velocity),1,true,false);
        v.hammer=was;
    }
}

void Engine::grain(int take,int shape,float amp,float ms,std::uint32_t seed) noexcept {
    if(amp<=1e-5f)return;
    auto& pool=grains[size_t(take)];
    Grain* g=&pool[0];
    for(auto& candidate:pool)if(!candidate.active){g=&candidate;break;}
    *g=Grain{};g->active=true;g->shape=shape;g->amp=amp;g->random=seed|1u;
    g->length=std::max(8,int(double(ms)*.001*rate));
    const auto hz=[&](double f){return float(2*std::sin(3.14159265358979*std::min(f,rate/7)/rate));};
    switch(shape){
        case 0: g->freq=g->freqEnd=hz(900);g->q=1.2f;break;             // a hand landing on the strings
        case 1: g->freq=hz(2600);g->freqEnd=hz(4200);g->q=.35f;break;   // fingers sliding on wound strings
        case 2:   // a pick's edge dragged down the wound strings: it clicks over each turn of the winding, slowing
            g->rate=float(2600./rate);g->rateMul=float(std::pow(420./2600.,1./double(g->length)));g->q=.16f;break;
        case 4: g->freq=hz(1700);g->freqEnd=hz(5200);g->q=.22f;break;   // a finger squeaking along a wound string
        case 5: g->freq=g->freqEnd=hz(3800);g->q=.5f;break;             // a fret wire passing under a sliding finger
        case 6: g->freq=hz(5200);g->freqEnd=hz(2400);g->q=.5f;break;   // the pick's edge leaving the string
        default: g->freq=g->freqEnd=hz(1600);g->q=.9f;break;            // a choke
    }
}

void Engine::apply(const Command& c) noexcept {
    const int takes=settings.doubleTrack!=0?2:1;
    switch(c.kind){
        case Command::start:
            for(int take=0;take<takes;++take){
                // A note still waiting to start gives way to this one; one ringing hands over when this starts.
                Voice* slot=queued(take,c.string);
                if(slot==nullptr)slot=fresh(take,c.string);
                auto& v=*slot;
                auto* line=v.line;auto* twin=v.twinLine;const int write=v.write;v=Voice{};v.line=line;v.twinLine=twin;v.write=write;
                v.active=true;v.string=c.string;v.take=take;v.pending=c;
                // Take 2 is a second performance: its own pick, a little late, a little out of tune.
                if(take==1){
                    std::uint32_t r=c.seed^0x5bd1e995u;step(r);
                    v.pending.seed=r;
                    v.pending.delay+=int((.25f+.75f*unit(r))*settings.tightnessMs*.001f*float(rate));
                    v.detune=((c.seed>>3)&1u?1.f:-1.f)*settings.detuneCents*.01f*(.6f+.4f*unit(r));
                    v.pending.velocity=std::clamp(c.velocity*(1.f+.08f*uniform(r)),0.f,1.f);
                }
                // A late start lands on the 16-sample grid of the clock, as modulation does, so
                // any buffer size renders the same samples (0.3 ms at most).
                v.queuedAt=applying;
                if(v.pending.delay<=0)start(v,v.pending);
                else{v.waiting=true;v.startAt=(applying+v.pending.delay+chunk-1)/chunk*chunk;}
            }
            view[size_t(c.string)].fret=c.fret;
            // A new note on a bent string starts straight (a BEND key bends it again).
            bendFrom[size_t(c.string)]=bendTo[size_t(c.string)]=stringBend[size_t(c.string)]=0;bendPos[size_t(c.string)]=1;
            for(int take=0;take<takes;++take){
                const std::uint32_t seed=c.seed^std::uint32_t(0x51ed27u*unsigned(take+1));
                if(c.squeak>0)grain(take,4,settings.noise*.05f*c.squeak,55.f+40.f*c.squeak,seed);
                // A finger sliding in hisses on a wound string, barely on a plain one.
                if(c.slideIn>0)grain(take,1,settings.noise*.04f*(.2f+.8f*c.velocity)*(tuning(settings.tuning).open[size_t(c.string)]<=52?1.f:.25f),
                                     std::clamp(settings.slideMs*.9f,40.f,140.f),seed^0x9u);
            }
            break;
        case Command::legato: case Command::slide:
            for(int take=0;take<takes;++take){
                auto* v=current(take,c.string);
                if(v==nullptr){
                    // The string had already died away: a new pick instead.
                    if(take==0){Command again=c;again.kind=Command::start;again.seed=Performer::hash(clock+c.offset,c.note,c.string,7);again.slideIn=0;again.squeak=0;apply(again);}
                    return;
                }
                if(v->waiting){v->pending.note=c.note;v->pending.fret=c.fret;continue;}
                legato(*v,c,c.kind==Command::slide);
                // The finger's hiss: on a wound string, barely on a plain one,
                // and never louder than what the string still has, so a note
                // nearly gone (a palm mute, a long tail) slides nearly silent.
                if(c.kind==Command::slide){
                    const float left=std::min(1.f,1.5f*v->envelope/std::max(1e-6f,v->onsetLevel));
                    const float gauge=tuning(settings.tuning).open[size_t(c.string)]<=52?1.f:.25f;
                    grain(take,1,settings.noise*.05f*(.2f+.8f*c.velocity)*left*gauge*(1.f-.8f*v->mute),settings.slideMs,c.seed^std::uint32_t(c.note*977+take));
                }
            }
            view[size_t(c.string)].fret=c.fret;
            break;
        case Command::release:
            for(int take=0;take<maxTakes;++take){
                Voice* v=queued(take,c.string);
                if(v!=nullptr&&v->pending.note!=c.note)v=nullptr;   // the waiting note is a newer one: the release is the ringing note's
                if(v==nullptr)v=sounding(take,c.string);
                if(v==nullptr)continue;
                // Let go before it started: it still sounds as long as it was held.
                if(v->waiting){v->releaseDelay=int(std::max<std::int64_t>(1,applying-v->queuedAt))+c.delay;continue;}
                if(c.delay>0)v->releaseDelay=c.delay;
                else{release(*v,false);grain(take,0,settings.noise*.035f*(.3f+.7f*v->velocity),25,v->random^std::uint32_t(c.string*131));}
            }
            break;
        case Command::choke:
            for(auto& v:voices)if(v.active){if(v.waiting)v.active=false;else release(v,true);}
            for(int take=0;take<takes;++take)grain(take,3,settings.noise*.08f*(.4f+.6f*c.velocity),40,Performer::hash(clock+c.offset,14,take,3));
            break;
        case Command::scrape:
            for(int take=0;take<takes;++take)grain(take,2,(.05f+.25f*settings.noise)*(.3f+.7f*c.velocity),420.f+260.f*c.velocity,Performer::hash(clock+c.offset,15,take,3));
            break;
        case Command::silence:
            for(auto& v:voices)v.active=false;
            for(auto& take:grains)for(auto& g:take)g.active=false;
            for(auto& p:pickup)p.z1=p.z2=0;
            dcIn.fill(0);dcOut.fill(0);cableState.fill(0);toneState.fill(0);
            break;
        case Command::bend: bendTarget=c.value;break;
        case Command::bendString:{
            const auto i=size_t(std::clamp(c.string,0,maxStrings-1));
            bendFrom[i]=stringBend[i];bendTo[i]=c.value;bendPos[i]=0;bendStep[i]=float(chunk)/std::max(1.f,c.span);
            break;}
        case Command::slideOut:
            for(int take=0;take<maxTakes;++take)if(auto* v=current(take,c.string)){
                if(v->waiting){v->active=false;continue;}
                v->fallDepth=c.value;v->fallPos=0;v->fallStep=float(chunk)/std::max(1.f,c.span);v->fretStep=0;
                v->releasing=true;v->releaseDelay=-1;v->tail=0;
                v->decayTarget=std::min(v->decayTarget,2.4f*c.span/float(rate));   // fading as the finger lifts, heard most of the way
                if(take<takes&&tuning(settings.tuning).open[size_t(c.string)]<=52)grain(take,1,settings.noise*.022f*(.4f+.6f*v->velocity),1000.f*c.span/float(rate),c.seed^std::uint32_t(take*7919));
            }
            break;
        case Command::vibrato: vibratoTarget=c.value;break;
        case Command::mute:
            muteDepth=c.value;
            for(auto& v:voices)if(v.active&&!v.releasing&&v.articulation<=MuteTight){v.mute=c.value;lossFor(v,v.mute);v.tailAt=v.age+int(double(v.hold)*rate);}
            break;
    }
}

// Pitch, decay and brightness move on a 16-sample grid of the clock, never of
// the block, so any buffer size renders the same samples.
void Engine::updateChunk(std::int64_t now) noexcept {
    for(auto& v:voices)if(v.active&&v.waiting&&v.startAt<=now)start(v,v.pending);
    const float settle=1.f-std::exp(-float(chunk)/(.004f*float(rate)));
    bend+=(bendTarget-bend)*settle;
    // Finger vibrato: a fretted note can only be bent up, so it rises and
    // comes back to pitch, never under it. It eases in, and its rate wanders.
    vibrato+=(vibratoTarget-vibrato)*(1.f-std::exp(-float(chunk)/(.08f*float(rate))));
    vibratoWander+=2.f*pi*.31f*float(chunk)/float(rate);
    if(vibratoWander>2.f*pi)vibratoWander-=2.f*pi;
    vibratoPhase+=2.f*pi*settings.vibratoRate*(1.f+.07f*std::sin(vibratoWander))*float(chunk)/float(rate);
    if(vibratoPhase>2.f*pi)vibratoPhase-=2.f*pi;
    vibratoNow=vibrato*.8f*.5f*(1.f-std::cos(vibratoPhase));
    for(int i=0;i<maxStrings;++i){
        if(bendPos[size_t(i)]<1)bendPos[size_t(i)]=std::min(1.f,bendPos[size_t(i)]+bendStep[size_t(i)]);
        // A bend rises fast and eases into its pitch, as a pushing finger does.
        const float p=bendPos[size_t(i)],shape=1.f-(1.f-p)*(1.f-p)*(1.f-p);
        stringBend[size_t(i)]=bendFrom[size_t(i)]+(bendTo[size_t(i)]-bendFrom[size_t(i)])*(bendTo[size_t(i)]>=bendFrom[size_t(i)]?shape:smooth(p));
    }
    const float driftStep=2.f*pi*float(chunk)/float(rate);
    const float glide=1.f-std::exp(-float(chunk)/(.006f*float(rate)));
    const float sagRate=1.f-std::exp(-float(chunk)/(.02f*float(rate)));
    for(auto& v:voices){
        if(!v.active||v.waiting)continue;
        if(v.slidePos<1)v.slidePos=std::min(1.f,v.slidePos+v.slideStep);
        if(v.fallPos<1)v.fallPos=std::min(1.f,v.fallPos+v.fallStep);
        const bool moving=v.slidePos<1.f||(v.fallPos<1.f&&std::abs(v.fallDepth)>0.f);
        if(moving&&!v.fretless)fretTick(v);
        v.sag+=(v.sagTarget-v.sag)*sagRate;
        v.age+=chunk;
        if(v.tail>0&&v.age>=v.tailAt&&!v.releasing){v.decayTarget=v.tail;v.tail=0;}   // the palm's grip gives way to the ring it leaves
        v.glide*=v.glideFall;
        v.driftPhase+=driftStep*v.driftRate;if(v.driftPhase>2.f*pi)v.driftPhase-=2.f*pi;
        v.drift=v.driftDepth*std::sin(v.driftPhase);
        v.build*=v.buildFall;v.bloom*=v.bloomFall;
        v.attackStep=((1.f-v.build)*(1.f+v.bloom)-v.attack)/float(chunk);
        v.periodStep=(periodFor(v,v.cents)-float(v.period))/float(chunk);
        v.twinPeriodStep=(periodFor(v,v.twinCents)-float(v.twinPeriod))/float(chunk);
        v.bright+=(v.brightTarget-v.bright)*glide;
        // The decay glides in time constants, so a mute closes smoothly.
        // A sliding finger drags on the string: it rings shorter while it moves.
        const float target=moving&&!v.fretless?std::min(v.decayTarget,2.6f):v.decayTarget;
        v.decay=std::exp(std::log(v.decay)+(std::log(target)-std::log(v.decay))*glide);
        v.loop=loopFor(v);
        if(v.age<int(.12*rate))v.onsetLevel=std::max(v.onsetLevel,v.envelope);
        if(v.swellLeft>0){--v.swellLeft;v.loop*=v.swell;v.twinLoop*=v.swell;}
    }
}

void Engine::render(int from,int to,float* left,float* right) noexcept {
    const float envelopeFall=std::exp(-1.f/(.05f*float(rate)));
    const float dc=1.f-2.f*pi*25.f/float(rate);
    for(int i=from;i<to;++i){left[i]=0;right[i]=0;}
    const int takes=settings.doubleTrack!=0?2:1;
    for(int take=0;take<maxTakes;++take){
        float* out=take==0?left:right;   // take 2 builds in the right channel, and is panned in process()
        for(auto& v:voices){
            if(!v.active||v.waiting||v.take!=take)continue;
            int write=v.write;
            // One trip round a polarization: a fractional delay (cubic
            // Lagrange), the loss filter, the stiffness allpasses, then the
            // loss. The pickup hears the swing before this trip's loss, so a
            // palm mute's first swing is as strong as an open string's.
            const auto trip=[&](float* line,double period,float lag,float& last,float loop,std::array<float,8>& ap){
                const float d=float(period)-lag;
                const int whole=int(d);const float f=d-float(whole);
                const float xm=line[(write-whole+1)&mask],x0=line[(write-whole)&mask],
                            x1=line[(write-whole-1)&mask],x2=line[(write-whole-2)&mask];
                const float cm=-f*(f-1)*(f-2)/6,c0=(f+1)*(f-1)*(f-2)/2,c1=-(f+1)*f*(f-2)/2,c2=(f+1)*f*(f-1)/6;
                last=(1-v.bright)*(cm*xm+c0*x0+c1*x1+c2*x2)+v.bright*last;
                float y=last;
                for(int k=0;k<2*stiffSections;k+=2){const float x=y;y=v.stiff*x+ap[size_t(k)]-v.stiff*ap[size_t(k+1)];ap[size_t(k)]=x;ap[size_t(k+1)]=y;}
                line[write]=loop*y;
                return y;
            };
            for(int i=from;i<to;++i){
                if(v.releaseDelay>=0&&v.releaseDelay--==0){release(v,false);grain(take,0,settings.noise*.035f*(.3f+.7f*v.velocity),25,v.random);}
                const float y=trip(v.line,v.period,v.lag,v.last,v.loop,v.ap);
                const float y2=v.twinLevel>0?trip(v.twinLine,v.twinPeriod,v.twinLag,v.twinLast,v.twinLoop,v.twinAp):0.f;
                // Each pickup hears the string at its own distance from the bridge.
                const float sound=y+y2;
                const auto heard=[&](float delay,float mix){
                    const int tw=int(delay);const float tf=delay-float(tw);
                    const float tapped=v.line[(write-tw)&mask]*(1-tf)+v.line[(write-tw-1)&mask]*tf;
                    const float twinTapped=v.twinLevel>0?v.twinLine[(write-tw)&mask]*(1-tf)+v.twinLine[(write-tw-1)&mask]*tf:0.f;
                    return sound-mix*(tapped+twinTapped);};
                const float bridge=neckShare<1?heard(v.pickupDelay,v.pickupMix):0.f,neck=neckShare>0?heard(v.neckDelay,v.neckMix):0.f;
                write=(write+1)&mask;
                out[i]+=(bridge+neckShare*(neck-bridge))*v.fade*v.attack;
                v.envelope=std::max(std::abs(sound)*v.fade,v.envelope*envelopeFall);
                v.period+=v.periodStep;v.twinPeriod+=v.twinPeriodStep;v.attack+=v.attackStep;
                if(v.cutting){v.fade-=v.fadeStep;if(v.fade<=0){v.active=false;break;}}
                if(v.envelope<1e-6f){v.active=false;break;}   // died away
            }
            v.write=write;
        }
        // Noises: a hand muting, a slide, a scrape, a choke, a squeak.
        for(auto& g:grains[size_t(take)]){
            if(g.shape==2&&g.active){
                // The clicks ring the bandpass as a pitched zip, falling as the
                // pick slows; a hand never drags quite evenly.
                const float wobble=2.f*pi*5.3f/float(rate);
                for(int i=from;i<to&&g.active;++i){
                    const float t=float(g.at)/float(g.length);
                    g.phase+=g.rate*(1.f+.03f*std::sin(float(g.at)*wobble));g.rate*=g.rateMul;
                    float x=.18f*uniform(g.random);
                    if(g.phase>=1.f){g.phase-=1.f;x+=1.6f*(1.f+.4f*uniform(g.random));}
                    const float f=std::min(.9f,2.f*pi*2.5f*g.rate);
                    g.low+=f*g.band;const float high=x-g.low-g.q*g.band;g.band+=f*high;
                    const float env=std::min(1.f,float(g.at)/(.035f*float(rate)))*std::pow(1.f-t,.6f);
                    out[i]+=g.band*g.amp*env*8.f;
                    if(++g.at>=g.length)g.active=false;
                }
                continue;
            }
            for(int i=from;i<to&&g.active;++i){
                const float t=float(g.at)/float(g.length);
                const float freq=g.freq+(g.freqEnd-g.freq)*t;
                const float attack=std::min(1.f,float(g.at)/std::max(1.f,.002f*float(rate)));
                const float env=attack*(1-t)*(1-t);
                const float noise=uniform(g.random)*(g.shape==1?(.6f+.4f*std::sin(float(g.at)*.07f)):1.f);
                g.low+=freq*g.band;const float high=noise-g.low-g.q*g.band;g.band+=freq*high;
                out[i]+=g.band*g.amp*env*8.f;
                if(++g.at>=g.length)g.active=false;
            }
        }
        if(take>=takes)continue;
        for(int i=from;i<to;++i){
            cableState[size_t(take)]+=cable*(pickup[size_t(take)].run(out[i])-cableState[size_t(take)]);
            toneState[size_t(take)]+=toneCoef*(cableState[size_t(take)]-toneState[size_t(take)]);
            const float x=toneState[size_t(take)];
            const float y=x-dcIn[size_t(take)]+dc*dcOut[size_t(take)];dcIn[size_t(take)]=x;dcOut[size_t(take)]=y;
            out[i]=y;
        }
    }
}

void Engine::process(float* left,float* right,int samples,const juce::MidiBuffer& midi,const Settings& s,std::int64_t seedClock) noexcept {
    settings=s;settings.zones.tidy();
    neckShare=settings.pickup>=2?1.f:settings.pickup==1?std::clamp(settings.pickupBlend,0.f,1.f):0.f;
    tunePickup();
    for(const auto e:midi){
        if(e.numBytes<2)continue;
        const int status=e.data[0]&0xf0;
        if(status==0x90||status==0x80)rawDown[size_t(e.data[1]&0x7f)]=status==0x90&&e.numBytes>2&&e.data[2]>0;
        else if(status==0xb0&&(e.data[1]==120||e.data[1]==123))rawDown.fill(false);
    }
    perform.perform(midi,samples,clock,seedClock>=0?seedClock:clock,rate,settings);
    int at=0;
    const auto run=[&](int to){
        while(at<to){
            const std::int64_t now=clock+at;
            if((now&(chunk-1))==0)updateChunk(now);
            const int boundary=int(std::min<std::int64_t>(to,at+(chunk-(now&(chunk-1)))));
            render(at,boundary,left,right);
            at=boundary;
        }
    };
    int started=0;
    for(const auto& c:perform){run(std::clamp(c.offset,0,samples));applying=clock+std::clamp(c.offset,0,samples);apply(c);started+=c.kind==Command::start||c.kind==Command::legato||c.kind==Command::slide;}
    if(started>0)picks.fetch_add(started,std::memory_order_relaxed);
    run(samples);
    // The takes to the two sides, at the DI level.
    // At the neck the string swings wider and the pickup hears more of it
    // (measured +0.1 to +1.4 dB): the switch moves the tone, not the level.
    const float pickupTrim=-2.3f*neckShare;
    const float gain=outputGain*juce::Decibels::decibelsToGain(std::clamp(settings.trimDb,-12.f,12.f)+pickupTrim);
    // Double tracked, each take at its pan, constant power: hard left and right
    // are as wide as ever; both in the middle, each is 3 dB down.
    std::array<float,4> panGain{};
    const auto place=[&](float pan,size_t at){const float x=(std::clamp(pan,-1.f,1.f)+1.f)*pi*.25f;panGain[at]=std::cos(x);panGain[at+1]=std::sin(x);};
    place(settings.panLeft,0);place(settings.panRight,2);
    float high=0;
    for(int i=0;i<samples;++i){
        const float a=left[i],b=settings.doubleTrack!=0?right[i]:a;
        float l=a,r=b;
        if(settings.doubleTrack!=0){l=a*panGain[0]+b*panGain[2];r=a*panGain[1]+b*panGain[3];}
        left[i]=l*gain;right[i]=r*gain;
        high=std::max(high,std::max(std::abs(left[i]),std::abs(right[i])));
    }
    clock+=samples;
    peak=high;
    for(int string=0;string<maxStrings;++string){
        auto* v=current(0,string);
        auto& out=view[size_t(string)];
        const float level=v!=nullptr&&!v->waiting?std::min(1.f,v->envelope*2.f):0.f;
        out.level=level;
        if(v!=nullptr&&!v->waiting&&!v->releasing){out.note=v->note;out.articulation=int(v->articulation);}
        else if(level<1e-3f)out.note=-1;
    }
    articulationKey=perform.articulationKey();overlapMode=int(perform.overlapMode());lastVelocity=perform.lastVelocity;
    rejected=perform.rejected;forcedString=perform.forcedString();hand=perform.handPosition();sustain=perform.sustainHeld();
    int held=0;for(int t=0;t<keys::techniqueCount;++t)if(perform.techniqueHeld(t))held|=1<<t;
    techniques=held;
    for(size_t w=0;w<keysDown.size();++w){std::uint32_t bits=0;for(size_t b=0;b<32;++b)if(rawDown[w*32+b])bits|=1u<<b;keysDown[w]=bits;}
}
}
