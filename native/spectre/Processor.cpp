#include "Processor.h"
#include "Editor.h"
using namespace spectre;

juce::AudioProcessorValueTreeState::ParameterLayout SpectreProcessor::layout(){
 juce::AudioProcessorValueTreeState::ParameterLayout l;
 const auto knob=[&](int i){const auto& p=parameters[size_t(i)];l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,1},p.name,juce::NormalisableRange<float>{p.lo,p.hi,p.step,p.skew},p.initial,juce::AudioParameterFloatAttributes().withLabel(p.unit)));};
 const auto toggle=[&](const char* id,const char* name){l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id,1},name,false));};
 // BANSHEE and DOPPEL, then PHANTOM's controls appended after them, so the
 // first two pedals' host indexes never move.
 for(int i=0;i<=Output;++i)knob(i);
 toggle(switches[0],switchNames[0]);toggle(switches[1],switchNames[1]);
 juce::StringArray modes;for(auto* m:modeTitles)modes.add(m);
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"swellMode",1},"Banshee mode",modes,Swell));
 toggle("bypass","Bypass");
 for(int i=FilterSens;i<=FilterMix;++i)knob(i);
 toggle(switches[2],switchNames[2]);
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"filterMode",1},"Phantom filter",juce::StringArray{"Low-pass","Band-pass","High-pass"},1));
 toggle("filterDown","Phantom sweeps down");toggle("filterWah","Phantom follows the treadle");
 // AUTO, appended last.
 for(int i=AutoSpeed;i<Count;++i)knob(i);
 juce::StringArray sources{"Pedal","Cycle","Pick","Swell","Follow"},shapes{"Sine","Triangle","Ramp up","Ramp down","Square","Random"};
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"autoSource",1},"Auto",sources,0));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"autoShape",1},"Auto shape",shapes,0));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"autoSync",1},"Auto sync",true));
 // BANSHEE's STEADY footswitch: latched at full, whatever the treadle or AUTO does.
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"swellSteady",1},"Banshee steady",false));
 return l;
}

SpectreProcessor::SpectreProcessor(bool hostedInChain)
 :AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)
  // The sidechain: the dry guitar for AUTO's and PHANTOM's ears (Logic's Side Chain menu).
  .withInput("Sidechain",juce::AudioChannelSet::stereo(),false)),
  inChain(hostedInChain),
  state(*this,nullptr,"SPECTRE",layout()){
 for(int i=0;i<Count;++i)values[size_t(i)]=state.getRawParameterValue(parameters[size_t(i)].id);
 for(size_t i=0;i<switches.size();++i)toggles[i]=state.getRawParameterValue(switches[i]);
 swellMode=state.getRawParameterValue("swellMode");bypass=state.getRawParameterValue("bypass");
 filterMode=state.getRawParameterValue("filterMode");filterDown=state.getRawParameterValue("filterDown");filterWah=state.getRawParameterValue("filterWah");
 autoSource=state.getRawParameterValue("autoSource");autoShape=state.getRawParameterValue("autoShape");autoSync=state.getRawParameterValue("autoSync");swellSteady=state.getRawParameterValue("swellSteady");
}

bool SpectreProcessor::isBusesLayoutSupported(const BusesLayout& l)const{
 auto in=l.getMainInputChannelSet(),out=l.getMainOutputChannelSet();
 return(in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo())
      &&(out==in||(in==juce::AudioChannelSet::mono()&&out==juce::AudioChannelSet::stereo()))
      &&(l.inputBuses.size()<2||l.inputBuses[1].isDisabled()||l.inputBuses[1]==juce::AudioChannelSet::mono()||l.inputBuses[1]==juce::AudioChannelSet::stereo());
}

void SpectreProcessor::prepareToPlay(double sr,int n){
 engine.prepare(sr,std::max(32,n));
 keyBuffer.setSize(2,std::max(8192,n));   // room for a bigger block than promised: no allocation while playing
 setLatencySamples(engine.latency());
}

Settings SpectreProcessor::settings()const{
 Settings s;
 for(int i=0;i<Count;++i)s.value[size_t(i)]=values[size_t(i)]->load();
 for(size_t i=0;i<switches.size();++i)s.on[i]=toggles[i]->load()>.5f;
 s.swellMode=int(swellMode->load());s.bypass=bypass->load()>.5f;
 s.steady=swellSteady->load()>.5f;s.rise=riseHeld.load();
 s.filterMode=int(filterMode->load());s.filterDown=filterDown->load()>.5f;s.filterWah=filterWah->load()>.5f;
 s.autoSource=int(autoSource->load());s.autoShape=int(autoShape->load());s.autoSync=autoSync->load()>.5f;
 return s;
}

