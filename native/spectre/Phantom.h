#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
namespace spectre {
// The loudest level over the last 25 ms, a whole cycle of any note down to
// 40 Hz: steady through every cycle, and as quick as the input on a rise. A
// detector fed the raw rectified signal sagged between the crests of a low
// note, so whatever it drove swung at the note's own pitch, 50 to 160 times a
// second. A true sliding window: a pick's snap is let go exactly 25 ms later,
// not held for a whole extra block.
struct Crest {
 std::vector<std::pair<int,float>> ring;int head=0,count=0,clock=0,length=1;
 void prepare(double rate,double seconds=.025){length=std::max(1,int(rate*seconds));ring.assign(size_t(length)+1,{0,0.f});reset();}
 void reset() noexcept {head=count=clock=0;}
 float operator()(float level) noexcept {
  // A monotonic queue: each level waits behind none smaller than itself.
  const int size=int(ring.size());
  while(count>0){const int back=(head+count-1)%size;if(ring[size_t(back)].second>level)break;--count;}
  ring[size_t((head+count)%size)]={clock,level};++count;
  while(ring[size_t(head)].first<=clock-length){head=(head+1)%size;--count;}
  ++clock;if(clock>(1<<30)){for(int i=0;i<count;++i)ring[size_t((head+i)%size)].first-=1<<29;clock-=1<<29;}
  return ring[size_t(head)].second;
 }
};
// PHANTOM, an envelope filter: the harder you pick, the further a resonant
// filter opens, and it closes as the note dies, the quack of a Mu-Tron.
//
// The detector listens to the board's dry input, so it follows the pick
// whatever BANSHEE and DOPPEL do to the pitch; the filter works on the end of
// the board, so a bent note is swept too. With WAH on, the treadle (a foot,
// an expression pedal or AUTO) sets where the filter sits and the pick pushes
// it further, and the filter is voiced as a wah instead.
//
// The filter is a state-variable filter in its topology-preserving form
// (Zavalishin), so its cutoff can move every sample without zipper or blow-up.
// Its band-pass state saturates softly, as an analog filter's does, so a high
// PEAK sings instead of whistling. The output is matched to the input's
// loudness over a third of a second, so engaging it, a narrow band or a sweep
// to the top never drops the guitar out of the mix.
class Phantom {
public:
 struct Controls {float sens=50,peak=50,response=180,range=40;int mode=1;bool down=false;float pedal=-1;};  // pedal -1: no WAH
 void prepare(double sampleRate){rate=sampleRate;crest.prepare(rate);attack=coefficient(.002);smoothing=coefficient(.003);level=coefficient(.3);makeupK=coefficient(.12);reset();}
 void reset(){ic1=ic2=0;envelope=0;crest.reset();position=0;lastResponse=-1;inPower=outPower=0;makeup=1;}
 // Follows the input while the pedal is off, so engaging opens on the playing.
 // Its makeup is kept, so engaging opens at the level it last had.
 void track(float detect) noexcept {follow(detect,180);ic1=ic2=0;inPower=outPower=0;}

 float process(float detect,float x,const Controls& c) noexcept {
  follow(detect,c.response);
  // SENS: zero is no sweep at all; halfway, a firm pick on a DI opens it fully;
  // the top opens it on a light one.
  const float sens=std::clamp(c.sens,0.f,100.f)*.01f,gain=sens*sens*12.f;
  float swing=std::pow(std::min(1.f,envelope*gain),.7f);
  if(c.down)swing=1-swing;
  const bool wah=c.pedal>=0;
  float target=wah?std::clamp(c.pedal+.5f*swing*sens,0.f,1.f):swing;
  if(wah&&c.down)target=std::clamp(c.pedal-.5f*(1-swing)*sens,0.f,1.f);
  position+=(target-position)*smoothing;
  const float range=std::clamp(c.range,0.f,100.f),peak=std::clamp(c.peak,0.f,100.f);
  float q;
  if(wah){
   // A wah: an inductor's 2.7 octaves, 350 Hz to 2.3 kHz at RANGE's middle
   // (RANGE moves it an octave either way), its Q rising toward the toe.
   cutoff=350.f*std::exp2((range-50.f)*.02f+2.7f*position);
   q=(1.6f+peak*.085f)*(.8f+.4f*position);
  } else {
   // RANGE moves the sweep, three and a half octaves as a Mu-Tron's: from
   // 100 Hz to 1.1 kHz, up to 570 Hz to 6.4 kHz.
   cutoff=100.f*std::exp2(range*.025f+3.5f*position);
   q=.7f+peak*.113f;
  }
  cutoff=std::min({cutoff,12000.f,float(rate*.45)});
  const float k=1.f/q,g=std::tan(3.14159265f*cutoff/float(rate));
  const float a1=1.f/(1.f+g*(g+k)),a2=g*a1,a3=g*a2;
  const float v3=x-ic2,v1=a1*ic1+a2*v3,v2=ic2+a2*ic1+a3*v3;
  ic1=saturate(2*v1-ic1);ic2=2*v2-ic2;
  float y;
  if(wah)y=k*v1+.2f*v2;                            // the peak, over a little of the low end, as a Cry Baby leaks it
  else if(c.mode==0)y=v2;                          // LOW: a resonant low-pass, the classic
  else if(c.mode==2)y=x-k*v1-v2;                   // HIGH
  else y=k*v1*std::sqrt(q);                        // BAND: the vocal quack
  // Loudness: the filter's level follows the input's, within -3 and +15 dB.
  inPower+=(x*x-inPower)*level;outPower+=(y*y-outPower)*level;
  if(inPower>1e-9f){const float want=std::clamp(std::sqrt(inPower/(outPower+1e-12f)),.7f,5.6f);makeup+=(want-makeup)*makeupK;}
  return ceiling(y*makeup);
 }
 float cutoffHz() const noexcept {return cutoff;}
 float sweep() const noexcept {return position;}

private:
 double rate=48000;Crest crest;float ic1=0,ic2=0,envelope=0,position=0,cutoff=400,attack=.01f,smoothing=.007f,release=.0001f,lastResponse=-1;
 float inPower=0,outPower=0,makeup=1,level=.00007f,makeupK=.0002f;
 float coefficient(double seconds) const {return float(1.-std::exp(-1./(seconds*rate)));}
 void follow(float detect,float responseMs) noexcept {
  const float a=crest(std::abs(detect));
  if(std::abs(responseMs-lastResponse)>1e-4f){lastResponse=responseMs;release=coefficient(std::max(10.f,responseMs)*.001);}
  envelope+=(a-envelope)*(a>envelope?attack:release);
 }
 // Soft above 1.5, never past 3: an op-amp running out of rail.
 static float saturate(float s) noexcept {const float a=std::abs(s);return a<=1.5f?s:std::copysign(1.5f+1.5f*std::tanh((a-1.5f)/1.5f),s);}
 static float ceiling(float y) noexcept {const float a=std::abs(y);return a<=.8f?y:std::copysign(.8f+.2f*std::tanh((a-.8f)/.2f),y);}
};
}
