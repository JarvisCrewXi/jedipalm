#include "Engine.h"
#include "TestIR.h"
#include <iostream>
#include <cstdlib>
namespace {thread_local bool tracking=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p)noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p)noexcept{::operator delete(p);}
using namespace monolith;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
std::vector<float> render(Settings s,double rate,int maximum=64,bool toggle=false){
    Engine e;e.customCabinet(0).install(testIR());e.customCabinet(1).install(testIR());e.prepare(rate,maximum);
    juce::AudioBuffer<float> block(2,maximum);const int length=int(rate*.4);std::vector<float> output(size_t(length),0);
    for(int at=0;at<length;at+=maximum){const int n=std::min(maximum,length-at);for(int i=0;i<n;++i)for(int c=0;c<2;++c)block.setSample(c,i,float(.1*std::sin(2*juce::MathConstants<double>::pi*110*(at+i)/rate)));
        if(toggle){s.cabOffA=(at/int(rate*.08))%2;s.cabOffB=(at/int(rate*.11))%2;}
        juce::AudioBuffer<float> view(block.getArrayOfWritePointers(),2,n);tracking=true;e.process(view,2,s);tracking=false;
        for(int i=0;i<n;++i){check(std::isfinite(block.getSample(0,i)),"No IR nonfinite");output[size_t(at+i)]=block.getSample(0,i);}}
    return output;
}
void same(const std::vector<float>& a,const std::vector<float>& b,const char* message){float diff=0;for(size_t i=a.size()/2;i<a.size();++i)diff=std::max(diff,std::abs(a[i]-b[i]));check(diff<2e-5,message);}
std::vector<float> mix(const std::vector<float>& a,const std::vector<float>& b,float blend){auto out=a;for(size_t i=0;i<out.size();++i)out[i]=(1-blend)*a[i]+blend*b[i];return out;}
int main(){try {
    for(double rate:{44100.,48000.})for(int channel:{0,1})for(int cab:{0,3}) {
        Settings s;s.ampChannel=channel;s.cabA=cab;s.cabB=1;s.value[Width]=0;s.value[ReverbAmount]=0;
        auto a=s;a.cabB=cab;const auto onlyA=render(a,rate);
        auto b=s;b.cabA=1;const auto onlyB=render(b,rate);
        auto bypass=s;bypass.cab=false;const auto dry=render(bypass,rate);
        for(float blend:{0.f,25.f,50.f,75.f,100.f}) {
            s.value[Blend]=blend;s.cabOffA=true;s.cabOffB=false;same(render(s,rate),mix(dry,onlyB,blend*.01f),"A No IR does not blend unfiltered amp with B");
            s.cabOffA=false;s.cabOffB=true;same(render(s,rate),mix(onlyA,dry,blend*.01f),"B No IR does not blend A with unfiltered amp");
            s.cabOffA=true;same(render(s,rate),dry,"Both No IR differs from cabinet bypass");
        }
        s.value[Blend]=50;s.cabOffA=s.cabOffB=true;s.phaseB=true;
        same(render(s,rate),std::vector<float>(dry.size(),0),"No IR polarity does not apply to unfiltered signal");

    }
    Settings s;s.cabA=0;s.cabB=1;const auto a=render(s,48000,32,true),b=render(s,48000,32,true);same(a,b,"No IR toggling nondeterministic");
    float jump=0;for(size_t i=4800;i<a.size();++i)jump=std::max(jump,std::abs(a[i]-a[i-1]));check(jump<.08,"No IR switching clicks");
    check(allocations==0,"No IR processing allocates C++ memory");
    std::cout<<"PASS: No IR passthrough, linear blend at five positions, both-No-IR bypass, polarity, custom/synthetic, CH2/CH3, two rates, crossfades, zero callback C++ allocations\n";
}catch(const std::exception& e){tracking=false;std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
