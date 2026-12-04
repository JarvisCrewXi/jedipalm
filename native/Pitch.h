#pragma once
#include <juce_dsp/juce_dsp.h>

namespace monolith {
// Original phase-locked spectral transposer. A long analysis window separates
// low guitar chord notes; a shorter synthesis window reduces playing delay.
// All storage and FFT plans are prepared outside the audio callback.
class Pitch {
    using Complex = std::complex<float>;
    using Floats = std::vector<float>;
    static constexpr float tau=juce::MathConstants<float>::twoPi;
public:
    void prepare(double rate) {
        int order=10;while((1<<order)<rate*.08)++order;
        n=1<<order;m=n/4;hop=n/32;bins=n/2+1;
        fft=std::make_unique<juce::dsp::FFT>(order);
        window.resize(n);synthesis.resize(m);energy.resize(bins);rotation.resize(bins);nextRotation.resize(bins);
        peaks.reserve(bins);time.resize(n);spectrumOut.resize(n);
        for(auto& c:channel){c.input.resize(n);c.output.resize(n);c.spectrum.resize(n);c.previousSpectrum.resize(bins);}
        for(int i=0;i<n;++i)window[i]=.5f-.5f*std::cos(tau*i/n);
        for(int i=0;i<m;++i){float norm=0;for(int k=i%hop;k<m;k+=hop)norm+=window[(n-m)/2+k]*(.5f-.5f*std::cos(tau*k/m));synthesis[i]=(.5f-.5f*std::cos(tau*i/m))/norm;}
        ratioSmoothing=std::exp(-double(hop)/(rate*.02));
        neutralMix.reset(rate,.025);
        reset();
    }
    int latency() const noexcept {return (n+m)/2;}
    // The analysis window, and how long after a reset the output is whole
    // (every overlapping synthesis frame has landed).
    int windowSize() const noexcept {return n;}
    int warmup() const noexcept {return m;}
    // After reset: fill the analysis window with the input just before it
    // (history(c, j) is channel c, j samples ago), so the first frames hear the
    // note already ringing instead of fading in from silence.
    template<class History> void prime(int count,History&& history) noexcept {
        count=std::min(count,n-1);
        for(int c=0;c<2;++c)for(int j=1;j<=count;++j)channel[c].input[(position+n-j)%n]=history(c,j);
    }
    void reset(float semitones=0) noexcept {
        position=counter=0;firstFrame=true;previousEnergy=0;semitones=juce::jlimit(-12.f,12.f,std::isfinite(semitones)?semitones:0.f);currentRatio=std::exp2(semitones/12.f);
        for(auto& c:channel){std::fill(c.input.begin(),c.input.end(),0);std::fill(c.output.begin(),c.output.end(),0);std::fill(c.previousSpectrum.begin(),c.previousSpectrum.end(),Complex{});}
        std::fill(rotation.begin(),rotation.end(),0);
        neutralMix.setCurrentAndTargetValue(semitones==0?1.f:0.f);
    }
    void process(float* const* data,int count,float semitones) noexcept {
        targetRatio=std::exp2(juce::jlimit(-12.f,12.f,std::isfinite(semitones)?semitones:0.f)/12.f);
        neutralMix.setTargetValue(semitones==0?1.f:0.f);
        for(int i=0;i<count;++i){
            const float neutral=neutralMix.getNextValue();
            for(int c=0;c<2;++c){auto& ch=channel[c];ch.input[position]=data[c][i];const float dry=ch.input[(position+n-latency())%n];data[c][i]=ch.output[position]+neutral*(dry-ch.output[position]);ch.output[position]=0;}
            position=(position+1)%n;
            if(++counter==hop){counter=0;frame();}
        }
    }
private:
    void frame() noexcept {
        currentRatio=targetRatio+float(ratioSmoothing)*(currentRatio-targetRatio);
        if(std::abs(currentRatio-targetRatio)<1.e-6f)currentRatio=targetRatio;
        std::fill(energy.begin(),energy.end(),0);
        for(auto& c:channel){
            for(int i=0;i<n;++i)time[(i+n/2)%n]={c.input[(position+i)%n]*window[i],0};
            fft->perform(time.data(),c.spectrum.data(),false);
            for(int k=0;k<bins;++k)energy[k]+=std::norm(c.spectrum[k]);
        }
        float total=0;for(float e:energy)total+=e;
        // Coherent phase resets on strong new attacks, shared by both channels.
        const bool onset=firstFrame || (total>previousEnergy*4.f && total>1.e-5f);
        previousEnergy=total;firstFrame=false;
        peaks.clear();
        for(int k=1;k<bins-1;++k)if(energy[k]>energy[k-1]&&energy[k]>=energy[k+1]&&energy[k]>1.e-12f)peaks.push_back(k);
        if(peaks.empty())peaks.push_back(1);
        nextRotation=rotation;
        for(size_t p=0;p<peaks.size();++p){
            const int peak=peaks[p];const int reference=std::norm(channel[1].spectrum[peak])>std::norm(channel[0].spectrum[peak])?1:0;
            const auto& ref=channel[reference];const float omega=tau*peak/n;
            const float deviation=std::remainder(std::arg(ref.spectrum[peak])-std::arg(ref.previousSpectrum[peak])-omega*hop,tau);
            const float frequency=omega+deviation/hop;
            const float angle=onset?0.f:std::remainder(rotation[peak]+frequency*(currentRatio-1.f)*hop,tau);
            const int first=p==0?0:(peaks[p-1]+peak)/2+1;
            const int last=p+1==peaks.size()?bins-1:(peak+peaks[p+1])/2;
            for(int k=first;k<=last;++k)nextRotation[k]=angle;
        }
        for(auto& c:channel){
            std::fill(spectrumOut.begin(),spectrumOut.end(),Complex{});
            for(size_t p=0;p<peaks.size();++p){
                const int peak=peaks[p],reference=std::norm(channel[1].spectrum[peak])>std::norm(channel[0].spectrum[peak])?1:0;
                const auto& ref=channel[reference];const float omega=tau*peak/n;
                const float deviation=std::remainder(std::arg(ref.spectrum[peak])-std::arg(ref.previousSpectrum[peak])-omega*hop,tau);
                const float shift=(currentRatio-1.f)*(omega+deviation/hop)*n/tau;
                const Complex turn=std::polar(1.f,nextRotation[peak]);
                const int first=p==0?0:(peaks[p-1]+peak)/2+1,last=p+1==peaks.size()?bins-1:(peak+peaks[p+1])/2;
                for(int k=first;k<=last;++k){
                    const float mapped=k+shift;const int q=static_cast<int>(std::floor(mapped));const float fraction=mapped-q;
                    const Complex value=c.spectrum[k]*turn;
                    if(q>=0&&q<bins)spectrumOut[q]+=value*(1-fraction);
                    if(q+1>=0&&q+1<bins)spectrumOut[q+1]+=value*fraction;
                }
            }
            spectrumOut[0]={spectrumOut[0].real(),0};spectrumOut[bins-1]={spectrumOut[bins-1].real(),0};
            for(int k=1;k<bins-1;++k)spectrumOut[n-k]=std::conj(spectrumOut[k]);
            fft->perform(spectrumOut.data(),time.data(),true); // JUCE inverse includes 1/N.
            for(int i=0;i<m;++i)c.output[(position+i)%n]+=time[(i+n-m/2)%n].real()*synthesis[i];
        }
        // Update only after both channels use the same phase history.
        // Keep the frame, not its phases: only the peak bins ever need an angle.
        for(auto& c:channel)std::copy_n(c.spectrum.begin(),bins,c.previousSpectrum.begin());
        rotation.swap(nextRotation);
    }
    struct Channel {Floats input,output;std::vector<Complex> spectrum,previousSpectrum;};
    std::array<Channel,2> channel;
    std::unique_ptr<juce::dsp::FFT> fft;
    Floats window,synthesis,energy,rotation,nextRotation;
    std::vector<int> peaks;
    std::vector<Complex> time,spectrumOut;
    int n=0,m=0,hop=0,bins=0,position=0,counter=0;
    bool firstFrame=true;
    float currentRatio=1,targetRatio=1,previousEnergy=0;
    double ratioSmoothing=0;
    juce::SmoothedValue<float> neutralMix;
};
}
