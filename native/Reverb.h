#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace monolith {
// Original FDN design: orthogonal scattering, lossy walls and input diffusion.
// Theory references and voicing measurements: docs/REVERB.md.
class Reverb {
    struct Delay {
        std::vector<float> samples;
        size_t position=0;
        void prepare(int n) {samples.assign(static_cast<size_t>(std::max(1,n)),0);position=0;}
        void reset() {std::fill(samples.begin(),samples.end(),0);position=0;}
        float read() const noexcept {return samples[position];}
        void write(float x) noexcept {samples[position]=x;if(++position==samples.size())position=0;}
        float tick(float x) noexcept {const float y=read();write(x);return y;}
        float allpass(float x,float g) noexcept {const float y=read()-g*x;write(x+g*y);return y;}
    };
    struct Tank {
        std::array<Delay,8> lines,diffusers;
        std::array<Delay,2> pre;
        std::array<float,8> loss{},injection{},damped{},bass{};
        std::array<float,2> inputLow{},inputHigh{};
        float damping=0,bassC=0,inputC=0,early=0;
        void prepare(double sr,int type) {
            constexpr double lengths[]={23.3,29.9,37.1,43.7,53.3,61.7,71.9,83.9};
            constexpr double scale[]={.68,.88,1.37},decay[]={.65,1.45,2.8},cutoff[]={4600,6200,3900},predelay[]={.009,.017,.029};
            damping=float(std::exp(-6.283185307*cutoff[type]/sr));bassC=float(std::exp(-6.283185307*180/sr));inputC=float(std::exp(-6.283185307*140/sr));early=type==0?.32f:type==1?.12f:.19f;
            const auto prime=[](int n){for(;;++n){bool ok=true;for(int d=2;d*d<=n;++d)if(n%d==0){ok=false;break;}if(ok)return n;}};
            for(size_t i=0;i<8;++i){const int n=prime(int(sr*.001*lengths[i]*scale[type]));lines[i].prepare(n);loss[i]=float(std::pow(10.,-3.*n/(sr*decay[type])));injection[i]=std::sqrt(1-loss[i]*loss[i]);diffusers[i].prepare(prime(int(sr*.001*(3.1+double(i)*1.71)*(type==1?.7:1.))));}
            for(size_t c=0;c<2;++c)pre[c].prepare(int(sr*predelay[type]));reset();
        }
        void reset(){for(auto& d:lines)d.reset();for(auto& d:diffusers)d.reset();for(auto& d:pre)d.reset();damped={};bass={};inputLow={};inputHigh={};}
        std::array<float,2> tick(float left,float right) noexcept {
            std::array<float,2> input{left,right},earlySignal{};
            for(size_t c=0;c<2;++c){inputLow[c]=inputC*inputLow[c]+(1-inputC)*input[c];input[c]-=inputLow[c];inputHigh[c]=damping*inputHigh[c]+(1-damping)*input[c];input[c]=pre[c].tick(inputHigh[c]);earlySignal[c]=input[c];for(size_t j=0;j<4;++j)input[c]=diffusers[c*4+j].allpass(input[c],.64f);}
            std::array<float,8> v{};float l=0,r=0;
            constexpr float leftSigns[]={1,1,-1,-1,1,1,-1,-1},rightSigns[]={1,-1,1,-1,1,-1,1,-1};
            for(size_t i=0;i<8;++i){const float x=lines[i].read();l+=x*leftSigns[i];r+=x*rightSigns[i];damped[i]=damping*damped[i]+(1-damping)*x;bass[i]=bassC*bass[i]+(1-bassC)*damped[i];v[i]=(damped[i]-.16f*bass[i])*loss[i];}
            // Normalised 8x8 Hadamard: energy-preserving before per-line loss.
            for(size_t stride=1;stride<8;stride*=2)for(size_t base=0;base<8;base+=2*stride)for(size_t j=0;j<stride;++j){const float a=v[base+j],b=v[base+j+stride];v[base+j]=a+b;v[base+j+stride]=a-b;}
            for(size_t i=0;i<8;++i){const float feed=(i%2==0?input[0]:input[1])*(i<4?.5f:-.5f);lines[i].write(v[i]*.353553391f+feed*injection[i]);}
            return {l*.88f+earlySignal[0]*early,r*.88f+earlySignal[1]*early};
        }
    };
    std::array<Tank,3> tanks;
    std::array<float,3> mix{1,0,0};
    std::array<bool,3> resting{false,true,true}; // faded out and cleared: skipped until selected
    float modeC=0,attack=0,release=0,envelope=0;
    int selected=0;
public:
    void prepare(double rate){for(int i=0;i<3;++i)tanks[static_cast<size_t>(i)].prepare(rate,i);modeC=float(std::exp(-1/(rate*.025)));attack=float(std::exp(-1/(rate*.005)));release=float(std::exp(-1/(rate*.16)));reset();}
    void reset(){for(auto& t:tanks)t.reset();envelope=0;mix={0,0,0};mix[static_cast<size_t>(selected)]=1;for(size_t i=0;i<3;++i)resting[i]=int(i)!=selected;}
    void setType(int type) noexcept {selected=std::clamp(type,0,2);}
    static float send(float amount) noexcept {const float a=std::isfinite(amount)?std::clamp(amount,0.f,10.f):0.f;if(a<=5)return 1.5f*(.004f*a+.0032f*a*a);const float t=a-5;return 1.5f*(.1f+.019f*t+.0022f*t*t);}
    std::array<float,2> tick(float left,float right,float amount) noexcept {
        const float magnitude=std::max(std::abs(left),std::abs(right));const float c=magnitude>envelope?attack:release;envelope=c*envelope+(1-c)*magnitude;
        // Bounded ducking (at most 4.4 dB): tails recover between phrases.
        const float duck=1-.4f*envelope/(envelope+.12f),gain=send(amount)*duck;
        std::array<float,2> wet{};
        for(size_t i=0;i<3;++i){
            const bool on=selected==int(i);
            mix[i]=modeC*mix[i]+(1-modeC)*(on?1.f:0.f);
            // A tank faded below -100 dB stops and empties; it fades in from
            // silence when its type is chosen again.
            if(!on&&mix[i]<1e-5f){if(!resting[i]){tanks[i].reset();resting[i]=true;}mix[i]=0;continue;}
            resting[i]=false;
            const auto y=tanks[i].tick(left,right);for(size_t ch=0;ch<2;++ch)wet[ch]+=mix[i]*y[ch];
        }
        return {left+gain*wet[0],right+gain*wet[1]};
    }
};
}
