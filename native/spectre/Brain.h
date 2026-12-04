#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace spectre {
// AUTO: the treadle without a foot on it. It moves the treadle, so it moves
// whatever the treadle drives (BANSHEE's bend, and PHANTOM when WAH is on),
// either in time with the song or in answer to the playing:
//   PEDAL   the treadle is yours: drag it, or an expression pedal moves it.
//   CYCLE   it rocks heel to toe and back in time: locked to the host's beat
//           while the transport runs, otherwise at the host's tempo or TAP's.
//           It keeps time like a tremolo's LFO: no pick ever restarts it.
//   PICK    every pick fires one gesture, SPEED long: a quack, a scoop, a stab.
//   SWELL   short notes stay dry; a note held past SPEED blooms toward the
//           toe, and the next pick drops it back: it bends or opens only the
//           notes you let ring.
//   FOLLOW  the treadle follows how hard you play.
// It hears the board's dry input and learns its level as you play (a running
// peak and a noise floor), so a light touch on a quiet DI moves it as far as
// digging in on a hot one.
//
// SPEED is a note value when SYNC is on (2 bars to 1/32, triplets and dotted
// between) and a time when it is off (3 s to 40 ms). DEPTH is how far toward
// the toe it goes. SHAPE is the gesture: SINE, TRIANGLE, RAMP UP, RAMP DOWN,
// SQUARE or RANDOM (a new height every cycle or every pick).
inline constexpr int autoCount=5,shapeCount=6,divisionCount=12;
inline constexpr std::array<const char*,autoCount> autoNames{"PEDAL","CYCLE","PICK","SWELL","FOLLOW"};
inline constexpr std::array<const char*,shapeCount> shapeNames{"SINE","TRIANGLE","RAMP UP","RAMP DOWN","SQUARE","RANDOM"};
inline constexpr std::array<const char*,divisionCount> divisionNames{"2 BARS","1 BAR","1/2","1/4 DOT","1/4","1/4 TRIP","1/8 DOT","1/8","1/8 TRIP","1/16","1/16 TRIP","1/32"};
inline constexpr std::array<double,divisionCount> divisionBeats{8,4,2,1.5,1,2./3,.75,.5,1./3,.25,1./6,.125};
inline int division(float speed){return std::clamp(int(std::lround(double(speed)*.01*(divisionCount-1))),0,divisionCount-1);}
inline float freeMilliseconds(float speed){return 3000.f*std::pow(40.f/3000.f,std::clamp(speed,0.f,100.f)*.01f);}

class Brain {
public:
 enum Source {Pedal,Cycle,Pick,Swell,Follow};
 enum Shape {Sine,Triangle,RampUp,RampDown,Square,Random};
 struct Controls {int source=Pedal,shape=Sine;bool sync=true;float speed=55,depth=100,bpm=120,sens=50;};

 void prepare(double sampleRate){
  rate=sampleRate;
  const auto k=[&](double seconds){return float(1.-std::exp(-1./(seconds*rate)));};
  hpCoeff=float(std::exp(-2*3.141592653589793*250/rate));clickCoeff=float(std::exp(-2*3.141592653589793*2500/rate));
  fastAttack=k(.0005);fastRelease=k(.015);slowK=k(.05);levelAttack=k(.002);levelRelease=k(.03);
  floorFall=k(.05);floorRise=k(3.);peakFall=k(4.);followAttack=k(.005);slew=k(.003);
  refractory=int(.09*rate);quietLimit=int(.35*rate);
  reset();
 }
 void reset(){
  hp=lastIn=fast=slow=level=0;click1=click2=clickIn=clickLast=clickFast=clickSlow=0;clickFloor=1e-5f;floor=1e-4f;peak=.003f;notePeak=0;sinceOnset=1<<30;quiet=1<<30;wait=0;
  phase=0;value=out=follow=0;randomNow=randomFrom=randomTo=0;height=1;held=false;pickedNow=false;onsets=0;
 }
 // Once per block, from the host: its tempo (<= 0: none) and, while the
 // transport runs, the block's position in quarter notes.
 void setHost(double bpm,double ppq,bool playing) noexcept {hostBpm=bpm;hostPpq=playing?ppq:-1;sample=0;}
 double tempo(const Controls& c) const noexcept {return hostBpm>0?hostBpm:std::clamp(double(c.bpm),20.,400.);}
 bool locked(const Controls& c) const noexcept {return c.sync&&hostPpq>=0&&hostBpm>0;}
 // The length of one cycle or one gesture, in seconds.
 double seconds(const Controls& c) const noexcept {
  return c.sync?divisionBeats[size_t(division(c.speed))]*60./tempo(c):freeMilliseconds(c.speed)*.001;
 }

