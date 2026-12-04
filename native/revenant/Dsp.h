#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace revenant {
inline constexpr double pi2=6.283185307179586;

// Catmull-Rom fractional delay. A swept tap has to have a continuous first
// derivative or every sweep clicks; linear interpolation does not, and its
// loss rises with frequency as the fraction moves, which sounds like a gate.
struct Line {
 std::vector<float> buffer;int write=0;
 void prepare(int n){buffer.assign(size_t(std::max(8,n)),0.f);write=0;}
 void clear() noexcept {std::fill(buffer.begin(),buffer.end(),0.f);write=0;}
 void push(float x) noexcept {buffer[size_t(write)]=x;if(++write>=int(buffer.size()))write=0;}
 float read(float samples) const noexcept {
  const int n=int(buffer.size());
  // At least two samples back: any closer and the fourth point would wrap
  // round to the oldest sample in the line (a ghost echo a whole line late).
  float position=float(write)-std::clamp(samples,2.f,float(n-4));
  while(position<0)position+=float(n);
  const int i=int(position);const float f=position-float(i);
  const auto at=[&](int k){int j=i+k;while(j<0)j+=n;while(j>=n)j-=n;return buffer[size_t(j)];};
  const float y0=at(-1),y1=at(0),y2=at(1),y3=at(2);
  const float a=.5f*(-y0+3*y1-3*y2+y3),b=y0-2.5f*y1+2*y2-.5f*y3,c=.5f*(y2-y0);
  return ((a*f+b)*f+c)*f+y1;
 }
};

struct OnePole {
 float z=0,c=0;
 void set(double hz,double rate) noexcept {c=float(std::exp(-pi2*std::clamp(hz,1.,rate*.49)/rate));}
 float lp(float x) noexcept {z=c*z+(1-c)*x;return z;}
 float hp(float x) noexcept {return x-lp(x);}
 void clear() noexcept {z=0;}
};

// Complementary pair: low+high is the input exactly, which is what a vintage
// harmonic tremolo's RC split does and why the two bands can be swung against
// each other without the sum wandering in level.
struct Split {
 OnePole low;
 void set(double hz,double rate) noexcept {low.set(hz,rate);}
 void tick(float x,float& lo,float& hi) noexcept {lo=low.lp(x);hi=x-lo;}
 void clear() noexcept {low.clear();}
};

struct Dc {
 float x1=0,y1=0;
 float tick(float x) noexcept {const float y=x-x1+.9975f*y1;x1=x;y1=y;return y;}
 void clear() noexcept {x1=y1=0;}
};

struct Noise {
 std::uint32_t seed=0x9e3779b9u;
 float next() noexcept {seed=seed*1664525u+1013904223u;return float(int(seed>>8)&0xffff)/32768.f-1.f;}
};

struct Lfo {
 double phase=0,inc=0;
 // sin(2 pi phase) by rotation, resynchronised exactly at every wrap.
 double sn=0,cs=1,rs=0,rc=1;
 // Called every sample by the pedals that sweep their rate, so it costs
 // nothing unless the rate moved, and never resynchronises: the rotation
 // carries on from where the phase is at the new speed.
 void setRate(double hz,double rate) noexcept {
  const double next=std::clamp(hz,.001,120.)/std::max(rate,1.);
  if(next==inc)return;
  inc=next;rs=std::sin(pi2*inc);rc=std::cos(pi2*inc);
 }
 void advance() noexcept {phase+=inc;if(phase>=1){phase-=1;sync();}else{const double s=sn*rc+cs*rs;cs=cs*rc-sn*rs;sn=s;}}
 void reset(double p=0) noexcept {phase=p;sync();}
 void sync() noexcept {sn=std::sin(pi2*phase);cs=std::cos(pi2*phase);}
 // morph 0 is a sine, morph 1 a square with an analog slew rather than a step.
 static float shape(float s,float morph) noexcept {
  if(morph<=1e-4f)return s;
  const float squared=std::tanh(s*(1.f+24.f*morph));
  return s+morph*(squared-s);
 }
 static float wave(double p,float morph) noexcept {return shape(float(std::sin(pi2*p)),morph);}
 float value(float morph=0) const noexcept {return shape(float(sn),morph);}
 float at(double offset,float morph=0) const noexcept {double p=phase+offset;p-=std::floor(p);return wave(p,morph);}
};

