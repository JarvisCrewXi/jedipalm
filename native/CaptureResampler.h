#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace monolith {
// Original causal, stereo, windowed-sinc converter. A fixed phase table and
// bounded history make work independent of callback size, with no allocations.
// Input delay is explicit so two converters can report an integer host latency.
class CaptureResampler {
public:
    static constexpr int half=32, taps=64, phases=1024, history=256;
    void prepare(double inputRate,double outputRate,double delay=half) {
        ratio=inputRate/outputRate; delaySamples=delay;
        coefficients.resize(phases*taps);
        const double cutoff=.94*std::min(1.,outputRate/inputRate);
        constexpr double pi=3.14159265358979323846;
        for(int p=0;p<phases;++p) {
            const double fraction=double(p)/phases;double sum=0;
            for(int k=0;k<taps;++k) {
                const double d=k-(half-1)-fraction;
                const double window=.42+.5*std::cos(pi*d/half)+.08*std::cos(2*pi*d/half);
                const double sinc=std::abs(d)<1e-12?cutoff:std::sin(pi*cutoff*d)/(pi*d);
                coefficients[size_t(p*taps+k)]=float(sinc*window);sum+=sinc*window;
            }
            for(int k=0;k<taps;++k)coefficients[size_t(p*taps+k)]/=float(sum);
        }
        reset();
    }
    void reset() noexcept { ring={}; inputIndex=-1; outputIndex=0; }
    // For an already-drained, inaudible channel: retain fractional-rate phase
    // without evaluating a sinc convolution whose input is known to be zero.
    int advanceSilence(int samples) noexcept {
        int produced=0;
        for(int i=0;i<samples;++i){
            ++inputIndex;ring[0][size_t(inputIndex%history)]=ring[1][size_t(inputIndex%history)]=0;
            while(double(outputIndex)*ratio<=double(inputIndex)+1e-9){++outputIndex;++produced;}
        }
        return produced;
    }
    template<class Sink> void push(float left,float right,Sink&& sink) noexcept {
        ++inputIndex;ring[0][size_t(inputIndex%history)]=left;ring[1][size_t(inputIndex%history)]=right;
        while(double(outputIndex)*ratio<=double(inputIndex)+1e-9) {
            const double center=double(outputIndex)*ratio-delaySamples;
            const auto base=int64_t(std::floor(center));
            const int phase=std::min(phases-1,int((center-double(base))*phases));
            std::array<float,2> frame{};
            for(int k=0;k<taps;++k) {
                const auto at=base-(half-1)+k;
                if(at<0 || at>inputIndex || inputIndex-at>=history)continue;
                const auto coefficient=coefficients[size_t(phase*taps+k)];
                for(int c=0;c<2;++c)frame[size_t(c)]+=coefficient*ring[size_t(c)][size_t(at%history)];
            }
            sink(outputIndex++,frame);
        }
    }
private:
    double ratio=1,delaySamples=half;
    int64_t inputIndex=-1,outputIndex=0;
    std::array<std::array<float,history>,2> ring{};
    std::vector<float> coefficients;
};
}
