#pragma once
#include "Parameters.h"
#include "../lifeblood/Eq.h"
namespace aftermath {
// The exact same complex response is used by the audio engine and the display.
struct FilterBank {
 std::array<lifeblood::EqBand,4> stages{};int count=1,type=Bell,slope=0;
 void configure(int shape,int steepness,double sr,double hz,double gain,double q) noexcept {
  type=std::clamp(shape,0,7);slope=std::clamp(steepness,0,3);
  int t=type==EnvelopeLowCut?LowCut:type==EnvelopeHighCut?HighCut:type;
  count=(t==LowCut||t==HighCut)?slope+1:1;
  hz=std::clamp(hz,10.,sr*.49);
  if(t<=HighShelf){stages[0].setParametric(t==Bell?1:t==LowShelf?0:2,sr,hz,gain,q);return;}
  const double w=6.283185307179586*hz/sr,c=std::cos(w),sn=std::sin(w);
  for(int i=0;i<count;++i){auto& f=stages[size_t(i)];
   // Cascaded Butterworth sections maintain a -3 dB corner at every slope.
   double sectionQ=t==Notch?q:1./(2*std::sin((2*i+1)*3.141592653589793/(4*count)));
   double alpha=sn/(2*sectionQ),a0=1+alpha;
   if(t==LowCut){f.b0=(1+c)/2;f.b1=-(1+c);f.b2=f.b0;}
   else if(t==HighCut){f.b0=(1-c)/2;f.b1=1-c;f.b2=f.b0;}
   else{f.b0=1;f.b1=-2*c;f.b2=1;}
   f.a1=-2*c/a0;f.a2=(1-alpha)/a0;f.b0/=a0;f.b1/=a0;f.b2/=a0;
  }
 }
 float tick(float x) noexcept{for(int i=0;i<count;++i)x=stages[size_t(i)].tick(x);return x;}
 std::complex<double> response(double hz,double sr)const noexcept {
  auto z=std::polar(1.,-6.283185307179586*hz/sr);std::complex<double> h=1.;
  for(int i=0;i<count;++i){const auto& f=stages[size_t(i)];h*=(f.b0+f.b1*z+f.b2*z*z)/(1.+f.a1*z+f.a2*z*z);}return h;
 }
 double magnitude(double hz,double sr,double wet=1.)const noexcept{return std::abs(1.+wet*(response(hz,sr)-1.));}
};
struct AdvancedFilter {
 FilterBank current,previous;double fade=1,step=.001;bool initialized=false;
 void configure(int type,int slope,double sr,double hz,double gain,double q)noexcept{
  if(!initialized){current.configure(type,slope,sr,hz,gain,q);previous=current;initialized=true;return;}
  if((type!=current.type||slope!=current.slope)&&fade>=1){previous=current;current={};fade=0;step=1./(sr*.008);}
  // Finish a transition before accepting another topology; normal automation continues.
  if(fade<1&&type!=current.type&&fade>0)return;
  current.configure(type,slope,sr,hz,gain,q);
 }
 float tick(float x)noexcept{float now=current.tick(x);if(fade>=1)return now;float old=previous.tick(x);fade=std::min(1.,fade+step);return old+float(fade)*(now-old);}
};
}