void SpectreProcessor::setTreadle(float percent){
 if(auto* p=state.getParameter("treadle")){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(0.f,100.f,percent)));p->endChangeGesture();}
}
// TAP: the tempo from the last taps, if they came steadily (a pause of two
// seconds starts again).
void SpectreProcessor::tap(){
 const double now=juce::Time::getMillisecondCounterHiRes()*.001;
 if(!taps.empty()&&now-taps.back()>2)taps.clear();
 // A switch's bounce or a double click is no tap: 240 BPM, the fastest
 // tempo there is, is 250 ms a beat.
 if(!taps.empty()&&now-taps.back()<.15)return;
 taps.push_back(now);if(taps.size()>5)taps.erase(taps.begin());
 if(taps.size()<2)return;
 const double bpm=60.*double(taps.size()-1)/(taps.back()-taps.front());
 if(auto* p=state.getParameter("tempo")){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(float(juce::jlimit(40.,240.,bpm))));p->endChangeGesture();}
}
void SpectreProcessor::postExpression(){const float v=pendingTreadle.exchange(-1);if(v>=0)setTreadle(v);}
void SpectreProcessor::Poster::timerCallback(){owner.postExpression();}

void SpectreProcessor::readExpression(const juce::MidiBuffer& midi) noexcept {
 for(const auto event:midi){
  const auto m=event.getMessage();
  if(!m.isController())continue;
  const int cc=m.getControllerNumber();
  if(learning.exchange(false))expressionCC=cc;
  if(cc!=expressionCC.load())continue;
  const int value=m.getControllerValue();
  lastExpression=value;
  heldTreadle=float(value)*100.f/127.f;heldBlocks=0;
  pendingTreadle=heldTreadle;
 }
}

spectre::Settings SpectreProcessor::blockSettings(juce::MidiBuffer& m,bool off,int samples){
 readExpression(m);m.clear();
 auto s=settings();s.bypass|=off;
 // The host's tempo and, while its transport runs, where in the bar we are.
 if(auto* head=getPlayHead())if(const auto position=head->getPosition()){
  if(const auto bpm=position->getBpm())s.hostBpm=*bpm;
  if(const auto ppq=position->getPpqPosition())s.hostPpq=*ppq;
  s.hostPlaying=position->getIsPlaying()&&position->getPpqPosition().hasValue();
 }
 // The pedal's own value until the parameter has caught up with it (or a
 // quarter second has passed, so a hand on the treadle always wins).
 if(heldTreadle>=0){
  if(std::abs(s.value[Treadle]-heldTreadle)<.05f||(heldBlocks+=samples)>int(getSampleRate()*.25))heldTreadle=-1;
  else s.value[Treadle]=heldTreadle;
 }
 return s;
}

void SpectreProcessor::publish() noexcept {
 inPeak=engine.inputPeak;outPeak=engine.outputPeak;
 swellAmount=engine.swellAmount;swellGain=engine.swellGain;ambiencePeak=engine.ambiencePeak;decayNow=engine.decayNow;frozen=engine.frozen;doppelShift=engine.doppelShift;lagMs=engine.delayMilliseconds;
 bansheeActive=engine.bansheeActive;doppelActive=engine.doppelActive;
 phantomActive=engine.phantomActive;filterHz=engine.filterHz;filterSweep=engine.filterSweep;
 keyActive=engine.keyActive;treadleNow=engine.treadleNow;picks=engine.picks;tempoNow=float(engine.tempoNow);tempoLocked=engine.tempoLocked;tempoFromHost=engine.tempoFromHost;
}

void SpectreProcessor::run(juce::AudioBuffer<float>& b,juce::MidiBuffer& m,bool off,const juce::AudioBuffer<float>* given){
 const auto s=blockSettings(m,off,b.getNumSamples());
 // The main bus alone goes through the board; the sidechain, if the host
 // enabled one, is only listened to.
 const int mainIn=getMainBusNumInputChannels(),mainOut=getMainBusNumOutputChannels();
 juce::AudioBuffer<float> board(b.getArrayOfWritePointers(),std::max(mainIn,mainOut),b.getNumSamples());
 // Copied first: with a mono input its channels share the buffer with the board's output.
 bool keyed=false;
 if(given!=nullptr&&given->getNumChannels()>0&&given->getNumSamples()>=b.getNumSamples()){
  keyBuffer.setSize(given->getNumChannels(),b.getNumSamples(),false,false,true);
  for(int c=0;c<given->getNumChannels();++c)keyBuffer.copyFrom(c,0,*given,c,0,b.getNumSamples());
  keyed=true;
 } else if(getBusCount(true)>1&&getBus(true,1)->isEnabled()){
  const auto side=getBusBuffer(b,true,1);
  if(side.getNumChannels()>0){
   keyBuffer.setSize(side.getNumChannels(),b.getNumSamples(),false,false,true);
   for(int c=0;c<side.getNumChannels();++c)keyBuffer.copyFrom(c,0,side,c,0,b.getNumSamples());
   keyed=true;}
 }
 engine.process(board,mainIn,s,keyed?&keyBuffer:nullptr);
 publish();
}

