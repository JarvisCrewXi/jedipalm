#include "Engine.h"
#include "CaptureResampler.h"
#include "lifeblood/Engine.h"
#include "revenant/Engine.h"
#include "aftermath/Engine.h"
#include <iostream>
#include <cstdlib>
#include <stdexcept>
namespace {thread_local bool tracking=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p) noexcept {::operator delete(p);}
void require(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
float signal(int at,double rate){return float(.12*std::sin(at*juce::MathConstants<double>::twoPi*113/rate)+.03*std::sin(at*juce::MathConstants<double>::twoPi*997/rate));}
int main(){try{
 float worstReference=0,worstResume=0;
 for(double hostRate:{44100.,48000.,96000.})for(bool reverse:{false,true}){
  monolith::CaptureResampler a,b;a.prepare(reverse?48000:hostRate,reverse?hostRate:48000);b.prepare(reverse?48000:hostRate,reverse?hostRate:48000);
  auto discard=[](int64_t,const std::array<float,2>&){};
  for(int i=0;i<1000;++i){a.push(0,0,discard);b.push(0,0,discard);}
  const int skipped=a.advanceSilence(837);int referenceCount=0;
  for(int i=0;i<837;++i)b.push(0,0,[&](int64_t,const std::array<float,2>&){++referenceCount;});
  require(skipped==referenceCount,"Sleeping converter frame count changed");
  std::vector<std::pair<int64_t,std::array<float,2>>> expected,actual;
  for(int i=0;i<2000;++i){float x=signal(i,hostRate);a.push(x,x*.7f,[&](int64_t at,const std::array<float,2>& f){actual.push_back({at,f});});b.push(x,x*.7f,[&](int64_t at,const std::array<float,2>& f){expected.push_back({at,f});});}
  require(actual==expected,"Sleeping converter lost fractional sample phase");
 }
 for(double rate:{44100.,48000.})for(int bs:{96,256}){
  // A freshly selected channel must render the same samples as the original
  // always-warm routing, including tone automation and stereo ambience.
  for(int ch=0;ch<4;++ch){
   monolith::Engine candidate,reference;reference.setIdleOptimizationEnabled(false);
   candidate.prepare(rate,bs);reference.prepare(rate,bs);
   for(int c=1;c<4;++c)require(candidate.captureReady(c),"Missing captured model");
   monolith::Settings s;s.ampChannel=ch;s.value[monolith::Width]=35;s.value[monolith::ReverbAmount]=4;
   juce::AudioBuffer<float> a(2,bs),b(2,bs);
   for(int at=0;at<int(rate*.3);at+=bs){
    s.value[monolith::Bass]=float((at/bs)%13)-6;
    for(int c=0;c<2;++c)for(int i=0;i<bs;++i)a.setSample(c,i,signal(at+i,rate)*(c?.71f:1.f));
    b.makeCopyOf(a,true);tracking=true;candidate.process(a,2,s);reference.process(b,2,s);tracking=false;
    for(int c=0;c<2;++c)for(int i=0;i<bs;++i){float error=std::abs(a.getSample(c,i)-b.getSample(c,i));worstReference=std::max(worstReference,error);require(error<1e-6f,"Active channel differs from always-warm reference");}
   }
  }
  monolith::Engine amp;lifeblood::Engine pre;revenant::Engine post;aftermath::Engine finish;
  amp.prepare(rate,bs);pre.prepare(rate,bs);post.prepare(rate,bs);finish.prepare(rate,bs);
  monolith::Settings a;lifeblood::Settings l;revenant::Settings r;aftermath::Settings f;
  const int latency=amp.latency()+pre.latency()+post.latency()+finish.latency();
  juce::AudioBuffer<float> b(2,bs);
  // Loud wet history, sustained dry bypass, then silence on reactivation.
  for(int cycle=0;cycle<3;++cycle)for(int phase=0;phase<3;++phase){
   const int blocks=int(rate*(phase==1?.8:.3)/bs);
   a.enabled=phase!=1;l.bypass=r.bypass=f.bypass=phase==1;a.ampChannel=cycle+1;
   for(int block=0;block<blocks;++block){
    for(int c=0;c<2;++c)for(int i=0;i<bs;++i)b.setSample(c,i,(phase==2||(phase==1&&block*bs>=int(rate*.5)))?0:signal(block*bs+i,rate)*(c?.71f:1.f));
    tracking=true;pre.process(b,2,l);amp.process(b,2,a);post.process(b,2,r);finish.process(b,2,f);tracking=false;
    require(latency==amp.latency()+pre.latency()+post.latency()+finish.latency(),"Latency changed on bypass/reactivation");
    for(int c=0;c<2;++c)for(int i=0;i<bs;++i){const float x=b.getSample(c,i);require(std::isfinite(x)&&std::abs(x)<8,"Unbounded bypass/reactivation output");
     if(phase==1&&block*bs>int(rate*.25)&&block*bs+bs<int(rate*.5))require(std::abs(x-signal(block*bs+i-latency,rate)*(c?.71f:1.f))<1e-6f,"Sleeping chain dry timing changed");
     if(phase==2&&block*bs>latency+bs){worstResume=std::max(worstResume,std::abs(x));require(std::abs(x)<.005f,"Stale wet audio on reactivation");}
    }
   }
  }
  std::cout<<"PASS rate="<<rate<<" block="<<bs<<" latency="<<latency<<"\n";
 }
 require(allocations==0,"C++ allocation during sleep/drain/reactivation");
 std::cout<<"PASS active reference peak difference="<<worstReference<<" silent resume peak="<<worstResume<<" callback allocations="<<allocations<<"\n";
}catch(const std::exception& e){tracking=false;std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
