#include "Engine.h"
#include "ChannelCalibration.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace monolith {
namespace {
// Rows of the per-sample control buffer: eight mix values, both slots' cabinet
// weights (A's choices, then B's), then the post-cabinet controls.
constexpr int selectRow=8,widthRow=selectRow+2*cabChoices,airRow=widthRow+1,reverbRow=widthRow+2,offARow=widthRow+3,offBRow=widthRow+4,controlRows=widthRow+5;

// Designed cabinets: a target magnitude in dB against frequency in Hz, shaped
// from broad, well-known speaker, cabinet and microphone behaviour (authored,
// not measured), then made minimum phase at the host rate.
double knee(double octaves,double width){return octaves>0?octaves+width*std::log1p(std::exp(-octaves/width)):width*std::log1p(std::exp(octaves/width));} // smooth max(0,x)
double bump(double hz,double centre,double db,double octaves){const double x=std::log2(hz/centre)/octaves;return db*std::exp(-.5*x*x);}
struct Lcg {std::uint32_t x;double next(){x=x*1664525u+1013904223u;return x/4294967296.0;}};
// Narrow, alternating peaks and notches from a fixed seed: cone break-up.
double breakup(double hz,std::uint32_t seed,double lo,double hi,int count,double dbLo,double dbHi,double widthLo,double widthHi){
    Lcg random{seed};double sum=0;const double span=std::log2(hi/lo);
    for(int i=0;i<count;++i){
        const double centre=lo*std::exp2(span*(i+.2+.6*random.next())/count);
        const double db=(dbLo+(dbHi-dbLo)*random.next())*(i%2==0?1:-1);
        const double width=widthLo+(widthHi-widthLo)*random.next();
        sum+=bump(hz,centre,db,width);
    }
    return sum;
}
// Closed-back 4x12, modern British-style 75 W speakers, close dynamic mic at the
// cap edge: a tight resonance with a sealed-box fall below it, scooped low mids,
// a dip under an aggressive presence peak, break-up ripple, and a steep top
// (48 dB/oct from 5.8 kHz) that takes the fizz out of high gain.
double granite(double hz){
    return -15*knee(std::log2(78/hz),.22)+bump(hz,105,6,.3)+bump(hz,430,-2.5,.42)+bump(hz,780,1,.35)
        +bump(hz,1400,-4.5,.22)+bump(hz,2500,6.5,.3)+breakup(hz,0x6a17,3000,6200,8,1.5,3.5,.03,.06)-48*knee(std::log2(hz/5800),.12);
}
// Open-back 2x12, vintage-style speakers, a mic blend leaning on the ribbon: no
// low bump (the open back cancels it), fuller low mids, a rounded mid hump,
// softer presence and a smooth top falling gently from 4.5 kHz.
double cedar(double hz){
    return -9*knee(std::log2(105/hz),.45)-9*knee(std::log2(55/hz),.3)+bump(hz,260,3,.6)+bump(hz,1350,3,.45)
        +bump(hz,2900,1.5,.3)+breakup(hz,0x0c3d,2400,5000,5,.6,1.4,.05,.09)-18*knee(std::log2(hz/4500),.4);
}
struct Reflection {double seconds,gain,highpass,lowpass;};
// Cedar's room: the floor and the wall behind the open back (inverted, like the
// cone's rear wave), then a short, darkening ambience gone by 26 ms. Every path
// is band-limited, so the low end stays the cabinet's own.
std::vector<Reflection> cedarRoom(){
    std::vector<Reflection> paths{{.00115,.15,220,4500},{.00205,-.06,150,1400},{.0029,.11,220,3500}};
    Lcg random{0x51ed};
    for(double t=.0035;t<.026;t+=.0004+.0011*random.next())
        paths.push_back({t,.1*std::exp(-(t-.0035)/.0065)*(random.next()<.5?1:-1),300,3000*std::exp(-(t-.0035)/.02)+600});
    return paths;
}
juce::AudioBuffer<float> designedCab(double (*curve)(double),const std::vector<Reflection>& room,double trimDb,double sr){
    // About 0.3 s of transform: the cepstrum cannot wrap and lows resolve finely.
    const int order=int(std::ceil(std::log2(sr*.3))),n=1<<order,half=n/2;
    juce::dsp::FFT fft(order);std::vector<std::complex<float>> a(static_cast<size_t>(n)),b(static_cast<size_t>(n));
    // Level from the curve on a fixed grid, not the rate's bins.
    double peak=-1e9;for(int i=0;i<=480;++i)peak=std::max(peak,curve(20*std::exp2(i/48.)));
    // Real cepstrum of the log magnitude (floored at -90 dB), folded onto
    // positive time, is the log of the minimum-phase spectrum.
    for(int k=0;k<=half;++k){const float logMagnitude=float(.5*std::log(std::pow(10.,(curve(std::max(1.,k*sr/n))-peak)/10)+1e-9));
        a[size_t(k)]={logMagnitude,0};if(k>0&&k<half)a[size_t(n-k)]={logMagnitude,0};}
    fft.perform(a.data(),b.data(),true);
    for(int i=0;i<n;++i)b[size_t(i)]={i==0||i==half?b[size_t(i)].real():i<half?2*b[size_t(i)].real():0.f,0.f};
    fft.perform(b.data(),a.data(),false);
    // Reflections are exact fractional delays here, so every rate hears the same room.
    std::vector<std::complex<double>> paths(static_cast<size_t>(half+1));
    for(const auto& r:room){
        const std::complex<double> step=std::polar(1.,-2*juce::MathConstants<double>::pi*r.seconds*sr/n);std::complex<double> turn=1;
        for(int k=0;k<=half;++k,turn*=step){const double hz=k*sr/n;const std::complex<double> high(0,hz/r.highpass);
            paths[size_t(k)]+=r.gain*turn*high/((1.+high)*std::complex<double>(1,hz/r.lowpass));}
    }
    for(int k=0;k<=half;++k){const auto h=std::exp(std::complex<double>(a[size_t(k)].real(),a[size_t(k)].imag()))*(1.+paths[size_t(k)]);
        b[size_t(k)]=std::complex<float>(h);if(k>0&&k<half)b[size_t(n-k)]=std::conj(b[size_t(k)]);}
    fft.perform(b.data(),a.data(),true);
    // 60 ms with the last 35% faded: both responses are below -60 dB by then.
    const int length=juce::roundToInt(sr*.06),fade=juce::roundToInt(length*.35);
    const double gain=.95*std::pow(10.,trimDb/20);
    juce::AudioBuffer<float> ir(1,length);
    for(int i=0;i<length;++i){const int f=i-(length-fade);
        ir.setSample(0,i,float(a[size_t(i)].real()*(f<0?1.:.5+.5*std::cos(juce::MathConstants<double>::pi*f/fade))*gain));}
    return ir;
}
}
void Biquad::set(Type type,double sr,double hz,double q,double db) {
    hz=juce::jlimit(5.0,sr*0.45,hz);
    if(coefficientsValid && cachedType==type && cachedRate==sr && cachedHz==hz && cachedQ==q && cachedDb==db)return;
    coefficientsValid=true;cachedType=type;cachedRate=sr;cachedHz=hz;cachedQ=q;cachedDb=db;
    const double w=2.0*juce::MathConstants<double>::pi*hz/sr, c=std::cos(w), s=std::sin(w);
    const double alpha=s/(2*q), A=std::pow(10.0,db/40.0);
    double a0;
    if(type==HP) { b0=(1+c)/2;b1=-(1+c);b2=b0;a0=1+alpha;a1=-2*c;a2=1-alpha; }
    else if(type==LP) { b0=(1-c)/2;b1=1-c;b2=b0;a0=1+alpha;a1=-2*c;a2=1-alpha; }
    else { b0=1+alpha*A;b1=-2*c;b2=1-alpha*A;a0=1+alpha/A;a1=-2*c;a2=1-alpha/A; }
    b0/=a0;b1/=a0;b2/=a0;a1/=a0;a2/=a0;
}
float Biquad::tick(float x) noexcept {
    const double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;
    return static_cast<float>(y);
}
juce::AudioBuffer<float> Engine::syntheticCab(int index,double sr) {
    index=juce::jlimit(0,factoryCabs-1,index);
    // Trimmed to play as loud as Obelisk on real riffs (both within 1.5 dB on
    // high gain, clean and crunch): a shared spectral peak says little about
    // loudness once the shapes differ this much.
    if(index==3)return designedCab(granite,{},1.0,sr);
    if(index==4)return designedCab(cedar,cedarRoom(),-1.8,sr);
    const int length=static_cast<int>(sr*0.04);
    juce::AudioBuffer<float> ir(1,length);ir.clear();
    Biquad hp,lp1,lp2,notch,resonance;
    hp.set(Biquad::HP,sr,75+index*12,0.7);
    lp1.set(Biquad::LP,sr,5500-index*850,0.65);
    lp2.set(Biquad::LP,sr,7500-index*700,0.7);
    notch.set(Biquad::Peak,sr,1500+index*380,1.2,-5-index);
    resonance.set(Biquad::Peak,sr,115+index*25,1.1,4);
    for(int i=0;i<length;++i) {
        float x=i==0 ? 1.0f : 0.0f;
        // Authored early reflections; not measured cabinet or microphone data.
        if(i==static_cast<int>(sr*(0.00031+index*0.00007))) x-=0.18f;
        if(i==static_cast<int>(sr*(0.00083+index*0.00011))) x+=0.1f;
        ir.setSample(0,i,lp2.tick(lp1.tick(notch.tick(resonance.tick(hp.tick(x))))));
    }
    // Bound maximum spectral gain consistently across the synthetic responses.
    juce::dsp::FFT fft(13);std::vector<float> spectrum(16384,0);
    std::copy_n(ir.getReadPointer(0),juce::jmin(length,8192),spectrum.begin());
    fft.performFrequencyOnlyForwardTransform(spectrum.data());
    float peak=0;for(int i=0;i<4097;++i)peak=juce::jmax(peak,spectrum[static_cast<size_t>(i)]);
    ir.applyGain(0.95f/juce::jmax(peak,0.001f));return ir;
}
void Engine::prepare(double sr,int block) {
    rate=sr;maximum=juce::jmax(1,block);
    oversampling=std::make_unique<juce::dsp::Oversampling<float>>(2,2,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);
    oversampling->initProcessing(static_cast<size_t>(maximum));
    captureAvailable.store(capture.prepare(rate,maximum));
    cleanAvailable.store(cleanCapture.prepare(rate,maximum,2));
    mildAvailable.store(mildCapture.prepare(rate,maximum,3));
    // Wet paths and hidden captures drain on silence before sleeping. The drain
    // must outlast the longest capture history (132 ms for the A2 captures).
    drainSamples=std::max({int(std::ceil(rate*.12)),capture.historySamples(),cleanCapture.historySamples(),mildCapture.historySamples()});
    cleanAudio.setSize(2,maximum);mildAudio.setSize(2,maximum);
    for(auto& weight:channelWeights)weight.reset(rate,.04);
    captureAudio.setSize(2,maximum);captureControls.setSize(Count+3,maximum);
    for(size_t c=0;c<channelTrimGain.size();++c)channelTrimGain[c]=juce::Decibels::decibelsToGain(channelOutputTrimDb[c]);
    for(auto& line:channelDelay)line.assign(size_t(capture.latency()+1),0);
    latencySamples=capture.latency()+static_cast<int>(std::round(oversampling->getLatencyInSamples()));
    work.setSize(2,maximum);dry.setSize(2,maximum);controls.setSize(controlRows,maximum);reverb.prepare(rate);
    pitch.prepare(rate);fastPitch.prepare(rate);sampleRateNow=rate;pitched.setSize(2,maximum);pitchMix.reset(rate,.025);
    widthDelay.assign(static_cast<size_t>(juce::jmax(1,juce::roundToInt(rate*.009))),0);
    widthHP.set(Biquad::HP,rate,300,.707);widthLP.set(Biquad::LP,rate,6500,.707);
    for(auto* off:{&cabOffA,&cabOffB}){off->reset(rate,.04);off->setCurrentAndTargetValue(0);}
    for(int i=0;i<2*cabChoices;++i) {cabSelection[size_t(i)].reset(rate,0.04);cabSelection[size_t(i)].setCurrentAndTargetValue(i==0 || i==cabChoices+1?1.f:0.f);}
    for(int i=0;i<2;++i) {customBuffer[i].setSize(2,maximum);customCabinets[i].prepare(rate,maximum);}
    for(int i=0;i<factoryCabs;++i) {
        cabBuffer[i].setSize(2,maximum);
        cabinets[i].loadImpulseResponse(syntheticCab(i,rate),rate,juce::dsp::Convolution::Stereo::no,juce::dsp::Convolution::Trim::no,juce::dsp::Convolution::Normalise::no);
        cabinets[i].prepare({rate,static_cast<juce::uint32>(maximum),2});
    }
    for(int i=0;i<Count;++i) {smooth[i].reset(rate*4,0.025);smooth[i].setCurrentAndTargetValue(parameters[i].initial);}
    for(auto* v:{&conditionMix,&weightMix,&ampMix,&cabMix,&enabledMix,&polarityA,&polarityB,&voiceMix}) {v->reset(rate*4,0.02);v->setCurrentAndTargetValue(1);}
    voiceMix.setCurrentAndTargetValue(0);
    // Long enough to hold a whole analysis window too: an engage primes the
    // transposers from it.
    transposedDelay=latencySamples+pitch.latency();
    for(auto& line:bypassDelay) line.assign(static_cast<size_t>(std::max(transposedDelay,pitch.windowSize())+1),0);
    reset();
}
void Engine::reset() {
    wetSleeping=false;bypassDrain=0;captureDrain={};
    capture.reset();cleanCapture.reset();mildCapture.reset();firstChannelBlock=true;channelDelayPosition=0;
    for(auto& line:channelDelay)std::fill(line.begin(),line.end(),0);
    channel={};coefficientCounter=0;bypassPosition=0;lastInputPeak=lastOutputPeak=lastAmpPeak=0;
    pitch.reset();fastPitch.reset();pitchModeNow=-1;pitchMix.setCurrentAndTargetValue(0);pitchWasOn=false;firstPitchBlock=true;pitchWarm=0;pitchWanted=false;
    reverb.reset();widthPosition=0;widthHP.reset();widthLP.reset();std::fill(widthDelay.begin(),widthDelay.end(),0);
    scopePosition.store(0);scopeCounter=0;for(auto& x:scopeA)x.store(0);for(auto& x:scopeB)x.store(0);
    if(oversampling)oversampling->reset();
    for(auto& cab:cabinets)cab.reset();
    for(auto& cab:customCabinets)cab.reset();
    legacyResting=reverbResting=true;cabResting.fill(true);customResting.fill(true);
    for(auto& line:bypassDelay)std::fill(line.begin(),line.end(),0);
}
void Engine::process(juce::AudioBuffer<float>& buffer,int inputs,const Settings& settings) noexcept {
    juce::ScopedNoDenormals noDenormals;
    reverb.setType(settings.reverbType);
    const int requested=juce::jlimit(0,3,settings.ampChannel);
    const int selected=captureReady(requested)?requested:0;
    for(int c=0;c<4;++c){if(firstChannelBlock)channelWeights[c].setCurrentAndTargetValue(c==selected?1.f:0.f);channelWeights[c].setTargetValue(c==selected?1.f:0.f);}
    firstChannelBlock=false;
    const int pitchMode=settings.pitchMode==1?1:0;
    // A mode change while transposing first fades the old mode out to the dry
    // signal; a fresh engine never starts under a full mix (it was a dropout).
    const bool modeFading=pitchModeNow>=0&&pitchMode!=pitchModeNow&&settings.pitchOn&&pitchWasOn&&pitchMix.getCurrentValue()>0;
    if(!modeFading&&((settings.pitchOn&&!pitchWasOn)||pitchMode!=pitchModeNow)){
        const float semitones=std::isfinite(settings.value[Transpose])?settings.value[Transpose]:0.f;
        const auto history=[this](int c,int j){const auto& line=bypassDelay[size_t(c)];const int size=int(line.size());return line[size_t((bypassPosition-j+2*size)%size)];};
        const int available=int(bypassDelay[0].size())-1;
        pitch.reset(semitones);pitch.prime(available,history);
        fastPitch.reset();fastPitch.snapTo(semitones);fastPitch.prime(available,history);
        // HI-RES is whole only once its overlapping frames have landed: a
        // fresh engage holds its crossfade until then (21 ms at 48 kHz).
        pitchWarm=pitchMode==1&&!firstPitchBlock&&pitchMix.getCurrentValue()==0?pitch.warmup():0;
        pitchModeNow=pitchMode;
    }
    pitchWanted=settings.pitchOn&&!modeFading;
    if(firstPitchBlock){pitchMix.setCurrentAndTargetValue(settings.pitchOn?1.f:0.f);firstPitchBlock=false;}
    pitchMix.setTargetValue(pitchWanted&&pitchWarm==0?1.f:0.f);pitchWasOn=settings.pitchOn;
    lastInputPeak=lastOutputPeak=lastAmpPeak=0;
    for(int i=0;i<Count;++i) smooth[i].setTargetValue(juce::jlimit(parameters[i].lo,parameters[i].hi,std::isfinite(settings.value[i])?settings.value[i]:parameters[i].initial));
    conditionMix.setTargetValue(settings.condition?1.f:0.f);weightMix.setTargetValue(settings.weight?1.f:0.f);
    ampMix.setTargetValue(settings.amp?1.f:0.f);cabMix.setTargetValue(settings.cab?1.f:0.f);
    enabledMix.setTargetValue(settings.enabled?1.f:0.f);polarityA.setTargetValue(settings.phaseA?-1.f:1.f);polarityB.setTargetValue(settings.phaseB?-1.f:1.f);voiceMix.setTargetValue(settings.voice?1.f:0.f);
    cabOffA.setTargetValue(settings.cabOffA?1.f:0.f);cabOffB.setTargetValue(settings.cabOffB?1.f:0.f);
    for(int i=0;i<cabChoices;++i) {cabSelection[size_t(i)].setTargetValue(!settings.cabOffA&&settings.cabA==i?1.f:0.f);cabSelection[size_t(i+cabChoices)].setTargetValue(!settings.cabOffB&&settings.cabB==i?1.f:0.f);}
    for(int offset=0;offset<buffer.getNumSamples();offset+=maximum)
        processChunk(buffer,offset,juce::jmin(maximum,buffer.getNumSamples()-offset),inputs,settings);
}
void Engine::processChunk(juce::AudioBuffer<float>& buffer,int offset,int count,int inputs,const Settings& settings) noexcept {
    const int outputs=juce::jmin(2,buffer.getNumChannels());
    for(int i=0;i<count;++i)for(int c=0;c<2;++c) {
        float x=buffer.getSample(juce::jlimit(0,buffer.getNumChannels()-1,juce::jmin(c,inputs-1)),offset+i);
        if(!std::isfinite(x))x=0;
        x=juce::jlimit(-8.f,8.f,x);lastInputPeak=juce::jmax(lastInputPeak,std::abs(x));work.setSample(c,i,x);
    }
    const bool fullyBypassed=idleOptimization&&!settings.enabled&&!enabledMix.isSmoothing()&&enabledMix.getCurrentValue()==0;
    if(!fullyBypassed){bypassDrain=drainSamples;wetSleeping=false;}
    const bool sleepWet=fullyBypassed&&bypassDrain==0;
    const bool processPitch=!fullyBypassed&&(settings.pitchOn||pitchMix.isSmoothing());
    const bool fast=pitchModeNow==0;
    if(!processPitch)fastDelay.store(0,std::memory_order_relaxed);
    if(processPitch){for(int c=0;c<2;++c)pitched.copyFrom(c,0,work,c,0,count);const float shift=juce::jlimit(-12.f,12.f,std::isfinite(settings.value[Transpose])?settings.value[Transpose]:0.f);
        if(fast){fastPitch.process(pitched.getArrayOfWritePointers(),count,shift);fastDelay.store(fastPitch.delayMilliseconds()*fastPitch.wetness(),std::memory_order_relaxed);}else pitch.process(pitched.getArrayOfWritePointers(),count,shift);}
    for(int i=0;i<count;++i) {
        if(pitchWarm>0&&--pitchWarm==0&&pitchWanted)pitchMix.setTargetValue(1);
        const float mix=pitchMix.getNextValue();
        for(int c=0;c<2;++c) {
            const float x=work.getSample(c,i);auto& delay=bypassDelay[c];const int size=static_cast<int>(delay.size());delay[static_cast<size_t>(bypassPosition)]=x;
            const float normal=delay[static_cast<size_t>((bypassPosition+size-latencySamples)%size)];
            const float transposed=fast?normal:delay[static_cast<size_t>((bypassPosition+size-transposedDelay)%size)];
            dry.setSample(c,i,normal+mix*(transposed-normal));
            if(processPitch)work.setSample(c,i,x+mix*(pitched.getSample(c,i)-x));
        }
        bypassPosition=(bypassPosition+1)%static_cast<int>(bypassDelay[0].size());
    }
    if(sleepWet){
        if(!wetSleeping){
            // Wet tails must not reappear after a long bypass. All storage was
            // allocated in prepare; leave the continuous dry-delay line alone.
            channel={};coefficientCounter=0;oversampling->reset();
            for(auto& cab:cabinets)cab.reset();for(auto& cab:customCabinets)cab.reset();
            reverb.reset();widthHP.reset();widthLP.reset();std::fill(widthDelay.begin(),widthDelay.end(),0);widthPosition=0;
            for(auto& line:channelDelay)std::fill(line.begin(),line.end(),0);channelDelayPosition=0;
            capture.clearSignalHistory();cleanCapture.clearSignalHistory();mildCapture.clearSignalHistory();captureDrain={};
            pitch.reset();fastPitch.reset();pitchModeNow=-1;wetSleeping=true;
            legacyResting=reverbResting=true;cabResting.fill(true);customResting.fill(true);
        }
        for(auto& v:smooth)v.skip(count*4);
        for(auto* v:{&conditionMix,&weightMix,&ampMix,&cabMix,&enabledMix,&polarityA,&polarityB,&voiceMix})v->skip(count*4);
        for(auto& v:cabSelection)v.skip(count);cabOffA.skip(count);cabOffB.skip(count);
        for(auto& v:channelWeights)v.skip(count);
        capture.advanceSilence(count);cleanCapture.advanceSilence(count);mildCapture.advanceSilence(count);
        for(int c=0;c<outputs;++c){buffer.copyFrom(c,offset,dry,c,0,count);lastOutputPeak=juce::jmax(lastOutputPeak,dry.getMagnitude(c,0,count));}
        return;
    }
    if(fullyBypassed){work.clear(0,count);bypassDrain=juce::jmax(0,bypassDrain-count);}
    std::array<CapturedChannel*,3> models{&capture,&cleanCapture,&mildCapture};
    std::array<juce::AudioBuffer<float>*,3> modelAudio{&captureAudio,&cleanAudio,&mildAudio};
    std::array<bool,3> audible{};
    for(int k=0;k<3;++k){
        const auto& weight=channelWeights[size_t(k+1)];
        audible[size_t(k)]=!idleOptimization||(!fullyBypassed&&(weight.getCurrentValue()!=0||weight.getTargetValue()!=0));
        if(audible[size_t(k)]){captureDrain[size_t(k)]=drainSamples;for(int c=0;c<2;++c)modelAudio[size_t(k)]->copyFrom(c,0,work,c,0,count);}
        else modelAudio[size_t(k)]->clear(0,count);
    }
    auto block=juce::dsp::AudioBlock<float>(work).getSubBlock(0,static_cast<size_t>(count));
    const float previousAmpPeak=lastAmpPeak;
    // CH2's amp (and its 4x oversampler) runs only while it is heard. Its
    // filters and oversampler start from rest when it goes quiet, so a later
    // switch back cannot replay old guitar; the shared cut/air filters stay.
    const bool legacyLive=!idleOptimization||(!fullyBypassed&&(channelWeights[0].getCurrentValue()!=0||channelWeights[0].getTargetValue()!=0));
    if(!legacyLive&&!legacyResting){
        for(auto& ch:channel){Channel fresh;fresh.lowCut=ch.lowCut;fresh.highCut=ch.highCut;fresh.air=ch.air;ch=fresh;}
        coefficientCounter=0;oversampling->reset();
    }
    legacyResting=!legacyLive;
    juce::dsp::AudioBlock<float> up;
    if(legacyLive)up=oversampling->processSamplesUp(block);
    const size_t upSamples=static_cast<size_t>(count)*4;
    const float sr=static_cast<float>(rate*4), detectorAttack=std::exp(-1.f/(sr*0.00015f)),detectorRelease=std::exp(-1.f/(sr*0.04f));
    const float fastC=std::exp(-1.f/(sr*0.002f)),slowC=std::exp(-1.f/(sr*0.06f));
    const float gateAttack=std::exp(-1.f/(sr*0.0005f)),gateRelease=std::exp(-1.f/(sr*0.018f));
    const float sagC=std::exp(-1.f/(sr*0.045f)),dcC=std::exp(-2.f*juce::MathConstants<float>::pi*8.f/sr);
    std::array<float,Count> p {};
    float mixCab=1,mixEnabled=1,pa=1,pb=1;
    for(size_t i=0;i<upSamples;++i) {
        for(int j=0;j<Count;++j)p[j]=smooth[j].getNextValue();
        const float cm=conditionMix.getNextValue(),wm=weightMix.getNextValue(),am=ampMix.getNextValue(),voice=voiceMix.getNextValue();
        mixCab=cabMix.getNextValue();mixEnabled=enabledMix.getNextValue();pa=polarityA.getNextValue();pb=polarityB.getNextValue();
        if(i%4==3) {
            const int at=static_cast<int>(i/4);
            for(int j=0;j<Count;++j)captureControls.setSample(j,at,p[j]);
            captureControls.setSample(Count,at,cm);captureControls.setSample(Count+1,at,wm);captureControls.setSample(Count+2,at,am);
            const float controlValues[]={juce::Decibels::decibelsToGain(p[Output]),p[Blend]*0.01f,mixCab,mixEnabled,pa,pb,p[LowCut],p[HighCut]};
            for(int j=0;j<8;++j)controls.setSample(j,at,controlValues[j]);
            for(int j=0;j<2*cabChoices;++j)controls.setSample(selectRow+j,at,cabSelection[size_t(j)].getNextValue());
            controls.setSample(widthRow,at,p[Width]*.01f);controls.setSample(airRow,at,p[AirCut]);controls.setSample(reverbRow,at,p[ReverbAmount]);
            controls.setSample(offARow,at,cabOffA.getNextValue());controls.setSample(offBRow,at,cabOffB.getNextValue());
        }
        if(!legacyLive)continue;
        const float inputGain=juce::Decibels::decibelsToGain(p[Input]),threshold=juce::Decibels::decibelsToGain(p[Gate]);
        if(coefficientCounter++%32==0) for(auto& ch:channel) {
            ch.tight.set(Biquad::HP,sr,25+1.65*p[Tight],0.707);
            ch.bass.set(Biquad::Peak,sr,125,0.6,p[Bass]+0.035*p[Depth]);
            ch.mid.set(Biquad::Peak,sr,850,0.65,p[Mid]);ch.treble.set(Biquad::Peak,sr,3200,0.65,p[Treble]);
            ch.presence.set(Biquad::Peak,sr,4800,0.7,(p[Presence]-50)*0.08);
            ch.boostTone.set(Biquad::Peak,sr,1100,.7,p[Boost]*.22);
            ch.biteHP.set(Biquad::HP,sr,850,.707);ch.biteLP.set(Biquad::LP,sr,4500,.707);
            ch.weightFilter.set(Biquad::LP,sr,p[Focus],.707);
        }
        for(int c=0;c<2;++c) {
            auto& ch=channel[c];float x=up.getSample(c,i)*inputGain;const float magnitude=std::abs(x);
            float envC=magnitude>ch.detector?detectorAttack:detectorRelease;
            ch.detector=envC*ch.detector+(1-envC)*magnitude;
            if(ch.detector>threshold)ch.gateOpen=true;else if(ch.detector<threshold*0.55f)ch.gateOpen=false;
            const float gc=ch.gateOpen?gateAttack:gateRelease;ch.gateGain=gc*ch.gateGain+(1-gc)*(ch.gateOpen?1.f:0.f);
            ch.fast=fastC*ch.fast+(1-fastC)*magnitude;ch.slow=slowC*ch.slow+(1-slowC)*magnitude;
            const float transient=juce::jlimit(0.f,1.f,(ch.fast-ch.slow)/(ch.slow+0.015f));
            const float filtered=ch.tight.tick(x);x+=cm*(filtered-x);
            x*=1+cm*p[Attack]*0.008f*transient;
            const float pre=x;
            x=ch.boostTone.tick(x)*juce::Decibels::decibelsToGain(p[Boost]);
            ch.sag=sagC*ch.sag+(1-sagC)*std::abs(x);
            const float supply=1.f/(1.f+p[Sag]*0.035f*ch.sag);
            const float g1=2.f+p[Drive]*3.2f;
            // Three asymmetric stages, DC rejection, and level-dependent supply.
            x=std::tanh(x*g1+0.08f+voice*0.08f)-std::tanh(0.08f+voice*0.08f);
            x=std::tanh((x-0.13f*x*x)*(1.7f+0.9f*voice)*supply);
            x=std::tanh(x*1.3f)*0.45f;
            float dc=x-ch.dcIn+dcC*ch.dcOut;ch.dcIn=x;ch.dcOut=dc;
            const float band=ch.biteLP.tick(ch.biteHP.tick(dc));
            // Parallel, band-limited nonlinear residual adds upper-mid harmonics.
            const float harmonics=std::tanh(band*6.f+.15f)-std::tanh(.15f)-band*5.866999f;
            dc += p[Bite]*.01f*(band*.65f-harmonics*.16f);
            x=pre+am*(dc-pre);
            const float toned=ch.presence.tick(ch.treble.tick(ch.mid.tick(ch.bass.tick(x))));
            x+=am*(toned-x);
            // Post-distortion parallel low band: audible even with Drive at 10.
            const float low=ch.weightFilter.tick(x),body=p[Body]*.01f;
            const float dirty=low+body*(.25f*std::tanh(low*(2.f+body*10.f))-low);
            const float impact=juce::Decibels::decibelsToGain(p[Impact]*.01f*(4.f+4.f*transient));
            x+=wm*(dirty*impact-low);
            // DI-keyed attenuation after distortion suppresses stage noise/tails.
            x*=1+cm*(ch.gateGain-1);
            lastAmpPeak=juce::jmax(lastAmpPeak,std::abs(x));up.setSample(c,i,x);
        }
    }
    if(legacyLive)oversampling->processSamplesDown(block);else work.clear(0,count);
    // Only audible/crossfading models run continuously. Hidden models drain on
    // silence before sleeping, so a later switch cannot replay old guitar audio.
    // The existing 40 ms crossfade remains; no buffering or host latency is added.
    for(int k=0;k<3;++k)if(models[size_t(k)]->ready()&&(audible[size_t(k)]||captureDrain[size_t(k)]>0)){
        models[size_t(k)]->process(*modelAudio[size_t(k)],captureControls,count,settings.engineMode);
        if(!audible[size_t(k)]){
            captureDrain[size_t(k)]=juce::jmax(0,captureDrain[size_t(k)]-count);
            if(captureDrain[size_t(k)]==0)models[size_t(k)]->clearSignalHistory();
        }
    }else if(models[size_t(k)]->ready())models[size_t(k)]->advanceSilence(count);
    lastAmpPeak=previousAmpPeak;
    for(int i=0;i<count;++i) {
        std::array<float,4> weights;for(int c=0;c<4;++c)weights[c]=channelWeights[c].getNextValue();
        const float ampAmount=captureControls.getSample(Count+2,i);
        const float gain2=1+ampAmount*(channelTrimGain[0]-1),gain3=1+ampAmount*(channelTrimGain[1]-1);
        for(int c=0;c<2;++c) {
            auto& line=channelDelay[c];line[size_t(channelDelayPosition)]=work.getSample(c,i);
            const float legacy=line[size_t((channelDelayPosition+1)%int(line.size()))];
            // Calibrate after all channel distortion/Weight processing, before the
            // existing channel crossfade and shared cabinets. Amp-off stays unity.
            const float ch2=legacy*gain2,ch3=captureAudio.getSample(c,i)*gain3;
            const float x=weights[0]*ch2+weights[1]*ch3+weights[2]*cleanAudio.getSample(c,i)*(1+ampAmount*(channelTrimGain[2]-1))+weights[3]*mildAudio.getSample(c,i)*(1+ampAmount*(channelTrimGain[3]-1));
            work.setSample(c,i,x);lastAmpPeak=juce::jmax(lastAmpPeak,std::abs(x));
        }
        channelDelayPosition=(channelDelayPosition+1)%int(channelDelay[0].size());
    }
    // Only the cabinets a slot is on (or fading to or from) convolve. One that
    // goes unused starts from rest, so selecting it later cannot replay old
    // guitar. Slot A's choices are selections 0-5, B's 6-11 (choice+6); choice 3
    // is the custom IR, which falls back to the first cabinet while empty.
    const auto heard=[&](int j){return !idleOptimization||cabSelection[size_t(j)].getCurrentValue()!=0||cabSelection[size_t(j)].getTargetValue()!=0;};
    const std::array<bool,2> customLive{heard(customCab),heard(cabChoices+customCab)};
    for(int k=0;k<factoryCabs;++k) {
        const int choice=cabChoice(k);
        const bool live=heard(choice)||heard(choice+cabChoices)||(k==0&&(customLive[0]||customLive[1]));
        if(!live){
            if(!cabResting[size_t(k)])cabinets[k].reset();
            cabResting[size_t(k)]=true;cabBuffer[k].clear(0,count);continue;
        }
        cabResting[size_t(k)]=false;
        for(int c=0;c<2;++c)cabBuffer[k].copyFrom(c,0,work,c,0,count);
        auto cb=juce::dsp::AudioBlock<float>(cabBuffer[k]).getSubBlock(0,static_cast<size_t>(count));
        juce::dsp::ProcessContextReplacing<float> context(cb);cabinets[k].process(context);
    }
    for(int k=0;k<2;++k) {
        if(!customLive[size_t(k)]){
            if(!customResting[size_t(k)])customCabinets[k].reset();
            customResting[size_t(k)]=true;customBuffer[k].clear(0,count);continue;
        }
        customResting[size_t(k)]=false;
        auto destination=juce::dsp::AudioBlock<float>(customBuffer[k]).getSubBlock(0,static_cast<size_t>(count));
        auto fallback=juce::dsp::AudioBlock<float>(cabBuffer[0]).getSubBlock(0,static_cast<size_t>(count));
        customCabinets[k].process(block,fallback,destination);
    }
    juce::ignoreUnused(settings);
    // At 0 the room adds nothing, so it stops and empties (amount is smoothed
    // and monotone within a block); it rises again from silence.
    const bool reverbLive=!idleOptimization||controls.getSample(reverbRow,0)!=0||controls.getSample(reverbRow,count-1)!=0;
    if(!reverbLive&&!reverbResting)reverb.reset();
    reverbResting=!reverbLive;
    for(int i=0;i<count;++i) {
        std::array<float,2> frame{};
        for(int c=0;c<2;++c) {
            auto& ch=channel[c];
            ch.lowCut.set(Biquad::HP,rate,controls.getSample(6,i),.707);ch.highCut.set(Biquad::LP,rate,controls.getSample(7,i),.707);
            ch.air.set(Biquad::LP,rate,controls.getSample(airRow,i),.707);
            float a=0,b=0;
            for(int k=0;k<factoryCabs;++k){const int row=selectRow+cabChoice(k);const float x=cabBuffer[size_t(k)].getSample(c,i);a+=controls.getSample(row,i)*x;b+=controls.getSample(row+cabChoices,i)*x;}
            a+=controls.getSample(selectRow+customCab,i)*customBuffer[0].getSample(c,i);b+=controls.getSample(selectRow+cabChoices+customCab,i)*customBuffer[1].getSample(c,i);
            // A No IR slot passes the unfiltered amp signal into the normal blend.
            a+=controls.getSample(offARow,i)*work.getSample(c,i);
            b+=controls.getSample(offBRow,i)*work.getSample(c,i);
            if(c==0 && ++scopeCounter>=32){scopeCounter=0;const int pos=scopePosition.load(std::memory_order_relaxed);scopeA[static_cast<size_t>(pos)].store(a,std::memory_order_relaxed);scopeB[static_cast<size_t>(pos)].store(b,std::memory_order_relaxed);scopePosition.store((pos+1)%256,std::memory_order_release);}
            const float blend=controls.getSample(1,i);
            float x=work.getSample(c,i);
            const float cabinet=(1-blend)*controls.getSample(4,i)*a+blend*controls.getSample(5,i)*b;
            x+=controls.getSample(2,i)*(cabinet-x);
            x=ch.highCut.tick(ch.lowCut.tick(x));
            const float air=ch.air.tick(x),airMix=juce::jlimit(0.f,1.f,(16000.f-controls.getSample(airRow,i))/1000.f);
            frame[static_cast<size_t>(c)]=x+airMix*(air-x);
        }
        // Complementary side signal preserves the mono sum, including mono DI.
        const float mid=(frame[0]+frame[1])*.5f;
        const float delayed=widthDelay[static_cast<size_t>(widthPosition)];widthDelay[static_cast<size_t>(widthPosition)]=mid;
        widthPosition=(widthPosition+1)%static_cast<int>(widthDelay.size());
        const float side=widthLP.tick(widthHP.tick(delayed-mid))*.65f*controls.getSample(widthRow,i);
        if(outputs==2){frame[0]+=side;frame[1]-=side;}
        if(outputs==1)frame[1]=frame[0]; // Feed the actual mono cabinet output to the stereo tank.
        if(reverbLive)frame=reverb.tick(frame[0],frame[1],controls.getSample(reverbRow,i));
        if(outputs==1)frame[0]=(frame[0]+frame[1])*.5f;
        for(int c=0;c<outputs;++c){float x=frame[static_cast<size_t>(c)]*controls.getSample(0,i);x=dry.getSample(c,i)+controls.getSample(3,i)*(x-dry.getSample(c,i));if(!std::isfinite(x))x=0;buffer.setSample(c,offset+i,x);lastOutputPeak=juce::jmax(lastOutputPeak,std::abs(x));}
    }
}
void Engine::visualFrame(VisualFrame& frame) const noexcept {
    const int pos=scopePosition.load(std::memory_order_acquire);
    for(int i=0;i<256;++i){const auto at=static_cast<size_t>((pos+i)%256);frame.a[static_cast<size_t>(i)]=scopeA[at].load(std::memory_order_relaxed);frame.b[static_cast<size_t>(i)]=scopeB[at].load(std::memory_order_relaxed);}
}
}
