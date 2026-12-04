#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
namespace monolith {
// Non-audio preview of the source impulse, not the guitar passing through it.
struct IRWaveform {
    std::array<float,256> low{},high{};
    float durationMs=0;
    int channels=0;
    bool operator==(const IRWaveform&) const = default;
    static IRWaveform from(const juce::AudioBuffer<float>& audio,double rate) {
        IRWaveform w;const int n=audio.getNumSamples();if(n==0||rate<=0)return w;
        w.channels=audio.getNumChannels();w.durationMs=float(n/rate*1000);
        float peak=0;
        for(int c=0;c<w.channels;++c)for(int i=0;i<n;++i)peak=juce::jmax(peak,std::abs(audio.getSample(c,i)));
        if(peak<=0)return w;
        // Logarithmic time expands the first milliseconds without discarding the tail.
        const double span=std::log1p(double(n));
        for(int b=0;b<256;++b){const int start=juce::jmin(n-1,int(std::expm1(span*b/256.))),end=juce::jmin(n,juce::jmax(start+1,b==255?n:int(std::expm1(span*(b+1)/256.))));
            for(int c=0;c<w.channels;++c)for(int i=start;i<end;++i){const float x=audio.getSample(c,i)/peak;w.low[size_t(b)]=juce::jmin(w.low[size_t(b)],x);w.high[size_t(b)]=juce::jmax(w.high[size_t(b)],x);}}
        return w;
    }
};
}
