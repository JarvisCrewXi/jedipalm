#pragma once
#include "Dsp.h"
#include <array>

namespace revenant {
// A distortion pedal built the way the good analog ones are: two gain stages,
// not one wall of digital gain.
//  1. An op-amp whose gain rises above about 300 Hz (the cap in its gain leg)
//     and falls above about 6 kHz (the cap across its feedback), into a pair
//     of mismatched diodes in its feedback loop: soft, and still rising as it
//     clips, with one side giving way first.
//  2. A coupling cap and a treble bleed, then a second stage into diodes to
//     ground: a firmer knee. The supply sags with what the first stage passes,
//     so the second loses a little gain and its bias shifts: a hard pick
//     squashes and blooms, a light one cleans up.
//  3. The tone: SCOOP (BODY's ID) takes the mids out around 600 Hz, from a
//     mid-forward push at 0 to a deep metal scoop at 100, and lifts the lows
//     and the presence as it goes; SMOOTH pulls a steep speaker-like roll-off
//     from about 10 kHz down to 3.5 kHz.
// The clipping runs four times oversampled through allpass half-band filters
// (flat to 20 kHz, -99 dB above 27.5 kHz at 48 kHz), so the fizz is the
// circuit's, not aliasing. No lookahead and no reported latency.
class Velvet {
public:
 void prepare(double sr) noexcept {
  rate=sr;const double fast=4*rate;
  glide=float(1-std::exp(-1/(.012*rate)));
  tight.set(80,rate);dc.set(16,rate);
  leg.set(300,fast);feedback.set(6000,fast);couple.set(110,fast);treble.set(7500,fast);
  sagAttack=1-std::exp(-1/(.003*fast));sagRelease=1-std::exp(-1/(.12*fast));
  last={-1,-1,-1};configure(70,45,35);g1=g1Target;g2=g2Target;makeup=makeupTarget;reset();
 }
 // Coefficients for the knobs; cheap to call often, and nothing moves when they do not.
 void configure(float drive,float scoopAmount,float smooth) noexcept {
  if(drive==last[0]&&scoopAmount==last[1]&&smooth==last[2])return;
  last={drive,scoopAmount,smooth};
  const double d=std::clamp(drive*.01,0.,1.),sc=std::clamp(scoopAmount*.01,0.,1.),s=std::clamp(smooth*.01,0.,1.);
  g1Target=std::pow(10.,(8+24*d)/20);g2Target=std::pow(10.,(4+28*d)/20);
  // Level: a typical input's peaks come out where they went in, whatever the
  // gain; past that the clip holds them, as a pedal's level knob would be set.
  // A scoop takes out the band that carries most of the level: it is put back,
  // so SCOOP changes the shape, not the loudness.
  makeupTarget=float(reference/firm(g2Target*soft(g1Target*reference))*std::pow(10.,8.5*sc/20)*.7);   // and 3 dB under unity, for headroom after it
  lows.lowShelf(120,.7,1+4*sc,rate);
  mids.peak(600,.7,3-13*sc,rate);
  presence.peak(3800,.8,2+3*sc,rate);
  const double top=10500*std::pow(3500./10500.,s);
  speakerA.lowPass(top,1.1,rate);speakerB.lowPass(top,.7,rate);speakerC.lowPass(top*1.2,.55,rate);
 }
 void reset() noexcept {
  tight.clear();dc.clear();sag=0;
  for(auto* p:{&leg,&feedback,&couple,&treble})p->clear();
  for(auto* h:{&upA,&upB,&downA,&downB})h->clear();
  for(auto* f:{&lows,&mids,&presence,&speakerA,&speakerB,&speakerC})f->clear();
 }
 float tick(float input) noexcept {
  g1+=double(glide)*(g1Target-g1);g2+=double(glide)*(g2Target-g2);makeup+=glide*(makeupTarget-makeup);
  const double x=tight.hp(input);
  // Up four times, through the circuit, and back down.
  double a,b,c0,c1,c2,c3;
  upA.up(x,a,b);upB.up(a,c0,c1);upB.up(b,c2,c3);
  c0=circuit(c0);c1=circuit(c1);c2=circuit(c2);c3=circuit(c3);
  const double y0=downB.down(c0,c1),y1=downB.down(c2,c3),clipped=downA.down(y0,y1);
  float y=dc.hp(float(clipped)*makeup);
  // Zero on every knob is the lightest it goes, not a bypass: until 3.5.0 all
  // three at zero passed the input, so a hair of SCOOP or SMOOTH switched the
  // whole circuit in. MIX at zero (or the switch) is the dry signal.
  return speakerC.run(speakerB.run(speakerA.run(presence.run(mids.run(lows.run(y))))));
 }
private:
 // A first-order section in double precision, for the oversampled circuit.
 struct Pole {
  double z=0,c=0;
  void set(double hz,double r) noexcept {c=std::exp(-pi2*std::clamp(hz,1.,r*.49)/r);}
  double lp(double x) noexcept {z=c*z+(1-c)*x;return z;}
  double hp(double x) noexcept {return x-lp(x);}
  void clear() noexcept {z=0;}
 };
 // Two allpass chains in polyphase: a 2x half-band, up or down.
 struct HalfBand {
  static constexpr std::array<double,8> k{.040633460924,.150505129023,.300757055992,.460774504961,
                                          .609524314896,.738503841119,.849223810392,.949742783705};
  std::array<double,10> m{};
  void pass(double& p,double& q) noexcept {
   for(size_t i=0;i<8;i+=2){const double t0=(p-m[i+2])*k[i]+m[i],t1=(q-m[i+3])*k[i+1]+m[i+1];m[i]=p;m[i+1]=q;p=t0;q=t1;}
   m[8]=p;m[9]=q;
  }
  void up(double x,double& first,double& second) noexcept {first=second=x;pass(first,second);}
  double down(double first,double second) noexcept {double p=second,q=first;pass(p,q);return .5*(p+q);}
  void clear() noexcept {m.fill(0);}
 };
 // RBJ biquad, transposed direct form II.
 struct Biquad {
  float b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
  float run(float x) noexcept {const float y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
  void clear() noexcept {z1=z2=0;}
  void set(double c0,double c1,double c2,double d0,double d1,double d2) noexcept {
   b0=float(c0/d0);b1=float(c1/d0);b2=float(c2/d0);a1=float(d1/d0);a2=float(d2/d0);}
  void lowPass(double hz,double q,double r) noexcept {
   const double w=pi2*std::min(hz,r*.45)/r,cw=std::cos(w),al=std::sin(w)/(2*q);
   set((1-cw)/2,1-cw,(1-cw)/2,1+al,-2*cw,1-al);}
  void peak(double hz,double q,double db,double r) noexcept {
   const double A=std::pow(10.,db/40),w=pi2*std::min(hz,r*.45)/r,cw=std::cos(w),al=std::sin(w)/(2*q);
   set(1+al*A,-2*cw,1-al*A,1+al/A,-2*cw,1-al/A);}
  void lowShelf(double hz,double q,double db,double r) noexcept {
   const double A=std::pow(10.,db/40),w=pi2*std::min(hz,r*.45)/r,cw=std::cos(w),al=std::sin(w)/(2*q),t=2*std::sqrt(A)*al;
   set(A*((A+1)-(A-1)*cw+t),2*A*((A-1)-(A+1)*cw),A*((A+1)-(A-1)*cw-t),(A+1)+(A-1)*cw+t,-2*((A-1)+(A+1)*cw),(A+1)+(A-1)*cw-t);}
 };
 static constexpr double reference=.22;
 // Diodes in the feedback loop: logarithmic, never flat; the negative side
 // has a second diode in series, so it gives way later.
 static double soft(double u) noexcept {return u>=0?std::asinh(u):1.4*std::asinh(u/1.4);}
 // Diodes to ground: a firmer knee that does flatten.
 static double firm(double u) noexcept {return u/std::cbrt(1+std::abs(u)*u*u);}
 double circuit(double x) noexcept {
  const double boosted=x+(g1-1)*feedback.lp(leg.hp(x));
  const double between=couple.hp(treble.lp(soft(boosted)));
  const double level=std::abs(between);
  sag+=(level>sag?sagAttack:sagRelease)*(level-sag);
  const double held=std::min(sag,2.),gain=g2/(1+.3*held),bias=.09*held;
  return firm(gain*between+bias)-firm(bias);
 }
 double rate=48000,g1=1,g2=1,g1Target=1,g2Target=1,sag=0,sagAttack=.01,sagRelease=.001;
 float glide=.002f,makeup=1,makeupTarget=1;std::array<float,3> last{};
 OnePole tight,dc;
 Pole leg,feedback,couple,treble;
 HalfBand upA,upB,downA,downB;
 Biquad lows,mids,presence,speakerA,speakerB,speakerC;
};
}