 // One sample: hears the dry input, returns where the treadle is (0 heel .. 1 toe).
 float process(float x,const Controls& c) noexcept {
  listen(x,c.sens);
  const double T=std::max(.01,seconds(c));
  const float dt=float(1./(T*rate));
  float v=0;
  switch(c.source){
   case Cycle:{
    if(locked(c)){
     const double ppq=hostPpq+double(sample)*hostBpm/60./rate,beats=divisionBeats[size_t(division(c.speed))];
     const double p=ppq/beats;const double next=p-std::floor(p);
     if(next<phase-.5)wrap();
     phase=next;
    } else {
     phase+=double(dt);if(phase>=1){phase-=std::floor(phase);wrap();}
    }
    v=cycleShape(c.shape,float(phase));
    break;}
   case Pick:{
    const float u=float(sinceOnset)*dt;
    switch(c.shape){
     case Sine: v=u<1?std::pow(std::sin(3.14159265f*u),2.f):0;break;
     case Triangle: v=u<1?1-std::abs(2*u-1):0;break;
     case RampDown: v=u<1?1-u:0;break;
     case Square: v=u<1?1:0;break;
     // RAMP UP and RANDOM rise and stay until the next pick, so a swell
     // never cuts off the note it swelled while it rings.
     default: v=c.shape==RampUp?std::min(u,1.f):height*std::min(4*u,1.f);
    }
    if(sinceOnset>=(1<<29))v=0;
    break;}
   case Swell:{
    // Waits one SPEED, then blooms over the next. RAMP DOWN turns it round:
    // a pick starts at the toe and a held note settles to the heel.
    if(held){
     const float s=std::clamp(float(sinceOnset)*dt-1,0.f,1.f),smooth=s*s*(3-2*s);
     const float a=c.shape==Sine?smooth:c.shape==Square?(s>0?1.f:0.f):c.shape==Random?height*smooth:s;
     value=c.shape==RampDown?1-a:a;
    } else value=std::max(0.f,value-2*dt);
    v=value;
    break;}
   case Follow:{
    const float e=std::min(1.f,level/std::max(peak*.8f,3*floor));
    follow+=(e-follow)*(e>follow?followAttack:float(1.-std::exp(-1./(T*rate))));
    switch(c.shape){
     case Sine: v=follow*follow*(3-2*follow);break;
     case RampDown: v=1-follow;break;
     case Square: v=follow>.5f?1.f:0.f;break;
     case Random: v=follow*height;break;
     default: v=follow;
    }
    break;}
   default: v=0;
  }
  out+=(std::clamp(v,0.f,1.f)-out)*slew;
  ++sample;
  return out*std::clamp(c.depth,0.f,100.f)*.01f;
 }
 // True on the sample a pick was heard; the count is for the screen's lamp.
 bool picked() const noexcept {return pickedNow;}
 unsigned pickCount() const noexcept {return onsets;}
 float position() const noexcept {return out;}

private:
 double rate=48000,phase=0,hostBpm=-1,hostPpq=-1;long long sample=0;
 float hpCoeff=.97f,fastAttack=.04f,fastRelease=.0014f,slowK=.0003f,levelAttack=.01f,levelRelease=.0007f;
 float floorFall=.0004f,floorRise=7e-6f,peakFall=5e-6f,followAttack=.004f,slew=.007f;
 float hp=0,lastIn=0,fast=0,slow=0,level=0,floor=1e-4f,peak=.003f,notePeak=0;
 float clickCoeff=.7f,click1=0,click2=0,clickIn=0,clickLast=0,clickFast=0,clickSlow=0,clickFloor=1e-5f;   // the pick's click, above 2.5 kHz
 int sinceOnset=1<<30,quiet=1<<30,wait=0,refractory=2400,quietLimit=16800;
 float value=0,out=0,follow=0,randomNow=0,randomFrom=0,randomTo=0,height=1;
 bool held=false,pickedNow=false,quietBefore=false;unsigned onsets=0;std::uint32_t seed=0x9e3779b9u;

