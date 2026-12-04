#include "Engine.h"
namespace aftermath {
namespace {float db(float x){return juce::Decibels::gainToDecibels(std::max(x,1e-10f),-100.f);}float gain(float d){return juce::Decibels::decibelsToGain(d);}float follow(float old,float x,float a,float r){return x+(x>old?a:r)*(old-x);} }
void Engine::bandpass(Biquad& f,float hz,float q)noexcept{double w=juce::MathConstants<double>::twoPi*std::min(double(hz),osRate*.45)/osRate,alpha=std::sin(w)/(2*q),a=1+alpha;f.b0=alpha/a;f.b1=0;f.b2=-alpha/a;f.a1=-2*std::cos(w)/a;f.a2=(1-alpha)/a;}
void Engine::prepare(double sr,int block){rate=std::clamp(sr,8000.,384000.);osRate=rate*4;maximum=std::clamp(block,32,1024);look=int(std::ceil(rate*.002))*4;
 sleeping=false;meteringActive=false;destruction.prepare(osRate);impact.prepare(osRate);for(auto& voice:noteGrit)voice.prepare(osRate);
 os=std::make_unique<juce::dsp::Oversampling<float>>(2,2,juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,true,true);os->initProcessing(size_t(maximum));os->reset();
 peakOS=std::make_unique<juce::dsp::Oversampling<float>>(2,2,juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,true,true);peakOS->initProcessing(size_t(maximum));peakOS->reset();
 delaySamples=int(std::round(os->getLatencyInSamples()))+look/4;work.setSize(2,maximum);dry.setSize(2,maximum);visual.setSize(6,maximum);
 for(auto& l:dryLine)l.assign(size_t(delaySamples+1),0);for(auto& l:lookLine)l.assign(size_t(look+1),0);
 gainLine.assign(size_t(look/2),1);gainAt=0;gainSum=double(gainLine.size());queueSize=look+3;peaks.assign(size_t(queueSize),0);times.assign(size_t(queueSize),0);head=tail=0;
 for(auto& s:smooth)s.reset(osRate,.025);for(auto& s:bandWet)s.reset(osRate,.015);for(auto& e:enabled)e.reset(osRate,.015);for(auto& v:voiceMix)v.reset(osRate,.025);bypassMix.reset(rate,.015);monoMix.reset(osRate,.025);
 eq={};detector={};weighting={};bandEnv={};actualGain={};actualWet={};envelopeAmount={};bodyLow={};biteLow={};dcIn={};dcOut={};sideLow=compEnv=compDb=levelEnv=levelDb=inputEnv=wetEnv=matchDb=postEnv=cutDb=0;limitGain=ceilingSmooth=1;corrL=corrR=corrLR=loudSum=0;counter=0;sampleIndex=0;first=true;dryAt=lookAt=0;loudAt=0;loudWindow.assign(size_t(std::ceil(rate*3)),0);
 // De Man / BS.1770 K-weighting, recalculated for the host sample rate.
 for(auto& pair:weighting){double k=std::tan(juce::MathConstants<double>::pi*1681.974450955533/rate),q=.7071752369554196,vh=std::pow(10.,3.999843853973347/20),vb=std::pow(vh,.4996667741545416),a=1+k/q+k*k;auto& f=pair[0];f.b0=(vh+vb*k/q+k*k)/a;f.b1=2*(k*k-vh)/a;f.b2=(vh-vb*k/q+k*k)/a;f.a1=2*(k*k-1)/a;f.a2=(1-k/q+k*k)/a;k=std::tan(juce::MathConstants<double>::pi*38.13547087602444/rate);q=.5003270373238773;a=1+k/q+k*k;auto& h=pair[1];h.b0=1;h.b1=-2;h.b2=1;h.a1=2*(k*k-1)/a;h.a2=(1-k/q+k*k)/a;}
 for(auto& pair:heldWeighting){double k=std::tan(juce::MathConstants<double>::pi*1681.974450955533/osRate),q=.7071752369554196,vh=std::pow(10.,3.999843853973347/20),vb=std::pow(vh,.4996667741545416),a=1+k/q+k*k;auto& f=pair[0];f.b0=(vh+vb*k/q+k*k)/a;f.b1=2*(k*k-vh)/a;f.b2=(vh-vb*k/q+k*k)/a;f.a1=2*(k*k-1)/a;f.a2=(1-k/q+k*k)/a;f.z1=f.z2=0;k=std::tan(juce::MathConstants<double>::pi*38.13547087602444/osRate);q=.5003270373238773;a=1+k/q+k*k;auto& h=pair[1];h.b0=1;h.b1=-2;h.b2=1;h.a1=2*(k*k-1)/a;h.a2=(1-k/q+k*k)/a;h.z1=h.z2=0;}
 blockLength=int(osRate*.1);heldEpoch=-1;heldBlocks=heldCount=0;heldSum=blockEnergy=0;heldLocked=false;heldDb=heldGoal=0;heldCoeff=0;
 if(analysis)analysis->rate=rate;
}
// Once a block: AUTO LEVEL's goal for the settings playing now.
void Engine::heldBlock(int samples)noexcept{
 juce::ignoreUnused(samples);
 const auto toGain=[](float loud){return std::clamp(Held::target-loud,-Held::range,Held::range);};
 const int epoch=held.epoch.load();
 if(epoch!=heldEpoch){
  // New settings. Known ones come in at their level with the switch itself;
  // unknown ones after a preset or channel switch start at their own level,
  // and after a knob keep the level they had, until the playing is heard.
  heldEpoch=epoch;heldBlocks=heldCount=0;heldSum=blockEnergy=0;heldLocked=false;
  if(held.known.load()){heldGoal=toGain(held.loudness.load());heldCoeff=heldStep(20);heldLocked=true;}
  else if(held.fresh.exchange(false)){heldGoal=0;heldCoeff=heldStep(20);}
 } else if(held.known.load()&&!heldLocked){heldGoal=toGain(held.loudness.load());heldCoeff=heldStep(400);heldLocked=true;}
 if(!held.on.load()){heldGoal=0;heldCoeff=heldStep(300);}
 else if(heldLocked&&held.known.load())heldGoal=toGain(held.loudness.load());
}
void Engine::process(juce::AudioBuffer<float>& buffer,int inputs,const Settings& setting)noexcept{juce::ScopedNoDenormals denormals;if(!os||buffer.getNumChannels()<1)return;
 for(int p=0;p<Count;++p){float v=std::clamp(setting.v[size_t(p)],parameters[size_t(p)].lo,parameters[size_t(p)].hi);if(!std::isfinite(v))v=parameters[size_t(p)].initial;if(first)smooth[size_t(p)].setCurrentAndTargetValue(v);else smooth[size_t(p)].setTargetValue(v);}
 for(int i=0;i<6;++i){float v=setting.on[size_t(i)]?1.f:0.f;if(first)enabled[size_t(i)].setCurrentAndTargetValue(v);else enabled[size_t(i)].setTargetValue(v);}
 for(int i=0;i<3;++i){float v=setting.character==i?1.f:0.f;if(first)voiceMix[size_t(i)].setCurrentAndTargetValue(v);else voiceMix[size_t(i)].setTargetValue(v);}
 for(int b=0;b<maxBands;++b){float wet=setting.bandOn[size_t(b)]?1.f:0.f;if(first)bandWet[size_t(b)].setCurrentAndTargetValue(wet);else bandWet[size_t(b)].setTargetValue(wet);}
 if(first){bypassMix.setCurrentAndTargetValue(setting.bypass?0.f:1.f);monoMix.setCurrentAndTargetValue(setting.mono?1.f:0.f);}else{bypassMix.setTargetValue(setting.bypass?0.f:1.f);monoMix.setTargetValue(setting.mono?1.f:0.f);}first=false;
 const float postA0=float(std::exp(-1./(rate*.15))),postR0=float(std::exp(-1./(rate*.65))),postSlow0=float(std::exp(-1./(rate*.7)));
 if(recalled.exchange(false))settleLeft=int(rate*.35);
 const float levelA0=coeff(150),levelR0=coeff(650),dc=float(std::exp(-2*juce::MathConstants<double>::pi*18/osRate)),corrA=float(std::exp(-1./(.3*rate)));
 if(setting.bypass&&!bypassMix.isSmoothing()&&bypassMix.getCurrentValue()==0){
  if(!sleeping){
   os->reset();peakOS->reset();destruction.reset();impact.reset();for(auto& voice:noteGrit)voice.reset();eq={};detector={};bandEnv={};actualGain={};actualWet={};envelopeAmount={};bodyLow={};biteLow={};dcIn={};dcOut={};
   // Glue, the leveler and Level Match keep where they were: from zero, an
   // un-bypass came back up to 9 dB loud while they settled (1.5 s for Level
   // Match), which a player A/B-ing hears as the rack being louder.
   sideLow=0;limitGain=ceilingSmooth=1;counter=0;sampleIndex=0;lookAt=0;
   for(auto& line:lookLine)std::fill(line.begin(),line.end(),0);std::fill(gainLine.begin(),gainLine.end(),1);gainAt=0;gainSum=double(gainLine.size());head=tail=0;
   for(auto& pair:weighting)for(auto& f:pair)f.z1=f.z2=0;
   corrL=corrR=corrLR=loudSum=0;std::fill(loudWindow.begin(),loudWindow.end(),0);loudAt=0;
   if(analysis){analysis->levelGain=analysis->matchGain=0;for(int b=0;b<maxBands;++b){analysis->dynamicGain[size_t(b)]=0;analysis->bandWet[size_t(b)]=0;}}
   sleeping=true;
  }
  const int n=buffer.getNumSamples();for(auto& v:smooth)v.skip(n*4);for(auto& v:enabled)v.skip(n*4);for(auto& v:voiceMix)v.skip(n*4);for(auto& v:bandWet)v.skip(n*4);monoMix.skip(n*4);
  for(int i=0;i<n;++i){std::array<float,2> raw{},out{};
   for(int c=0;c<2;++c){float x=buffer.getSample(inputs<2?0:c,i);if(!std::isfinite(x))x=0;raw[size_t(c)]=std::clamp(x,-32.f,32.f);auto& line=dryLine[size_t(c)];out[size_t(c)]=line[size_t(dryAt)];line[size_t(dryAt)]=raw[size_t(c)];}
   dryAt=(dryAt+1)%delaySamples;for(int c=0;c<std::min(2,buffer.getNumChannels());++c)buffer.setSample(c,i,out[size_t(c)]);
   if(analysis){analysis->peak(analysis->input,std::max(std::abs(raw[0]),std::abs(raw[1])));analysis->peak(analysis->output,std::max(std::abs(out[0]),std::abs(out[1])));}
  }
  return;
 }
 sleeping=false;
 const bool metering=analysis&&analysis->active.load(std::memory_order_relaxed);
 if(metering&&!meteringActive)peakOS->reset();
 meteringActive=metering;
 const bool heldActive=held.active.load();
 for(int at=0;at<buffer.getNumSamples();at+=maximum){int n=std::min(maximum,buffer.getNumSamples()-at);
  if(heldActive)heldBlock(n);
  const bool heldListening=heldActive&&!heldLocked&&!held.paused.load();
  for(int i=0;i<n;++i){for(int c=0;c<2;++c){float x=buffer.getSample(inputs<2?0:c,at+i);if(!std::isfinite(x))x=0;x=std::clamp(x,-32.f,32.f);work.setSample(c,i,x);visual.setSample(c,i,x);dry.setSample(c,i,dryLine[size_t(c)][size_t(dryAt)]);dryLine[size_t(c)][size_t(dryAt)]=x;}dryAt=(dryAt+1)%delaySamples;}
  auto block=juce::dsp::AudioBlock<float>(work).getSubBlock(0,size_t(n));auto up=os->processSamplesUp(block);
  float grMax=0,limitMax=0,compIn=0,compOut=0;std::array<float,Count> v{};
  std::array<float,maxBands> bandA{},bandR{};float compA=0,compR=0;
  // A preset recalled, as a footswitch does from a clean chain to a heavy
  // one: the leveler and Level Match chase the new tone in tens of
  // milliseconds for the first 350 ms, then go back to their slow, steady
  // times. At those times they took 1.5 s to arrive, and Level Match let the
  // new tone through up to 6 dB loud until they did.
  const bool settling=settleLeft>0;settleLeft=std::max(0,settleLeft-n);
  const float coeff400=coeff(settling?15.f:400.f),coeff700=coeff(settling?15.f:700.f);
  const float levelA=settling?coeff(5):levelA0,levelR=settling?coeff(40):levelR0;
  const float postA=settling?float(std::exp(-1./(rate*.005))):postA0,postR=settling?float(std::exp(-1./(rate*.04))):postR0,postSlow=settling?float(std::exp(-1./(rate*.015))):postSlow0;
  // Dynamic-band smoothing was a fixed per-sample step, so a band tracked
  // four times faster at 192 kHz than at 48 kHz. Hold the original step at
  // the 192 kHz reference internal rate and compensate elsewhere; the
  // reference case is returned exactly so 48 kHz output is unchanged.
  const float envRatio=float(192000./osRate);
  const float envSmooth=envRatio==1.f?.002f:1.f-std::pow(1.f-.002f,envRatio);
  std::array<int,Count> live{};int liveCount=0;for(int p=0;p<Count;++p){if(smooth[size_t(p)].isSmoothing())live[size_t(liveCount++)]=p;else v[size_t(p)]=smooth[size_t(p)].getTargetValue();}
  auto idle=[&](int k){return !enabled[size_t(k)].isSmoothing()&&enabled[size_t(k)].getTargetValue()==0.f;};const bool glueIdle=idle(1),densityIdle=idle(2);
  float cachedTone=-1e9f,lowA=0,highA=0,cachedCeil=1e9f,ceilingG=1,cachedRel=-1,relC=0,minSoft=1e9f;
  for(size_t i=0;i<up.getNumSamples();++i){for(int j=0;j<liveCount;++j){const int p=live[size_t(j)];v[size_t(p)]=smooth[size_t(p)].getNextValue();}std::array<float,6> e{};for(int k=0;k<6;++k)e[size_t(k)]=enabled[size_t(k)].getNextValue();float x[2]={up.getSample(0,i),up.getSample(1,i)};float inputPower=.5f*(x[0]*x[0]+x[1]*x[1]);inputEnv=follow(inputEnv,inputPower,levelA,levelR);
   const bool update=(counter++%32)==0;const bool envUpdate=update||i==0;
   const float detectorInput[2]={x[0],x[1]};
   for(int b=0;b<maxBands;++b){const auto k=size_t(b);float wet=bandWet[k].getNextValue()*e[0];
    if(wet==0&&!bandWet[k].isSmoothing()){actualGain[k]=actualWet[k]=envelopeAmount[k]=0;continue;}
    const float freq=v[size_t(freqParams[k])],q=v[size_t(qParams[k])];const int shape=setting.type[k];
    const bool dynamic=setting.dynamic[k]||shape>=EnvelopeLowCut;if(dynamic){
    float bandPeak=0;for(int c=0;c<2;++c){if(update)bandpass(detector[size_t(c)][k],freq,q);bandPeak=std::max(bandPeak,std::abs(detector[size_t(c)][k].tick(detectorInput[c])));}
    if(envUpdate){bandA[k]=coeff(v[size_t(attackParams[k])]);bandR[k]=coeff(v[size_t(releaseParams[k])]);}
    bandEnv[k]=follow(bandEnv[k],bandPeak,bandA[k],bandR[k]);}
    float amount=dynamic?std::clamp((db(bandEnv[k])-v[size_t(thresholdParams[k])])/12.f,0.f,1.f):1.f;
    envelopeAmount[k]+=envSmooth*(amount-envelopeAmount[k]);
    float desired=v[size_t(gainParams[k])]*amount;actualGain[k]+=envSmooth*(desired-actualGain[k]);
    actualWet[k]=wet*(shape>=LowCut?envelopeAmount[k]:1.f);
    if(update)for(int c=0;c<2;++c)eq[size_t(c)][k].configure(shape,setting.slope[k],osRate,freq,actualGain[k],q);
    for(int c=0;c<2;++c){float filtered=eq[size_t(c)][k].tick(x[c]);x[c]+=actualWet[k]*(filtered-x[c]);}
   }
   if(i%4==0){visual.setSample(2,int(i/4),x[0]);visual.setSample(3,int(i/4),x[1]);}
   compIn=std::max({compIn,std::abs(x[0]),std::abs(x[1])});float power=std::max(x[0]*x[0],x[1]*x[1]);if(envUpdate){compA=coeff(v[Attack]);compR=coeff(v[Release]);}compEnv=follow(compEnv,power,compA,compR);if(!glueIdle){float over=10.f*std::log10(std::max(compEnv,1e-16f))-v[Threshold];float knee=over<=-3?0:over>=3?over:(over+3)*(over+3)/12;compDb=knee*(1-1/v[Ratio]);grMax=std::max(grMax,compDb*e[1]);float wetComp=gain(-compDb+v[Makeup]);for(float& a:x)a*=1+(wetComp-1)*v[Mix]*.01f*e[1];}compOut=std::max({compOut,std::abs(x[0]),std::abs(x[1])});
   float voices[3];for(int k=0;k<3;++k)voices[k]=voiceMix[size_t(k)].getNextValue();if(v[Tone]!=cachedTone){cachedTone=v[Tone];lowA=float(1-std::exp(-2*juce::MathConstants<double>::pi*(180+v[Tone]*2.4)/osRate));highA=float(1-std::exp(-2*juce::MathConstants<double>::pi*(900+v[Tone]*30)/osRate));}
   if(densityIdle){if(i%4==0)for(int c=0;c<2;++c)visual.setSample(4+c,int(i/4),x[c]);}else for(int c=0;c<2;++c){bodyLow[size_t(c)]+=lowA*(x[c]-bodyLow[size_t(c)]);biteLow[size_t(c)]+=highA*(x[c]-biteLow[size_t(c)]);float lo=bodyLow[size_t(c)],hi=x[c]-biteLow[size_t(c)],body=v[Body]*.01f,bite=v[Bite]*.01f,colour=0;
    for(int k=0;k<3;++k){if(voices[k]==0.f)continue;float d=1+body*(k==0?2.f:5.f),h=1+bite*(k==2?9.f:4.f),bias=k==1?.10f:0;float warm=(std::tanh(d*lo+bias)-std::tanh(bias))/(1+body*.8f)-lo;float edge=k==2?float(std::atan(h*hi))/(1+bite):std::tanh(h*hi)/(1+bite*.6f);colour+=voices[k]*(body*warm+bite*(edge-hi));}
    float shaped=colour*v[DensityMix]*.01f;float dcRemoved=shaped-dcIn[size_t(c)]+dc*dcOut[size_t(c)];dcIn[size_t(c)]=shaped;dcOut[size_t(c)]=dcRemoved;x[c]+=dcRemoved*e[2];if(i%4==0)visual.setSample(4+c,int(i/4),x[c]);
   }
   // This stage only sees processed rack input: in Complete Chain that is
   // already downstream of Monolith transpose, cabinet and Revenant.
   const float mid=.5f*(x[0]+x[1]),mix=v[DestructionMix]*.01f*e[3];
   float octaveLayer=0;
   if(mix>0&&v[Strength]>0)octaveLayer=destruction.tick(mid,v[Weight],v[Grind])*v[Strength]*.01f;
   else destruction.reset();
   for(int c=0;c<2;++c){float grit=0;if(mix>0&&v[Grit]>0)grit=noteGrit[size_t(c)].tick(x[c],v[Grit]);else noteGrit[size_t(c)].reset();x[c]+=mix*(octaveLayer+grit);}
   float mono=monoMix.getNextValue(),monoSignal=.5f*(x[0]+x[1]);for(auto& a:x)a+=(monoSignal-a)*mono;
   impact.process(x[0],x[1],v[ImpactPunch],v[ImpactSustain],v[ImpactFocus],v[ImpactMix]*.01f*e[5]);
   float preGain;
   if(heldActive){
    // AUTO LEVEL: hear the playing (K-weighted, in 100 ms blocks, silence and
    // fading tails left out) until it locks; the gain only glides to its goal.
    if(heldListening){
     double power=0;for(int c=0;c<2;++c){const float w=heldWeighting[size_t(c)][1].tick(heldWeighting[size_t(c)][0].tick(x[c]));power+=double(w)*w;}
     blockEnergy+=power;
     if(++heldCount>=blockLength){
      const double energy=blockEnergy/heldCount;blockEnergy=0;heldCount=0;
      const float loud=float(-.691+10*std::log10(std::max(energy,1e-20)));
      const float sofar=heldBlocks>0?float(-.691+10*std::log10(heldSum/heldBlocks)):-100.f;
      if(!heldLocked&&loud>-60.f&&(heldBlocks<5||loud>sofar-12.f)){
       heldSum+=energy;++heldBlocks;
       const float heard=float(-.691+10*std::log10(heldSum/heldBlocks));
       if(heldBlocks>=Held::provisional&&held.on.load()){heldGoal=std::clamp(Held::target-heard,-Held::range,Held::range);heldCoeff=heldStep(heldBlocks==Held::provisional?250.f:1500.f);}
       if(heldBlocks>=Held::lock){heldLocked=true;held.learned.store(heard);held.learnedEpoch.store(heldEpoch);}
      }
     }
    }
    heldDb=heldGoal+heldCoeff*(heldDb-heldGoal);
    preGain=gain(heldDb+v[Drive]*e[4]);
   } else {
    float rmsPower=.5f*(x[0]*x[0]+x[1]*x[1]);levelEnv=follow(levelEnv,rmsPower,levelA,levelR);float rmsDb=10.f*std::log10(std::max(levelEnv,1e-16f)),levelTarget=std::clamp(-18-rmsDb,-4.f,4.f)*v[Leveler]*.01f*std::clamp((rmsDb+65)/15,0.f,1.f)*e[4];levelDb=levelTarget+coeff400*(levelDb-levelTarget);
    preGain=gain(levelDb*e[4]+v[Drive]*e[4]);
   }for(auto& a:x)a*=preGain;wetEnv=follow(wetEnv,.5f*(x[0]*x[0]+x[1]*x[1]),levelA,levelR);float matchTarget=setting.match&&inputEnv>1e-9f?std::clamp(10*std::log10((inputEnv+1e-12f)/(wetEnv+1e-12f)),0.f,12.f):0;matchDb=matchTarget+coeff700*(matchDb-matchTarget);for(auto& a:x)a*=gain(matchDb);
   // Stereo-linked two-millisecond predictive limiter at 4x. Peak deque
   // includes every sample that will arrive before the delayed current sample.
   float peak=std::max(std::abs(x[0]),std::abs(x[1]));while(head!=tail&&times[size_t(head)]<sampleIndex-look)head=(head+1)%queueSize;while(head!=tail){int back=(tail+queueSize-1)%queueSize;if(peaks[size_t(back)]>peak)break;tail=back;}peaks[size_t(tail)]=peak;times[size_t(tail)]=sampleIndex++;tail=(tail+1)%queueSize;
   if(v[Ceiling]!=cachedCeil){cachedCeil=v[Ceiling];ceilingG=gain(v[Ceiling]-1.25f);}float ceiling=ceilingG,target=std::min(1.f,ceiling/std::max(peaks[size_t(head)],1e-12f));float releaseMs=setting.autoRelease?60+180*(1-target):100;if(target<limitGain)limitGain=target;else{if(releaseMs!=cachedRel){cachedRel=releaseMs;relC=coeff(releaseMs);}limitGain=target+relC*(limitGain-target);}gainSum+=double(limitGain)-gainLine[size_t(gainAt)];gainLine[size_t(gainAt)]=limitGain;gainAt=(gainAt+1)%int(gainLine.size());float softGain=float(gainSum/double(gainLine.size()));if(e[4]==1.f){if(softGain<minSoft){minSoft=softGain;limitMax=std::max(limitMax,-db(softGain));}}else limitMax=std::max(limitMax,-db(softGain)*e[4]);
   for(int c=0;c<2;++c){float delayed=lookLine[size_t(c)][size_t(lookAt)];lookLine[size_t(c)][size_t(lookAt)]=x[c];up.setSample(c,i,delayed*(1+(softGain-1)*e[4]));}lookAt=(lookAt+1)%look;
  }
  os->processSamplesDown(block);
  if(heldActive)held.gainDb.store(heldDb);
  // Level Match, in two halves: a processed signal quieter than the input is
  // lifted before the limiter (above), one louder is brought down here, after
  // it, measured on what the limiter actually let through. Matching that
  // before the limiter undid DRIVE and hid the limiting it was meant to let
  // you compare; a cut after it can never break the ceiling.
  for(int i=0;i<n;++i){
   const float power=.5f*(work.getSample(0,i)*work.getSample(0,i)+work.getSample(1,i)*work.getSample(1,i));postEnv=follow(postEnv,power,postA,postR);
   const float cutTarget=setting.match&&inputEnv>1e-9f?std::clamp(10*std::log10((inputEnv+1e-12f)/(postEnv+1e-12f)),-12.f,0.f):0;cutDb=cutTarget+postSlow*(cutDb-cutTarget);
   if(cutDb<0){const float g=gain(cutDb);for(int c=0;c<2;++c)work.setSample(c,i,work.getSample(c,i)*g);}
  }
  for(int i=0;i<n;++i){float wet=bypassMix.getNextValue();float out[2];for(int c=0;c<2;++c){out[c]=dry.getSample(c,i)+(work.getSample(c,i)-dry.getSample(c,i))*wet;work.setSample(c,i,out[c]);if(c<buffer.getNumChannels())buffer.setSample(c,at+i,out[c]);}
   if(buffer.getNumChannels()==1)out[1]=out[0];double energy=0;for(int c=0;c<(buffer.getNumChannels()==1?1:2);++c){float weighted=weighting[size_t(c)][1].tick(weighting[size_t(c)][0].tick(out[c]));energy+=double(weighted)*weighted;}loudSum+=energy-loudWindow[loudAt];loudWindow[loudAt]=energy;loudAt=(loudAt+1)%loudWindow.size();corrL=corrA*corrL+(1-corrA)*out[0]*out[0];corrR=corrA*corrR+(1-corrA)*out[1]*out[1];corrLR=corrA*corrLR+(1-corrA)*out[0]*out[1];
   if(metering){analysis->peak(analysis->input,std::max(std::abs(visual.getSample(0,i)),std::abs(visual.getSample(1,i))));analysis->peak(analysis->output,std::max(std::abs(out[0]),std::abs(out[1])));analysis->push({visual.getSample(0,i),visual.getSample(1,i),visual.getSample(2,i),visual.getSample(3,i),out[0],out[1],visual.getSample(4,i),visual.getSample(5,i)});}
  }
  if(metering){auto trueSignal=peakOS->processSamplesUp(block);float tp=0;for(size_t i=0;i<trueSignal.getNumSamples();++i)tp=std::max({tp,std::abs(trueSignal.getSample(0,i)),std::abs(trueSignal.getSample(1,i))});analysis->peak(analysis->truePeak,tp);analysis->peak(analysis->gr,grMax);analysis->peak(analysis->limitGR,limitMax);analysis->peak(analysis->compIn,compIn);analysis->peak(analysis->compOut,compOut);analysis->lufs=float(-.691+10*std::log10(std::max(loudSum/double(loudWindow.size()),1e-10)));analysis->correlation=float(corrLR/std::sqrt(std::max(corrL*corrR,1e-20)));analysis->levelGain=heldActive?heldDb:levelDb;analysis->matchGain=matchDb+cutDb;for(int b=0;b<maxBands;++b){analysis->dynamicGain[size_t(b)]=actualGain[size_t(b)];analysis->bandWet[size_t(b)]=actualWet[size_t(b)];}}
 }
}
}
