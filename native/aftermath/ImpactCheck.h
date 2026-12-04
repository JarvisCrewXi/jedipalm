#pragma once
inline void checkImpact(){
 Settings neutral;neutral.on.fill(false);
 // Saturated low-D riff with a decaying palm-muted envelope and silence between hits.
 Signal riff=[](double t){double p=std::fmod(t,.42);float x=p<.32?float(.16*std::tanh(7*std::sin(t*6.28318530718*73.416))*std::exp(-p*11)):0;return std::pair{x,-.6f*x};};
 auto window=[](const Render& r,double rate,double start,double stop){double sum=0;for(size_t i=size_t(start*rate)+size_t(r.latency);i<size_t(stop*rate)+size_t(r.latency);++i)sum+=r.l[i]*r.l[i];return sum;};
 for(double rate:{44100.,48000.,96000.}){
  auto dry=render(neutral,rate,96,1.3,riff);auto state=neutral;state.on[5]=true;
  auto zero=render(state,rate,257,1.3,riff);
  for(size_t i=0;i<dry.l.size();++i)check(std::abs(dry.l[i]-zero.l[i])<1e-6,"Neutral Impact changes old presets");
  state.v[ImpactPunch]=100;auto punch=render(state,rate,96,1.3,riff);state.v[ImpactPunch]=-100;auto softened=render(state,rate,96,1.3,riff);
  const double boost=10*std::log10(window(punch,rate,.42,.44)/window(dry,rate,.42,.44));
  check(boost>1,"Impact attack not audible on saturated low riff");check(window(softened,rate,.42,.44)<window(dry,rate,.42,.44)*.8,"Negative Punch does not soften attack");
  state.v[ImpactPunch]=0;state.v[ImpactSustain]=100;auto bloom=render(state,rate,96,1.3,riff);state.v[ImpactSustain]=-100;auto tight=render(state,rate,96,1.3,riff);
  check(window(bloom,rate,.57,.69)>window(dry,rate,.57,.69)*1.3,"Positive Sustain does not lift decay");check(window(tight,rate,.57,.69)<window(dry,rate,.57,.69)*.7,"Negative Sustain does not tighten decay");
  auto partition=render(state,rate,257,1.3,riff);for(size_t i=0;i<tight.l.size();++i){check(std::abs(tight.l[i]-partition.l[i])<1e-6,"Impact depends on block size");check(std::abs(tight.r[i]+.6f*tight.l[i])<1e-5,"Impact shifts stereo balance");}
  check(punch.latency==dry.latency&&tight.latency==dry.latency,"Impact adds latency");
  state.v[ImpactMix]=0;auto mixZero=render(state,rate,96,1.3,riff);state.v[ImpactMix]=100;state.on[5]=false;auto off=render(state,rate,96,1.3,riff);
  for(size_t i=0;i<dry.l.size();++i)check(dry.l[i]==mixZero.l[i]&&dry.l[i]==off.l[i],"Impact bypass or zero Mix changes input");
  std::cout<<"Impact saturated low D "<<rate<<" Hz: attack lift "<<boost<<" dB; latency unchanged "<<dry.latency<<" samples\n";
 }
 auto state=neutral;state.on[5]=true;state.v[ImpactPunch]=85;state.v[ImpactSustain]=-60;state.v[ImpactFocus]=0;auto low=render(state,48000,96,1.3,riff);state.v[ImpactFocus]=100;auto high=render(state,48000,96,1.3,riff);double delta=0;for(size_t i=0;i<low.l.size();++i)delta+=std::abs(low.l[i]-high.l[i]);check(delta>1,"Focus has no audible detector effect");
 state.on[4]=true;state.v[ImpactSustain]=100;state.v[Drive]=12;auto limited=render(state,48000,96,.3,riff);check(truePeak(limited.l)<=std::pow(10.,-.99/20),"Impact bypasses final true peak limiter");
 {Engine engine;engine.prepare(48000,96);juce::AudioBuffer<float> buffer(2,96);Settings live=neutral;live.on[5]=true;float previous=0,maxStep=0;
  for(int block=0;block<600;++block){if(block%75==0){live.v[ImpactPunch]=(block/75)%2?100.f:-100.f;live.v[ImpactSustain]=-live.v[ImpactPunch];live.v[ImpactFocus]=float((block/75)%2)*100;live.v[ImpactMix]=block==300?0:100;live.on[5]=block!=450;}
   for(int i=0;i<96;++i){float x=.05f*std::sin(float(block*96+i)*.0096f);buffer.setSample(0,i,x);buffer.setSample(1,i,x);}tracking=true;engine.process(buffer,2,live);tracking=false;
   for(int i=0;i<96;++i){float x=buffer.getSample(0,i);check(std::isfinite(x),"Impact automation not finite");maxStep=std::max(maxStep,std::abs(x-previous));previous=x;}}
  check(maxStep<.008f,"Impact live automation causes a discontinuity");}
 std::cout<<"PASS: Impact attack/decay, neutral, dry mix, bypass, Focus, stereo linkage, rates/blocks and final limiter\n";
}
