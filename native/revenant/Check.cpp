#include "Engine.h"
#include "../TapTempo.h"
#include <chrono>
#include <cstdlib>
#include <iostream>

// Allocation counter. Anything the engine allocates while processing is a
// dropout waiting for a busy session, so the audio path must not allocate once.
namespace {thread_local bool tracking=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p)noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p)noexcept{::operator delete(p);}

using namespace revenant;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}

struct Source {
 int kind=0;double frequency=220;
 float at(double t) const {
  switch(kind){
   case 1: return t<1e-9?1.f:0.f;                                   // impulse
   case 2: return float(.35*std::sin(6.283185307179586*frequency*t)); // steady tone
   case 3: return float(.3*(std::sin(6.283185307179586*frequency*t)   // tone + partials
                          +.4*std::sin(6.283185307179586*frequency*2*t)
                          +.2*std::sin(6.283185307179586*frequency*3*t)));
   case 4: return t<.05?float(.3*std::sin(6.283185307179586*frequency*t)):0.f;  // 50 ms burst
   case 5: return t<1.?float(.35*std::sin(6.283185307179586*frequency*t)):0.f;  // one second, then silence
   case 6: {std::uint32_t k=std::uint32_t(t*192000.+.5)*2654435761u;k^=k>>15;k*=2246822519u;k^=k>>13;  // white noise
            return float(int(k&0xffff)-32768)/32768.f*.2f;}
   case 7: {double y=0;                                              // a note through an amp and cabinet:
            for(int n=1;frequency*n<10000;++n){const double f=frequency*n;   // harmonics falling 3 dB an octave, an
             const double cab=1/std::sqrt(1+std::pow(f/4500,4)),low=f*f/std::sqrt(f*f*f*f+std::pow(80.,4)); // 80 Hz low cut,
             const double mid=1+.585*std::exp(-std::pow(std::log2(f/1200)/.6,2)); // 4 dB at 1.2 kHz, a cabinet's roll-off
             y+=std::sin(6.283185307179586*f*t+n*n*.7)/std::sqrt(double(n))*cab*low*mid;}      // above 4.5 kHz
            return float(.12*y);}
   default: return float(.4*std::exp(-1.8*t)*std::sin(6.283185307179586*220*t)); // pluck
  }
 }
};

bool velvetUnity=true;   // the voice checks below hear Velvet without its automatic level
std::vector<float> render(Settings s,double rate,int block,Source source,float seconds,
                          Engine* keep=nullptr,double* compute=nullptr){
 Engine local;Engine& e=keep?*keep:local;e.velvetUnity=velvetUnity;
 e.prepare(rate,block);
 std::vector<float> result(size_t(rate*seconds),0.f);
 juce::AudioBuffer<float> scratch(2,block);
 double elapsed=0;size_t leaked=0;
 for(size_t at=0;at<result.size();){
  const int n=std::min(int(result.size()-at),block);
  for(int i=0;i<n;++i){const float x=source.at(double(at+size_t(i))/rate);scratch.setSample(0,i,x);scratch.setSample(1,i,x);}
  juce::AudioBuffer<float> view(scratch.getArrayOfWritePointers(),2,n);
  const auto start=std::chrono::steady_clock::now();
  tracking=true;allocations=0;
  e.process(view,2,s);
  tracking=false;leaked+=allocations;
  elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
  for(int i=0;i<n;++i){
   const float y=scratch.getSample(0,i);
   check(std::isfinite(y)&&std::abs(y)<=16.f,"Nonfinite or unbounded audio");
   result[at+size_t(i)]=y;
  }
  at+=size_t(n);
 }
 check(leaked==0,"Engine allocated on the audio thread");
 if(compute)*compute=elapsed;
 return result;
}

// What Wraith adds, alone. It never touches the note, so its reverb is exactly
// the output less the input: measured through the same path a guitar takes.
std::vector<float> renderWet(const Settings& s,double rate,int block,Source source,float seconds){
 auto y=render(s,rate,block,source,seconds);
 for(size_t i=0;i<y.size();++i)y[i]-=source.at(double(i)/rate);
 return y;
}

// Power at one frequency over a window, by direct correlation.
double tonePower(const std::vector<float>& v,size_t a,size_t b,double hz,double rate){
 double re=0,im=0;
 for(size_t i=a;i<b;++i){const double w=6.283185307179586*hz*double(i)/rate;re+=v[i]*std::cos(w);im+=v[i]*std::sin(w);}
 return (re*re+im*im)/double((b-a)*(b-a));
}

// Power across a band. A delay-line pitch shifter's window splits its octave
// into sidebands a few hertz apart, so a single bin under-reads it badly.
double bandPower(const std::vector<float>& v,size_t a,size_t b,double low,double high,double rate){
 double sum=0;const double step=rate/double(b-a);
 for(double hz=std::ceil(low/step)*step;hz<=high;hz+=step)sum+=tonePower(v,a,b,hz,rate);
 return 2*sum;
}

