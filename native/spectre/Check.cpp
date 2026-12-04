#include "Engine.h"
#include <chrono>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <random>

// Allocation counter. Anything the engine allocates while processing is a
// dropout waiting for a busy session, so the audio path must not allocate once.
namespace {thread_local bool tracking=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p)noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p)noexcept{::operator delete(p);}

using namespace spectre;
bool monoOut=true;   // off while BANSHEE's ambience (stereo) is on
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
constexpr double tau=6.283185307179586;

struct Source {
 int kind=0;double frequency=110;
 float at(double t) const {
  switch(kind){
   case 1: return float(.35*std::sin(tau*frequency*t));                              // steady tone
   case 2: return float(.25*(std::sin(tau*frequency*t)+.5*std::sin(tau*frequency*2*t+.3)+.3*std::sin(tau*frequency*3*t+1.1))); // tone with partials
   case 3: {std::uint32_t k=std::uint32_t(t*192000.+.5)*2654435761u;k^=k>>15;k*=2246822519u;k^=k>>13;  // white noise
            return float(int(k&0xffff)-32768)/32768.f*.3f;}
   case 4: return t<.4?float(.35*std::sin(tau*frequency*t)):0.f;                      // a note, then silence
   default: return float(.4*std::exp(-1.8*t)*std::sin(tau*220*t));                    // pluck
  }
 }
};

using Timeline=std::function<Settings(double)>;
std::vector<float> render(const Timeline& at,double rate,int block,Source source,float seconds,double* compute=nullptr,Engine* keep=nullptr){
 Engine local;Engine& e=keep?*keep:local;
 e.prepare(rate,block);
 std::vector<float> result(size_t(rate*seconds),0.f);
 juce::AudioBuffer<float> scratch(2,block);
 double elapsed=0;size_t leaked=0;
 for(size_t pos=0;pos<result.size();){
  const int n=std::min(int(result.size()-pos),block);
  for(int i=0;i<n;++i){const float x=source.at(double(pos+size_t(i))/rate);scratch.setSample(0,i,x);scratch.setSample(1,i,x);}
  juce::AudioBuffer<float> view(scratch.getArrayOfWritePointers(),2,n);
  const Settings s=at(double(pos)/rate);
  const auto start=std::chrono::steady_clock::now();
  tracking=true;allocations=0;
  e.process(view,2,s);
  tracking=false;leaked+=allocations;
  elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
  for(int i=0;i<n;++i){
   const float y=scratch.getSample(0,i);
   check(std::isfinite(y)&&std::abs(y)<=16.f,"Nonfinite or unbounded audio");
   if(monoOut)check(y==scratch.getSample(1,i),"A mono source came out different on the two channels");
   result[pos+size_t(i)]=y;
  }
  pos+=size_t(n);
 }
 check(leaked==0,"The engine allocated while processing");
 if(compute)*compute=elapsed;
 return result;
}
std::vector<float> render(const Settings& s,double rate,int block,Source source,float seconds,double* compute=nullptr){
 return render([s](double){return s;},rate,block,source,seconds,compute);
}

// Pitch by normalised autocorrelation: the first lag that matches nearly as
// well as the best, refined between samples.
double pitch(const std::vector<float>& y,double rate,double from,double to){
 const size_t a=size_t(from*rate),b=size_t(to*rate);
 const int lo=int(rate/2000),hi=int(rate/20),L=int(b-a)-hi;
 std::vector<double> c(size_t(hi+2),0);double best=0;
 for(int lag=lo;lag<=hi+1;++lag){
  double num=0,e0=1e-12,e1=1e-12;
  for(int i=0;i<L;++i){const double p=y[a+size_t(i)],q=y[a+size_t(i+lag)];num+=p*q;e0+=p*p;e1+=q*q;}
  c[size_t(lag)]=num/std::sqrt(e0*e1);if(lag<=hi)best=std::max(best,c[size_t(lag)]);
 }
 int k=lo+1;while(k<hi&&!(c[size_t(k)]>=.9*best&&c[size_t(k)]>=c[size_t(k-1)]&&c[size_t(k)]>=c[size_t(k+1)]))++k;
 const double l=c[size_t(k-1)],m=c[size_t(k)],r=c[size_t(k+1)],den=l-2*m+r;
 return rate/(k+(den<0?.5*(l-r)/den:0.));
}
// The level of one frequency, by Goertzel.
double tone(const std::vector<float>& y,double rate,double from,double to,double hz){
 const size_t a=size_t(from*rate),b=size_t(to*rate);const double k=2*std::cos(tau*hz/rate);double s1=0,s2=0;
 for(size_t i=a;i<b;++i){const double s0=y[i]+k*s1-s2;s2=s1;s1=s0;}
 return std::sqrt(std::max(0.,s1*s1+s2*s2-k*s1*s2))/double(b-a);
}
double cents(double measured,double expected){return 1200*std::log2(measured/expected);}
double rms(const std::vector<float>& y,double rate,double from,double to){
 double e=0;const size_t a=size_t(from*rate),b=size_t(to*rate);for(size_t i=a;i<b;++i)e+=double(y[i])*y[i];return std::sqrt(e/double(b-a));
}

