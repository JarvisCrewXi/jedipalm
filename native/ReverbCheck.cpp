#include "Engine.h"
#include <iostream>
#include <stdexcept>
#include <cstdlib>
static bool tracking=false;static size_t allocations=0;
void* operator new(std::size_t n){if(tracking)++allocations;if(void* p=std::malloc(n))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p) noexcept {::operator delete(p);}
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
using namespace monolith;
struct Response {std::vector<float> l,r;};
Response impulse(int type,double rate,float amount) {
    Reverb v;v.prepare(rate);v.setType(type);for(int i=0;i<int(rate*.5);++i)v.tick(0,0,amount);
    Response result;result.l.resize(size_t(rate*6));result.r.resize(result.l.size());
    juce::ScopedNoDenormals noDenormals;
    tracking=true;
    for(size_t i=0;i<result.l.size();++i){const auto y=v.tick(i==0?.2f:0,i==0?.2f:0,amount);result.l[i]=y[0];result.r[i]=y[1];}
    tracking=false;return result;
}
double energy(const Response& r,double rate,double start,double end){double sum=0;for(size_t i=size_t(start*rate);i<std::min(r.l.size(),size_t(end*rate));++i)sum+=double(r.l[i])*r.l[i]+double(r.r[i])*r.r[i];return sum;}
double decayTime(const Response& r,double rate){const double total=energy(r,rate,.12,6);double sum=0;for(size_t i=r.l.size();i-->size_t(rate*.12);){sum+=double(r.l[i])*r.l[i]+double(r.r[i])*r.r[i];if(sum>total*.001)return double(i)/rate-.12;}return 0;}
Response renderEngine(int block,int channels,bool active=true) {
    Engine e;e.prepare(48000,block);Settings s;s.value[ReverbAmount]=active?10:0;s.reverbType=2;Response r;r.l.resize(48000);r.r.resize(48000);juce::AudioBuffer<float> b(channels,block);
    for(int n=0;n<48000;n+=block){const int size=std::min(block,48000-n);for(int i=0;i<size;++i)for(int c=0;c<channels;++c)b.setSample(c,i,n+i<12000?.08f*std::sin(float(n+i)*.026f):0);juce::AudioBuffer<float> view(b.getArrayOfWritePointers(),channels,size);tracking=true;e.process(view,channels,s);tracking=false;for(int i=0;i<size;++i){r.l[size_t(n+i)]=b.getSample(0,i);r.r[size_t(n+i)]=b.getSample(channels-1,i);}}
    return r;
}
int main(){try{
    check(std::abs(Reverb::send(5)-.15f)<1e-6&&std::abs(Reverb::send(10)-.375f)<1e-6,"Reverb presence curve changed unexpectedly");
    double previous=0;
    for(int type=0;type<3;++type){auto r=impulse(type,48000,10);const double decay=decayTime(r,48000);check(decay>previous+.1,"Reverb modes lack distinct decay times");previous=decay;
        const double tail=energy(r,48000,.1,5),last=energy(r,48000,5,6);check(tail>1.e-9 && last<tail*1.e-7,"Tail missing or does not decay within reported host tail");
        double stereo=0;for(size_t i=1;i<r.l.size();++i){check(std::isfinite(r.l[i])&&std::abs(r.l[i])<1,"Unstable impulse response");stereo+=std::pow(r.l[i]-r.r[i],2);}check(stereo>1.e-8,"Reverb does not generate stereo space");
        std::cout<<"Mode "<<type<<": late-tail -30 dB time "<<decay<<" s, final-second energy ratio "<<last/tail<<"\n";
        for(double rate:{22050.,44100.,96000.,192000.}){auto atRate=impulse(type,rate,10);const double d=decayTime(atRate,rate);check(std::abs(d-decay)<.12,"Reverb decay changes excessively with sample rate");}
    }
    // Wet/dry curve measured from rendered impulses, excluding the direct sample.
    double last=0,atFive=0;
    for(float amount:{0.f,1.f,2.f,4.f,5.f,10.f}){auto r=impulse(1,48000,amount);check(r.l[0]==.2f && r.r[0]==.2f,"Reverb changed the direct attack");const double wet=energy(r,48000,1./48000,6);if(amount==0)check(wet==0,"Zero amount leaks reverb");else check(wet>last,"Amount is not monotonic");if(amount==5)atFive=wet;if(amount==10)check(wet<atFive*7,"Maximum amount overwhelms sweet spot");last=wet;std::cout<<"Amount "<<amount<<": wet impulse energy "<<wet<<"\n";}
    Reverb verb;verb.prepare(48000);juce::ScopedNoDenormals noDenormals;
    tracking=true;double zeroError=0;for(int i=0;i<48000;++i){const float l=.2f*std::sin(i*.1f),r=.1f*std::cos(i*.2f);const auto y=verb.tick(l,r,0);zeroError+=std::abs(y[0]-l)+std::abs(y[1]-r);}tracking=false;check(zeroError==0,"Amount zero changes audio");
    verb.reset();tracking=true;bool silent=true;for(int i=0;i<48000;++i){auto y=verb.tick(0,0,10);silent=silent&&y[0]==0&&y[1]==0;}tracking=false;check(silent,"Reset retains a stale reverb tail");
    float prev=0,maxStep=0,peak=0;tracking=true;for(int i=0;i<480000;++i){if(i%997==0)verb.setType((i/997)%3);const auto y=verb.tick(.2f*std::sin(i*.057f),.17f*std::cos(i*.035f),10);peak=std::max(peak,std::abs(y[0]));maxStep=std::max(maxStep,std::abs(y[0]-prev));prev=y[0];}tracking=false;check(std::isfinite(peak)&&peak<.7f&&maxStep<.08f,"Mode automation creates instability or a click");
    auto a=renderEngine(64,2),b=renderEngine(257,2),mono=renderEngine(64,1),dry=renderEngine(64,2,false);double error=0,monoError=0;
    for(size_t i=0;i<a.l.size();++i){error=std::max(error,double(std::abs(a.l[i]-b.l[i])));monoError=std::max(monoError,std::abs(double(mono.l[i])-(a.l[i]+a.r[i])*.5));}
    check(error<1.e-6,"Reverb depends on host block size");check(monoError<1.e-6,"Mono reverb differs from stereo fold-down");check(energy(a,48000,.6,1)>energy(dry,48000,.6,1)+1.e-7,"Reverb is not connected in the amplifier engine");check(allocations==0,"Reverb allocates C++ memory on audio thread");
    std::cout<<"PASS: 3 decays, 5 rates, stereo field, restrained amount curve, exact dry at zero, reset, mode automation, mono fold-down, engine tail, block invariance and no audio C++ allocations.\n";
}catch(const std::exception& e){tracking=false;std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
