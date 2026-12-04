#include "Engine.h"
#include <iostream>
#include <complex>
#include <stdexcept>
#include <cstdlib>
namespace {thread_local bool track=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void check(bool x,const char* message){if(!x)throw std::runtime_error(message);}
using namespace monolith;
struct Render {std::vector<float> l,r;int latency=0;Engine::VisualFrame scope;};
Render run(Settings s,double frequency=73.416,double amplitude=.1,int block=64,double rate=48000,int kind=0) {
    Engine e;e.prepare(rate,block);juce::AudioBuffer<float> audio(2,block);Render result;const int frames=static_cast<int>(rate*2);result.l.reserve(frames);result.r.reserve(frames);result.latency=e.latency();
    for(int at=0;at<frames;at+=block){int n=juce::jmin(block,frames-at);for(int i=0;i<n;++i){double t=(at+i)/rate;float x=static_cast<float>(amplitude*std::sin(2*juce::MathConstants<double>::pi*frequency*t));if(kind==1)x*=float(.1+.9*std::exp(-std::fmod(t,.19)*26));if(kind==3)x+=static_cast<float>(amplitude*(.6*std::sin(2*juce::MathConstants<double>::pi*frequency*1.5*t)+.4*std::sin(2*juce::MathConstants<double>::pi*frequency*2*t)));if(kind==2)x=(at+i==10000)?float(amplitude):0;for(int c=0;c<2;++c)audio.setSample(c,i,x);}
        juce::AudioBuffer<float> view(audio.getArrayOfWritePointers(),2,n);track=true;e.process(view,2,s);track=false;
        for(int i=0;i<n;++i){check(std::isfinite(audio.getSample(0,i))&&std::isfinite(audio.getSample(1,i)),"non-finite feature output");result.l.push_back(audio.getSample(0,i));result.r.push_back(audio.getSample(1,i));}
    }result.latency=e.latency();e.visualFrame(result.scope);return result;
}
double energy(const std::vector<float>& x){double sum=0;for(size_t i=x.size()/4;i<x.size();++i)sum+=x[i]*x[i];return sum;}
double difference(const std::vector<float>& a,const std::vector<float>& b){double sum=0;for(size_t i=a.size()/4;i<a.size();++i)sum+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(sum/juce::jmax(energy(a),1.e-12));}
double magnitude(const std::vector<float>& x,double frequency,double rate=48000){std::complex<double> sum=0;for(size_t i=x.size()/2;i<x.size();++i){const double angle=-2*juce::MathConstants<double>::pi*frequency*i/rate;sum+=double(x[i])*std::complex<double>(std::cos(angle),std::sin(angle));}return std::abs(sum)/(x.size()/2);}
int main(){try{
    Settings s;s.condition=false;s.value[Drive]=10;s.value[Impact]=0;s.value[Body]=0;
    auto flat=run(s);s.value[Impact]=100;auto impact=run(s);double punch=10*std::log10(energy(impact.l)/energy(flat.l));check(punch>2,"Impact does not add measurable low-end weight at Drive 10");
    s.value[Impact]=0;s.value[Body]=100;auto dirt=run(s);check(difference(flat.l,dirt.l)>.12,"Low Dirt remains inaudible at Drive 10");
    s.value[Focus]=70;auto focusLow=run(s);s.value[Focus]=350;auto focusHigh=run(s);check(difference(focusLow.l,focusHigh.l)>.12,"Focus does not change the affected low band");
    s.weight=false;auto weightOff=run(s);check(difference(flat.l,weightOff.l)<1.e-5,"Weight bypass is not neutral");
    s.value[Boost]=0;auto normal=run(s,330,.004);s.value[Boost]=18;auto boosted=run(s,330,.004);double ratioBefore=magnitude(normal.l,990)/magnitude(normal.l,330),ratioAfter=magnitude(boosted.l,990)/magnitude(boosted.l,330);check(ratioAfter>ratioBefore*1.4,"Boost adds no meaningful extra saturation");
    s.value[Boost]=0;auto noBite=run(s,330,.07);s.value[Bite]=100;auto bite=run(s,330,.07);check(difference(noBite.l,bite.l)>.03,"Bite exciter has no meaningful effect");
    s=Settings{};s.condition=s.weight=s.amp=s.cab=false;s.value[Output]=0;s.value[LowCut]=20;s.value[HighCut]=16000;
    auto narrow=run(s,440);s.value[Width]=100;auto wide=run(s,440);double monoError=0,sideEnergy=0;for(size_t i=12000;i<wide.l.size();++i){monoError=juce::jmax(monoError,std::abs((wide.l[i]+wide.r[i])*.5-double(narrow.l[i])));sideEnergy+=(wide.l[i]-wide.r[i])*(wide.l[i]-wide.r[i]);}check(monoError<1.e-6&&sideEnergy>1,"Width failed stereo effect or mono-sum preservation");
    s.value[Width]=0;auto airOpen=run(s,9000);s.value[AirCut]=4000;auto airClosed=run(s,9000);double airDrop=10*std::log10(energy(airClosed.l)/energy(airOpen.l));check(airDrop<-10,"Air Cut does not attenuate high frequencies");
    s=Settings{};s.value[Boost]=18;s.value[Bite]=100;s.value[Impact]=100;s.value[Body]=100;auto silence=run(s,440,0);check(energy(silence.l)<1.e-12,"Metal controls introduce noise on silence");
    auto animated=run(s,120,.1,64,48000,1);double scopeDifference=0;for(int i=0;i<256;++i)scopeDifference+=std::abs(animated.scope.a[i]-animated.scope.b[i]);check(scopeDifference>.001,"Cabinet scopes do not show distinct real audio");
    check(allocations==0,"C++ heap allocation in feature processing");
    std::cout<<"PASS: Impact +"<<punch<<" dB, Low Dirt and Focus audibility, Weight bypass, Boost H3/H1 "<<ratioBefore<<" -> "<<ratioAfter<<", Bite change "<<difference(noBite.l,bite.l)<<", stereo width mono error "<<monoError<<", Air Cut "<<airDrop<<" dB, silent high gain, independent cabinet scopes, and no audio C++ allocations.\n";
}catch(const std::exception& e){track=false;std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