// Bucket-brigade companding. sqrt in, square out: the pair cancels exactly, so
// a clean signal stays clean, but anything the line adds in between - noise,
// clock residue, the soft clip - is expanded back down with the quiet parts.
inline float compand(float x) noexcept {return std::copysign(std::sqrt(std::abs(x)),x);}
inline float expand(float x) noexcept {return x*std::abs(x);}

// A real BBD's clock is stages/(2*delay), and its anti-alias and reconstruction
// filters sit below half of that. Long delays therefore clock slowly and go
// dark on their own; that is the entire reason analog delays sound the way
// they do, so it is modelled from the stage count rather than dialled in.
struct Bbd {
 OnePole preLp,postLp;Noise noise;double rate=48000;float stages=4096;
 void prepare(double sampleRate,float stageCount) noexcept {rate=sampleRate;stages=stageCount;preLp.clear();postLp.clear();}
 void setDelay(float seconds,float toneHz) noexcept {
  const double clock=double(stages)/(2.0*std::max(1e-4f,seconds));
  const double corner=std::clamp(clock*.42,400.,std::max(400.,double(toneHz)));
  preLp.set(corner,rate);postLp.set(corner*1.1,rate);
 }
 // hiss: the chain's noise, 1 while the pedal is on (an idle, switched-off
 // delay would otherwise hiss on its own).
 float in(float x,float hiss=1) noexcept {return compand(preLp.lp(x))+noise.next()*4.5e-4f*hiss;}
 // The line (delay and chorus): the whole bucket chain on the way in (compander, noise,
 // the stages' soft clip, expander), so the line holds plain audio. A
 // fractional read of companded samples interpolated across the square
 // root's corner at every zero crossing, which aliased (-34 dB on a 3 kHz
 // tone at 20.01 ms), and a change of voicing read them back as audio, a
 // +12 dB burst. Same level and the same repeats, now clean at any time.
 float write(float x,float hiss=1) noexcept {return expand(std::tanh(in(x,hiss)*1.18f)*.92f);}
 float read(float x) noexcept {return postLp.lp(x);}
 void clear() noexcept {preLp.clear();postLp.clear();}
};

// Wow is the capstan turning, flutter is the tape fighting the guides. Both are
// modulation of the read position, not of the level, so they bend pitch.
struct Transport {
 Lfo wow,flutterA,flutterB;OnePole scrape;Noise noise;
 void prepare(double rate) noexcept {
  wow.setRate(.61,rate);flutterA.setRate(6.3,rate);flutterB.setRate(11.7,rate);
  scrape.set(120,rate);wow.reset(.13);flutterA.reset(.41);flutterB.reset(.77);
 }
 float advance() noexcept {
  wow.advance();flutterA.advance();flutterB.advance();
  return wow.value()*.0042f+flutterA.value()*.0011f+flutterB.value()*.0006f+scrape.lp(noise.next())*.0009f;
 }
};

// Shared voicing for the delay repeats. Analog darkens and softens every pass,
// tape adds head bump and a little grit, digital only does what the tone knob
// asks so a clean repeat stays clean.
struct Repeat {
 OnePole tone,bump;Dc dc;
 void prepare(double rate) noexcept {tone.clear();bump.clear();dc.clear();bump.set(110,rate);}
 float tick(float x,int mode,float drive) noexcept {
  float y=tone.lp(x);
  if(mode==0)y=std::tanh(y*(1.f+drive))/(1.f+drive*.55f);
  else if(mode==1){const float lowEnd=bump.lp(y);y+=lowEnd*.22f;y=std::tanh(y*(1.f+drive*1.4f))/(1.f+drive*.8f);}
  return dc.tick(y);
 }
};
}
