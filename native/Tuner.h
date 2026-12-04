#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
#include <memory>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
namespace jedipalm {

// Shared by Revenant (post-amp board) and Lifeblood (pre-amp board). Lifeblood
// sees the raw DI, which is where a pitch detector actually wants to sit.
namespace tuner_detail {
constexpr double pi2=6.283185307179586;
struct OnePole {
 float z=0,c=0;
 void set(double hz,double rate) noexcept {c=float(std::exp(-pi2*std::clamp(hz,1.,rate*.49)/rate));}
 float lp(float x) noexcept {z=c*z+(1-c)*x;return z;}
 void clear() noexcept {z=0;}
};
}

// McLeod pitch method: a normalised square difference function, read off the
// first peak that clears a fraction of the best one. Plain autocorrelation
// picks the tallest peak and so reports an octave down on a wound low E as
// often as not; normalising by the running energy and taking the *first*
// qualifying peak is what makes it stable on a guitar.
//
// The whole thing runs on a decimated side branch. Audio is never routed
// through it, so the tuner cannot colour the signal or add latency.
class Tuner {
public:
 static constexpr int window=2048,order=12,size=1<<order,hop=512;

 void prepare(double sampleRate){
  rate=std::max(sampleRate,8000.);
  decimate=std::max(1,int(std::lround(rate/12000.)));
  decimated=rate/decimate;
  guard.set(decimated*.42,rate);
  history.assign(size_t(window),0.f);spectrum.assign(size_t(2*size),0.f);
  power.assign(size_t(window+1),0.0);nsdf.assign(size_t(window/2+1),0.f);
  fft=std::make_unique<juce::dsp::FFT>(order);
  filled=counter=phase=0;level=0;reset();
 }
 void reset() noexcept {
  std::fill(history.begin(),history.end(),0.f);filled=0;counter=0;phase=0;
  guard.clear();level=0;frequency=0;clarity=0;cents=0;note=-1;octave=0;held=0;
 }
 // One audio sample in. Returns nothing: this branch is observation only.
 void push(float x) noexcept {
  level=std::max(level.load(std::memory_order_relaxed)*.9997f,std::abs(x));
  const float band=guard.lp(x);
  if(++phase<decimate)return;
  phase=0;
  history[size_t(filled)]=band;
  filled=(filled+1)%window;
  if(++counter<hop)return;
  counter=0;
  analyse();
 }
 void setReference(float hz) noexcept {reference=std::clamp(hz,415.f,466.f);}

 std::atomic<float> frequency{0},clarity{0},cents{0},level{0};
 std::atomic<int> note{-1},octave{0};

private:
 void analyse() noexcept {
  // Oldest sample first, so lag really is lag.
  std::fill(spectrum.begin(),spectrum.end(),0.f);
  // Remove DC on the observation branch before correlation. Interface
  // offsets must not mask the periodic part of a quiet guitar note.
  double mean=0;for(float sample:history)mean+=sample;mean/=window;
  double sum=0;power[0]=0;
  for(int i=0;i<window;++i){
   const float v=history[size_t((filled+i)%window)]-float(mean);
   spectrum[size_t(i)]=v;sum+=double(v)*v;power[size_t(i+1)]=sum;
  }
  if(sum<1e-9){publish(0,0);return;}

  // Autocorrelation the cheap way: power spectrum, then straight back.
  // Zero padding to twice the window keeps the circular result linear.
  fft->performRealOnlyForwardTransform(spectrum.data());
  for(int i=0;i<=size/2;++i){
   const float re=spectrum[size_t(2*i)],im=spectrum[size_t(2*i+1)];
   spectrum[size_t(2*i)]=re*re+im*im;spectrum[size_t(2*i+1)]=0;
  }
  for(int i=size/2+1;i<size;++i){
   spectrum[size_t(2*i)]=spectrum[size_t(2*(size-i))];spectrum[size_t(2*i+1)]=0;
  }
  fft->performRealOnlyInverseTransform(spectrum.data());

  const int lowest=std::max(2,int(decimated/1400.)),highest=std::min(window/2,int(decimated/28.));
  // Normalise against lag zero rather than trusting the transform's scaling:
  // r(0) is the window energy by definition, so this holds whatever convention
  // the FFT uses, and it makes nsdf[0] exactly 1.
  const double scale=spectrum[0]>1e-12f?power[size_t(window)]/double(spectrum[0]):0.0;
  float best=0;
  for(int tau=0;tau<=window/2;++tau){
   const double m=power[size_t(window-tau)]+power[size_t(window)]-power[size_t(tau)];
   nsdf[size_t(tau)]=m>1e-12?float(2.0*scale*spectrum[size_t(tau)]/m):0.f;
  }
  // Step past the main lobe: everything before the first positive-going zero
  // crossing belongs to lag zero, not to a period.
  int tau=1;
  while(tau<highest&&nsdf[size_t(tau)]>0)++tau;
  while(tau<highest&&nsdf[size_t(tau)]<=0)++tau;
  tau=std::max(tau,lowest);

  int chosen=-1;
  for(int i=tau;i<highest-1;++i)best=std::max(best,nsdf[size_t(i)]);
  const float threshold=best*.88f;
  for(int i=tau;i<highest-1&&chosen<0;++i)
   if(nsdf[size_t(i)]>nsdf[size_t(i-1)]&&nsdf[size_t(i)]>=nsdf[size_t(i+1)]&&nsdf[size_t(i)]>=threshold)chosen=i;

  if(chosen<lowest||best<.55f){publish(0,best);return;}
  // Sub-sample peak: one bin at 12 kHz is 8 cents at the twelfth fret, so
  // without this the needle would step rather than move.
  const float a=nsdf[size_t(chosen-1)],b=nsdf[size_t(chosen)],c=nsdf[size_t(chosen+1)];
  const float denominator=a-2*b+c;
  const float shift=std::abs(denominator)>1e-9f?std::clamp(.5f*(a-c)/denominator,-1.f,1.f):0.f;
  publish(float(decimated)/(float(chosen)+shift),std::clamp(b,0.f,1.f));
 }

 void publish(float hz,float confidence) noexcept {
  clarity=confidence;
  if(hz<20||hz>2000||confidence<.55f||level.load()<3e-4f){
   if(++held>6){frequency=0;note=-1;cents=0;clarity=0;}
   return;
  }
  held=0;
  const float previous=frequency.load();
  // Lock to a reading before smoothing it, so a jump to a new string is
  // immediate but a settled note stops trembling.
  frequency=previous>0&&std::abs(hz-previous)<previous*.06f?previous+(hz-previous)*.25f:hz;
  const float f=frequency.load();
  const float midi=69.f+12.f*std::log2(f/reference);
  const int nearest=int(std::lround(midi));
  cents=(midi-float(nearest))*100.f;
  note=((nearest%12)+12)%12;
  octave=nearest/12-1;
 }

 std::unique_ptr<juce::dsp::FFT> fft;
 std::vector<float> history,spectrum,nsdf;std::vector<double> power;
 tuner_detail::OnePole guard;
 double rate=48000,decimated=12000;
 int decimate=4,filled=0,counter=0,phase=0,held=0;
 float reference=440;
};
inline constexpr std::array<const char*,12> noteNames{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
}
