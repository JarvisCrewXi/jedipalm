#include "Engine.h"
#include "CaptureResampler.h"
#include <iostream>
#include <chrono>
#include <cstdlib>
#include <stdexcept>
namespace {thread_local bool tracking=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p)noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
using namespace monolith;
std::vector<float> render(double rate,int size,Settings settings,bool variable=false,bool switching=false) {
    Engine engine;engine.prepare(rate,size);for(int channel=1;channel<4;++channel)require(engine.captureReady(channel),"Embedded capture failed to load");
    const int length=int(rate*.6);std::vector<float> result(size_t(length),0);
    juce::AudioBuffer<float> block(2,size);
    double total=0,worst=0;int callbacks=0;
    for(int at=0;at<length;) {
        const int n=std::min(length-at,variable?1+(callbacks*31)%size:size);
        for(int i=0;i<n;++i) {
            const double t=(at+i)/rate;
            block.setSample(0,i,float(.12*std::sin(2*juce::MathConstants<double>::pi*110*t)+.03*std::sin(2*juce::MathConstants<double>::pi*997*t)));
            block.setSample(1,i,0);
        }
        if(switching)settings.ampChannel=(at/int(rate*.07))%4;
        juce::AudioBuffer<float> view(block.getArrayOfWritePointers(),2,n);
        const auto start=std::chrono::steady_clock::now();tracking=true;engine.process(view,2,settings);tracking=false;
        const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        total+=elapsed;worst=std::max(worst,elapsed);++callbacks;
        for(int i=0;i<n;++i) {
            const float x=block.getSample(0,i);
            // Every control at max, +12 dB Output and +12 dB on each EQ band included,
            // puts CH3 near +18 dBFS (3.0: +14). Runaway gain shows up far beyond that.
            require(std::isfinite(x)&&std::abs(x)<16,"Unbounded CH3 output");
            // Tiny learned DC bias is permitted below -90 dBFS on a silent lane.
            require(std::abs(block.getSample(1,i))<3e-5,"CH3 stereo leakage");
            result[size_t(at+i)]=x;
        }
        at+=n;
    }
    std::cout<<"rate="<<rate<<" block="<<size<<" variable="<<variable<<" mean_ms="<<total/callbacks<<" worst_ms="<<worst<<" latency="<<engine.latency()<<"\n";
    return result;
}
double difference(const std::vector<float>& a,const std::vector<float>& b){double d=0;for(size_t i=a.size()/2;i<a.size();++i)d+=(a[i]-b[i])*(a[i]-b[i]);return d;}
int main(){try {
    Settings settings;settings.ampChannel=1;settings.value[Drive]=10;
    for(double rate:{44100.,48000.,88200.,96000.,192000.}) {
        const auto a=render(rate,64,settings),b=render(rate,257,settings,true);
        float peak=0;for(size_t i=0;i<a.size();++i)peak=std::max(peak,std::abs(a[i]-b[i]));
        require(peak<3e-4,"CH3 callback-size dependent");
    }
    render(48000,16,settings);render(48000,32,settings);render(48000,128,settings);
    const auto high=render(48000,64,settings);
    auto low=settings;low.value[Drive]=1;require(difference(high,render(48000,64,low))>.01,"CH3 Drive ineffective");
    auto legacy=settings;legacy.ampChannel=0;require(difference(high,render(48000,64,legacy))>.01,"CH3 duplicates CH2");
    for(int parameter:{Boost,Bite,Impact,Body,Bass,Mid,Treble,Presence,Sag}) {
        auto altered=settings;altered.value[size_t(parameter)]=parameters[size_t(parameter)].hi;
        require(difference(high,render(48000,64,altered))>1e-5,"CH3 control ineffective");
    }
    auto noCab=settings;noCab.cab=false;require(difference(high,render(48000,64,noCab))>.01,"Cabinet missing after CH3");
    for(int channel:{2,3}) {
        auto added=settings;added.ampChannel=channel;
        for(double rate:{44100.,48000.,96000.}) {
            const auto regular=render(rate,64,added),variable=render(rate,257,added,true);
            float peak=0;for(size_t i=0;i<regular.size();++i)peak=std::max(peak,std::abs(regular[i]-variable[i]));
            require(peak<3e-4,"New channel callback-size dependent");
        }
        require(difference(high,render(48000,64,added))>.01,"New capture duplicates high gain");
    }
    auto clean=settings,mild=settings;clean.ampChannel=2;mild.ampChannel=3;require(difference(render(48000,64,clean),render(48000,64,mild))>.01,"Clean and breakup captures are identical");
    const auto switched=render(48000,32,settings,false,true);
    float derivative=0;for(size_t i=1000;i<switched.size();++i)derivative=std::max(derivative,std::abs(switched[i]-switched[i-1]));
    require(derivative<.15,"Channel switching produces a discontinuity");
    auto extreme=settings;for(int p=0;p<Count;++p)extreme.value[size_t(p)]=parameters[size_t(p)].hi;
    extreme.value[Width]=0;extreme.value[ReverbAmount]=0;render(48000,64,extreme);
    // Input +24 and Boost 18 drive each capture far past its training DI. They must
    // saturate there, not extrapolate: unlimited, CH1 passed +20 dBFS; 3.0 reached +2.
    for(int channel:{1,2,3})for(int mode:{0,1,2}) {
        auto hot=settings;hot.ampChannel=channel;hot.engineMode=mode;hot.value[Input]=24;hot.value[Boost]=18;
        float peak=0;for(float x:render(48000,64,hot))peak=std::max(peak,std::abs(x));
        require(peak<4,"Capture extrapolates when pushed");
    }
    // Dry bypass must stay exactly aligned with the reported total latency.
    for(double rate:{44100.,48000.,96000.,192000.}) {
        Engine e;e.prepare(rate,64);auto bypass=settings;bypass.enabled=false;
        juce::AudioBuffer<float> b(2,8192);b.clear();e.process(b,2,bypass);
        b.clear();b.setSample(0,0,1);e.process(b,2,bypass);
        for(int i=0;i<b.getNumSamples();++i)require(std::abs(b.getSample(0,i)-(i==e.latency()?1.f:0.f))<1e-7,"Bypass latency mismatch");
    }
    // Converter-only low-frequency gain, integer latency and stopband rejection.
    for(double rate:{44100.,88200.,96000.,192000.}) {
        CaptureResampler a,b;const int queue=int(std::ceil(rate/48000.))+1;
        const int latency=int(std::ceil(32*(1+rate/48000.)))+queue;
        a.prepare(rate,48000);b.prepare(48000,rate,(latency-queue-32)*48000./rate);
        std::vector<float> output(size_t(rate)+1024,0);
        for(int i=0;i<int(rate);++i) {
            const float x=float(.2*std::sin(2*juce::MathConstants<double>::pi*440*i/rate));
            a.push(x,x,[&](int64_t,const std::array<float,2>& f){b.push(f[0],f[1],[&](int64_t at,const std::array<float,2>& v){output[size_t(at+queue)]=v[0];});});
        }
        double err=0,energy=0;for(int i=1024;i<int(rate)-1024;++i){const double target=.2*std::sin(2*juce::MathConstants<double>::pi*440*(i-latency)/rate);err+=std::pow(output[size_t(i)]-target,2);energy+=target*target;}
        require(err/energy<1e-6,"Converter pitch/gain/latency error");
        if(rate>=88200) {
            a.reset();double power=0;int count=0;
            for(int i=0;i<int(rate*.1);++i){const float x=float(std::sin(2*juce::MathConstants<double>::pi*30000*i/rate));a.push(x,x,[&](int64_t at,const std::array<float,2>& f){if(at>1000){power+=f[0]*f[0];++count;}});}
            require(power/count<1e-4,"Converter aliases ultrasonic input");
        }
    }
    require(allocations==0,"C++ allocation during CH3 callback");
    std::cout<<"PASS: four channels, three embedded captures, five rates, variable blocks, controls, cabs, stereo isolation, crossfade, bounded extremes, PDC, anti-aliasing and zero callback C++ allocations\n";
}catch(const std::exception& e){tracking=false;std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
