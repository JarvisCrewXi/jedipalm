#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
namespace lifeblood {
// RBJ low/high shelves (S=1) and a broad peaking mid (Q=.8).
struct EqBand {
 double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
 void set(int band,double rate,double gainDb){setParametric(band==0?0:band==2?2:1,rate,band==0?120.:band==1?850.:4200.,gainDb,band==1?.8:1.);}
 void setParametric(int band,double rate,double hz,double gainDb,double q) noexcept {
  hz=std::clamp(hz,10.,rate*.49);gainDb=std::clamp(gainDb,-24.,24.);q=std::clamp(q,.2,band==1?12.:1.);
  const double w=6.283185307179586*hz/rate,c=std::cos(w),s=std::sin(w),A=std::pow(10.,gainDb/40);
  const double alpha=s*.5*(band==1?1/q:std::sqrt((A+1/A)*(1/q-1)+2)),beta=2*std::sqrt(A)*alpha;double a0;
  if(band==0){b0=A*((A+1)-(A-1)*c+beta);b1=2*A*((A-1)-(A+1)*c);b2=A*((A+1)-(A-1)*c-beta);a0=(A+1)+(A-1)*c+beta;a1=-2*((A-1)+(A+1)*c);a2=(A+1)+(A-1)*c-beta;}
  else if(band==2){b0=A*((A+1)+(A-1)*c+beta);b1=-2*A*((A-1)+(A+1)*c);b2=A*((A+1)+(A-1)*c-beta);a0=(A+1)-(A-1)*c+beta;a1=2*((A-1)-(A+1)*c);a2=(A+1)-(A-1)*c-beta;}
  else {b0=1+alpha*A;b1=-2*c;b2=1-alpha*A;a0=1+alpha/A;a1=-2*c;a2=1-alpha/A;}
  b0/=a0;b1/=a0;b2/=a0;a1/=a0;a2/=a0;
 }
 float tick(float x)noexcept{const double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return float(y);}
 double magnitude(double hz,double rate)const{const auto z=std::polar(1.,-6.283185307179586*hz/rate);return std::abs((b0+b1*z+b2*z*z)/(1.+a1*z+a2*z*z));}
};
}
