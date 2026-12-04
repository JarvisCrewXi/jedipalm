#pragma once
#include "Dsp.h"
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace revenant {
// WRAITH: the reverb at the end of the board.
//
// A studio plate in the classic figure-eight form (Dattorro's, from the
// Lexicon lineage). Six allpasses diffuse the input into a smooth wash; two
// cross-coupled halves, each a slowly moving allpass, a short allpass, a
// delay, damping, two more allpasses and a second delay, carry it round. The
// extra allpasses over the textbook tank make the tail dense within 40 ms, so
// a pick attack never comes back as a flutter of separate echoes. Both
// outputs are fixed taps across both halves, so a mono guitar comes out wide
// with no extra modulation to make it so.
//
// PLATE, HALL and CATHEDRAL are that tank at three sizes, each its own
// instance. A mode change sends new notes to the new room while the old one
// rings out on its own, so switching never bends pitch or clicks.
//
// Every loss in the loop is a gain below one, a lowpass or a highpass, so
// DECAY is an RT60 and nothing inside can add level. A tube-style send and a
// soft limit in the loop give every room the same warmth; neither can lift a
// quiet signal, so they thicken the tail without lengthening it. There is no
// pre-delay: the reverb starts with the note, and the note underneath it is
// always exactly as played.
//
// MIX is the reverb: zero is none at all, and the rest of the knob is how
// loud the selected room is. Everything else shapes that room, and each knob
// changes it audibly at any setting of the others. DECAY is how long it rings,
// from a short room at the bottom to ten seconds. BLOOM sends each note to the
// room through two small dense reverbs in a row, so the reverb starts softly
// and swells up after the pick, then falls away slowly, seconds longer than
// the room alone. SHIMMER passes an octave halo on at each crossing of the
// tank, and lays the room an octave up over it, a few cents apart on each side
// so it moves against the guitar's own harmonics like a choir, sustained by a
// hall of its own; all of it stays below the highs. GLASS takes the reverb from
// dark (closed down to 800 Hz) to bright (highs lifted 9 dB, lows thinned),
// and turning it up changes the colour, not the loudness.
//
// Everything runs per sample from fixed phases, so the pedal produces the same
// audio at every host block size.

// Integer delay line. at(1) is the most recent sample pushed.
struct Delay {
 std::vector<float> buffer;int write=0;
 void prepare(int n){buffer.assign(size_t(std::max(2,n+1)),0.f);write=0;}
 void clear() noexcept {std::fill(buffer.begin(),buffer.end(),0.f);write=0;}
 void push(float x) noexcept {buffer[size_t(write)]=x;if(++write>=int(buffer.size()))write=0;}
 float at(int samples) const noexcept {int i=write-samples;if(i<0)i+=int(buffer.size());return buffer[size_t(i)];}
};

// Schroeder allpass: flat magnitude, smeared phase.
struct Allpass {
 Delay line;int length=1;
 void prepare(int n){length=std::max(1,n);line.prepare(length);}
 void clear() noexcept {line.clear();}
 float tick(float x,float g) noexcept {const float delayed=line.at(length);const float w=x+g*delayed;line.push(w);return delayed-g*w;}
};

// The same allpass with a fractional, slowly moving length. A few cents of
// movement is what keeps a plate's modes from settling into a metallic ring;
// it is far too small to hear as chorus.
struct MovingAllpass {
 Line line;
 void prepare(int n){line.prepare(n);}
 void clear() noexcept {line.clear();}
 float tick(float x,float delay,float g) noexcept {const float delayed=line.read(delay);const float w=x+g*delayed;line.push(w);return delayed-g*w;}
};

// DC blocker for inside the loop. Normalised so its gain never exceeds one at
// any frequency, with the corner at 1 Hz, so a frozen loop at unity cannot
// creep upwards through it.
struct LoopDc {
 float x1=0,y1=0,pole=.99987f,scale=.999935f;
 void set(double rate) noexcept {pole=float(std::exp(-pi2/rate));scale=.5f*(1.f+pole);}
 float tick(float x) noexcept {const float y=scale*(x-x1)+pole*y1;x1=x;y1=y;return y;}
 void clear() noexcept {x1=y1=0;}
};

struct Follower {
 float value=0,attack=0,release=0;
 void set(double attackSeconds,double releaseSeconds,double rate) noexcept {
  attack=float(std::exp(-1.0/(std::max(1e-5,attackSeconds)*rate)));
  release=float(std::exp(-1.0/(std::max(1e-5,releaseSeconds)*rate)));
 }
 float tick(float x) noexcept {const float k=x>value?attack:release;value=k*value+(1-k)*x;return value;}
 void clear() noexcept {value=0;}
};

struct WraithControls {
 float level=.4f,decay=3.5f,bloom=.25f,shimmer=.3f,tone=.5f; // 0..1, then seconds, then 0..1
 float engaged=0;                                             // smoothed footswitch
 int mode=0;bool freeze=false,duck=false;                     // Plate, Hall, Cathedral
};

// Delay-line pitch shifter. Two heads sweep a window half a cycle apart, each
// faded by a sine, so their powers always sum to one. Each head starts its
// sweep from a fresh, seeded random point in the line: with the two heads a
// fixed distance apart, a held note would meet itself in or out of phase
// depending on its pitch, so some notes would shimmer twice as loud as others
// and some would flutter. Random starts even every pitch out to the same
// level, and the seed keeps the output identical from run to run.
struct Shifter {
 Line line;Noise noise;double phase=0,start=0,step=0;float window=4800,spread=0;bool rising=true;
 std::uint32_t seed=1;std::array<double,2> last{},sn{},cs{1,1};std::array<float,2> jump{};double rs=0,rc=1;
 void prepare(double rate,double windowMs,double ratio,double offset,std::uint32_t seedValue){
  window=float(rate*windowMs*.001);spread=.35f*window;line.prepare(int(window+spread)+16);
  step=std::abs(1.-ratio)/double(window);rising=ratio>1;rs=std::sin(pi2*.5*step);rc=std::cos(pi2*.5*step);start=offset;seed=seedValue;clear();
 }
 void clear() noexcept {
  line.clear();phase=start;noise.seed=seed;
  for(size_t k=0;k<2;++k){last[k]=at(k);jump[k]=spread*(.5f+.5f*noise.next());sn[k]=std::sin(pi2*.5*last[k]);cs[k]=std::cos(pi2*.5*last[k]);}
 }
 float tick(float x) noexcept {
  line.push(x);
  phase+=step;if(phase>=1)phase-=1;
  float y=0;
  for(size_t k=0;k<2;++k){
   const double p=at(k);
   // The head's fade, sin(pi p), by rotation, set exactly as each sweep starts.
   if(p<last[k]){jump[k]=spread*(.5f+.5f*noise.next());sn[k]=std::sin(pi2*.5*p);cs[k]=std::cos(pi2*.5*p);}   // this head starts a new sweep
   else{const double s=sn[k]*rc+cs[k]*rs;cs[k]=cs[k]*rc-sn[k]*rs;sn[k]=s;}
   last[k]=p;
   y+=float(sn[k])*line.read(2.f+jump[k]+float(rising?1.-p:p)*window);
  }
  return y;
 }
private:
 double at(size_t k) const noexcept {const double p=phase+.5*double(k);return p>=1?p-1:p;}
};

// SHIMMER's halo: an octave above the notes' fundamentals and an octave below
// the upper ones, kept between about 100 Hz and 1.5 kHz. Steep band limits
// before each shifter are what stop the classic shimmer climb into whistling
// highs: what has already gone up an octave is above the next shift's band,
// and what has gone down is below it, so the halo settles into a warm pad
// around the note instead of rising forever.
// Where a halo's octave up is taken from and how high it may reach, and how
// much of each octave is heard.
struct HaloVoicing {double upAbove=120,upFrom=700,upTo=1500;float up=.8f,down=.6f;};
struct Halo {
 Shifter up,down;HaloVoicing voicing;
 std::array<OnePole,3> upLow;std::array<OnePole,2> upAfter,downLow,downHigh,downAfter;OnePole upHigh,downAfterHigh;
 // detune moves both octaves a hair sharp (above one) or flat (below).
 void prepare(double rate,double offset,std::uint32_t seed,double detune=1.,HaloVoicing v={}){
  voicing=v;
  up.prepare(rate,100,2.*detune,offset,seed);down.prepare(rate,140,.5*detune,offset+.25,seed*2654435761u+1u);
  for(auto& f:upLow)f.set(v.upFrom,rate);
  upHigh.set(v.upAbove,rate);for(auto& f:upAfter)f.set(v.upTo,rate);
  for(auto& f:downHigh)f.set(220,rate);
  for(auto& f:downLow)f.set(1100,rate);downAfterHigh.set(80,rate);for(auto& f:downAfter)f.set(800,rate);
 }
 void clear() noexcept {
  up.clear();down.clear();for(auto& f:upLow)f.clear();for(auto& f:upAfter)f.clear();for(auto& f:downLow)f.clear();for(auto& f:downHigh)f.clear();for(auto& f:downAfter)f.clear();
  upHigh.clear();downAfterHigh.clear();
 }
 float tick(float x) noexcept {
  float u=upHigh.hp(x);for(auto& f:upLow)u=f.lp(u);
  u=up.tick(u);for(auto& f:upAfter)u=f.lp(u);
  float d=x;for(auto& f:downLow)d=f.lp(d);for(auto& f:downHigh)d=f.hp(d);
  d=downAfterHigh.hp(down.tick(d));for(auto& f:downAfter)d=f.lp(d);
  return voicing.up*u+voicing.down*d;
 }
};

// A small, dense reverb: BLOOM's two stages, and SHIMMER's hall. A note goes
// in and comes out spread over its time. Eight delays mixed by a Hadamard
// matrix, which loses nothing, so the gains alone set how long a note is
// spread. They add up to well over a third of a second and two of them sway by
// a fraction of a millisecond, so its resonances overlap and no one note
// blooms louder than the next; two short allpasses in front turn its first
// returns into a swell rather than a flam. stretch scales every delay, so two
// in a row never share a resonance.
struct Bloom {
 void prepare(double sampleRate,double stretch=1.){
  rate=sampleRate;
  constexpr std::array<double,8> ms{19.7,27.1,33.8,41.3,49.7,58.1,67.9,79.3};
  excursion=float(.0003*rate);
  for(size_t i=0;i<8;++i){length[i]=float(ms[i]*stretch*.001*rate);line[i].prepare(int(length[i]+excursion)+16);}
  smear[0].prepare(int(std::lround(.0047*rate)));smear[1].prepare(int(std::lround(.0113*rate)));
  sway[0].setRate(.31,rate);sway[1].setRate(.47,rate);
  seconds=-1;clear();
 }
 void clear() noexcept {for(auto& l:line)l.clear();for(auto& a:smear)a.clear();sway[0].reset(0);sway[1].reset(.4);}
 // How long a note is spread, as an RT60. Each pass round the delays keeps
 // their mean gain squared of the energy, so all the passes together return
 // mean/(1-mean) of what went in; the output is scaled by the inverse, so a
 // note puts the same energy into the room however long it is spread.
 void setTime(float t) noexcept {
  if(std::abs(t-seconds)<1e-4f)return;
  seconds=t;double mean=0;
  for(size_t i=0;i<8;++i){gain[i]=float(std::pow(10.,-3.*double(length[i])/(double(t)*rate)));mean+=.125*double(gain[i])*gain[i];}
  norm=float(std::sqrt((1.-mean)/std::max(mean,1e-4)));
 }
 float tick(float x) noexcept {float a=0,b=0;tick(x,a,b);return a;}
 // Two outputs, one from each of two orthogonal sign patterns across the
 // same delays: alike in level and colour, unalike in detail, so a hall fed
 // in mono comes out wide.
 void tick(float x,float& a,float& b) noexcept {
  x=smear[1].tick(smear[0].tick(x,.6f),.6f);
  sway[0].advance();sway[1].advance();
  std::array<float,8> out{};float ya=0,yb=0;
  for(size_t i=0;i<8;++i){
   const float moved=i==1?excursion*float(sway[0].value()):i==6?excursion*float(sway[1].value()):0.f;
   out[i]=gain[i]*line[i].read(length[i]+moved);ya+=(i&1u)?-out[i]:out[i];yb+=(i&4u)?-out[i]:out[i];
  }
  // Fast Walsh-Hadamard transform, scaled to keep the energy.
  for(size_t h=1;h<8;h*=2)for(size_t i=0;i<8;i+=2*h)for(size_t j=i;j<i+h;++j){const float p=out[j],q=out[j+h];out[j]=p+q;out[j+h]=p-q;}
  const float in=x*.35355339f;
  for(size_t i=0;i<8;++i)line[i].push(.35355339f*out[i]+((i&2u)?-in:in));
  a=norm*ya;b=norm*yb;
 }
private:
 double rate=48000;float seconds=-1,norm=1,excursion=1;
 std::array<Line,8> line;std::array<float,8> length{},gain{};std::array<Allpass,2> smear;std::array<Lfo,2> sway;
};

// GLASS's voicing of everything the pedal adds. Below the centre a lowpass
// closes from the top of the range down to 800 Hz at 12 dB an octave, with a
// little more body underneath; above it the highs lift by up to 9 dB from
// 2 kHz and the lows thin out below 320 Hz. At the centre it is flat.
struct ToneStage {
 std::array<OnePole,2> top,bottom;Split body,air;float bodyGain=1,airGain=1;
 void prepare(double rate){body.set(300,rate);air.set(2000,rate);}
 void set(float tone,double rate) noexcept {
  const float t=std::clamp(2.f*tone-1.f,-1.f,1.f),dark=std::max(0.f,-t),bright=std::max(0.f,t);
  for(auto& f:top)f.set(18000.*std::pow(800./18000.,double(dark)),rate);
  for(auto& f:bottom)f.set(20.*std::pow(320./20.,double(bright)),rate);
  bodyGain=std::pow(10.f,3.f*dark*.05f);airGain=std::pow(10.f,9.f*bright*.05f);
 }
 float tick(float x) noexcept {
  for(auto& f:top)x=f.lp(x);
  for(auto& f:bottom)x=f.hp(x);
  float lo=0,hi=0;body.tick(x,lo,hi);x=bodyGain*lo+hi;
  air.tick(x,lo,hi);return lo+airGain*hi;
 }
 void clear() noexcept {for(auto& f:top)f.clear();for(auto& f:bottom)f.clear();body.clear();air.clear();}
};

// One room: the figure-eight tank at one size.
class Room {
public:
 // size scales the tank and spread the input diffusers; excursion and the
 // two rates are the moving allpasses' travel, damping a bias on GLASS, the
 // next two the lengths of the added tank allpasses, and gain evens out the
 // three rooms' loudness.
 struct Shape {double size,spread,excursionMs,rateL,rateR,damping,shortMs,thirdMs,gain;};
 bool idle=true;int quiet=0;float energy=0;

 void prepare(double sampleRate,const Shape& s){
  rate=sampleRate;shape=s;
  // Lengths are Dattorro's, given at 29761 Hz.
  const double unit=rate/29761.,scale=unit*shape.size;
  const auto n=[](double base,double k){return std::max(1,int(std::lround(base*k)));};
  // The last two diffusers are short ones added for density; being short
  // they thicken the onset without delaying it.
  constexpr std::array<double,6> diffusers{142,107,379,277,57,79};
  for(size_t i=0;i<6;++i)diffuser[i].prepare(n(diffusers[i],unit*shape.spread));
  excursion=float(shape.excursionMs*rate*.001);
  movingLength={float(672*scale),float(908*scale)};
  const double ms=rate*.001;
  thirdLength={float(shape.thirdMs*ms),float(shape.thirdMs*1.27*ms)};
  lengthA={n(4453,scale),n(4217,scale)};lengthB={n(3720,scale),n(3163,scale)};
  second[0].prepare(n(1800,scale));second[1].prepare(n(2656,scale));
  shortPass[0].prepare(n(shape.shortMs,ms));shortPass[1].prepare(n(shape.shortMs*1.37,ms));
  for(size_t h=0;h<2;++h){
   moving[h].prepare(int(movingLength[h]+excursion)+16);third[h].prepare(int(thirdLength[h]+excursion)+16);
   delayA[h].prepare(lengthA[h]);delayB[h].prepare(lengthB[h]);
   dc[h].set(rate);
  }
  // Each moving allpass follows its own sine plus a slower one at an
  // unrelated rate, so the movement never repeats as a pattern you can hear.
  lfo[0].setRate(shape.rateL,rate);lfo[1].setRate(shape.rateR,rate);
  outputGain=.6f*float(shape.gain);tunedFor=-1;
  halo[0].prepare(rate,0,0x2545f491u);halo[1].prepare(rate,.37,0x9e3779b9u);
  slow[0].setRate(.37,rate);slow[1].setRate(.37*1.31,rate);
  // Output taps: node, position, sign. Nodes 0-2 are the left half's first
  // delay, second allpass and second delay; 3-5 the right half's.
  // Dattorro's taps, except that each side's first tap is moved to the very
  // start of its delay, so the reverb begins within a couple of milliseconds
  // of the note instead of after a built-in gap.
  constexpr std::array<std::array<int,3>,7> left{{{3,40,1},{3,2974,1},{4,1913,-1},{5,1996,1},{0,1990,-1},{1,187,-1},{2,1066,-1}}};
  constexpr std::array<std::array<int,3>,7> right{{{0,55,1},{0,3627,1},{1,1228,-1},{2,2673,1},{3,2111,-1},{4,335,-1},{5,121,-1}}};
  // A tap's age is how far its sample has travelled since the last decay
  // gain; weighting each tap by that much more decay makes the tail fall
  // smoothly between the gains instead of in steps, which matters most when
  // a short DECAY meets a big room.
  const auto age=[&](int node,int at){return float(at+(node==2||node==5?second[size_t(node/3)].length+int(thirdLength[size_t(node/3)]):0));};
  for(size_t i=0;i<7;++i){
   const int atL=n(left[i][1],scale),atR=n(right[i][1],scale);
   tapL[i]={left[i][0],atL,float(left[i][2]),age(left[i][0],atL),float(left[i][2])};
   tapR[i]={right[i][0],atR,float(right[i][2]),age(right[i][0],atR),float(right[i][2])};
  }
  clear();
 }

 void clear() noexcept {
  for(auto& d:diffuser)d.clear();
  for(size_t h=0;h<2;++h){
   moving[h].clear();shortPass[h].clear();delayA[h].clear();delayB[h].clear();second[h].clear();third[h].clear();
   damping[h].clear();low[h].clear();dc[h].clear();
  }
  lfo[0].reset(0);lfo[1].reset(.25);slow[0].reset(.6);slow[1].reset(.1);
  for(auto& h:halo)h.clear();
  idle=true;quiet=0;energy=0;
 }

 void configure(float decay,double dampHz,double lowHz,float clipAmount,float shimmer) noexcept {
  // SHIMMER's share of the tail taken at each crossing; the square root gives
  // the low half of the knob a usable, gentle glow.
  take=std::sin(.6f*std::sqrt(std::clamp(shimmer,0.f,1.f)));
  const float samples=decay*float(rate);
  if(std::abs(decay-tunedFor)>1e-4f){
   tunedFor=decay;
   // Each allpass in the loop is a small reverb of its own, ringing for
   // 3D/log10(1/g). In a big room that can outlast a short DECAY and hold the
   // tail up, so every one is kept to under half the knob's time (Dattorro
   // eases his second diffusion off at short decays for the same reason).
   // The loop gains then come from the energy each allpass actually spreads
   // over time, not just its length, so the tail falls at exactly the RT60
   // on the knob instead of a little slower.
   const double alpha=6.*std::log(10.)/double(samples);   // energy decay per sample
   const auto limit=[&](double g,double d){return std::min(g,std::pow(10.,-6.*d/double(samples)));};
   const auto spread=[&](double g,double d){const double e=std::exp(alpha*d),g2=g*g;return std::log(g2+(1-g2)*(1-g2)*e/(1-g2*e))/alpha;};
   for(size_t h=0;h<2;++h){
    const double m=movingLength[h],sp=shortPass[h].length,se=second[h].length,th=thirdLength[h];
    movingG[h]=float(limit(.7,m));shortG[h]=float(limit(.6,sp));secondG[h]=float(limit(.5,se));thirdG[h]=float(limit(.5,th));
    gainA[h]=float(std::exp(-.5*alpha*(spread(movingG[h],m)+spread(shortG[h],sp)+lengthA[h])));
    gainB[h]=float(std::exp(-.5*alpha*(spread(secondG[h],se)+spread(thirdG[h],th)+lengthB[h])));
   }
  }
  for(size_t h=0;h<2;++h){
   damping[h].set(dampHz*shape.damping,rate);
   low[h].set(lowHz,rate);
  }
  clip=clipAmount;
  for(auto* taps:{&tapL,&tapR})for(auto& t:*taps)t.gain=t.sign*std::pow(10.f,-3.f*t.age/samples);
 }

 // freeze 1 holds the tank: unity gains, no damping or low cut, input closed
 // by the caller.
 void tick(float in,float freeze,float& outL,float& outR) noexcept {
  float x=in;
  for(size_t i=0;i<6;++i)x=diffuser[i].tick(x,i<2?.75f:i<4?.625f:.7f);
  const float open=1-freeze;
  float fromLeft=delayB[0].at(lengthB[0])*(gainB[0]+(1-gainB[0])*freeze);
  float fromRight=delayB[1].at(lengthB[1])*(gainB[1]+(1-gainB[1])*freeze);
  // Shimmer: each crossing between the halves passes its halo on with the
  // tail, so the octaves gather pass by pass while the note fades. The halo's
  // band limits never pass more than .37 of its input's power at any pitch, so
  // the tail gives up just .42 of the halo's power share to make room for it:
  // in the halo's band the loop keeps its full DECAY, it can never gain, and
  // above it, where the halo adds nothing, the tail darkens a little faster.
  // The halo runs all the time so turning the knob never releases stale
  // audio, and FREEZE holds the tail as it is rather than letting it move.
  {
   // With no shimmer the halo is not heard: it rests, and starts from
   // silence when the knob comes up, so it never releases stale audio.
   if(take>0){
    if(haloResting){for(auto& hh:halo)hh.clear();haloResting=false;}
    const float haloL=halo[0].tick(fromLeft),haloR=halo[1].tick(fromRight);
    const float t=take*(1-freeze);
    if(t>0){const float k=std::sqrt(1-haloShare*t*t);fromLeft=k*fromLeft+t*haloL;fromRight=k*fromRight+t*haloR;}
   } else haloResting=true;
  }
  const std::array<float,2> into{x+fromRight,x+fromLeft};
  float peak=std::max({std::abs(x),std::abs(fromLeft),std::abs(fromRight)});
  const float k=clip*(1-.85f*freeze);
  for(size_t h=0;h<2;++h){
   lfo[h].advance();slow[h].advance();
   const float sway=.65f*lfo[h].value()+.35f*slow[h].value();
   const float a=moving[h].tick(into[h],movingLength[h]+excursion*sway,-movingG[h]);
   float b=delayA[h].at(lengthA[h]);delayA[h].push(shortPass[h].tick(a,shortG[h]));
   b+=open*(damping[h].lp(b)-b);
   b*=gainA[h]+(1-gainA[h])*freeze;
   b-=open*low[h].lp(b);
   b=dc[h].tick(b);
   if(k>.02f)b=std::tanh(k*b)/k;
   // A ceiling for the pathological case only; playing never reaches it.
   if(std::abs(b)>2.f)b=std::copysign(2.f+std::tanh(std::abs(b)-2.f),b);
   b=second[h].tick(b,secondG[h]);
   delayB[h].push(third[h].tick(b,thirdLength[h]+.5f*excursion*slow[1-h].value(),thirdG[h]));
   peak=std::max(peak,std::abs(b));
  }
  // The taps keep their decay weighting when frozen: they sit outside the
  // loop, so they cannot move the held level, and lifting them to full would
  // make a short room jump several dB louder the moment FREEZE goes down.
  float l=0,r=0;
  for(size_t i=0;i<7;++i){
   l+=tapL[i].gain*node(tapL[i].node,tapL[i].at);
   r+=tapR[i].gain*node(tapR[i].node,tapR[i].at);
  }
  outL=outputGain*l;outR=outputGain*r;
  energy=peak;
 }

private:
 struct Tap {int node=0,at=1;float sign=1,age=0,gain=1;};
 float node(int which,int at) const noexcept {
  switch(which){
   case 0:return delayA[0].at(at);case 1:return second[0].line.at(at);case 2:return delayB[0].at(at);
   case 3:return delayA[1].at(at);case 4:return second[1].line.at(at);default:return delayB[1].at(at);
  }
 }
 double rate=48000;Shape shape{1,1,.45,1,1,1,6,8,1};
 std::array<Allpass,6> diffuser;
 std::array<MovingAllpass,2> moving,third;std::array<Allpass,2> shortPass,second;std::array<Delay,2> delayA,delayB;
 std::array<OnePole,2> damping,low;std::array<LoopDc,2> dc;std::array<Lfo,2> lfo,slow;
 std::array<float,2> movingLength{},thirdLength{},gainA{},gainB{};
 std::array<float,2> movingG{.7f,.7f},shortG{.6f,.6f},secondG{.5f,.5f},thirdG{.5f,.5f};
 std::array<Halo,2> halo;
 std::array<int,2> lengthA{},lengthB{};
 std::array<Tap,7> tapL{},tapR{};
 static constexpr float haloShare=.42f;
 float excursion=1,clip=0,outputGain=.6f,tunedFor=-1,take=0;bool haloResting=true;
};

class Wraith {
public:
 static constexpr int plate=0,hall=1,cathedral=2;

 void prepare(double sampleRate){
  rate=sampleRate;configuredFor.fill(std::numeric_limits<float>::quiet_NaN());
  for(size_t m=0;m<3;++m)room[m].prepare(rate,shapes[m]);
  // A fixed low cut keeps the reverb out of the sub-bass a low tuning lives in.
  for(auto& f:lowCut)f.set(100,rate);
  dcBlock.set(12,rate);bodyLow.set(380,rate);
  duckEnv.set(.004,.180,rate);
  bloom.prepare(rate);bloomLate.prepare(rate,1.37);choir.prepare(rate,1.71);
  // The pad's sides are 5 cents apart, one sharp and one flat. It leans on
  // the octave above, taken from the guitar's middle rather than its low
  // strings so the halo floats over a low riff instead of thickening it, and
  // still well under the highs; the octave below stays light, so a low
  // tuning's reverb never turns to mud.
  constexpr HaloVoicing airy{320,1100,2400,1.f,.1f};
  pad[0].prepare(rate,.11,0x6c8e9cf5u,1.0029,airy);pad[1].prepare(rate,.61,0x4f1bbcdcu,1./1.0029,airy);
  for(auto& side:padBlur){side[0].prepare(int(std::lround(.0071*rate)));side[1].prepare(int(std::lround(.0137*rate)));}
  for(auto& side:padLow)for(auto& f:side)f.set(300,rate);
  for(auto& side:padTop)for(auto& f:side)f.set(2800,rate);
  for(auto& t:toneStage)t.prepare(rate);
  for(auto* w:{&weighBefore,&weighAfter}){w->rumble.set(60,rate);w->presence.set(1500,rate);}
  energyPole=float(std::exp(-1.0/(.4*rate)));
  // The warmth stage: a tube send (soft, slightly asymmetric, so it adds even
  // harmonics and rounds off the loudest notes) and fuller low mids, trimmed
  // back out of the level so it colours without getting louder.
  drive=1.f+4.f*warmth;bias=.25f*warmth;biasLevel=std::tanh(bias);driveNorm=1.f/(drive*(1.f-biasLevel*biasLevel));
  body=.45f*warmth;bodyTrim=1.f/(1.f+.5f*body);
  const auto follow=[&](double seconds){return float(std::exp(-1.0/(seconds*rate)));};
  sendGlide=follow(.03);freezeGlide=follow(.06);gainGlide=follow(.03);
  reset();
 }

 void reset() noexcept {
  for(auto& r:room)r.clear();
  clearInput();duckEnv.clear();
  counter=0;sleeping=true;weight={0,0,0};freezeAmount=0;duckGain=1;peak=0;
  configure(WraithControls{});levelGain=levelTarget;
 }

 bool asleep() const noexcept {return sleeping;}
 float peak=0;   // wet peak, for the screen

 void tick(float inL,float inR,const WraithControls& c,float& outL,float& outR) noexcept {
  // Trails: the rooms keep ringing after the footswitch lifts, and the pedal
  // only goes to sleep once they are genuinely silent. Until it is first
  // engaged it is asleep, so a disengaged Wraith is exactly nothing.
  const int mode=std::clamp(c.mode,0,2);
  if(sleeping){
   if(c.engaged<=0){outL=outR=0;peak=0;return;}
   sleeping=false;configure(c);counter=1;levelGain=levelTarget;
   for(int m=0;m<3;++m)weight[size_t(m)]=m==mode?1.f:0.f;
  }else if(counter++%16==0)configure(c);
  levelGain=glide(levelGain,levelTarget,gainGlide);

  // Mode, freeze and duck move on glides that land exactly on their targets:
  // a glide left a hair short would leave a frozen tank open to the guitar.
  for(int m=0;m<3;++m)weight[size_t(m)]=glide(weight[size_t(m)],m==mode?1.f:0.f,sendGlide);
  const bool frozen=c.freeze&&c.engaged>.5f;
  freezeAmount=glide(freezeAmount,frozen?1.f:0.f,freezeGlide);

  // Duck: the wet signal steps back while you play and returns when you stop.
  const float loud=.5f*(std::abs(inL)+std::abs(inR));
  float duckTarget=1;
  const float env=duckEnv.tick(loud);
  if(c.duck){const float db=std::clamp((20.f*std::log10(env+1e-9f)+40.f)*.8f,0.f,18.f);duckTarget=std::pow(10.f,-db*.05f);}
  duckGain=glide(duckGain,duckTarget,gainGlide);

  // Send: no pre-delay, BLOOM's two stages, a fixed low cut, the warmth
  // stage, then the tone's bandwidth. BLOOM comes before FREEZE closes the
  // send, so a frozen tank is never fed by a swell still on its way in.
  float x=.5f*(inL+inR)*c.engaged*inputScale;
  x=direct*x+bloomGain*bloomLate.tick(bloom.tick(x));
  x=lowCut[1].hp(lowCut[0].hp(x*(1-freezeAmount)));
  x=(std::tanh(drive*x+bias)-biasLevel)*driveNorm;
  x=dcBlock.hp(x);
  x=bandwidth.lp((x+body*bodyLow.lp(x))*bodyTrim);

  float l=0,r=0;bool active=false;
  for(size_t m=0;m<3;++m){
   Room& rm=room[m];
   const bool feeding=weight[m]>0&&c.engaged>0;
   if(rm.idle&&!feeding)continue;
   rm.idle=false;active=true;
   float a=0,b=0;rm.tick(x*weight[m],freezeAmount,a,b);l+=a;r+=b;
   if(!feeding&&freezeAmount<=0&&rm.energy<1e-7f){if(++rm.quiet>int(rate*.5))rm.clear();}
   else rm.quiet=0;
  }
  // SHIMMER's pad: the rooms' own sound an octave up (and a trace of the
  // octave down), blurred so the shifters' seams disappear into it, then
  // sustained by a small hall of its own, the choir, so the halo gathers and
  // rings on as an ambient pad whatever DECAY is. Nothing it makes goes back
  // through a shifter, so it never climbs. It runs all the time, so turning
  // the knob up never releases stale audio.
  float choirL=0,choirR=0;
  if(padGain>0||padRinging){
   if(!padRinging){for(auto& h:pad)h.clear();for(auto& side:padBlur)for(auto& a:side)a.clear();for(auto& side:padLow)for(auto& f:side)f.clear();for(auto& side:padTop)for(auto& f:side)f.clear();choir.clear();}
   padRinging=true;
   const float padL=padTop[0][1].lp(padTop[0][0].lp(padBlur[0][1].tick(padBlur[0][0].tick(pad[0].tick(padLow[0][1].hp(padLow[0][0].hp(l))),.55f),.55f)));
   const float padR=padTop[1][1].lp(padTop[1][0].lp(padBlur[1][1].tick(padBlur[1][0].tick(pad[1].tick(padLow[1][1].hp(padLow[1][0].hp(r))),.55f),.55f)));
   choir.tick(.5f*(padL+padR),choirL,choirR);
   l=roomShare*l+padGain*(padDirect*padL+choirL);r=roomShare*r+padGain*(padDirect*padR+choirR);
  } else {l=roomShare*l;r=roomShare*r;}
  // A choir still ringing keeps the pedal awake, so its tail is never cut.
  if(padRinging){if(std::max(std::abs(choirL),std::abs(choirR))>1e-7f)choirQuiet=0;else if(choirQuiet<int(rate))++choirQuiet;
   if(padGain<=0&&choirQuiet>=int(rate*.5))padRinging=false;}
  active=active||choirQuiet<int(rate*.5);
  // GLASS's loudness hold hears the wet before and after the tone stage, on
  // a loudness curve, and above the centre evens out exactly what the
  // brightening changed, on whatever is playing (see configure()).
  const float before=heard(.5f*(l+r),weighBefore);
  l=toneStage[0].tick(l);r=toneStage[1].tick(r);
  const float after=heard(.5f*(l+r),weighAfter);
  energyBefore=energyPole*energyBefore+(1-energyPole)*before*before;
  energyAfter=energyPole*energyAfter+(1-energyPole)*after*after;
  if(counter%16==1)glassTarget=bright>0?std::clamp(std::sqrt((energyBefore+1e-14f)/(energyAfter+1e-14f)),glassFloor,glassCeiling):1.f;
  glassTrim=glide(glassTrim,glassTarget,gainGlide);
  const float gain=outputScale*duckGain*levelGain*glassTrim;
  outL=l*gain;outR=r*gain;
  peak=std::max(std::abs(outL),std::abs(outR));

  if(c.engaged<=0&&freezeAmount<=0&&!active){sleeping=true;clearInput();outL=outR=0;peak=0;}
 }

private:
 // A one-pole glide that arrives. In float a slow glide stalls short of its
 // target, once each step is under half an ulp (about 1e-4 away at 60 ms);
 // when it stops moving it is close enough to finish in one inaudible step.
 static float glide(float value,float target,float pole) noexcept {
  const float next=target+pole*(value-target);
  return juce::exactlyEqual(next,value)||std::abs(next-target)<1e-6f?target:next;
 }

 // Plate, hall, cathedral. Bigger rooms build up more slowly, move a little
 // more and lose their highs sooner, as air does over a longer path.
 static constexpr std::array<Room::Shape,3> shapes{{
  {1.00,1.00,.45,.93,1.17,1.15,6,8,1.00},
  {1.45,1.00,.55,.61,.77,.85,8,10,1.23},
  {2.00,1.30,.65,.43,.54,.65,10,12,1.55}}};

 void clearInput() noexcept {
  for(auto& f:lowCut)f.clear();bandwidth.clear();dcBlock.clear();bodyLow.clear();bloom.clear();bloomLate.clear();choir.clear();
  for(auto& h:pad)h.clear();for(auto& side:padBlur)for(auto& a:side)a.clear();for(auto& side:padLow)for(auto& f:side)f.clear();for(auto& side:padTop)for(auto& f:side)f.clear();for(auto& t:toneStage)t.clear();
  for(auto* w:{&weighBefore,&weighAfter}){w->rumble.clear();w->presence.clear();}
  energyBefore=energyAfter=0;glassTrim=glassTarget;
  choirQuiet=int(rate);
 }

 void configure(const WraithControls& c) noexcept {
  // It runs every 16 samples, but only the controls move what it works out
  // (three rooms' worth of pow, exp and log): while they stand still there
  // is nothing to retune, and the output is the same sample for sample.
  const std::array<float,5> key{c.decay,c.tone,c.bloom,c.shimmer,c.level};
  if(key==configuredFor)return;
  configuredFor=key;
  const float decay=std::clamp(c.decay,.3f,12.f);
  const float tone=std::clamp(c.tone,0.f,1.f),swell=std::clamp(c.bloom,0.f,1.f),shimmer=std::clamp(c.shimmer,0.f,1.f);
  const double damp=1300.*std::pow(16000./1300.,double(tone))*(1.-.45*double(warmth));
  for(auto& rm:room)rm.configure(decay,damp,35.,1.6f*warmth,shimmer);
  bandwidth.set(2600.*std::pow(18000./2600.,double(tone))*(1.-.35*double(warmth)),rate);
  for(auto& t:toneStage)t.set(tone,rate);
  // Long decays store more energy and short ones lose more in their first
  // pass; scale the send so the knob mostly changes the length, with a long
  // tail only a little louder than a short one, as it would be in a room.
  inputScale=std::clamp(std::pow(3.f/decay,.35f),.6f,2.f);
  // BLOOM: how much of each note reaches the room through the bloom's two
  // stages, and how long each spreads it. Two in a row make the reverb rise
  // before it falls, peaking about a third of a second after the pick at
  // full, and ring on seconds past a short DECAY. An equal-power crossfade
  // that always sends a little of the note straight in, so the reverb still
  // starts with the pick, softly, and blooms from there; the bloomed part is
  // made up for what spreading it out takes from its loudness, so at full the
  // reverb blooms bigger than the room alone, never smaller.
  const float angle=1.45f*std::pow(swell,.7f),spreadTime=.3f+2.1f*std::pow(swell,1.2f);
  direct=std::cos(angle);
  bloomGain=std::sin(angle)*std::sqrt(1.f+bloomBody*spreadTime/decay)*(1.f+.5f*swell);
  bloom.setTime(spreadTime);bloomLate.setTime(spreadTime);
  // SHIMMER: the pad's level on a steep curve, so the first third of the knob
  // is a glow and the top a choir over the room, and its hall's length, from
  // two and a half seconds to six. Toward the top the halo takes over some of
  // the room's level rather than only adding its own, so the knob changes what
  // the reverb is more than how loud it is.
  const float halo=std::pow(shimmer,1.5f);
  padGain=padScale*halo;roomShare=1.f-.3f*halo;
  choir.setTime(2.5f+3.5f*shimmer);
  // GLASS brightens without getting louder. How much louder brightening
  // makes it depends on what is playing: a fixed trim, tuned on a test note,
  // left a distorted riff through a cabinet 3 dB quieter at the top. So the
  // trim is measured instead (in tick()): the wet's loudness after the tone
  // stage is held to its loudness before, lifting the thinned lows back up
  // as well as taking the added highs out. The rooms' damping also opens
  // with GLASS, upstream of that measurement; half a dB at the top takes it
  // back. Below the centre darker is also further away, as a room's reverb
  // is, so that side is left as it is.
  bright=std::max(0.f,2.f*tone-1.f);
  levelTarget=4.f*std::pow(std::clamp(c.level,0.f,1.f),2.f)*std::pow(10.f,-.5f*bright*.05f);
 }

 double rate=48000;
 std::array<Room,3> room;
 std::array<OnePole,2> lowCut;OnePole bandwidth,dcBlock,bodyLow;
 Follower duckEnv;
 Bloom bloom,bloomLate,choir;std::array<Halo,2> pad;std::array<std::array<Allpass,2>,2> padBlur;std::array<std::array<OnePole,2>,2> padLow,padTop;
 std::array<ToneStage,2> toneStage;
 std::array<float,3> weight{0,0,0};
 float freezeAmount=0,duckGain=1,inputScale=1;
 float direct=1,bloomGain=0,padGain=0,roomShare=1,levelGain=1,levelTarget=1;
 int choirQuiet=0;bool padRinging=false;
 // Sets the wet level: at the centre of MIX the room is a little under the
 // dry signal's loudness, a balanced plate; MIX's taper is square, so full
 // is four times that, a wash, and a quarter is a sixteenth, a trace.
 static constexpr float outputScale=.97f;
 // BLOOM's make-up for spreading, against DECAY; SHIMMER's pad at full, and
 // how much of it is heard straight as well as through its hall.
 static constexpr float bloomBody=1.f,padScale=7.f,padDirect=.8f;
 // GLASS's loudness hold: a loudness curve (rumble out, the presence region
 // up 4 dB, as K-weighting does) for the wet before and after the tone stage,
 // their energies over 0.4 s, and the trim's range: 9 dB down (the most the
 // top end is lifted) to 6 dB up (lows thinned on a bass-heavy wet).
 struct Weigh {OnePole rumble;Split presence;};
 Weigh weighBefore,weighAfter;
 float energyBefore=0,energyAfter=0,energyPole=.99995f,bright=0,glassTarget=1,glassTrim=1;
 static constexpr float glassFloor=.355f,glassCeiling=2.f;
 static float heard(float x,Weigh& w) noexcept {x=w.rumble.hp(x);float lo=0,hi=0;w.presence.tick(x,lo,hi);return x+.585f*hi;}
 // Every room's warmth, once a knob of its own, at what was its default.
 static constexpr float warmth=.35f;
 float drive=1,bias=0,biasLevel=0,driveNorm=1,body=0,bodyTrim=1;
 float sendGlide=0,freezeGlide=0,gainGlide=0;
 unsigned counter=0;bool sleeping=true;
 std::array<float,5> configuredFor{};   // the controls the rooms are tuned for (NaN: none yet)
};
}
