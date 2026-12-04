#pragma once
inline void checkDestruction(){
 Settings neutral;neutral.on.fill(false);
 auto tone=[](double t){float x=.2f*float(std::sin(juce::MathConstants<double>::twoPi*80*t));return std::pair{x,x};};
 auto magnitude=[](const std::vector<float>& data,double rate,double hz){double real=0,imag=0;size_t start=size_t(rate*.5);for(size_t i=start;i<data.size();++i){double angle=juce::MathConstants<double>::twoPi*hz*double(i)/rate;real+=data[i]*std::cos(angle);imag+=data[i]*std::sin(angle);}return 2*std::hypot(real,imag)/double(data.size()-start);};
 for(double rate:{44100.,48000.,96000.}){
  auto dry=render(neutral,rate,96,1,tone);
  auto effect=neutral;effect.on[3]=true;effect.v[Weight]=100;effect.v[Grind]=0;
  auto zero=render(effect,rate,256,1,tone);check(dry.latency==zero.latency,"Destruction adds latency");
  for(size_t i=0;i<dry.l.size();++i)check(std::abs(dry.l[i]-zero.l[i])<1e-6,"Zero Strength is not dry");
  effect.v[Strength]=100;auto full=render(effect,rate,96,1,tone),partition=render(effect,rate,256,1,tone);
  effect.v[Strength]=50;auto half=render(effect,rate,96,1,tone);
  const double sub=magnitude(full.l,rate,40),halfSub=magnitude(half.l,rate,40);
  check(sub>.015&&sub>magnitude(dry.l,rate,40)*50,"Missing octave-down undertone");
  check(std::abs(halfSub/sub-.5)<.02,"Strength is not a parallel blend");
  for(size_t i=0;i<full.l.size();++i){check(std::abs(full.l[i]-partition.l[i])<1e-6,"Destruction depends on block size");check(full.l[i]==full.r[i],"Mono Destruction creates stereo differences");}
  auto stop=[](double t){float x=t<.4?.2f*float(std::sin(juce::MathConstants<double>::twoPi*80*t)):0.f;return std::pair{x,x};};
  auto tail=render(effect,rate,96,1,stop);check(power(tail.l,size_t(rate*.8))<1e-10,"Destruction drones after input stops");
  effect.on[3]=false;auto off=render(effect,rate,96,1,tone);for(size_t i=0;i<dry.l.size();++i)check(off.l[i]==dry.l[i],"Bypassed Destruction changes signal");
  std::cout<<"Destruction "<<rate<<" Hz: sub="<<sub<<", latency="<<full.latency<<", active CPU="<<full.elapsed*100<<"%, baseline CPU="<<dry.elapsed*100<<"%\n";
 }
 auto effect=neutral;effect.on[3]=true;effect.v[Strength]=100;effect.v[Weight]=0;effect.v[Grind]=100;
 auto grit=render(effect,48000,128,1,tone);check(magnitude(grit.l,48000,240)>.001,"Grind adds no low harmonic texture");
 effect.on[4]=true;effect.v[Weight]=100;effect.v[Drive]=18;
 auto limited=render(effect,48000,96,.2,tone);check(truePeak(limited.l)<=std::pow(10.,-.99/20),"Destruction exceeds Finish ceiling");
 // Compare mono and stereo inputs, including cancellation of the center layer.
 auto anti=render(effect,48000,96,.2,[](double t){float x=.2f*float(std::sin(t*502.6548246));return std::pair{x,-x};});
 for(size_t i=0;i<anti.l.size();++i)check(std::abs(anti.l[i]+anti.r[i])<1e-6,"Destruction damages antiphase stereo");
 // Mid-stream automation must remain smooth and allocate nothing.
 {Engine engine;engine.prepare(48000,128);juce::AudioBuffer<float> buffer(2,128);Settings state=neutral;state.on[3]=true;float previous=0,maxStep=0;
  for(int block=0;block<750;++block){if(block==120)state.v[Strength]=100;if(block==240){state.v[Grind]=100;state.v[Grit]=100;}if(block==360)state.on[3]=false;if(block==480){state.on[3]=true;state.v[DestructionMix]=0;}if(block==600)state.v[DestructionMix]=100;
   for(int i=0;i<128;++i){auto [l,r]=tone(double(block*128+i)/48000);buffer.setSample(0,i,l);buffer.setSample(1,i,r);}tracking=true;engine.process(buffer,2,state);tracking=false;
   for(int i=0;i<128;++i){float x=buffer.getSample(0,i);check(std::isfinite(x),"Destruction automation produced invalid output");maxStep=std::max(maxStep,std::abs(x-previous));previous=x;}
  }check(maxStep<.04f,"Destruction automation clicks");
 }
 // Grit works on the current note alone: harmonics, no new sub-octave.
 for(double rate:{44100.,48000.,96000.}){
  auto s=neutral;s.on[3]=true;s.v[Strength]=0;s.v[Grit]=100;
  auto gritOnly=render(s,rate,96,1,tone);auto partition=render(s,rate,256,1,tone);
  const auto fundamental=magnitude(gritOnly.l,rate,80),third=magnitude(gritOnly.l,rate,240),octave=magnitude(gritOnly.l,rate,40);
  std::cout<<"Grit spectrum "<<rate<<": fundamental="<<fundamental<<" third="<<third<<" sub="<<octave<<"\n";
  check(third>.002&&fundamental>.1,"Grit lacks saturation or loses the played note");
  check(octave<fundamental*.005,"Grit adds an unwanted lower octave");
  for(size_t i=0;i<gritOnly.l.size();++i)check(std::abs(gritOnly.l[i]-partition.l[i])<1e-6,"Grit depends on block size");
  s.v[DestructionMix]=0;auto dry=render(s,rate,96,1,tone);auto baseline=render(neutral,rate,96,1,tone);
  for(size_t i=0;i<dry.l.size();++i)check(dry.l[i]==baseline.l[i],"Zero overall Mix is not dry");
  s.v[DestructionMix]=50;auto half=render(s,rate,96,1,tone);
  for(size_t i=0;i<half.l.size();++i)check(std::abs(half.l[i]-(baseline.l[i]+gritOnly.l[i])*.5f)<2e-6,"Grit Mix is not parallel");
  auto stop=[](double t){float x=t<.3?.2f*float(std::sin(juce::MathConstants<double>::twoPi*80*t)):0.f;return std::pair{x,x};};
  auto silence=render(s,rate,96,1,stop);check(power(silence.l,size_t(rate*.8))<1e-12,"Grit drones after the note ends");
 }
 // Input frequency determines the lower octave, even after transposition.
 for(double hz:{40.,60.,80.,120.}){
  auto s=neutral;s.on[3]=true;s.v[Strength]=100;s.v[Weight]=100;s.v[Grind]=0;
  auto shifted=render(s,48000,128,1,[hz](double t){float x=.2f*float(std::sin(juce::MathConstants<double>::twoPi*hz*t));return std::pair{x,x};});
  check(magnitude(shifted.l,48000,hz*.5)>.01,"Octave does not follow the actual input note");
 }
 check(allocations==0,"Destruction allocates on audio thread");
 std::cout<<"PASS: Destruction subharmonic, grind, strength, dry/bypass, decay, mono compatibility, limiter, rates, blocks, latency and allocations\n";
}