void SpectreProcessor::beginRouted(int samples,juce::MidiBuffer& m,const juce::AudioBuffer<float>* key,bool off){
 routed=blockSettings(m,off,samples);
 engine.begin(samples,routed,key!=nullptr&&key->getNumChannels()>0&&key->getNumSamples()>=samples?key:nullptr);
}
void SpectreProcessor::runRouted(juce::AudioBuffer<float>& b,const int* pedals,int count,bool firstGroup,bool lastGroup){
 engine.run(b,b.getNumChannels(),pedals,count,firstGroup,lastGroup);
}
void SpectreProcessor::finishRouted(){engine.finish();publish();}

void SpectreProcessor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,false);}
void SpectreProcessor::processInChain(juce::AudioBuffer<float>& b,juce::MidiBuffer& m,const juce::AudioBuffer<float>* key,bool bypassed){run(b,m,bypassed,key);}
void SpectreProcessor::processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,true);}
juce::AudioProcessorParameter* SpectreProcessor::getBypassParameter()const{return state.getParameter("bypass");}

void SpectreProcessor::setCurrentProgram(int i){
 if(i<0||i>=getNumPrograms())return;
 setUserPresetName({});
 const auto s=preset(i);
 const auto set=[&](const char* id,float value){auto* p=state.getParameter(id);if(!p)return;p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(value));p->endChangeGesture();};
 for(int p=0;p<Count;++p)set(parameters[size_t(p)].id,s.value[size_t(p)]);
 for(size_t p=0;p<switches.size();++p)set(switches[p],s.on[p]?1.f:0.f);
 set("swellMode",float(s.swellMode));set("bypass",0);
 set("filterMode",float(s.filterMode));set("filterDown",s.filterDown?1.f:0.f);set("filterWah",s.filterWah?1.f:0.f);
 set("autoSource",float(s.autoSource));set("autoShape",float(s.autoShape));set("autoSync",s.autoSync?1.f:0.f);set("swellSteady",s.steady?1.f:0.f);
 program=i;
}

void SpectreProcessor::getStateInformation(juce::MemoryBlock& b){
 auto t=state.copyState();
 t.setProperty("userPresetName",getUserPresetName(),nullptr);
 t.setProperty("program",program.load(),nullptr);
 t.setProperty("expressionCC",expressionCC.load(),nullptr);
 t.setProperty("schema",1,nullptr);
 copyXmlToBinary(*t.createXml(),b);
}

void SpectreProcessor::setStateInformation(const void* data,int n){
 if(n<=0||n>1024*1024)return;
 auto xml=getXmlFromBinary(data,n);
 if(!xml||!xml->hasTagName("SPECTRE"))return;
 auto t=juce::ValueTree::fromXml(*xml);
 auto clean=state.copyState();
 for(auto child:clean)if(auto* p=state.getParameter(child.getProperty("id").toString()))child.setProperty("value",p->convertFrom0to1(p->getDefaultValue()),nullptr);
 // Validate the whole snapshot before replacing anything, and tolerate fields
 // a future version might add.
 for(const auto& child:t)if(child.hasType("PARAM")){
  auto id=child.getProperty("id").toString();
  auto* p=state.getParameter(id);if(!p)continue;
  if(!child.hasProperty("value"))return;
  const float value=float(child.getProperty("value"));
  if(!std::isfinite(value))return;
  auto target=clean.getChildWithProperty("id",id);
  if(target.isValid())target.setProperty("value",p->convertFrom0to1(std::clamp(p->convertTo0to1(value),0.f,1.f)),nullptr);
 }
 state.replaceState(clean);
 setUserPresetName(xml->getStringAttribute("userPresetName"));
 program=juce::jlimit(0,getNumPrograms()-1,int(t.getProperty("program",0)));
 expressionCC=juce::jlimit(-1,127,int(t.getProperty("expressionCC",11)));
}

juce::AudioProcessorEditor* SpectreProcessor::createEditor(){return new SpectreEditor(*this);}
#ifndef JEDIPALM_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new SpectreProcessor();}
#endif