int main(){
 try{
  // ── 1. Off, bypassed, at the heel or at unison, the board is its input,
  //       sample for sample: no delay, no colour, no rounding.
  for(double rate:{44100.,48000.,96000.,192000.}){
   Source pluck;
   const auto exact=[&](const Settings& s,const char* what){
    auto y=render(s,rate,128,pluck,.5f);
    for(size_t i=0;i<y.size();++i)check(y[i]==pluck.at(double(i)/rate),what);
   };
   Settings off;exact(off,"Disengaged board is not a clean passthrough");
   Settings toe;toe.on={true,false};toe.swellMode=Volume;exact(toe,"BANSHEE's VOLUME at the toe is not the input");
   Settings dryWash;dryWash.on={true,false};dryWash.swellMode=Wash;dryWash.value[SwellMix]=0;exact(dryWash,"WASH at zero mix is not the input");
   Settings heelWash;heelWash.on={true,false};heelWash.swellMode=Wash;heelWash.value[Treadle]=0;exact(heelWash,"WASH at the heel is not the input");
   Settings unison;unison.on={false,true};unison.value[Interval]=0;exact(unison,"DOPPEL at unison is not the input");
   Settings dryFilter;dryFilter.on={false,false,true};dryFilter.value[FilterMix]=0;exact(dryFilter,"PHANTOM at zero mix is not the input");
   Settings bypassed;bypassed.on={true,true,true};bypassed.value[Treadle]=100;bypassed.bypass=true;exact(bypassed,"Bypass is not a clean passthrough");
   check(Engine().latency()==0,"Engine claims latency");
  }
  std::cout<<"passthrough, VOLUME at the toe, WASH at the heel or zero mix, unison and bypass exact at four sample rates\n";

  // ── 2. BANSHEE as a volume pedal: a smooth taper, silence at the heel, MIN
  //       raising the floor, STEADY the full level whatever the treadle and AUTO do.
  {const Source sine{1,220};const auto level=[&](Settings s){s.on={true,false};auto y=render(s,48000,256,sine,.6f);return rms(y,48000,.3,.6);};
   const double full=level(Settings{});
   Settings half;half.value[Treadle]=50;
   const double db=20*std::log10(level(half)/full);
   check(std::abs(db+12.04)<.3,"VOLUME's taper: halfway is not a quarter of the level");
   Settings heel;heel.value[Treadle]=0;check(level(heel)==0,"VOLUME at the heel is not silence");
   Settings floor;floor.value[Treadle]=0;floor.value[SwellMin]=50;
   check(std::abs(20*std::log10(level(floor)/full)+12.04)<.3,"MIN 50 does not hold the heel at half the treadle");
   Settings steady;steady.value[Treadle]=0;steady.steady=true;check(std::abs(20*std::log10(level(steady)/full))<.1,"STEADY is not the full level");
   // STEADY ignores AUTO too: a tremolo's cycle moves nothing, while PHANTOM's wah still rocks with it.
   {Settings trem;trem.on={true,false};trem.value[SwellMin]=0;trem.autoSource=Brain::Cycle;trem.value[AutoSpeed]=64;trem.steady=true;
    auto y=render(trem,48000,256,sine,1.6f);double lo=1e9,hi=0;
    for(double t=.4;t<1.5;t+=.05){const double r=rms(y,48000,t,t+.05);lo=std::min(lo,r);hi=std::max(hi,r);}
    check(20*std::log10(hi/lo)<.2&&std::abs(20*std::log10(hi/full))<.1,"STEADY still follows AUTO");
    Engine e;e.prepare(48000,256);Settings wah=trem;wah.on={true,false,true};wah.filterWah=true;wah.value[FilterSens]=0;
    juce::AudioBuffer<float> b(2,256);float f0=1e9,f1=0;
    for(int block=0;block<300;++block){for(int i=0;i<256;++i){const float x=sine.at(double(block*256+i)/48000);b.setSample(0,i,x);b.setSample(1,i,x);}e.process(b,2,wah);if(block>60){f0=std::min(f0,e.filterHz);f1=std::max(f1,e.filterHz);}}
    check(f1>f0*4,"STEADY stopped PHANTOM's wah following the treadle");}
   std::cout<<"VOLUME: halfway "<<db<<" dB, silent at the heel, MIN raises it; STEADY is full and ignores AUTO, PHANTOM's wah still rocks\n";}

  // ── 3. The ambience: SWELL's tail rings on after the heel; WASH only adds;
  //       HALO adds the octave; BLOOM grows with the treadle; FREEZE holds.
  monoOut=false;
  {Source sine{1,220};
   // SWELL: swell in, hold, heel back at 0.6 s: the dry note is gone, the tail is not.
   const Timeline swell=[](double t){Settings s;s.on={true,false};s.swellMode=Swell;s.value[Treadle]=t<.6?float(std::min(1.,t/.3)*100):0.f;return s;};
   auto y=render(swell,48000,256,sine,2.5f);
   const double during=rms(y,48000,.4,.6),after=rms(y,48000,.7,.9),late=rms(y,48000,2.,2.4);
   check(after>during*.05&&late<after,"SWELL: no tail after the heel, or it does not die away");
   // WASH only adds (its dry note is exact at zero MIX, above): the
   // ambience is the difference, and it is there.
   Settings dry;dry.on={false,false};auto d=render(dry,48000,256,sine,1.f);
   Settings wash;wash.on={true,false};wash.swellMode=Wash;auto w=render(wash,48000,256,sine,1.f);
   std::vector<float> wetW(w.size()),wetH;for(size_t i=0;i<w.size();++i)wetW[i]=w[i]-d[i];
   check(rms(wetW,48000,.5,1.)>rms(d,48000,.5,1.)*.05,"WASH adds no ambience");
   Settings halo=wash;halo.swellMode=HaloMode;auto h=render(halo,48000,256,sine,1.f);
   wetH.resize(h.size());for(size_t i=0;i<h.size();++i)wetH[i]=h[i]-d[i];
   const double octW=tone(wetW,48000,.5,1.,440)/tone(wetW,48000,.5,1.,220),octH=tone(wetH,48000,.5,1.,440)/tone(wetH,48000,.5,1.,220);
   check(octH>octW*3,"HALO adds no octave");
   // BLOOM: a short space at the heel, a long one at the toe.
   const auto tail=[&](float treadle){const Timeline burst=[treadle](double){Settings s;s.on={true,false};s.swellMode=BloomMode;s.value[Treadle]=treadle;return s;};
    auto z=render(burst,48000,256,Source{4,220},3.f);return rms(z,48000,2.,3.);};
   const double shortTail=tail(10),longTail=tail(100);
   std::cout<<"BLOOM tails "<<shortTail<<" "<<longTail<<"\n";
   check(longTail>shortTail*10,"BLOOM's toe does not ring longer than its heel");
   // FREEZE: at the toe the sound hangs after the note stops; below it, it dies.
   const auto held=[&](float treadle){const Timeline note=[treadle](double){Settings s;s.on={true,false};s.swellMode=Freeze;s.value[Treadle]=treadle;return s;};
    auto z=render(note,48000,256,Source{4,220},6.f);return std::pair{rms(z,48000,2.,2.5),rms(z,48000,5.,5.5)};};
   const auto [frozenEarly,frozenLate]=held(100);const auto [openEarly,openLate]=held(60);
   check(frozenLate>frozenEarly*.7&&frozenLate>1e-3,"FREEZE does not hold at the toe");
   check(openLate<openEarly*.2,"FREEZE holds below the toe");
   std::cout<<"SWELL tail "<<20*std::log10(after/during)<<" dB after the heel; WASH keeps the dry note; HALO octave x"<<octH/octW
    <<"; BLOOM toe tail x"<<longTail/shortTail<<"; FREEZE holds ("<<20*std::log10(frozenLate/frozenEarly)<<" dB over 3 s)\n";}
  monoOut=true;

  // DOPPEL at fixed intervals, with DETUNE adding cents, mixed with the dry note.
  for(int interval:{-12,-7,5,7,12,19}){
   Settings s;s.on={false,true};s.value[Interval]=float(interval);s.value[ShiftMix]=100;s.value[ShiftTone]=100;
   auto y=render(s,48000,256,Source{2,110},1.2f);
   const double off=cents(pitch(y,48000,.6,1.15),110*std::pow(2.,interval/12.));
   if(std::abs(off)>10){std::cerr<<"DOPPEL "<<interval<<": "<<off<<" cents\n";check(false,"DOPPEL out of tune");}
  }
  {Settings s;s.on={false,true};s.value[Interval]=0;s.value[Detune]=50;s.value[ShiftMix]=100;s.value[ShiftTone]=100;
   auto y=render(s,48000,256,Source{1,220},1.2f);
   check(std::abs(cents(pitch(y,48000,.6,1.15),220*std::pow(2.,.5/12.))-0)<4,"DETUNE is not in cents");}
  std::cout<<"DOPPEL in tune at six intervals and DETUNE in cents\n";
  // At full MIX a stereo input (a chorus, delay or reverb in front) keeps none
  // of the original pitch: the side shifts on the same heads as the mono sum.
  {Engine e;e.prepare(48000,256);Settings s;s.on={false,true};s.value[Interval]=-2;s.value[ShiftMix]=100;s.value[ShiftTone]=100;s.value[ShiftGlide]=0;
   const Source src{2,110};std::array<std::vector<float>,2> out;juce::AudioBuffer<float> b(2,256);
   for(int block=0;block<int(48000*1.2/256);++block){
    for(int i=0;i<256;++i){const double t=double(block*256+i)/48000;b.setSample(0,i,src.at(t));b.setSample(1,i,src.at(std::max(0.,t-.007)));}
    e.process(b,2,s);for(int c=0;c<2;++c)for(int i=0;i<256;++i)out[size_t(c)].push_back(b.getSample(c,i));
   }
   // Half a second holds whole cycles of both (55 and 49), so neither leaks into the other's reading.
   for(const auto& y:out)check(tone(y,48000,.6,1.1,110)<tone(y,48000,.6,1.1,110*std::pow(2.,-2/12.))*.01,"DOPPEL at full MIX leaves the original pitch in a stereo input");}
  std::cout<<"DOPPEL at full MIX leaves no original pitch, in mono or stereo\n";

  // ── 4. RISE returns to the exact dry input.
  {Source tone{2,110};
   // RISE: held with the pedal off it rises to the interval; with it on, it falls to unison.
   const Timeline rise=[](double t){Settings s;s.value[Interval]=7;s.value[ShiftMix]=100;s.value[ShiftTone]=100;s.on={false,t>=.8};s.rise=t<.4||t>=1.2;return s;};
   auto r=render(rise,48000,128,tone,1.6f);
   check(std::abs(cents(pitch(r,48000,.2,.38),110*std::pow(2.,7/12.)))<10,"RISE does not reach the interval");
   for(size_t i=size_t(48000*.65);i<size_t(48000*.8);++i)check(r[i]==tone.at(double(i)/48000),"Released RISE does not return to dry");
   check(std::abs(cents(pitch(r,48000,1.,1.18),110*std::pow(2.,7/12.)))<10,"Engaged DOPPEL is not at its interval");
   for(size_t i=size_t(48000*1.45);i<r.size();++i)check(r[i]==tone.at(double(i)/48000),"RISE held while engaged does not fall to unison");}
  std::cout<<"RISE returns to the exact dry input\n";

  // ── 5. Same audio at any block size, the ambience included.
  {Settings s;s.on={true,true,true};s.swellMode=HaloMode;s.value[Treadle]=70;s.value[Interval]=-5;s.filterWah=true;monoOut=false;
   Source tone{2,146.8};
   auto a=render(s,48000,64,tone,.8f),b=render(s,48000,257,tone,.8f),c=render(s,48000,1024,tone,.8f);
   check(a==b&&b==c,"Output depends on the host's block size");monoOut=true;}
  std::cout<<"identical at block sizes 64, 257 and 1024\n";

  // ── 6. Anything a player or a host can do stays finite and bounded.
  {std::mt19937 random(7);
   std::vector<Settings> moves(400);
   for(auto& s:moves){
    for(int p=0;p<Count;++p){const auto& i=parameters[size_t(p)];s.value[size_t(p)]=i.lo+(i.hi-i.lo)*float(random()%1001)/1000.f;}
    s.on={random()%2==0,random()%3!=0,random()%2==0};s.filterMode=int(random()%3);s.filterDown=random()%4==0;s.filterWah=random()%3==0;s.swellMode=int(random()%modeCount);s.steady=random()%5==0;s.rise=random()%6==0;s.bypass=random()%12==0;
    s.value[Input]=std::min(s.value[Input],6.f);s.value[Output]=std::min(s.value[Output],0.f);
   }
   const Timeline wild=[&](double t){return moves[size_t(t*100)%moves.size()];};
   monoOut=false;for(int kind:{0,2,3})render(wild,48000,97,Source{kind,98},4.f);monoOut=true;}
  std::cout<<"random settings every 10 ms on noise, tones and plucks: finite and bounded\n";

  // ── 6b. The sidechain: after a high-gain amp and a delay, which blur the
  //        picks, AUTO hears the dry guitar's picks
  //        through it, a key equal to the input changes nothing, and a silent
  //        key (no source chosen) falls back to the board's own input.
  {const double rate=48000;const int block=256,frames=int(rate*4);
   std::vector<float> dry(static_cast<size_t>(frames)),wet(static_cast<size_t>(frames));
   for(int i=0;i<frames;++i){const double t=i/rate,u=std::fmod(t,.3);const int note=int(t/.3);dry[size_t(i)]=float((.25+.15*((note*7)%5)/4.)*std::min(1.,u/.004)*std::exp(-6*u)*[&]{double v=0;for(int h=1;h<=6;++h)v+=std::sin(tau*h*(98+12*(note%4))*t+h)/h;return v*.6;}());}   // picks of uneven strength, each ringing into the next
   for(int i=0;i<frames;++i){const auto amp=[&](int j){return std::tanh(20.*dry[size_t(j)]);};   // a high-gain amp, then a dotted-eighth delay
    double w=amp(i);for(int k=1;k<6;++k){const int j=i-k*int(.39*rate);if(j>=0)w+=amp(j)*std::pow(.45,k);}wet[size_t(i)]=float(w*.3);}
   float sens=50;
   const auto run=[&](const std::vector<float>& main,const std::vector<float>* side,std::vector<float>* out=nullptr){
    Engine e;e.prepare(rate,block);Settings s;s.on={true,false,true};s.filterWah=true;s.autoSource=Brain::Pick;s.autoShape=Brain::RampDown;
    s.value[AutoSens]=sens;   // at 50 this synthetic amp and delay fool the ears; the real riff does it at any SENS
    juce::AudioBuffer<float> b(2,block),k(2,block);
    for(int pos=0;pos<frames;pos+=block){
     for(int i=0;i<block;++i)for(int c=0;c<2;++c){b.setSample(c,i,main[size_t(pos+i)]);k.setSample(c,i,side?(*side)[size_t(pos+i)]:0.f);}
     e.process(b,2,s,side?&k:nullptr);
     if(out)for(int i=0;i<block;++i)out->push_back(b.getSample(0,i));
    }
    return std::pair{e.picks,e.keyActive};};
   const std::vector<float> silent(static_cast<size_t>(frames),0.f);
   const auto [ownPicks,ownKey]=run(wet,nullptr);const auto [keyPicks,keyed]=run(wet,&dry);const auto [silentPicks,silentKeyed]=run(wet,&silent);
   const unsigned plucks=unsigned(std::ceil(4/.3));
   check(keyed&&keyPicks==plucks,"AUTO does not hear the sidechain's picks");
   check(ownPicks<plucks*3/4,"The amp and delay no longer blur the picks: this test proves nothing");
   check(!silentKeyed&&silentPicks==ownPicks&&!ownKey,"A silent sidechain does not fall back to the input");
   std::vector<float> a,b;run(wet,nullptr,&a);run(wet,&wet,&b);
   check(a==b,"A sidechain equal to the input changes the audio");
   // SENS: plucks fading from firm to whisper-light; up, it hears further down.
   std::vector<float> fading(static_cast<size_t>(frames));
   for(int i=0;i<frames;++i){const double t=i/rate,u=std::fmod(t,.3);const int note=int(t/.3);
    fading[size_t(i)]=float(.3*std::pow(.6,note)*std::min(1.,u/.004)*std::exp(-6*u)*[&]{double v=0;for(int h=1;h<=6;++h)v+=std::sin(tau*h*110*t+h)/h;return v;}());}
   sens=20;const auto heavy=run(fading,nullptr).first;sens=65;const auto normal=run(fading,nullptr).first;sens=95;const auto light=run(fading,nullptr).first;
   check(heavy<normal&&normal<light,"SENS does not hear lighter picks as it goes up");
   std::cout<<"SENS 20, 65, 95 hear "<<heavy<<", "<<normal<<", "<<light<<" picks ("<<plucks<<" played, each 4.4 dB lighter)\n";
   std::cout<<"sidechain: "<<keyPicks<<" of "<<plucks<<" picks heard through an amp and a delay (the input alone: "<<ownPicks<<"); a silent key falls back; the input as key is identical\n";}

  // ── 6c. CYCLE keeps time: a pick, even one out of a pause, never restarts
  //        it, so a tremolo or wah rocks on in rhythm through new notes.
  {const double rate=48000;Brain heard,deaf;heard.prepare(rate);deaf.prepare(rate);
   Brain::Controls c;c.source=Brain::Cycle;c.sync=true;c.speed=64;c.bpm=120;
   float worst=0;
   for(int i=0;i<int(rate*4);++i){
    const double t=i/rate;float x=0;
    for(double at:{1.7,2.05,3.3}){const double u=t-at;if(u>=0&&u<.3)x+=float(.3*std::exp(-9*u)*std::sin(tau*110*t));}   // picks after a pause, close together, after another pause
    worst=std::max(worst,std::abs(heard.process(x,c)-deaf.process(0.f,c)));
   }
   check(heard.pickCount()>=3,"CYCLE's test picks were not heard: this test proves nothing");
   check(worst<1e-6f,"A pick restarted CYCLE");
   std::cout<<"CYCLE keeps time through "<<heard.pickCount()<<" picks, two out of a pause\n";}

  // ── 7. PHANTOM: a harder pick opens it further; DOWN turns that round; with
  //       WAH on and SENS at zero the treadle alone sets it, heel to toe.
  {const auto at=[](float level,bool down,bool wah,float treadle){
    Settings s;s.on={false,false,true};s.filterDown=down;s.filterWah=wah;s.value[Treadle]=treadle;if(wah)s.value[FilterSens]=0;
    Engine e;
    e.prepare(48000,256);juce::AudioBuffer<float> b(2,256);
    for(int block=0;block<120;++block){for(int i=0;i<256;++i){const float x=level*float(std::sin(tau*110*double(block*256+i)/48000));b.setSample(0,i,x);b.setSample(1,i,x);}e.process(b,2,s);}
    return e.filterHz;};
   const float soft=at(.03f,false,false,0),hard=at(.4f,false,false,0);
   check(hard>soft*3,"A harder pick does not open PHANTOM");
   check(at(.4f,true,false,0)<at(.03f,true,false,0),"DOWN does not close PHANTOM on a hard pick");
   const float heel=at(.3f,false,true,0),toe=at(.3f,false,true,100);
   check(toe>heel*5.5f&&heel>250&&heel<500&&toe>1800&&toe<3000,"WAH: the treadle does not sweep PHANTOM across a wah's range");
   std::cout<<"PHANTOM opens with the pick ("<<soft<<" to "<<hard<<" Hz), DOWN reverses, WAH sweeps "<<heel<<" to "<<toe<<" Hz\n";}

  // ── 8. CPU: the whole board on, the ambience in HALO, the expensive case.
  {Settings s;s.on={true,true,true};s.swellMode=HaloMode;s.value[Treadle]=100;s.value[Interval]=7;monoOut=false;
   double compute=0;render(s,48000,256,Source{2,110},10.f,&compute);
   const double load=compute/10.*100;
   monoOut=true;
   std::cout<<"all three pedals on, DOPPEL shifting, BANSHEE in HALO: "<<load<<"% of one core at 48 kHz\n";
   // About 2% on an M4 Max and 8% on a GitHub Windows runner: the bound is there
   // to catch a regression, not to fail a slow build machine.
   check(load<15,"Too heavy for a guitar pedal");}

  std::cout<<"all checks passed\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
}
