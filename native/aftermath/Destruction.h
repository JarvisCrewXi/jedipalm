#pragma once
#include <algorithm>
#include <cmath>

namespace aftermath {
// Parallel, mono low-end texture. No delay line, FFT or lookahead. A hysteretic
// divider follows low-string cycles; this is a riff effect, not a polyphonic
// pitch shifter. Run inside the rack's existing oversampling/limiter path.
class Destruction {
public:
 void prepare(double rate) noexcept {
  auto pole=[rate](float hz){return float(1-std::exp(-6.283185307179586*hz/rate));};
  lowC=pole(180);subC=pole(110);dcC=pole(25);
  attack=float(1-std::exp(-1/(rate*.003)));release=float(1-std::exp(-1/(rate*.035)));
  holdMax=int(rate*.05);reset();
 }
 void reset() noexcept {low=low2=env=sub=sub2=dc=0;negative=false;polarity=1;age=0;}
 float tick(float input,float weight,float grind) noexcept {
  low+=lowC*(input-low);low2+=lowC*(low-low2);
  const float magnitude=std::abs(low2);
  env+=(magnitude>env?attack:release)*(magnitude-env);
  const float threshold=std::max(.0001f,env*.18f);
  if(low2 < -threshold)negative=true;
  if(negative&&low2>threshold){polarity=-polarity;negative=false;age=0;}
  if(age<holdMax)++age;
  // Gate the generated layer as the input dies; no drone between chugs.
  const float gate=std::clamp((env-.0002f)/.0018f,0.f,1.f);
  const float tracking=std::clamp(float(holdMax-age)/float(holdMax/2),0.f,1.f);
  sub+=subC*(polarity*env*gate*tracking-sub);sub2+=subC*(sub-sub2);
  const float w=weight*.01f,g=grind*.01f;
  const float driven=(std::tanh(low2*(1+g*14))/(1+g*3)-low2)*g;
  const float wet=1.4f*w*sub2+driven;
  dc+=dcC*(wet-dc);
  return wet-dc;
 }
private:
 float lowC=0,subC=0,dcC=0,attack=0,release=0;
 float low=0,low2=0,env=0,sub=0,sub2=0,dc=0,polarity=1;
 int age=0,holdMax=1;bool negative=false;
};
}
