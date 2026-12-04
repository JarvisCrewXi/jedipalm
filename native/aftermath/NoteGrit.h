#pragma once
#include <algorithm>
#include <cmath>
namespace aftermath {
// A slowly recovering saturation voice for the existing notes, independent of
// the octave divider. No oscillator, pitch shift, delay line or lookahead.
class NoteGrit {
public:
 void prepare(double rate) noexcept {
  auto pole=[rate](float hz){return float(1-std::exp(-6.283185307179586*hz/rate));};
  lowC=pole(700);dcC=pole(45);smoothC=pole(2400);
  attack=float(1-std::exp(-1/(rate*.025)));release=float(1-std::exp(-1/(rate*.220)));reset();
 }
 void reset() noexcept {low=dc=env=rounded=0;}
 float tick(float input,float amount) noexcept {
  low+=lowC*(input-low);dc+=dcC*(low-dc);const float band=low-dc;
  const float magnitude=std::abs(band);env+=(magnitude>env?attack:release)*(magnitude-env);
  const float g=amount*.01f,drive=1+14*g/(1+env*4);
  // Envelope compensation keeps Grit about texture instead of a static boost.
  const float reference=std::max(env,.0001f);
  const float compensation=std::max(1.f,std::tanh(drive*reference)/reference);
  const float delta=std::tanh(drive*band)/compensation-band;
  rounded+=smoothC*(delta-rounded);
  return g*rounded;
 }
private:
 float lowC=0,dcC=0,smoothC=0,attack=0,release=0,low=0,dc=0,env=0,rounded=0;
};
}