 float random01() noexcept {seed=seed*1664525u+1013904223u;return float(seed>>8)/16777216.f;}
 void wrap() noexcept {randomFrom=randomNow;randomTo=random01();}
 float cycleShape(int shape,float p) noexcept {
  switch(shape){
   case Triangle: return 1-std::abs(2*p-1);
   case RampUp: return p;
   case RampDown: return 1-p;
   case Square: return p<.5f?1.f:0.f;
   case Random:{const float s=std::min(1.f,p*4);randomNow=randomFrom+(randomTo-randomFrom)*s*s*(3-2*s);return randomNow;}
   default: return .5f-.5f*std::cos(6.2831853f*p);
  }
 }
 // The ears: a pick is a jump in the input's top end of 3.5 dB over its last
 // 50 ms, above the noise floor, at most one per 90 ms (a pick's double
 // attack is one pick); tuned on the DI takes against librosa's onsets, it
 // hears the firm picks and few that are not; a note is held while it stays within 15 dB of
 // how loud it struck.
 // SENS (0..100) is how light a pick it hears: 50 is the tuning above;
 // up lowers the floor it must clear and the jump it must make. The click
 // band hears a soft pick's attack above 2.5 kHz over a note still ringing.
 void listen(float x,float sens) noexcept {
  const float s=std::clamp(sens,0.f,100.f)*.01f,lighter=std::exp2(1-2*s);   // 2 at 0, 1 at 50, .5 at 100
  hp=hpCoeff*(hp+x-lastIn);lastIn=x;
  // The click: the string's attack above 2.5 kHz (two poles), which a soft
  // pick still makes over a ringing note that hides it lower down.
  click1=clickCoeff*(click1+x-clickIn);clickIn=x;click2=clickCoeff*(click2+click1-clickLast);clickLast=click1;
  {const float c=std::abs(click2);clickFast+=(c-clickFast)*(c>clickFast?fastAttack:fastRelease);clickSlow+=(clickFast-clickSlow)*slowK;
   clickFloor+=(clickFast-clickFloor)*(clickFast<clickFloor?floorFall:floorRise);clickFloor=std::max(clickFloor,1e-7f);}
  const float a=std::abs(hp),l=std::abs(x);
  fast+=(a-fast)*(a>fast?fastAttack:fastRelease);
  slow+=(fast-slow)*slowK;
  level+=(l-level)*(l>level?levelAttack:levelRelease);
  floor+=(fast-floor)*(fast<floor?floorFall:floorRise);floor=std::max(floor,1e-6f);
  peak=std::max(level,peak+(.003f-peak)*peakFall);
  const float threshold=std::max(6e-4f*lighter*lighter,4*floor*lighter),ratio=1.5f*std::pow(1.33f,1-2*s);
  pickedNow=false;
  if(wait>0)--wait;
  else if((fast>threshold&&fast>ratio*slow+threshold*.25f)||(level>threshold&&clickFast>std::max(1.5e-4f*lighter*lighter,4*clickFloor*lighter)&&clickFast>ratio*1.4f*clickSlow+clickFloor)){
   slow=std::max(slow,fast);clickSlow=std::max(clickSlow,clickFast);pickedNow=true;++onsets;wait=refractory;quietBefore=quiet>=quietLimit;sinceOnset=0;notePeak=level;height=.3f+.7f*random01();
  }
  if(sinceOnset<(1<<30))++sinceOnset;
  if(sinceOnset<refractory)notePeak=std::max(notePeak,level);
  held=sinceOnset<(1<<29)&&level>notePeak*.18f&&level>threshold*.5f;
  quiet=level<std::max(threshold,peak*.03f)?std::min(quiet+1,1<<30):0;
 }
};
}
