#include "CapturedChannel.h"
#include "CaptureResampler.h"
#include "Engine.h"
#include "MonolithModelData.h"
#include "NAM/get_dsp.h"
#include <stdexcept>

namespace monolith {
struct CapturedChannel::Impl {
    struct State {
        Biquad tight,boost,bass,mid,treble,presence,biteHP,biteLP,weight;
        float detector=0,gate=0,fast=0,slow=0,sag=0,dcIn=0,dcOut=0;
        bool open=false;
    };
    std::array<State,2> state;
    // Quality (8-channel captures), Efficiency (3-channel), Balanced (8-channel,
    // trained with Tanh: LeakyReLU's corner at zero left a fixed grit under soft
    // playing that no lower level cleaned up). Indexed by EngineMode.
    static constexpr int modes=3;
    // One model per audio channel, per mode.
    // One model can serve both channels while their input is identical,
    // which is the normal case for a mono guitar. prewarm is the model's
    // receptive field: how long channel 1 must rebuild before its own
    // output can be trusted again.
    struct Pair {
        std::array<std::unique_ptr<nam::DSP>,2> models;
        bool sharing=false;int warming=0,prewarm=1024;
    };
    std::array<Pair,modes> pairs;
    // A mode change runs the incoming pair unheard on the live signal for its
    // receptive field, then crossfades to it, so a switch mid-note never plays
    // a model with stale or empty history. Only the active pair runs otherwise.
    static constexpr int fadeSamples=960;  // 20 ms at the models' 48 kHz
    int active=0,next=-1,nextRun=0;
    // At rest (after reset or a drain) nothing is playing, so a pair whose
    // history is silence can take over at once without a crossfade.
    bool resting=true;
    std::array<bool,modes> silent{};
    // The A2 captures extrapolate almost linearly past the loudest DI they were
    // trained on (LeakyReLU, where 3.0's Tanh levelled off), so pushed further
    // they only got louder: with every control up CH1 reached +41 dBFS. Their
    // input is left alone up to 1.3x that peak, room for ATTACK's lift on a
    // pick, then rounds off towards 2x, so pushing harder saturates instead.
    // Boost 0 is untouched; tighter limits barely lowered the extremes but
    // changed the sound at Boost 6 and 12.
    float knee=1,ceiling=2;
    static float limitInput(float x,float knee,float ceiling) noexcept {
        const float a=std::abs(x);if(a<=knee)return x;
        const float room=ceiling-knee;
        return std::copysign(knee+room*std::tanh((a-knee)/room),x);
    }
    CaptureResampler toModel,toHost;
    juce::AudioBuffer<float> modelIn,modelOut,nextOut,post,aligned;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    std::array<std::vector<float>,2> outputHistory;
    std::array<std::vector<float>,6> alignment;
    double rate=48000;
    int maximum=0,modelMaximum=0,extraLatency=0,queueDelay=2,alignmentPosition=0,coefficientCounter=0;
    int64_t hostIndex=0;
    bool converting=false;