// Second-order filter section (RBJ cookbook), for measuring in a band.
struct Biquad {
 double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
 static Biquad make(bool high,double hz,double rate){
  const double w=6.283185307179586*hz/rate,c=std::cos(w),alpha=std::sin(w)/(2*.7071067811865476),a0=1+alpha;
  Biquad q;q.b0=(high?1+c:1-c)/2/a0;q.b1=(high?-(1+c):1-c)/a0;q.b2=q.b0;q.a1=-2*c/a0;q.a2=(1-alpha)/a0;return q;
 }
 double tick(double x){const double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
};

double rms(const std::vector<float>& v,size_t a,size_t b){
 double e=0;const size_t end=std::min(b,v.size());
 for(size_t i=a;i<end;++i)e+=double(v[i])*v[i];
 return std::sqrt(e/std::max(size_t(1),end-a));
}

int main(){
 try{
  Settings off;off.on={false,false,false,false,false};

  // ── 1. Everything disengaged is the input, sample for sample. This is the
  //       "clear passthrough" guarantee and it has to be exact, not close.
  for(double rate:{44100.,48000.,96000.,192000.}){
   Source pluck;
   auto through=render(off,rate,128,pluck,.5f);
   for(size_t i=0;i<through.size();++i){
    const float expected=pluck.at(double(i)/rate);
    check(std::abs(through[i]-expected)<1e-7f,"Disengaged board is not a clean passthrough");
   }
   auto bypassed=off;bypassed.on={true,true,true,true,true,true,true};bypassed.bypass=true;
   auto silentPath=render(bypassed,rate,128,pluck,.5f);
   for(size_t i=0;i<silentPath.size();++i)
    check(std::abs(silentPath[i]-pluck.at(double(i)/rate))<1e-7f,"Bypass is not a clean passthrough");
   Engine e;e.prepare(rate,64);
   juce::AudioBuffer<float> impulse(2,512);impulse.clear();impulse.setSample(0,0,1);impulse.setSample(1,0,1);
   e.process(impulse,2,bypassed);
   for(int i=0;i<512;++i)check(std::abs(impulse.getSample(0,i)-(i==0?1.f:0.f))<1e-7f,"Bypass reports latency it does not have");
   check(e.latency()==0,"Engine claims latency");
  }
  std::cout<<"passthrough and bypass exact at four sample rates\n";

  // ── 2. Same audio at any block size, for every voicing of every pedal.
  Settings all;all.on={false,true,true,true,true,true,true};
  for(int mode=0;mode<3;++mode){
   auto s=all;s.chorusMode=s.flangerMode=s.tremMode=s.delayMode=s.wraithMode=mode;s.wraithDuck=mode==1;
   Source pluck;
   auto a=render(s,48000,64,pluck,.4f),b=render(s,48000,257,pluck,.4f),c=render(s,48000,1024,pluck,.4f);
   float worst=0;
   for(size_t i=0;i<a.size();++i)worst=std::max({worst,std::abs(a[i]-b[i]),std::abs(a[i]-c[i])});
   check(worst<1e-5f,"Block size changes the audio");
  }
  std::cout<<"block size invariant across all voicings\n";

  // ── 3. Delay actually delays by what the knob says, in every voicing.
  for(int mode=0;mode<3;++mode){
   auto s=off;s.on[4]=true;s.delayMode=mode;
   s.value[DelayTime]=250;s.value[DelayMix]=100;s.value[DelayFeedback]=0;s.value[DelayMod]=0;
   Source impulse;impulse.kind=1;
   auto tail=render(s,48000,128,impulse,1.f);
   size_t loudest=0;double best=0;
   for(size_t i=2000;i<tail.size();++i)if(std::abs(tail[i])>best){best=std::abs(tail[i]);loudest=i;}
   const double ms=double(loudest)/48.0;
   check(best>1e-4,"Delay produced no repeat");
   check(std::abs(ms-250.)<12.,"Delay time does not match the setting");
  }
  std::cout<<"delay time accurate in analog, tape and digital\n";

  // ── 4. Runaway guard: 110% repeats must self-oscillate, not explode.
  {
   auto s=off;s.on[4]=true;s.value[DelayFeedback]=110;s.value[DelayMix]=100;s.value[DelayTime]=120;
   for(int mode=0;mode<3;++mode){s.delayMode=mode;Source pluck;auto tail=render(s,48000,256,pluck,12.f);
    check(rms(tail,tail.size()-48000,tail.size())<4.,"Feedback runs away");}
  }
  std::cout<<"feedback at 110% stays bounded in every voicing\n";

  // ── 5. Tremolo modulates at the rate asked for, and at zero depth it is
  //       transparent even in the voicings that add drive.
  for(int mode=0;mode<3;++mode){
   auto flat=off;flat.on[3]=true;flat.tremMode=mode;flat.value[TremDepth]=0;
   Source tone;tone.kind=2;
   auto clean=render(flat,48000,128,tone,.3f);
   for(size_t i=0;i<clean.size();++i)
    check(std::abs(clean[i]-tone.at(double(i)/48000.))<1e-6f,"Tremolo colours the signal at zero depth");
   auto moving=flat;moving.value[TremDepth]=100;moving.value[TremRate]=5;
   auto swung=render(moving,48000,128,tone,2.f);
   const double loud=rms(swung,48000,48000+2400),quiet=rms(swung,48000+4800,48000+7200);
   check(std::max(loud,quiet)/std::max(1e-9,std::min(loud,quiet))>1.8,"Tremolo is not modulating");
  }
  std::cout<<"tremolo transparent at zero depth, modulating at full\n";

  // Full-depth volume tremolo must reach silence in both channels together.
  // Constant input exposes the envelope directly instead of confusing a sine
  // wave's own zero crossings with the pedal's attenuation.
  for(double sr:{44100.,48000.,96000.})for(int mode:{0,1})for(float hz:{.66f,4.f,20.f})for(float shape:{0.f,90.f,100.f}){
   Engine e;e.prepare(sr,128);auto s=off;s.on[3]=true;s.tremMode=mode;
   s.value[TremDepth]=100;s.value[TremSpread]=0;s.value[TremRate]=hz;s.value[TremShape]=shape;
   juce::AudioBuffer<float> audio(2,128);float lowest=1,highest=0;int silent=0;
   const int count=int(sr*3./hz);
   for(int at=0;at<count;at+=128){
    for(int c=0;c<2;++c)for(int i=0;i<128;++i)audio.setSample(c,i,.2f);
    e.process(audio,2,s);
    if(at<sr/hz)continue;
    for(int i=0;i<128;++i){float v=std::abs(audio.getSample(0,i));lowest=std::min(lowest,v);highest=std::max(highest,v);if(v<1e-7f)++silent;
     check(std::abs(audio.getSample(0,i)-audio.getSample(1,i))<1e-7f,"Zero Spread does not chop both channels together");}
   }
   check(lowest<1e-6f,"Full-depth tremolo never reaches silence");
   check(highest>.15f,"Tremolo never opens sufficiently");
   if(shape>=90)check(silent>int(sr*.002),"Sharp tremolo has no sustained silent interval");
  }
  std::cout<<"Optical and Bias full-depth cutouts verified at three rates and speeds\n";

  // ── 6. Chorus and flanger move the signal without adding level or blowing up.
  for(int mode=0;mode<3;++mode){
   auto s=off;s.on[1]=true;s.chorusMode=mode;s.value[ChorusMix]=50;s.value[ChorusDepth]=80;
   Source tone;tone.kind=3;
   auto wet=render(s,48000,128,tone,1.5f);
   auto dryRun=render(off,48000,128,tone,1.5f);
   const double wetLevel=rms(wet,24000,72000),dryLevel=rms(dryRun,24000,72000);
   check(wetLevel>dryLevel*.25&&wetLevel<dryLevel*2.,"Chorus level is wrong");
   auto f=off;f.on[2]=true;f.flangerMode=mode;f.value[FlangerDepth]=90;f.value[FlangerRegen]=85;
   auto flanged=render(f,48000,128,tone,2.f);
   check(rms(flanged,48000,96000)<dryLevel*4.,"Flanger regeneration runs away");
   check(rms(flanged,48000,96000)>dryLevel*.05,"Flanger cancelled the signal entirely");
  }
  std::cout<<"chorus and flanger stable in every voicing\n";

  // ── 7. The tuner is retired. Its switch and mute stay in old sessions, but
  //       engaging them can neither mute nor colour the board.
  {
   auto s=off;s.on[0]=true;s.tunerMute=true;
   Source tone;tone.kind=2;
   auto heard=render(s,48000,128,tone,.5f);
   for(size_t i=0;i<heard.size();++i)
    check(std::abs(heard[i]-tone.at(double(i)/48000.))<1e-7f,"Retired tuner switch changes the signal");
  }
  std::cout<<"retired tuner switch is inert\n";

  // Combined routing must match two separate pedals: delay into tremolo.
  // This also checks that tremolo gates echoes, not just the original note.
  for(int mode=0;mode<3;++mode){
   Engine combined,delayOnly,tremOnly;combined.prepare(48000,128);delayOnly.prepare(48000,128);tremOnly.prepare(48000,128);
   auto both=off;both.on[3]=both.on[4]=true;both.delayMode=mode;
   both.value[TremDepth]=100;both.value[TremShape]=100;both.value[TremSpread]=0;both.value[TremRate]=4;
   both.value[DelayTime]=170;both.value[DelayMix]=100;both.value[DelayFeedback]=65;
   auto ds=both;ds.on[3]=false;auto ts=both;ts.on[4]=false;
   juce::AudioBuffer<float> actual(2,128),expected(2,128);
   float worst=0;int silentTail=0;float audibleTail=0;
   for(int at=0;at<96000;at+=128){
    for(int c=0;c<2;++c)for(int i=0;i<128;++i){const float input=at+i<4800?float(.2*std::sin(pi2*220*(at+i)/48000.)):0;actual.setSample(c,i,input);expected.setSample(c,i,input);}
    combined.process(actual,2,both);delayOnly.process(expected,2,ds);tremOnly.process(expected,2,ts);
    for(int c=0;c<2;++c)for(int i=0;i<128;++i){worst=std::max(worst,std::abs(actual.getSample(c,i)-expected.getSample(c,i)));if(at>9600){const float v=std::abs(actual.getSample(c,i));audibleTail=std::max(audibleTail,v);if(v<1e-7f)++silentTail;}}
   }
   check(worst<1e-6f,"Combined chain does not process Delay before Tremolo");
   check(audibleTail>.01f&&silentTail>4800,"Tremolo is not gating an audible delay tail");
  }
  std::cout<<"Delay into Tremolo matches serial pedals and gates echoes in every delay mode\n";

  // ── 9. Tempo sync: an eighth at 120 bpm is 250 ms, wherever it comes from.
  {
   auto s=off;s.on[4]=true;s.delaySync=true;s.delayDiv=3;s.bpm=120;
   s.value[DelayMix]=100;s.value[DelayFeedback]=0;s.value[DelayMod]=0;s.delayMode=2;
   Source impulse;impulse.kind=1;
   Engine e;
   auto tail=render(s,48000,128,impulse,1.f,&e);
   size_t loudest=0;double best=0;
   for(size_t i=2000;i<tail.size();++i)if(std::abs(tail[i])>best){best=std::abs(tail[i]);loudest=i;}
   check(std::abs(double(loudest)/48.0-250.)<12.,"Synced delay is not on the beat");
   s.tremSync=true;s.tremDiv=1;s.on[3]=true;
   Source tone;tone.kind=2;
   Engine t;render(s,48000,128,tone,1.f,&t);
   check(std::abs(t.tremoloHertz-2.f)<.01f,"Synced tremolo is not at the beat rate");
  }
  std::cout<<"tempo sync lands on the beat for delay and tremolo\n";

  // ── 9b. Tap tempo: a session starts clean, then averages every interval.
  {
   jedipalm::TapTempo tap;
   check(tap.tap(10000)==0,"First tap changed the tempo");
   check(std::abs(tap.tap(11000)-60)<1e-9,"Second tap is not the tempo of its own interval");
   // Human taps around one a second: the session average closes in on 60.
   const double gaps[]={1040,970,1015,985,1030,960,1010};double t=11000,bpm=0;
   for(double gap:gaps){t+=gap;bpm=tap.tap(t);}
   check(std::abs(bpm-60)<.6,"A long tapping session does not settle on the played tempo");
   check(std::abs(60000./1010-60)>std::abs(bpm-60),"Averaging did no better than the last tap alone");
   // After a pause the old tempo plays no part.
   t+=5000;check(tap.tap(t)==0,"A tap after a pause changed the tempo");
   t+=500;check(std::abs(tap.tap(t)-120)<1e-9,"A new session kept the old tempo");
   t+=500;check(std::abs(tap.tap(t)-120)<1e-9,"Steady taps drifted");
   // A deliberate change restarts from the previous tap; a bounce is ignored.
   t+=750;check(std::abs(tap.tap(t)-80)<1e-9,"A new tempo was averaged with the old one");
   t+=40;check(tap.tap(t)==0,"A switch bounce counted as a tap");
   t+=710;check(std::abs(tap.tap(t)-80)<1e-9,"The tap after a bounce lost its interval");
  }
  std::cout<<"tap tempo: clean sessions, interval averaging, tempo changes and bounces\n";

  // Through-zero polarity must cancel coincident taps, not double them.
  {
   auto s=off;s.on[2]=true;s.flangerMode=1;s.value[FlangerDepth]=0;s.value[FlangerRegen]=0;
   Source tone;tone.kind=2;auto wet=render(s,48000,64,tone,.5f);
   check(rms(wet,12000,24000)<1e-7,"Through-zero coincident taps do not cancel");
  }
  // Invalid tempo and minimum BBD tone must remain finite at every supported rate.
  for(double rate:{44100.,48000.,96000.}){
   auto s=off;s.on[1]=s.on[4]=true;s.value[ChorusTone]=400;s.value[DelayTone]=600;
   s.bpm=std::numeric_limits<double>::quiet_NaN();s.delaySync=s.tremSync=true;
   Source tone;tone.kind=3;auto wet=render(s,rate,31,tone,.5f);
   for(float x:wet)check(std::isfinite(x),"Invalid tempo or low BBD tone produced nonfinite audio");
  }
  std::cout<<"through-zero cancellation and defensive parameter checks pass\n";

  // A centred stereo input must still produce alternating ping-pong repeats.
  {
   Engine e;e.prepare(48000,128);auto s=off;s.on[4]=true;s.delayMode=2;s.delayPing=true;
   s.value[DelayTime]=100;s.value[DelayMod]=0;s.value[DelayMix]=100;s.value[DelayFeedback]=60;
   double energy[2][2]{};juce::AudioBuffer<float> b(2,128);
   for(int start=0;start<14400;start+=128){b.clear();if(start==0){b.setSample(0,0,.25f);b.setSample(1,0,.25f);}e.process(b,2,s);
    for(int i=0;i<128;++i)for(int repeatIndex=0;repeatIndex<2;++repeatIndex)if(std::abs(start+i-4800*(repeatIndex+1))<150)for(int c=0;c<2;++c)energy[repeatIndex][c]+=b.getSample(c,i)*b.getSample(c,i);
   }
   check(energy[0][0]>energy[0][1]*100&&energy[0][0]>1e-5,"First ping-pong repeat is not on left");
   check(energy[1][1]>energy[1][0]*100&&energy[1][1]>1e-5,"Second ping-pong repeat is not on right");
  }
  std::cout<<"ping-pong alternates a centred guitar between stereo channels\n";

  // ── 10. Cost. A guitar board has to leave room for the amp after it.
  for(int mode=0;mode<3;++mode){
   Settings busy;busy.on={true,true,true,true,true,true,true};busy.wraithMode=mode;
   busy.value[DelayFeedback]=60;busy.value[DelayMix]=40;busy.value[ChorusMix]=50;busy.value[WraithMix]=80;busy.value[WraithDecay]=10;busy.value[WraithShimmer]=80;
   double compute=0;Source pluck;
   render(busy,48000,128,pluck,5.f,nullptr,&compute);
   std::cout<<"five seconds of every pedal engaged, Wraith "<<wraithModes[size_t(mode)]<<", in "<<compute<<" s of CPU\n";
   check(compute<1.5,"Engine is too expensive");
  }

  // Velvet is a no-lookahead parallel voice, and must not alter the dry path.
  velvetUnity=false;
  for(double rate:{44100.,48000.,96000.}){
   auto tone=preset(5);Source source;source.kind=3;source.frequency=82.4069;
   auto full=render(tone,rate,96,source,.5f),other=render(tone,rate,256,source,.5f);
   float worst=0;for(size_t i=0;i<full.size();++i)worst=std::max(worst,std::abs(full[i]-other[i]));
   check(worst<1e-6f,"Velvet changes with buffer size");
   tone.value[VelvetMix]=0;auto dry=render(tone,rate,96,source,.5f);
   for(size_t i=0;i<dry.size();++i)check(std::abs(dry[i]-source.at(double(i)/rate))<1e-7f,"Velvet mix zero is not dry");
   tone.value[VelvetMix]=preset(5).value[VelvetMix]*.5f;auto half=render(tone,rate,96,source,.5f);
   for(size_t i=0;i<dry.size();++i)check(std::abs(half[i]-(dry[i]+full[i])*.5f)<1e-6f,"Velvet mix is not a parallel blend");
   // No knob jumps off zero: a hair of SCOOP, SMOOTH or DRIVE is a hair of change
   // (until 3.5.0 all three at zero bypassed the circuit).
   tone.value[VelvetMix]=100;tone.value[VelvetDrive]=tone.value[VelvetBody]=tone.value[VelvetSmooth]=0;
   const auto lowest=render(tone,rate,96,source,.5f);
   for(const int knob:{int(VelvetBody),int(VelvetSmooth),int(VelvetDrive)}){
    auto nudged=tone;nudged.value[size_t(knob)]=.5f;const auto y=render(nudged,rate,96,source,.5f);
    double change=0,energy=1e-20;for(size_t i=0;i<y.size();++i){change+=double(y[i]-lowest[i])*(y[i]-lowest[i]);energy+=double(lowest[i])*lowest[i];}
    check(change<energy*1e-3,"Half a percent of a Velvet knob makes a jump");
   }
   auto extreme=preset(6);extreme.value[VelvetDrive]=extreme.value[VelvetBody]=extreme.value[VelvetSmooth]=extreme.value[VelvetMix]=100;
   Engine e;auto stressed=render(extreme,rate,96,source,.5f,&e);check(e.latency()==0,"Velvet adds reported latency");
   juce::AudioBuffer<float> silence(2,96);for(int n=0;n<int(rate)/96;++n){silence.clear();e.process(silence,2,extreme);}
   check(silence.getMagnitude(0,96)<1e-7f,"Velvet leaves a DC offset or self oscillation");
  }
  // Simultaneous pedals must match Velvet followed by Tremolo, not a blend
  // between two modes. Check all three Tremolo voices and multiple rates.
  for(double rate:{44100.,48000.,96000.})for(int mode=0;mode<3;++mode){
   Engine combined,velvetOnly,tremOnly;for(auto* e:{&combined,&velvetOnly,&tremOnly})e->prepare(rate,96);
   auto both=preset(5);both.on[3]=true;both.tremMode=mode;both.value[TremDepth]=80;
   auto vs=both;vs.on[3]=false;auto ts=both;ts.on[5]=false;
   juce::AudioBuffer<float> a(2,96),b(2,96);
   for(int block=0;block<300;++block){
    for(int c=0;c<2;++c)for(int i=0;i<96;++i)a.setSample(c,i,.15f*std::sin(float(block*96+i)*6.2831853f*110.f/float(rate)));
    b.makeCopyOf(a);combined.process(a,2,both);velvetOnly.process(b,2,vs);tremOnly.process(b,2,ts);
    for(int c=0;c<2;++c)for(int i=0;i<96;++i)check(std::abs(a.getSample(c,i)-b.getSample(c,i))<1e-6f,"Velvet into Tremolo differs from separate serial pedals");
   }
  }
  std::cout<<"PASS: independent Velvet before all Tremolo voices at 44.1/48/96 kHz\n";
  velvetUnity=true;
  // Velvet comes on at the level it was off: learned once for each setting
  // from the playing, then there from the start every time it is switched in.
  {
   Engine e;e.prepare(48000,128);auto on=preset(5);on.value[VelvetDrive]=70;on.value[VelvetMix]=100;on.value[VelvetBody]=45;on.value[VelvetSmooth]=35;
   auto off=on;off.on[5]=false;long long t=0;juce::AudioBuffer<float> a(2,128);
   const std::array<double,6> notes{82.41,110.,146.83,196.,246.94,329.63};
   const auto play=[&](const Settings& set,double seconds){
    double energy=0;const int blocks=int(seconds*48000/128);
    for(int b=0;b<blocks;++b){
     for(int i=0;i<128;++i,++t){const double at=double(t%24000)/48000,f=notes[size_t((t/24000)%6)];double x=0;for(int h=1;h<=6;++h)x+=std::sin(6.283185307179586*f*h*at)/h;const float v=float(.1*x*std::exp(-at/.35));a.setSample(0,i,v);a.setSample(1,i,v);}
     e.process(a,2,set);for(int c=0;c<2;++c)for(int i=0;i<128;++i)energy+=double(a.getSample(c,i))*a.getSample(c,i);
    }
    return 10*std::log10(energy/(blocks*256.)+1e-20);
   };
   const double dry=play(off,3);play(on,.5);check(e.velvetHeard()>0,"Velvet is not listening");play(on,9.5);const float learned=e.velvetMakeup();const double wet=play(on,3);
   std::cout<<"Velvet at drive 70: makeup "<<learned<<" dB, on against off "<<wet-dry<<" dB\n";
   check(learned<-3.f&&std::abs(wet-dry)<2.,"Velvet does not come on at the level it was off");
   play(off,1);play(on,.1);check(std::abs(e.velvetMakeup()-learned)<.5f,"Velvet switched in again did not come in at its level");
   auto softer=on;softer.value[VelvetDrive]=30;play(softer,10);const float second=e.velvetMakeup();
   check(std::abs(second-learned)>.5f,"A second drive did not learn its own level");
   play(on,.1);check(std::abs(e.velvetMakeup()-learned)<.5f,"A drive heard before did not come back at its level");
   play(softer,.1);check(std::abs(e.velvetMakeup()-second)<.5f,"The other drive heard before did not come back at its level");
   // What is learned goes with the state.
   Engine other;other.prepare(48000,128);other.velvetLevels.read(e.velvetLevels.text());
   check(other.velvetLevels.find(1)==std::nullopt&&e.velvetLevels.text().isNotEmpty(),"Velvet's learned levels did not write out");
  }
  std::cout<<"PASS: Velvet at the level it was off, learned once per setting and there from the start after\n";
  // Scoop (BODY's ID) must take the mids out against the lows; Smooth must
  // reduce edge without muting the voice.
  {
   velvetUnity=false;
   auto s=preset(5);s.value[VelvetMix]=100;s.value[VelvetDrive]=s.value[VelvetSmooth]=0;
   const auto level=[&](float scoop,float hz){s.value[VelvetBody]=scoop;Source tone{2,hz};return rms(render(s,48000,128,tone,.5f),12000,24000);};
   const double mids=level(100,600)/level(10,600),lows=level(100,120)/level(10,120);
   check(mids<lows*.4,"Velvet Scoop does not take the mids out against the lows");
   s.value[VelvetBody]=0;
   Source high{2,6000};s.value[VelvetBody]=0;s.value[VelvetDrive]=50;auto bright=render(s,48000,128,high,.5f);
   s.value[VelvetSmooth]=100;auto smooth=render(s,48000,128,high,.5f);
   check(rms(smooth,12000,24000)<rms(bright,12000,24000)*.7,"Velvet Smooth does not soften upper edge");
   velvetUnity=true;
  }
  // Rapid mode/parameter automation must remain bounded and preserve stereo
  // symmetry. A distortion's own edges are steep, so a click is a step at a
  // switch or a knob jump well beyond the steepest the pedal makes when settled.
  {
   Engine e;e.prepare(48000,96);auto s=preset(5);juce::AudioBuffer<float> b(2,96);float previous=0,settled=0,switching=0;
   for(int block=0;block<500;++block){
    if(block%20==0){s.on[5]=!s.on[5];s.value[VelvetDrive]=block%40?100:0;s.value[VelvetSmooth]=block%40?100:0;}
    for(int i=0;i<96;++i){const float x=.2f*std::sin(float(block*96+i)*6.2831853f*82.f/48000.f);b.setSample(0,i,x);b.setSample(1,i,x);}
    e.process(b,2,s);for(int i=0;i<96;++i){const float x=b.getSample(0,i);check(std::isfinite(x),"Velvet automation is nonfinite");check(std::abs(x-b.getSample(1,i))<1e-7f,"Velvet shifts a centred source");
     auto& worst=block%20<3?switching:settled;if(block>0)worst=std::max(worst,std::abs(x-previous));previous=x;}
   }
   check(switching<settled*1.15f+.005f,"Velvet mode/knob automation clicks");
  }
  std::cout<<"Velvet: dry at zero MIX, no jump off zero on any knob, parallel mix, zero latency, buffer invariance, body/smooth voicing, silence and automation pass\n";

  // ── 11. Wraith ─────────────────────────────────────────────────────────
  Settings wraithOnly=off;wraithOnly.on[6]=true;
  // The reverb at its own level: MIX at its centre, measured without the note.
  auto wetOnly=wraithOnly;wetOnly.value[WraithMix]=50;wetOnly.value[WraithBloom]=0;wetOnly.value[WraithShimmer]=0;

  // MIX is the reverb: at zero the pedal is the dry signal, exactly, with
  // every other knob up, in every room at every rate.
  for(double rate:{44100.,48000.,96000.})for(int mode=0;mode<3;++mode){
   auto s=wraithOnly;s.wraithMode=mode;s.value[WraithMix]=0;s.value[WraithDecay]=10;
   for(auto knob:{WraithBloom,WraithShimmer,WraithGlass})s.value[size_t(knob)]=100;
   Source pluck;auto y=render(s,rate,128,pluck,.5f);
   for(size_t i=0;i<y.size();++i)check(std::abs(y[i]-pluck.at(double(i)/rate))<1e-7f,"Wraith at zero MIX is not dry");
  }

  // The pick attack is untouched at every MIX: the reverb is only ever
  // added to the note, so what comes out is exactly the dry signal plus
  // MIX's share of one and the same reverb (on its square taper, a quarter
  // of the knob a sixteenth of full, half a quarter), in every room at every
  // rate, BLOOM or not.
  for(double rate:{44100.,48000.,96000.})for(int mode=0;mode<3;++mode)for(float bloom:{0.f,100.f}){
   auto s=wraithOnly;s.wraithMode=mode;s.value[WraithBloom]=bloom;Source pluck;
   std::array<std::vector<float>,3> y;
   for(size_t k=0;k<3;++k){s.value[WraithMix]=k==0?25.f:k==1?50.f:100.f;y[k]=renderWet(s,rate,128,pluck,.3f);}
   double added=0;for(float w:y[1])added=std::max(added,double(std::abs(w)));check(added>1e-3,"Wraith added no reverb");
   for(size_t i=0;i<y[1].size();++i)check(std::abs(y[0][i]-.25f*y[1][i])<2e-6f&&std::abs(y[2][i]-4.f*y[1][i])<8e-6f,"Wraith takes something away from the note");
  }
  // DECAY's bottom is a short room, never silence: with MIX up, every room
  // answers a short burst at the shortest DECAY, and has died away a second
  // after it.
  for(int mode=0;mode<3;++mode){
   auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=.3f;Source burst;burst.kind=4;
   const auto y=renderWet(s,48000,128,burst,1.5f);
   const double ring=rms(y,0,9600),after=rms(y,57600,72000);
   if(!(ring>1e-3&&after<ring*1e-3))std::cerr<<wraithModes[size_t(mode)]<<": shortest DECAY "<<ring<<" then "<<after<<"\n";
   check(ring>1e-3,"Wraith's shortest DECAY is silent");
   check(after<ring*1e-3,"Wraith's shortest DECAY rings on");
  }
  // There is no pre-delay: with BLOOM at zero the reverb begins within 3 ms
  // of the note, in every room at every rate.
  for(double rate:{44100.,48000.,96000.})for(int mode=0;mode<3;++mode){
   auto s=wetOnly;s.wraithMode=mode;Source click;click.kind=1;
   auto y=renderWet(s,rate,128,click,.1f);double arrival=-1;
   for(size_t i=0;i<y.size();++i)if(std::abs(y[i])>1e-6f){arrival=double(i)/rate*1000;break;}
   if(!(arrival>=0&&arrival<3))std::cerr<<rate<<" Hz, "<<wraithModes[size_t(mode)]<<": first arrival "<<arrival<<" ms\n";
   check(arrival>=0&&arrival<3,"Wraith has a pre-delay");
  }
  // And the reverb then arrives promptly instead of swelling in: 50 ms after
  // a short burst of noise, both channels together are within 6 dB of their
  // loudest, in every room. (A pure tone would measure the room's beating
  // between reflections, not its build-up.)
  for(int mode=0;mode<3;++mode){
   auto s=wetOnly;s.wraithMode=mode;Source noise;noise.kind=6;
   Engine e;e.prepare(48000,128);juce::AudioBuffer<float> b(2,128);std::vector<double> energy;
   for(int at=0;at<48000;at+=128){
    std::array<float,128> fed{};
    for(int i=0;i<128;++i){const float x=at+i<960?noise.at(double(at+i)/48000.):0.f;fed[size_t(i)]=x;b.setSample(0,i,x);b.setSample(1,i,x);}
    e.process(b,2,s);for(int i=0;i<128;++i){const double l=b.getSample(0,i)-fed[size_t(i)],r=b.getSample(1,i)-fed[size_t(i)];energy.push_back(l*l+r*r);}
   }
   const auto window=[&](size_t a){double sum=0;for(size_t i=a;i<a+480;++i)sum+=energy[i];return sum;};
   double loudest=0;for(size_t a=0;a+480<=energy.size();a+=240)loudest=std::max(loudest,window(a));
   if(window(2400)<=loudest*.25)std::cerr<<wraithModes[size_t(mode)]<<": "<<10*std::log10(window(2400)/loudest)<<" dB at 50 ms\n";
   check(window(2400)>loudest*.25,"Wraith swells in instead of arriving with the note");
  }
  // BLOOM swells the reverb in behind a note and blooms past it: 50 ms into a
  // held note it is well below where it would be without BLOOM, and by a
  // second and a half it is above it.
  for(int mode=0;mode<3;++mode){
   const auto wet=[&](float bloom){auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=1;s.value[WraithBloom]=bloom;Source tone;tone.kind=2;
    return renderWet(s,48000,128,tone,1.6f);};
   const auto plain=wet(0),bloomed=wet(100);
   const double early=rms(bloomed,1920,2880)/rms(plain,1920,2880),late=rms(bloomed,67200,76800)/rms(plain,67200,76800);
   if(!(early<.5&&late>1.05))std::cerr<<wraithModes[size_t(mode)]<<": bloom "<<20*std::log10(early)<<" dB at 50 ms, "<<20*std::log10(late)<<" dB at 1.5 s\n";
   check(early<.5,"BLOOM does not swell the reverb in");
   check(late>1.05,"BLOOM never blooms past the plain room");
  }
  // And BLOOM is heard whatever DECAY is. At the shortest DECAY, after a
  // 50 ms burst, BLOOM at full peaks at least a sixth of a second after the
  // burst (it swells) and a second and a half later is still at least 20 dB
  // above the room alone (it rings on); held, it makes the reverb bigger but
  // never more than 8 dB louder.
  for(int mode=0;mode<3;++mode){
   const auto wet=[&](float bloom,int kind,float seconds){auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=.3f;s.value[WraithBloom]=bloom;Source source;source.kind=kind;
    return renderWet(s,48000,128,source,seconds);};
   const auto plain=wet(0,4,2.f),bloomed=wet(100,4,2.f);
   size_t loudest=0;double best=0;for(size_t a=0;a+2400<=bloomed.size();a+=480){const double v=rms(bloomed,a,a+2400);if(v>best){best=v;loudest=a;}}
   const double peakAt=double(loudest+1200)/48000.,later=rms(bloomed,72000,74400)/std::max(1e-12,rms(plain,72000,74400));
   const double held=rms(wet(100,2,3.f),96000,144000)/rms(wet(0,2,3.f),96000,144000);
   if(!(peakAt>.17&&later>10&&held<2.5&&held>.9))std::cerr<<wraithModes[size_t(mode)]<<": short-room bloom peaks at "<<peakAt<<" s, "<<20*std::log10(later)<<" dB at 1.5 s, held "<<20*std::log10(held)<<" dB\n";
   check(peakAt>.17,"BLOOM does not swell a short room");
   check(later>10,"BLOOM does not ring on past a short room");
   check(held<2.5&&held>.9,"BLOOM changes the held level too much");
  }
  std::cout<<"Wraith adds to the note without touching it at any MIX, is silent only at zero MIX, is a short room at the bottom of DECAY, has no pre-delay, arrives without a swell, and BLOOM swells in, blooms and rings on at any DECAY\n";

  // SHIMMER: an octave above and below a held note gathers in the tail, and
  // the halo is clearly heard, while the highs stay where they were.
  for(int mode=0;mode<3;++mode){
   struct Tail {double note,up,down,high,level;};
   const auto measure=[&](float shimmer){
    auto s=wetOnly;s.wraithMode=mode;s.value[WraithShimmer]=shimmer;Source tone;tone.kind=5;tone.frequency=330;
    auto y=renderWet(s,48000,128,tone,3.5f);Tail t{};
    t.note=bandPower(y,72000,168000,320,340,48000);t.up=bandPower(y,72000,168000,640,680,48000);t.down=bandPower(y,72000,168000,160,170,48000);
    std::array<Biquad,4> band{Biquad::make(true,4000,48000),Biquad::make(true,4000,48000),Biquad::make(false,8000,48000),Biquad::make(false,8000,48000)};
    double high=0;for(size_t i=0;i<y.size();++i){double v=y[i];for(auto& f:band)v=f.tick(v);if(i>=72000)high+=v*v;}
    t.high=high/96000;t.level=rms(y,72000,168000);return t;
   };
   const auto plain=measure(0),shimmer=measure(100);
   const auto db=[](double power){return 10*std::log10(power+1e-30);};
   const double up=db(shimmer.up/shimmer.note),down=db(shimmer.down/shimmer.note),gainedUp=db(shimmer.up/plain.up),gainedDown=db(shimmer.down/plain.down);
   // The highs are measured against the halo itself, which is now louder
   // than the note: on a pure tone, 4-8 kHz stays 40 dB under it. (What the
   // band filter reads there is mostly the halo's own octave leaking through
   // its skirt; the wide-band test below is the one that shows the highs
   // never rise.)
   const double high=db(shimmer.high/shimmer.up),level=20*std::log10(shimmer.level/plain.level);
   if(!(up>-20&&down>-20&&gainedUp>15&&gainedDown>15&&high<-40&&level>6&&level<18))
    std::cerr<<wraithModes[size_t(mode)]<<": shimmer up "<<up<<" dB (+"<<gainedUp<<"), down "<<down<<" dB (+"<<gainedDown<<"), highs "<<high<<" dB under the halo, level "<<level<<" dB\n";
   check(up>-20&&gainedUp>15,"SHIMMER adds no octave above");
   check(down>-20&&gainedDown>15,"SHIMMER adds no octave below");
   check(high<-40,"SHIMMER climbs into the highs");
   // A pure tone inside the halo's band is its loudest case, and the
   // CATHEDRAL, whose tank holds the octave longest, the loudest of the
   // rooms (about 16.5 dB): on a guitar, whose weight is mostly below the
   // band, full SHIMMER lifts the reverb by about 6 dB.
   check(level>6,"SHIMMER's halo is not heard");
   check(level<18,"SHIMMER swamps the tail");
  }
  // On a wide-band source the highs do not rise at all.
  {
   const auto top=[&](float shimmer){auto s=wetOnly;s.value[WraithShimmer]=shimmer;s.value[WraithDecay]=4;Source noise;noise.kind=6;
    auto y=renderWet(s,48000,128,noise,3.f);
    std::array<Biquad,4> band{Biquad::make(true,4000,48000),Biquad::make(true,4000,48000),Biquad::make(false,8000,48000),Biquad::make(false,8000,48000)};
    double sum=0;for(size_t i=0;i<y.size();++i){double v=y[i];for(auto& f:band)v=f.tick(v);if(i>=96000)sum+=v*v;}return sum;};
   const double rise=10*std::log10(top(100)/top(0));
   if(rise>1)std::cerr<<"shimmer lifts 4-8 kHz by "<<rise<<" dB\n";
   check(rise<1,"SHIMMER brightens the tail");
  }
  // SHIMMER is heard whatever DECAY is: at the shortest DECAY its halo rings
  // on after a note the room alone has long let go of, at least 20 dB above
  // it from half a second to two seconds later.
  for(int mode=0;mode<3;++mode){
   const auto tail=[&](float shimmer){auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=.3f;s.value[WraithShimmer]=shimmer;Source tone;tone.kind=5;tone.frequency=330;
    return rms(renderWet(s,48000,128,tone,3.5f),72000,144000);};
   const double gained=20*std::log10(tail(100)/std::max(1e-12,tail(0)));
   if(gained<20)std::cerr<<wraithModes[size_t(mode)]<<": shimmer over a short room "<<gained<<" dB\n";
   check(gained>20,"SHIMMER is not heard over a short room");
  }
  std::cout<<"Wraith SHIMMER adds both octaves at any DECAY, heard but never in the highs\n";

  // DECAY is an RT60. A burst of noise, both channels, in the 350-1400 Hz
  // band where RT60 is normally quoted: the level after the room's build-up
  // falls along a straight line in dB, and that line drops 60 dB in the
  // knob's time, in every room at every rate.
  for(double rate:{44100.,48000.,96000.})for(int mode=0;mode<3;++mode)for(float decay:{1.5f,4.f,10.f}){
   auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=decay;s.value[WraithGlass]=100;
   Engine e;e.prepare(rate,512);juce::AudioBuffer<float> b(2,512);Source noise;noise.kind=6;
   std::array<std::array<Biquad,4>,2> band;
   for(auto& f:band)f={Biquad::make(true,350,rate),Biquad::make(true,350,rate),Biquad::make(false,1400,rate),Biquad::make(false,1400,rate)};
   std::vector<double> energy;const int total=int(rate*(double(decay)+1.5));
   for(int at=0;at<total;at+=512){
    const int n=std::min(512,total-at);juce::AudioBuffer<float> view(b.getArrayOfWritePointers(),2,n);
    std::array<float,512> fed{};
    for(int i=0;i<n;++i){const double t=double(at+i)/rate;const float x=t<.05?noise.at(t):0.f;fed[size_t(i)]=x;view.setSample(0,i,x);view.setSample(1,i,x);}
    e.process(view,2,s);
    for(int i=0;i<n;++i){double sum=0;for(size_t c=0;c<2;++c){double v=view.getSample(int(c),i)-fed[size_t(i)];for(auto& f:band[c])v=f.tick(v);sum+=v*v;}energy.push_back(sum);}
   }
   const size_t w=size_t(rate*.04);std::vector<double> level(energy.size());double running=0;
   for(size_t i=0;i<energy.size();++i){running+=energy[i];if(i>=w)running-=energy[i-w];level[i]=running;}
   const size_t peak=size_t(std::max_element(level.begin(),level.end())-level.begin());
   double sx=0,sy=0,sxx=0,sxy=0,count=0;
   for(size_t i=peak;i<level.size();++i){const double db=10*std::log10(level[i]/level[peak]+1e-30);
    if(db<-10&&db>-50){const double t=double(i)/rate;sx+=t;sy+=db;sxx+=t*t;sxy+=t*db;++count;}}
   check(count>rate*.1,"Wraith tail does not decay");
   const double measured=-60/((count*sxy-sx*sy)/(count*sxx-sx*sx));
   if(std::abs(measured-decay)/decay>.1){std::cerr<<rate<<" Hz, "<<wraithModes[size_t(mode)]<<", "<<decay<<" s set, "<<measured<<" s measured\n";check(false,"Wraith decay is not the RT60 the knob says");}
  }
  std::cout<<"Wraith decay is the RT60 on the knob in every room at 44.1/48/96 kHz\n";

  // The longest DECAY still ends: ten seconds with MIX, GLASS, SHIMMER and
  // BLOOM all the way up, after loud playing, is 60 dB down twenty seconds
  // later and still falling, in every room.
  for(int mode=0;mode<3;++mode){
   auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=10;s.value[WraithMix]=100;s.value[WraithGlass]=100;s.value[WraithShimmer]=100;s.value[WraithBloom]=100;
   Engine e;e.prepare(48000,512);juce::AudioBuffer<float> b(2,512);std::vector<float> y;
   for(int at=0;at<48000*32;at+=512){
    std::array<float,512> fed{};
    for(int i=0;i<512;++i){const double t=double(at+i)/48000.;const float x=t<4?float(.7*std::sin(pi2*110*t)+.25*std::sin(pi2*1320*t)):0.f;fed[size_t(i)]=x;b.setSample(0,i,x);b.setSample(1,i,x);}
    e.process(b,2,s);for(int i=0;i<512;++i)y.push_back(b.getSample(0,i)-fed[size_t(i)]);
   }
   const double playing=rms(y,48000*2,48000*4),after=rms(y,48000*24,48000*26),later=rms(y,48000*30,48000*32);
   if(!(after<playing*1e-3&&later<after))std::cerr<<wraithModes[size_t(mode)]<<": "<<playing<<", "<<after<<", "<<later<<"\n";
   check(after<playing*1e-3,"Wraith at full decay does not die away");
   check(later<after,"Wraith at full decay stops falling");
  }
  std::cout<<"Wraith at full DECAY always fades away, in every room\n";

  // Trails: lifting the footswitch closes the input but the tail rings on,
  // then the pedal is exactly silent again once the tail has gone.
  {
   Engine e;e.prepare(48000,128);auto s=wraithOnly;s.value[WraithDecay]=1;s.value[WraithMix]=50;
   juce::AudioBuffer<float> b(2,128);std::vector<float> in,out;
   for(int at=0;at<48000*12;at+=128){
    s.on[6]=at<48000;
    for(int i=0;i<128;++i){const double t=double(at+i)/48000.;const float x=t<.9?float(.3*std::sin(pi2*196*t)):0.f;b.setSample(0,i,x);b.setSample(1,i,x);in.push_back(x);}
    e.process(b,2,s);for(int i=0;i<128;++i)out.push_back(b.getSample(0,i));
   }
   double tail=0;for(size_t i=52800;i<57600;++i)tail=std::max(tail,double(std::abs(out[i])));
   check(tail>1e-3,"Wraith cut its tail instead of trailing");
   for(size_t i=out.size()-48000;i<out.size();++i)check(out[i]==0.f,"Wraith tail never reached exact silence");
  }
  std::cout<<"Wraith trails after the switch lifts and then returns to exact silence\n";

  // Switching rooms mid-tail: the old room rings out under the new one, so
  // there is no gap and no click.
  for(int from=0;from<3;++from){
   const int to=(from+1)%3;auto s=wetOnly;s.wraithMode=from;
   Engine e;e.prepare(48000,128);juce::AudioBuffer<float> b(2,128);std::vector<float> y;
   for(int at=0;at<48000*3;at+=128){
    s.wraithMode=at<72000?from:to;
    std::array<float,128> fed{};
    for(int i=0;i<128;++i){const double t=double(at+i)/48000.;const float x=std::fmod(t,.5)<.25?float(.3*std::sin(pi2*247*t)):0.f;fed[size_t(i)]=x;b.setSample(0,i,x);b.setSample(1,i,x);}
    e.process(b,2,s);for(int i=0;i<128;++i)y.push_back(b.getSample(0,i)-fed[size_t(i)]);
   }
   float before=0,across=0;for(size_t i=48000;i<71900;++i)before=std::max(before,std::abs(y[i+1]-y[i]));
   for(size_t i=71900;i<76800;++i)across=std::max(across,std::abs(y[i+1]-y[i]));
   check(across<before*1.5f,"Switching Wraith rooms clicks");
   check(rms(y,72000,74400)>rms(y,69600,72000)*.5,"Switching Wraith rooms drops the tail");
  }
  std::cout<<"Wraith switches rooms without a click or a gap\n";

  // FREEZE holds the tank: it neither grows nor drains, and nothing played
  // over it gets in, in every room. A frozen tank's modes beat against each
  // other by a dB or two from one second to the next, so the level is
  // compared over two ten-second spans.
  for(int mode=0;mode<3;++mode){
   auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=3;s.value[WraithShimmer]=60;
   const auto run=[&](bool playOver){
    Engine e;e.prepare(48000,128);juce::AudioBuffer<float> b(2,128);std::vector<float> y;auto t=s;
    for(int at=0;at<48000*22;at+=128){
     t.wraithFreeze=at>=48000;
     std::array<float,128> fed{};
     for(int i=0;i<128;++i){const double time=double(at+i)/48000.;float x=time<1.?float(.3*std::sin(pi2*220*time)):0.f;
      if(playOver&&time>=2.)x=float(.4*std::sin(pi2*330*time));fed[size_t(i)]=x;b.setSample(0,i,x);b.setSample(1,i,x);}
     e.process(b,2,t);for(int i=0;i<128;++i)y.push_back(b.getSample(0,i)-fed[size_t(i)]);
    }
    return y;
   };
   auto held=run(false),over=run(true);
   const double early=rms(held,48000*2,48000*12),late=rms(held,48000*12,48000*22);
   if(!(early>1e-3&&late<early*1.12&&late>early*.5))std::cerr<<wraithModes[size_t(mode)]<<": "<<early<<" then "<<late<<"\n";
   check(early>1e-3,"Freeze held nothing");
   check(late<early*1.12,"Frozen tank grows");
   check(late>early*.5,"Frozen tank drains");
   float worst=0;for(size_t i=48000*2;i<held.size();++i)worst=std::max(worst,std::abs(held[i]-over[i]));
   check(worst<1e-6f,"Input leaks into a frozen tank");
  }
  // FREEZE holds a short room too, at about the level it had: frozen while a
  // note plays at the shortest DECAY, the held tail is within 6 dB of the
  // reverb just before, in every room.
  for(int mode=0;mode<3;++mode){
   auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=.3f;
   Engine e;e.prepare(48000,128);juce::AudioBuffer<float> b(2,128);std::vector<float> y;
   for(int at=0;at<48000*4;at+=128){
    s.wraithFreeze=at>=24000;
    std::array<float,128> fed{};
    for(int i=0;i<128;++i){const double time=double(at+i)/48000.;const float x=time<1.?float(.3*std::sin(pi2*220*time)):0.f;fed[size_t(i)]=x;b.setSample(0,i,x);b.setSample(1,i,x);}
    e.process(b,2,s);for(int i=0;i<128;++i)y.push_back(b.getSample(0,i)-fed[size_t(i)]);
   }
   const double before=rms(y,14400,24000),held=rms(y,96000,192000);
   if(!(held>before*.5&&held<before*2))std::cerr<<wraithModes[size_t(mode)]<<": short room "<<before<<" before FREEZE, "<<held<<" held\n";
   check(held>before*.5&&held<before*2,"FREEZE does not hold a short room at its level");
  }
  std::cout<<"Wraith FREEZE holds without growth or leakage in Plate, Hall and Cathedral, and holds a short room at its level\n";

  // GLASS: dark to bright. On a white-noise tail, the 2-5 kHz band against the
  // 300-600 Hz band falls at least 8 dB from the centre to zero and rises at
  // least 5 dB from the centre to full, in every room.
  for(int mode=0;mode<3;++mode){
   const auto band=[&](const std::vector<float>& y,double low,double high){
    std::array<Biquad,4> f{Biquad::make(true,low,48000),Biquad::make(true,low,48000),Biquad::make(false,high,48000),Biquad::make(false,high,48000)};
    double sum=0;for(size_t i=0;i<y.size();++i){double v=y[i];for(auto& q:f)v=q.tick(v);if(i>=48000)sum+=v*v;}return sum;};
   const auto tilt=[&](float tone){auto s=wetOnly;s.wraithMode=mode;s.value[WraithGlass]=tone;s.value[WraithDecay]=2;Source noise;noise.kind=6;
    const auto y=renderWet(s,48000,128,noise,2.f);return 10*std::log10(band(y,2000,5000)/band(y,300,600));};
   const double centre=tilt(50),dark=tilt(0)-centre,bright=tilt(100)-centre;
   if(!(dark<-8&&bright>5))std::cerr<<wraithModes[size_t(mode)]<<": GLASS "<<dark<<" dB at zero, +"<<bright<<" dB at full\n";
   check(dark<-8,"GLASS does not darken the reverb");
   check(bright>5,"GLASS does not brighten the reverb");
  }
  // DUCK steps the wet back while you play and brings it back when you stop.
  {
   auto s=wetOnly;s.value[WraithDecay]=4;Source tone;tone.kind=2;
   auto open=renderWet(s,48000,128,tone,2.f);s.wraithDuck=true;auto ducked=renderWet(s,48000,128,tone,2.f);
   check(rms(ducked,48000,96000)<rms(open,48000,96000)*.4,"Duck does not duck while playing");
   s.wraithDuck=false;Source note;note.kind=5;
   auto openTail=renderWet(s,48000,128,note,2.2f);s.wraithDuck=true;auto duckedTail=renderWet(s,48000,128,note,2.2f);
   check(rms(duckedTail,72000,105600)>rms(openTail,72000,105600)*.75,"Duck does not release when the playing stops");
  }
  // Turning GLASS up changes the colour, not the loudness: on a guitar's note
  // through an amp and cabinet, the reverb's K-weighted loudness stays within
  // a dB of the centre's from the centre to full, in every room, on a low E
  // and on a G an octave and a half up.
  for(int mode=0;mode<3;++mode){
   for(double pitch:{82.4,196.})for(int unused=0;unused<1;++unused){
   const auto loudness=[&](float tone){auto s=wetOnly;s.wraithMode=mode;s.value[WraithGlass]=tone;Source note;note.kind=7;note.frequency=pitch;
    const auto y=renderWet(s,48000,128,note,2.f);
    // ITU-R BS.1770's K-weighting at 48 kHz, ungated.
    struct Stage {double b0,b1,b2,a1,a2,z1=0,z2=0;double tick(double v){const double o=b0*v+z1;z1=b1*v-a1*o+z2;z2=b2*v-a2*o;return o;}};
    Stage shelf{1.53512485958697,-2.69169618940638,1.19839281085285,-1.69065929318241,.73248077421585},high{1.,-2.,1.,-1.99004745483398,.99007225036621};
    double sum=0;for(size_t i=0;i<y.size();++i){const double v=high.tick(shelf.tick(y[i]));if(i>=24000)sum+=v*v;}
    return 10*std::log10(sum/double(y.size()-24000)+1e-30);};
   const double centre=loudness(50),half=loudness(75)-centre,full=loudness(100)-centre;
   if(!(std::abs(half)<1&&std::abs(full)<1))std::cerr<<wraithModes[size_t(mode)]<<" at "<<pitch<<" Hz: GLASS 75 "<<half<<" dB, GLASS 100 "<<full<<" dB against the centre\n";
   check(std::abs(half)<1&&std::abs(full)<1,"GLASS gets louder as it brightens");
   }
  }
  std::cout<<"Wraith GLASS and DUCK do what they say, and GLASS brightens without getting louder\n";

  // Stereo from a mono guitar; extreme settings with FREEZE toggling stay
  // bounded and the tail still dies away afterwards.
  for(int mode=0;mode<3;++mode){
   auto s=wetOnly;s.wraithMode=mode;s.value[WraithDecay]=10;s.value[WraithMix]=100;s.value[WraithGlass]=100;s.value[WraithShimmer]=100;s.value[WraithBloom]=100;s.wraithDuck=mode==2;
   Engine e;e.prepare(48000,128);juce::AudioBuffer<float> b(2,128);double ll=0,rr=0,lr=0;float peak=0;std::vector<float> y;
   for(int at=0;at<48000*16;at+=128){
    s.wraithFreeze=at>=48000*6&&at<48000*8;
    std::array<float,128> fed{};
    for(int i=0;i<128;++i){const double t=double(at+i)/48000.;const float x=t<6&&std::fmod(t,1.5)<.4?float(.5*std::sin(pi2*110*t)+.3*std::sin(pi2*1650*t)):0.f;fed[size_t(i)]=x;b.setSample(0,i,x);b.setSample(1,i,x);}
    e.process(b,2,s);
    for(int i=0;i<128;++i){const float l=b.getSample(0,i)-fed[size_t(i)],r=b.getSample(1,i)-fed[size_t(i)];
     check(std::isfinite(l)&&std::isfinite(r),"Wraith produced nonfinite audio");
     peak=std::max({peak,std::abs(l),std::abs(r)});y.push_back(l);
     if(at>48000){ll+=double(l)*l;rr+=double(r)*r;lr+=double(l)*r;}}
   }
   check(peak<8.f,"Wraith runs away at extreme settings");
   check(rms(y,48000*13,48000*16)<rms(y,48000*8,48000*10),"Wraith tail grows after FREEZE releases");
   check(lr/std::sqrt(ll*rr)<.8,"Wraith is not stereo from a mono input");
  }
  std::cout<<"Wraith stereo from mono, and bounded at extreme settings in every room\n";
  std::cout<<"PASS: Revenant engine\n";
  return 0;
 }catch(const std::exception& e){
  std::cerr<<"FAIL: "<<e.what()<<"\n";
  return 1;
 }
}
