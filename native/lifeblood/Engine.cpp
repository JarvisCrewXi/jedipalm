#include "Engine.h"
#include <cmath>
namespace lifeblood {
namespace {float dbGain(float x){return std::pow(10.f,x*.05f);}float db(float x){return 20*std::log10(std::max(x,1e-9f));}float ease(float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);}float safe(float x){return std::isfinite(x)?std::clamp(x,-16.f,16.f):0.f;}}
void Engine::prepare(double sr,int block){rate=std::clamp(sr,8000.,384000.);maximum=std::max(1,block);
 sleeping=false;
 oversampling=std::make_unique<juce::dsp::Oversampling<float>>(2,2,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true);oversampling->initProcessing(size_t(maximum));latencySamples=int(std::round(oversampling->getLatencyInSamples()));
 work.setSize(2,maximum);preVisual.setSize(2,maximum);dry.setSize(2,maximum);controls.setSize(Count+7,maximum);
 for(auto& x:smooth)x.reset(rate,.04);for(auto& x:enabled)x.reset(rate,.025);
 for(auto& x:dryLine)x.assign(size_t(latencySamples+1),0);
 tuner.prepare(rate);tunerWasOn=false;
 dryPosition=0;eq={};eqCounter=0;bass={};airLow={};detector=gainDb=liftDb=0;guardGain=guardHeld=1;guardHold=0;first=true;
}
void Engine::process(juce::AudioBuffer<float>& buffer,int inputs,const Settings& s) noexcept{
 juce::ScopedNoDenormals noDenormals;if(!oversampling){buffer.clear();return;}
 // Muting while tuning has to survive both exits below, including the sleeping
 // bypass path, so it is released rather than written at each return.
 struct TunerMute{juce::AudioBuffer<float>& buffer;Engine& engine;bool active;
  ~TunerMute(){if(active){buffer.clear();engine.outputPeak=0;}}} tunerMute{buffer,*this,s.on[size_t(TunerSwitch)]&&s.tunerMute};
 if(s.on[size_t(TunerSwitch)]){
  const int channels=std::min(inputs,buffer.getNumChannels());
  for(int i=0;i<buffer.getNumSamples();++i)tuner.push(channels>0?safe(buffer.getSample(0,i)):0.f);
  tunerWasOn=true;
 }else if(tunerWasOn){tuner.reset();tunerWasOn=false;}
 for(int p=0;p<Count;++p){const auto& info=parameters[size_t(p)];const float v=std::isfinite(s.value[size_t(p)])?std::clamp(s.value[size_t(p)],info.lo,info.hi):info.initial;if(first)smooth[size_t(p)].setCurrentAndTargetValue(v);else smooth[size_t(p)].setTargetValue(v);}
 for(size_t p=0;p<7;++p){const float v=p<5?(s.on[p]?1.f:0.f):(p==5?(s.bypass?0.f:1.f):(s.eqEnabled?1.f:0.f));if(first)enabled[p].setCurrentAndTargetValue(v);else enabled[p].setTargetValue(v);}first=false;
 dynamicsPeak=inputPeak=outputPeak=reduction=lift=guardReduction=0;
 if(s.bypass&&!enabled[5].isSmoothing()&&enabled[5].getCurrentValue()==0){
  if(!sleeping){
   oversampling->reset();
   // The compressor keeps where it was, so switching back on is a clean
   // crossfade, not a moment uncompressed (+1.5 dB, 60 ms) while it clamps.
   eq={};eqCounter=0;bass={};airLow={};guardGain=guardHeld=1;guardHold=0;sleeping=true;
  }
  const int n=buffer.getNumSamples();for(auto& v:smooth)v.skip(n);for(auto& v:enabled)v.skip(n);
  for(int i=0;i<n;++i){std::array<float,2> frame{};
   for(int c=0;c<2;++c){const float raw=inputs>0?safe(buffer.getSample(std::min(c,std::min(inputs,buffer.getNumChannels())-1),i)):0;
    auto& line=dryLine[size_t(c)];line[size_t(dryPosition)]=raw;frame[size_t(c)]=line[size_t((dryPosition+1)%int(line.size()))];inputPeak=std::max(inputPeak,std::abs(raw));}
   dryPosition=(dryPosition+1)%int(dryLine[0].size());
   for(int c=0;c<buffer.getNumChannels();++c){const float y=c<2?frame[size_t(c)]:0;buffer.setSample(c,i,y);outputPeak=std::max(outputPeak,std::abs(y));}
  }
  return;
 }
 sleeping=false;
 const float detAttack=std::exp(-1.f/float(rate*.001)),detRelease=std::exp(-1.f/float(rate*.045));
 const float up=std::exp(-1.f/float(rate*.22)),down=std::exp(-1.f/float(rate*.008));
 const float bassC=std::exp(-float(2*juce::MathConstants<double>::pi*220/rate)),airC=std::exp(-float(2*juce::MathConstants<double>::pi*2700/rate));
 const float guardRelease=std::exp(-1.f/float(rate*.08));const int guardHoldSamples=int(rate*.025);   // a whole cycle of a 40 Hz note: 10 ms let go between a low E's crests, 12 ms apart, and rippled at its pitch
 for(int offset=0;offset<buffer.getNumSamples();offset+=maximum){const int n=std::min(maximum,buffer.getNumSamples()-offset);
  for(int i=0;i<n;++i){for(int p=0;p<Count;++p)controls.setSample(p,i,smooth[size_t(p)].getNextValue());for(int p=0;p<7;++p)controls.setSample(Count+p,i,enabled[size_t(p)].getNextValue());
   const auto v=[&](int p){return controls.getSample(p,i);};std::array<float,2> x{};
   for(int c=0;c<2;++c){const float raw=inputs>0?safe(buffer.getSample(std::min(c,std::min(inputs,buffer.getNumChannels())-1),offset+i)):0;dryLine[size_t(c)][size_t(dryPosition)]=raw;dry.setSample(c,i,dryLine[size_t(c)][size_t((dryPosition+1)%int(dryLine[size_t(c)].size()))]);x[size_t(c)]=raw*dbGain(v(Input));inputPeak=std::max(inputPeak,std::abs(x[size_t(c)]));}
   dryPosition=(dryPosition+1)%int(dryLine[0].size());
   const float level=std::max(std::abs(x[0]),std::abs(x[1]));const float detC=level>detector?detAttack:detRelease;detector=detC*detector+(1-detC)*level;
   const float levelDb=db(detector),amount=v(Compress)*.1f,threshold=-12-24*amount,ratio=1+5*amount,over=levelDb-threshold;
   // Six-dB soft knee. Stereo-linked detector retains pick image and chord balance.
   const float knee=over<=-3?0:over>=3?over:(over+3)*(over+3)/12;
   const float targetDb=-knee*(1-1/ratio),compC=std::exp(-1.f/float(rate*.001*(targetDb<gainDb?v(Attack):v(Release))));gainDb=compC*gainDb+(1-compC)*targetDb;
   // Upward lift only while real note energy remains above the user-set floor.
   // No noise gate: unboosted quiet input always passes, rather than being cut.
   const float noteWeight=ease((levelDb-v(Floor))/16),decayWeight=ease((-20-levelDb)/28);
   const float targetLift=18*v(Sustain)*.1f*noteWeight*decayWeight,liftC=targetLift>liftDb?up:down;liftDb=liftC*liftDb+(1-liftC)*targetLift;
   // A new pick over a sustained tail lets go of the lift at once: through
   // the detector it kept most of it, and the pick went out up to 15 dB hot.
   liftDb=std::min(liftDb,std::max(0.f,-20-db(level)));
   const float dynamicsMix=v(CompMix)*.01f*v(Count+1),dynamicGain=dbGain(gainDb+liftDb+v(Makeup));
   reduction=std::max(reduction,-gainDb*v(Count+1));lift=std::max(lift,liftDb*dynamicsMix);
   for(int c=0;c<2;++c){const float y=x[size_t(c)]*(1+dynamicsMix*(dynamicGain-1));work.setSample(c,i,y);preVisual.setSample(c,i,y);dynamicsPeak=std::max(dynamicsPeak,std::abs(y));}
  }
  auto block=juce::dsp::AudioBlock<float>(work).getSubBlock(0,size_t(n));auto high=oversampling->processSamplesUp(block);
  for(size_t i=0;i<high.getNumSamples();++i){const int at=int(i/4);const float w=controls.getSample(Warmth,at)*.1f*controls.getSample(Count,at),drive=1+3*w;
   for(size_t c=0;c<2;++c){const float x=high.getSample(c,i);high.setSample(c,i,x+w*(std::tanh(x*drive)/drive-x));}}
  oversampling->processSamplesDown(block);
  for(int i=0;i<n;++i){const auto v=[&](int p){return controls.getSample(p,i);};std::array<float,2>x{};
   if(eqCounter++%16==0)for(auto& channel:eq)for(int band=0;band<5;++band)channel[size_t(band)].setParametric(band==0?0:band==4?2:1,rate,v(Freq1+band),v(eqGains[size_t(band)])*v(Count+6),v(Q1+band));
   AnalysisFrame frame;
   for(int c=0;c<2;++c){float a=work.getSample(c,i);bass[size_t(c)]=bassC*bass[size_t(c)]+(1-bassC)*a;airLow[size_t(c)]=airC*airLow[size_t(c)]+(1-airC)*a;
    a+=v(Count)*(bass[size_t(c)]*(dbGain(v(Body))-1)+(a-airLow[size_t(c)])*(dbGain(v(Air))-1));if(c==0){frame.pre=preVisual.getSample(c,i);frame.post=a;frame.inL=a;}else frame.inR=a;for(auto& band:eq[size_t(c)])a=band.tick(a);x[size_t(c)]=a;if(c==0)frame.outL=a;else frame.outR=a;}
   if(analysis)analysis->push(frame);
   const float out=dbGain(v(Output));
   for(size_t c=0;c<2;++c)x[c]=safe(x[c]*out);
   // Peak guard: instant, so nothing passes .98 (-0.18 dBFS). The lowest
   // gain asked for is held 10 ms, longer than a low E's half cycle, so a
   // held note's gain sits still instead of twitching on every cycle's
   // sampled peak (that ripple put harmonics at -31 dB on a steady tone;
   // held, -60 dB). No look-ahead, so no latency.
   const float peak=std::max(std::abs(x[0]),std::abs(x[1])),target=peak>.98f?.98f/peak:1.f;
   if(target<=guardHeld){guardHeld=target;guardHold=guardHoldSamples;}else if(guardHold>0)--guardHold;else guardHeld=target;
   guardGain=guardHeld<guardGain?guardHeld:guardRelease*guardGain+(1-guardRelease)*guardHeld;
   const float protect=1+v(Count+4)*(guardGain-1);guardReduction=std::max(guardReduction,-db(protect));
   for(size_t c=0;c<2;++c)x[c]*=protect;
   if(buffer.getNumChannels()==1){x[0]=(x[0]+x[1])*.5f;}
   for(int c=0;c<buffer.getNumChannels();++c){const float y=c<2?dry.getSample(c,i)+v(Count+5)*(x[size_t(c)]-dry.getSample(c,i)):0;buffer.setSample(c,offset+i,y);outputPeak=std::max(outputPeak,std::abs(y));}
  }
 }
}
}
