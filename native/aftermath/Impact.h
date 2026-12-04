#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>
namespace aftermath {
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
// Causal stereo-linked transient shaping. Detector filters never enter the
// signal path: Focus cannot introduce a phase shift or a lookahead delay.
class Impact {
public:
 void prepare(double rate) {
  auto coefficient=[rate](double ms){return float(std::exp(-1.0/(rate*ms*.001)));};
  fastAttack=coefficient(.6);fastRelease=coefficient(22);
  slowAttack=coefficient(30);slowRelease=coefficient(100);
  // The tail charges over 15 ms: a sustained note fills it, but a pick's
  // snap, held a whole cycle by the crest window, no longer does, which had
  // read as the note dying and cut it straight after the pick.
  tailAttack=coefficient(15);tailRelease=coefficient(190);
  crest.prepare(rate);slew=coefficient(1);split=float(1-std::exp(-6.283185307179586*350/rate));reset();
 }
 void reset() noexcept { low={};crest.reset();fast=slow=tail=shape=0; }
 void process(float& left,float& right,float punch,float sustain,float focus,float mix) noexcept {
  // Host normalization may round bipolar zero by a few millionths.
  if(std::abs(punch)<.001f)punch=0;if(std::abs(sustain)<.001f)sustain=0;
  const float f=std::clamp(focus*.01f,0.f,1.f);float detector=0;
  const float input[2]={left,right};
  for(int c=0;c<2;++c){low[size_t(c)]+=split*(input[c]-low[size_t(c)]);
   // Retain broadband sensitivity at either end, with low/body or pick bias.
   const float weighted=(1-f)*std::abs(low[size_t(c)])+f*std::abs(input[c]-low[size_t(c)]);
   detector=std::max(detector,.25f*std::abs(input[c])+1.5f*weighted);
  }
  detector=crest(detector);
  fast=follow(fast,detector,fastAttack,fastRelease);
  slow=follow(slow,detector,slowAttack,slowRelease);
  tail=follow(tail,detector,tailAttack,tailRelease);
  const float attack=std::clamp((fast-slow)/std::max(fast,1e-5f),0.f,1.f);
  const float bloom=std::clamp((tail-fast)/std::max(tail,1e-5f),0.f,1.f);
  // Stop raising background noise as a note dies. No generated tail or pitch shift.
  const float gate=std::clamp((fast-0.00003f)/0.001f,0.f,1.f);
  const float desired=gate*(12.f*punch*.01f*attack+15.f*sustain*.01f*bloom);
  shape=desired+slew*(shape-desired);
  if(mix<=0||(punch==0&&sustain==0))return;
  const float gain=1+std::clamp(mix,0.f,1.f)*(std::exp2(std::clamp(shape,-18.f,15.f)/6.020599913f)-1);
  left*=gain;right*=gain;
 }
private:
 static float follow(float old,float value,float a,float r) noexcept {return value+(value>old?a:r)*(old-value);}
 std::array<float,2> low{};
 Crest crest;
 float fast=0,slow=0,tail=0,shape=0,fastAttack=0,fastRelease=0,slowAttack=0,slowRelease=0,tailAttack=0,tailRelease=0,slew=0,split=0;
};
}
