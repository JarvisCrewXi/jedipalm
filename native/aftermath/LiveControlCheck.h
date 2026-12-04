#pragma once
// Exercise installed plug-in parameters while its stream stays prepared/running.
inline void checkLiveControls(juce::AudioPluginFormatManager& formats,const juce::PluginDescription& description){
 for(int channels:{1,2}){
  juce::String error;auto p=formats.createPluginInstance(description,48000,128,error);check(bool(p),error.toRawUTF8());
  auto layout=p->getBusesLayout();layout.inputBuses.set(0,juce::AudioChannelSet::canonicalChannelSet(channels));layout.outputBuses.set(0,juce::AudioChannelSet::canonicalChannelSet(channels));check(p->setBusesLayout(layout),"Live channel layout rejected");
  auto set=[&](const char* name,float normalised){for(auto* v:p->getParameters())if(v->getName(100)==name){v->setValueNotifyingHost(normalised);return;}throw std::runtime_error(std::string("Missing control: ")+name);};
  auto neutral=[&]{for(auto* name:{"Sculpt enabled","Glue enabled","Density enabled","Destruction enabled","Finish enabled","Bypass","Level match","Mono check"})set(name,0);};
  neutral();p->prepareToPlay(48000,128);long long cursor=0;
  struct Reading{double rms=0,side=0;std::vector<float> samples;};
  auto stream=[&](float amplitude){Reading r;juce::AudioBuffer<float> b(channels,128);juce::MidiBuffer midi;double energy=0,side=0;int count=0;
   for(int block=0;block<1125;++block){for(int i=0;i<128;++i){double t=double(cursor+i)/48000;for(int c=0;c<channels;++c)b.setSample(c,i,amplitude*float(std::sin(juce::MathConstants<double>::twoPi*(c?330:440)*t)));}cursor+=128;p->processBlock(b,midi);if(block>=750)for(int i=0;i<128;++i){float l=b.getSample(0,i),right=channels==2?b.getSample(1,i):l;check(std::isfinite(l)&&std::isfinite(right),"Live control produces nonfinite audio");energy+=l*l;side+=(l-right)*(l-right)*.25;count++;r.samples.push_back(l);}}
   r.rms=std::sqrt(energy/count);r.side=std::sqrt(side/count);return r;};
  auto dbChange=[](const Reading& a,const Reading& b){return 20*std::log10(a.rms/b.rms);};
  set("Glue enabled",1);set("Ratio",0);set("Parallel mix",1);set("Makeup",.5f);auto zero=stream(.1f);set("Makeup",0);auto minus=stream(.1f);set("Makeup",1);auto plus=stream(.1f);
  std::cout<<description.pluginFormatName<<" / "<<channels<<"ch live Makeup -12: "<<dbChange(minus,zero)<<" dB; +12: "<<dbChange(plus,zero)<<" dB\n";
  check(std::abs(dbChange(minus,zero)+12)<.1&&std::abs(dbChange(plus,zero)-12)<.1,"Makeup does not respond during live stream");
  set("Threshold",0);set("Ratio",1.f/9);set("Parallel mix",.5f);set("Makeup",.5f);auto parallelZero=stream(.1f);set("Makeup",0);auto parallelMinus=stream(.1f);set("Makeup",1);auto parallelPlus=stream(.1f);
  std::cout<<"Current Glue style (-48 threshold / 2:1 / 50% mix), Makeup -12 vs 0: "<<dbChange(parallelMinus,parallelZero)<<" dB; +12 vs 0: "<<dbChange(parallelPlus,parallelZero)<<" dB\n";
  neutral();set("Density enabled",1);set("Body",1);set("Bite",1);set("Density mix",0);auto clean=stream(.1f);set("Density mix",1);auto colour=stream(.1f);double delta=0;for(size_t i=0;i<clean.samples.size();++i)delta+=std::pow(colour.samples[i]-clean.samples[i],2);double relative=std::sqrt(delta/clean.samples.size())/clean.rms;std::cout<<"Density live wet/dry difference: "<<20*std::log10(relative)<<" dB relative to dry\n";check(relative>.05,"Density does not respond during live stream");
  neutral();set("Destruction enabled",1);set("Strength",0);set("Destruction Mix",1);set("Grit",0);auto original=stream(.3f);set("Grit",1);auto gnarly=stream(.3f);double gritDelta=0;for(size_t i=0;i<original.samples.size();++i)gritDelta+=std::pow(original.samples[i]-gnarly.samples[i],2);check(std::sqrt(gritDelta/original.samples.size())>.001,"Grit does not respond during live stream");

  neutral();set("Finish enabled",1);set("Limit drive",0);set("Ceiling",float(11/11.9));set("Leveler",0);auto unlevelled=stream(.02f);set("Leveler",1);auto levelled=stream(.02f);std::cout<<"Leveler live weak-signal lift: "<<dbChange(levelled,unlevelled)<<" dB\n";check(dbChange(levelled,unlevelled)>3.8&&dbChange(levelled,unlevelled)<4.1,"Leveler does not respond during live stream");
  set("Leveler",0);auto highCeiling=stream(.6f);set("Ceiling",0);auto lowCeiling=stream(.6f);std::cout<<"Ceiling -1 -> -12: "<<dbChange(lowCeiling,highCeiling)<<" dB\n";check(dbChange(lowCeiling,highCeiling)<-7,"Ceiling does not respond during live stream");
  p->releaseResources();
 }
 std::cout<<"PASS: live parameter changes in installed mono and stereo instances, without stopping or re-preparing the stream\n";
}