    void clearSignalHistory(bool resetClock=false) noexcept {
        state={};alignmentPosition=coefficientCounter=0;
        for(auto& pair:pairs){pair.sharing=false;pair.warming=0;}
        // Only called after silence long enough to empty every pair that ran
        // through it, so a pending mode change can finish at once.
        resting=true;silent[size_t(active)]=true;
        if(next>=0){silent[size_t(next)]=true;active=next;next=-1;}
        if(resetClock){hostIndex=0;toModel.reset();toHost.reset();}
        oversampling->reset();
        for(auto& x:outputHistory)std::fill(x.begin(),x.end(),0);
        for(auto& x:alignment)std::fill(x.begin(),x.end(),0);
        modelIn.clear();modelOut.clear();nextOut.clear();post.clear();aligned.clear();
    }
    void reset() {
        clearSignalHistory(true);
        for(auto& pair:pairs) {
            for(int c=0;c<2;++c) {
                pair.models[size_t(c)]->Reset(48000,modelMaximum);
                auto* in=modelIn.getWritePointer(c);auto* out=modelOut.getWritePointer(c);
                // Force NAM's lazy maximum-block scratch allocation off the callback.
                pair.models[size_t(c)]->process(&in,&out,modelMaximum);
            }
            pair.prewarm=std::max(1,pair.models[0]->GetPrewarmSamples());pair.sharing=false;pair.warming=0;
        }
        silent.fill(true);
    }
    void prepare(double sr,int maxBlock,int channel) {
        if(!std::isfinite(sr)||sr<8000||sr>192000||maxBlock<1)throw std::runtime_error("Unsupported capture playback configuration");
        rate=sr;maximum=maxBlock;converting=std::abs(rate-48000)>.01;
        modelMaximum=int(std::ceil(maximum*48000./rate))+8;
        // The training DI's peak: CH1 0.571, CH1.5 0.662, CH3 0.891.
        const float trained=channel==2?.571f:channel==3?.662f:.891f;
        knee=1.3f*trained;ceiling=2*trained;
        if(converting) {
            const double conversionDelay=CaptureResampler::half*(1.+rate/48000.);
            queueDelay=int(std::ceil(rate/48000.))+1;
            extraLatency=int(std::ceil(conversionDelay))+queueDelay;
            toModel.prepare(rate,48000);
            toHost.prepare(48000,rate,(extraLatency-queueDelay-CaptureResampler::half)*48000./rate);
        }
        modelIn.setSize(2,modelMaximum);modelOut.setSize(2,modelMaximum);nextOut.setSize(2,modelMaximum);
        post.setSize(4,maximum);aligned.setSize(4,maximum);
        for(auto& x:outputHistory)x.assign(size_t(maximum*2+64),0);
        for(auto& x:alignment)x.assign(size_t(extraLatency+1),0);
        oversampling=std::make_unique<juce::dsp::Oversampling<float>>(4,2,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);
        oversampling->initProcessing(size_t(maximum));
        using Source=std::pair<const char*,int>;
        const auto pick=[channel](Source ch1,Source ch15,Source ch3){return channel==2?ch1:channel==3?ch15:ch3;};
        using namespace MonolithModelData;
        const std::array<Source,modes> sources{pick({ch1full_nam,ch1full_namSize},{ch15full_nam,ch15full_namSize},{ch3full_nam,ch3full_namSize}),
                                               pick({ch1lite_nam,ch1lite_namSize},{ch15lite_nam,ch15lite_namSize},{ch3lite_nam,ch3lite_namSize})
                                               ,pick({ch1fulltanh_nam,ch1fulltanh_namSize},{ch15fulltanh_nam,ch15fulltanh_namSize},{ch3fulltanh_nam,ch3fulltanh_namSize})};
        for(int m=0;m<modes;++m) {
            const auto [data,size]=sources[size_t(m)];
            const auto config=nlohmann::json::parse(data,data+size);
            if(config.at("sample_rate").get<double>()!=48000)throw std::runtime_error("Unexpected embedded model rate");
            for(auto& model:pairs[size_t(m)].models) {
                model=nam::get_dsp(config,nam::DspLoadOptions{false});
                if(model->NumInputChannels()!=1||model->NumOutputChannels()!=1)throw std::runtime_error("Expected mono model");
                model->SetPrewarmOnReset(true);
            }
        }
        reset();
    }
    // Identical input means the second model computes identical numbers,
    // so run one and copy. Its history then stops advancing, so on
    // divergence both run again and channel 1 stays mono for one
    // receptive field while that history rebuilds: no load spike, and
    // no stale-history artefact.
    void run(Pair& m,juce::AudioBuffer<float>& out,int modelCount,bool same) noexcept {
        const bool runBoth=!(m.sharing&&same);
        if(runBoth) {
            for(int c=0;c<2;++c) {
                auto* in=modelIn.getWritePointer(c);auto* o=out.getWritePointer(c);
                m.models[size_t(c)]->process(&in,&o,modelCount);
            }
            if(!same&&m.sharing){m.sharing=false;m.warming=m.prewarm;}
            if(m.warming>0) {
                // Channel 1's own output is wrong until its history refills,
                // and wrong by less as it does. Fade across the rebuild
                // rather than stepping onto it at the end.
                const float span=float(m.prewarm);
                for(int i=0;i<modelCount;++i) {
                    const float done=juce::jlimit(0.f,1.f,1.f-(float(m.warming)-float(i))/span);
                    const float shared=out.getSample(0,i),own=out.getSample(1,i);
                    out.setSample(1,i,shared+done*(own-shared));
                }
                m.warming=std::max(0,m.warming-modelCount);
            }
            if(m.warming==0&&same)m.sharing=true;
        } else {
            auto* in=modelIn.getWritePointer(0);auto* o=out.getWritePointer(0);
            m.models[0]->process(&in,&o,modelCount);
        }
        if(!runBoth)out.copyFrom(1,0,out,0,0,modelCount);
    }
    void process(juce::AudioBuffer<float>& audio,const juce::AudioBuffer<float>& p,int count,int mode) noexcept {
        const float sr=float(rate),osRate=sr*4;
        const float da=std::exp(-1/(sr*.00015f)),dr=std::exp(-1/(sr*.04f));
        const float ga=std::exp(-1/(sr*.0005f)),gr=std::exp(-1/(sr*.018f));
        const float fc=std::exp(-1/(sr*.002f)),sc=std::exp(-1/(sr*.06f));
        int modelCount=0;
        for(int i=0;i<count;++i) {
            const auto value=[&](int parameter){return p.getSample(parameter,i);};
            const float cm=value(Count),inputGain=juce::Decibels::decibelsToGain(value(Input));
            const float threshold=juce::Decibels::decibelsToGain(value(Gate));
            const float drive=juce::Decibels::decibelsToGain((value(Drive)-10)*3+value(Boost));
            std::array<float,2> frame{};
            for(int c=0;c<2;++c) {
                auto& s=state[size_t(c)];float x=audio.getSample(c,i)*inputGain;
                const float mag=std::abs(x),d=mag>s.detector?da:dr;
                s.detector=d*s.detector+(1-d)*mag;
                if(s.detector>threshold)s.open=true;else if(s.detector<threshold*.55f)s.open=false;
                const float g=s.open?ga:gr;s.gate=g*s.gate+(1-g)*(s.open?1.f:0.f);
                s.fast=fc*s.fast+(1-fc)*mag;s.slow=sc*s.slow+(1-sc)*mag;
                const float transient=juce::jlimit(0.f,1.f,(s.fast-s.slow)/(s.slow+.015f));
                s.tight.set(Biquad::HP,rate,25+1.65*value(Tight),.707);
                s.boost.set(Biquad::Peak,rate,1100,.7,value(Boost)*.22);
                const float filtered=s.tight.tick(x);x+=cm*(filtered-x);x*=1+cm*value(Attack)*.008f*transient;
                auto delay=[&](int lane,float v) {
                    auto& line=alignment[size_t(lane)];line[size_t(alignmentPosition)]=v;
                    return line[size_t((alignmentPosition+1)%int(line.size()))];
                };
                post.setSample(c+2,i,delay(c,x));
                aligned.setSample(c,i,delay(c+2,1+cm*(s.gate-1)));
                aligned.setSample(c+2,i,delay(c+4,transient));
                frame[size_t(c)]=limitInput(s.boost.tick(x)*drive,knee,ceiling);
            }
            alignmentPosition=(alignmentPosition+1)%int(alignment[0].size());
            if(converting)toModel.push(frame[0],frame[1],[&](int64_t,const std::array<float,2>& f){
                for(int c=0;c<2;++c)modelIn.setSample(c,modelCount,f[size_t(c)]);++modelCount;
            });
            else {for(int c=0;c<2;++c)modelIn.setSample(c,i,frame[size_t(c)]);++modelCount;}
        }
        if(modelCount>0) {
            bool same=true;
            for(int i=0;i<modelCount&&same;++i)if(modelIn.getSample(0,i)!=modelIn.getSample(1,i))same=false;
            const int want=juce::jlimit(0,modes-1,mode);
            if(resting&&next<0&&want!=active&&silent[size_t(want)])active=want;
            resting=false;
            if(next<0&&want!=active){next=want;nextRun=0;pairs[size_t(next)].sharing=false;pairs[size_t(next)].warming=0;}
            else if(next>=0&&want==active) {
                // Switched back mid-change. The outgoing pair is still warm: drop
                // the change before its crossfade starts, or run the fade back
                // from where it is.
                const int done=juce::jlimit(0,fadeSamples,nextRun-pairs[size_t(next)].prewarm);
                if(done==0)next=-1;
                else{std::swap(active,next);nextRun=pairs[size_t(next)].prewarm+fadeSamples-done;}
            }
            run(pairs[size_t(active)],modelOut,modelCount,same);silent[size_t(active)]=false;
            if(next>=0) {
                run(pairs[size_t(next)],nextOut,modelCount,same);silent[size_t(next)]=false;
                const int faded=nextRun-pairs[size_t(next)].prewarm;
                for(int i=0;i<modelCount;++i) {
                    const float g=juce::jlimit(0.f,1.f,float(faded+i)/float(fadeSamples));
                    if(g>0)for(int c=0;c<2;++c){const float a=modelOut.getSample(c,i);modelOut.setSample(c,i,a+g*(nextOut.getSample(c,i)-a));}
                }
                nextRun+=modelCount;
                if(nextRun-pairs[size_t(next)].prewarm>=fadeSamples){active=next;next=-1;}
            }
        }
        if(converting)for(int i=0;i<modelCount;++i)
            toHost.push(modelOut.getSample(0,i),modelOut.getSample(1,i),[&](int64_t at,const std::array<float,2>& f){
                for(int c=0;c<2;++c)outputHistory[size_t(c)][size_t(at%int64_t(outputHistory[0].size()))]=f[size_t(c)];
            });
        for(int i=0;i<count;++i)for(int c=0;c<2;++c) {
            const int64_t at=hostIndex+i-queueDelay;
            const float x=converting?(at<0?0:outputHistory[size_t(c)][size_t(at%int64_t(outputHistory[0].size()))]):modelOut.getSample(c,i);
            post.setSample(c,i,std::isfinite(x)?x:0);
        }
        hostIndex+=count;
        auto block=juce::dsp::AudioBlock<float>(post).getSubBlock(0,size_t(count));
        auto up=oversampling->processSamplesUp(block);
        const float sagC=std::exp(-1/(osRate*.045f)),dcC=std::exp(-2*juce::MathConstants<float>::pi*8/osRate);
        for(size_t i=0;i<up.getNumSamples();++i) {
            const int at=int(i/4);const auto value=[&](int parameter){return p.getSample(parameter,at);};
            const float am=value(Count+2),wm=value(Count+1);
            if(coefficientCounter++%32==0)for(auto& s:state) {
                s.bass.set(Biquad::Peak,osRate,125,.6,value(Bass)+.035*value(Depth));
                s.mid.set(Biquad::Peak,osRate,850,.65,value(Mid));s.treble.set(Biquad::Peak,osRate,3200,.65,value(Treble));
                s.presence.set(Biquad::Peak,osRate,4800,.7,(value(Presence)-50)*.08);
                s.biteHP.set(Biquad::HP,osRate,850,.707);s.biteLP.set(Biquad::LP,osRate,4500,.707);
                s.weight.set(Biquad::LP,osRate,value(Focus),.707);
            }
            for(int c=0;c<2;++c) {
                auto& s=state[size_t(c)];float x=up.getSample(c,i);
                s.sag=sagC*s.sag+(1-sagC)*std::abs(x);x/=1+value(Sag)*.035f*s.sag;
                float dc=x-s.dcIn+dcC*s.dcOut;s.dcIn=x;s.dcOut=dc;
                const float band=s.biteLP.tick(s.biteHP.tick(dc));
                const float harmonics=std::tanh(band*6+.15f)-std::tanh(.15f)-band*5.866999f;
                dc+=value(Bite)*.01f*(band*.65f-harmonics*.16f);
                const float pre=up.getSample(c+2,i);x=pre+am*(dc-pre);
                const float toned=s.presence.tick(s.treble.tick(s.mid.tick(s.bass.tick(x))));x+=am*(toned-x);
                const float low=s.weight.tick(x),body=value(Body)*.01f;
                const float dirty=low+body*(.25f*std::tanh(low*(2+body*10))-low);
                const float impact=juce::Decibels::decibelsToGain(value(Impact)*.01f*(4+4*aligned.getSample(c+2,at)));
                x+=wm*(dirty*impact-low);x*=aligned.getSample(c,at);
                up.setSample(c,i,x);
            }
        }
        oversampling->processSamplesDown(block);
        for(int c=0;c<2;++c)audio.copyFrom(c,0,post,c,0,count);
    }
};
CapturedChannel::CapturedChannel()=default;
CapturedChannel::~CapturedChannel()=default;
bool CapturedChannel::prepare(double rate,int maximum,int channel) {
    try {auto next=std::make_unique<Impl>();next->prepare(rate,maximum,channel);impl=std::move(next);{std::lock_guard lock(errorMutex);loadError.clear();}return true;}
    catch(const std::exception& e){impl.reset();{std::lock_guard lock(errorMutex);loadError=e.what();}juce::Logger::writeToLog("Monolith capture load failed: "+juce::String(e.what()));return false;}
}
void CapturedChannel::reset(){if(impl)impl->reset();}
void CapturedChannel::clearSignalHistory() noexcept {if(impl)impl->clearSignalHistory();}
void CapturedChannel::advanceSilence(int count) noexcept {
    if(impl){if(impl->converting)impl->toHost.advanceSilence(impl->toModel.advanceSilence(count));impl->hostIndex+=count;}
}
int CapturedChannel::latency()const noexcept{return impl?impl->extraLatency:0;}
int CapturedChannel::historySamples()const noexcept{
    if(!impl)return 0;
    int longest=0;for(const auto& pair:impl->pairs)longest=std::max(longest,pair.prewarm);
    // Margin covers the engine noticing the drain's end up to a block late.
    return int(std::ceil((longest+512)*impl->rate/48000.))+impl->extraLatency;
}
bool CapturedChannel::ready()const noexcept{return bool(impl);}
void CapturedChannel::process(juce::AudioBuffer<float>& audio,const juce::AudioBuffer<float>& controls,int count,int mode)noexcept{
    if(impl)impl->process(audio,controls,count,mode);
}
}
