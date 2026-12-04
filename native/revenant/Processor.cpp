#include "Processor.h"
#include "Editor.h"
using namespace revenant;

juce::AudioProcessorValueTreeState::ParameterLayout RevenantProcessor::layout(){
 juce::AudioProcessorValueTreeState::ParameterLayout l;
 const auto knob=[&](int i,int version=1){const auto& p=parameters[size_t(i)];l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,version},p.name,juce::NormalisableRange<float>{p.lo,p.hi,p.step,p.skew},p.initial,juce::AudioParameterFloatAttributes().withLabel(p.unit)));};
 for(int i=0;i<LegacyCount;++i)knob(i);
 // The (now retired) tuner starts disengaged: a board that mutes the moment it
 // loads is a support ticket, not a feature.
 const bool initial[5]={false,false,false,false,false};
 for(size_t i=0;i<5;++i)l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{switches[i],1},switchNames[i],initial[i]));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"chorusMode",1},"Chorus voicing",juce::StringArray{"Vintage","Lush","Dimension"},0));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"flangerMode",1},"Flanger voicing",juce::StringArray{"Jet","Through zero","Barber pole"},0));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"tremMode",1},"Tremolo voicing",juce::StringArray{"Optical","Bias","Harmonic"},0));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"delayMode",1},"Delay voicing",juce::StringArray{"Analog","Tape","Digital"},0));
 juce::StringArray divisionList;for(auto* d:divisionNames)divisionList.add(d);
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"tremDiv",1},"Tremolo division",divisionList,1));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"delayDiv",1},"Delay division",divisionList,1));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"tunerDisplay",1},"Tuner display (retired)",juce::StringArray{"Needle","Needle (legacy)"},0));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"tremSync",1},"Tremolo tempo sync",false));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"delaySync",1},"Delay tempo sync",false));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"delayPing",1},"Ping-pong repeats (retired)",false));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"tunerMute",1},"Tuner mute (retired)",true));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass",1},"Bypass",false));
 l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"tapBpm",1},"Tapped tempo",juce::NormalisableRange<float>{40.f,260.f,.1f},120.f,juce::AudioParameterFloatAttributes().withLabel(" BPM")));
 for(int i=LegacyCount;i<VelvetEnd;++i)knob(i);
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"velvetMode",1},"Velvet mode (retired)",true));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"velvetOn",1},"Velvet",false));
 // V3: Wraith, appended so every earlier host parameter keeps its index, and
 // version 2 so AU hosts list it after everything an earlier session knew.
 for(int i=VelvetEnd;i<WraithEnd;++i)knob(i,2);
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"wraithMode",2},"Wraith mode",juce::StringArray{wraithModes[0],wraithModes[1],wraithModes[2]},0));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"wraithFreeze",2},"Wraith freeze",false));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"wraithDuck",2},"Wraith duck",false));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"wraithOn",2},"Wraith",false));
 return l;
}

RevenantProcessor::RevenantProcessor(bool hostedInChain)
 :AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),
  inChain(hostedInChain),
  state(*this,nullptr,"REVENANT",layout()){
 for(int i=0;i<Count;++i)values[size_t(i)]=state.getRawParameterValue(parameters[size_t(i)].id);
 for(size_t i=0;i<switches.size();++i)toggles[i]=state.getRawParameterValue(switches[i]);
 chorusMode=state.getRawParameterValue("chorusMode");flangerMode=state.getRawParameterValue("flangerMode");
 tremMode=state.getRawParameterValue("tremMode");delayMode=state.getRawParameterValue("delayMode");
 tremDiv=state.getRawParameterValue("tremDiv");delayDiv=state.getRawParameterValue("delayDiv");
 tunerDisplay=state.getRawParameterValue("tunerDisplay");tremSync=state.getRawParameterValue("tremSync");
 delaySync=state.getRawParameterValue("delaySync");delayPing=state.getRawParameterValue("delayPing");
 tunerMute=state.getRawParameterValue("tunerMute");bypass=state.getRawParameterValue("bypass");
 tapBpm=state.getRawParameterValue("tapBpm");
 wraithMode=state.getRawParameterValue("wraithMode");wraithFreeze=state.getRawParameterValue("wraithFreeze");
 wraithDuck=state.getRawParameterValue("wraithDuck");
}

bool RevenantProcessor::isBusesLayoutSupported(const BusesLayout& l)const{
 auto in=l.getMainInputChannelSet(),out=l.getMainOutputChannelSet();
 return(in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo())
      &&(out==in||(in==juce::AudioChannelSet::mono()&&out==juce::AudioChannelSet::stereo()));
}

void RevenantProcessor::prepareToPlay(double sr,int n){
 engine.analysis=&analysis;analysis.rate=sr;engine.prepare(sr,std::max(32,n));
 setLatencySamples(engine.latency());
}

Settings RevenantProcessor::settings()const{
 Settings s;
 for(int i=0;i<Count;++i)s.value[size_t(i)]=values[size_t(i)]->load();
 for(size_t i=0;i<switches.size();++i)s.on[i]=toggles[i]->load()>.5f;
 s.chorusMode=int(chorusMode->load());s.flangerMode=int(flangerMode->load());
 s.tremMode=int(tremMode->load());s.delayMode=int(delayMode->load());
 s.tremDiv=int(tremDiv->load());s.delayDiv=int(delayDiv->load());
 s.tunerDisplay=int(tunerDisplay->load());
 s.tremSync=tremSync->load()>.5f;s.delaySync=delaySync->load()>.5f;
 // Keep legacy parameter IDs for session loading; these controls are retired.
 s.delayPing=false;s.value[DelayMod]=0;s.on[0]=false;s.tunerMute=false;
 s.wraithMode=int(wraithMode->load());s.wraithFreeze=wraithFreeze->load()>.5f;s.wraithDuck=wraithDuck->load()>.5f;
 s.bypass=bypass->load()>.5f;
 return s;
}

// Tapped on the editor's message thread; the audio thread only ever reads the
// resulting parameter, so no lock is needed between them.
void RevenantProcessor::tap() noexcept {
 const double bpm=tapTempo.tap(juce::Time::getMillisecondCounterHiRes());
 if(bpm>0)setTempo(float(bpm));
}
void RevenantProcessor::setTempo(float bpm) noexcept {
 if(auto* p=state.getParameter("tapBpm")){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(40.f,260.f,bpm)));p->endChangeGesture();}
 syncDelay();
}
// A tempo tapped or set means "follow this": the delay can only do that synced.
void RevenantProcessor::syncDelay() noexcept {
 if(state.getRawParameterValue("delaySync")->load()<.5f)if(auto* p=state.getParameter("delaySync")){p->beginChangeGesture();p->setValueNotifyingHost(1);p->endChangeGesture();}
}

revenant::Settings RevenantProcessor::blockSettings(bool off){
 auto s=settings();s.bypass|=off;
 // Host tempo when there is one, the tapped tempo when there is not. That
 // makes the same TAP button meaningful in a DAW and in the standalone app.
 double bpm=double(tapBpm->load());bool fromHost=false;
 if(auto* head=getPlayHead()){
  if(const auto position=head->getPosition()){
   if(const auto hosted=position->getBpm();hosted&&*hosted>=20.&&*hosted<=300.){bpm=*hosted;fromHost=true;}
   s.hostPlaying=position->getIsPlaying();
   if(const auto ppq=position->getPpqPosition();ppq&&s.hostPlaying)s.hostPpq=*ppq;
  }
 }
 tempoFromHost=fromHost;s.bpm=bpm;liveBpm=float(bpm);
 return s;
}

void RevenantProcessor::publish(const revenant::Settings& s) noexcept {
 inPeak=engine.inputPeak;outPeak=engine.outputPeak;wraithPeak=engine.wraithPeak;
 liveDelayMs=engine.delayMilliseconds;liveTremHz=engine.tremoloHertz;
 analysis.delayMs=engine.delayMilliseconds;analysis.tremHz=engine.tremoloHertz;
 analysis.synced=s.delaySync;
 Analysis::peak(analysis.input,engine.inputPeak);
 Analysis::peak(analysis.output,engine.outputPeak);
 Analysis::peak(analysis.echo,engine.echoPeak);
}

void RevenantProcessor::run(juce::AudioBuffer<float>& b,juce::MidiBuffer& m,bool off){
 m.clear();
 const auto s=blockSettings(off);
 engine.process(b,getTotalNumInputChannels(),s);
 publish(s);
}

void RevenantProcessor::beginRouted(int samples,bool off){
 routed=blockSettings(off);engine.begin(samples,routed);
}
void RevenantProcessor::runRouted(juce::AudioBuffer<float>& b,const int* pedals,int count,bool firstGroup,bool lastGroup){
 engine.run(b,b.getNumChannels(),pedals,count,firstGroup,lastGroup);
}
void RevenantProcessor::finishRouted(){engine.finish();publish(routed);}

void RevenantProcessor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,false);}
void RevenantProcessor::processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,true);}
juce::AudioProcessorParameter* RevenantProcessor::getBypassParameter()const{return state.getParameter("bypass");}

void RevenantProcessor::setCurrentProgram(int i){
 if(i<0||i>=getNumPrograms())return;
 setUserPresetName({});
 const auto s=preset(i);
 const auto set=[&](const char* id,float value){auto* p=state.getParameter(id);if(!p)return;p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(value));p->endChangeGesture();};
 for(int p=0;p<Count;++p)set(parameters[size_t(p)].id,s.value[size_t(p)]);
 for(size_t p=0;p<switches.size();++p)set(switches[p],s.on[p]?1.f:0.f);
 set("chorusMode",float(s.chorusMode));set("flangerMode",float(s.flangerMode));
 set("tremMode",float(s.tremMode));set("delayMode",float(s.delayMode));
 set("tremDiv",float(s.tremDiv));set("delayDiv",float(s.delayDiv));
 set("tremSync",s.tremSync?1.f:0.f);set("delaySync",s.delaySync?1.f:0.f);
 set("delayPing",s.delayPing?1.f:0.f);set("tunerDisplay",float(s.tunerDisplay));set("tunerMute",s.tunerMute?1.f:0.f);set("tapBpm",120);set("bypass",0);
 set("velvetMode",1);
 // FREEZE is a performance control: a preset never loads holding a tank.
 set("wraithMode",float(s.wraithMode));set("wraithFreeze",0);set("wraithDuck",s.wraithDuck?1.f:0.f);
 program=i;
}

void RevenantProcessor::getStateInformation(juce::MemoryBlock& b){
 auto t=state.copyState();
 t.setProperty("userPresetName",getUserPresetName(),nullptr);
 t.setProperty("program",program.load(),nullptr);
 t.setProperty("schema",6,nullptr);
 t.setProperty("velvetLevels",engine.velvetLevels.text(),nullptr);   // Velvet's learned levels go with it
 copyXmlToBinary(*t.createXml(),b);
}

void RevenantProcessor::setStateInformation(const void* data,int n){
 if(n<=0||n>1024*1024)return;
 auto xml=getXmlFromBinary(data,n);
 if(!xml||!xml->hasTagName("REVENANT"))return;
 auto t=juce::ValueTree::fromXml(*xml);
 auto clean=state.copyState();
 for(auto child:clean)if(auto* p=state.getParameter(child.getProperty("id").toString()))child.setProperty("value",p->convertFrom0to1(p->getDefaultValue()),nullptr);
 if(!t.getChildWithProperty("id","velvetMode").isValid())clean.getChildWithProperty("id","velvetMode").setProperty("value",0.f,nullptr);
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
 // Earlier versions shared tremOn between two mutually exclusive voices.
 // Migrate once; new states store two independent pedals. Missing mode means
 // an original Tremolo preset, so its sound and controls remain intact.
 if(!t.getChildWithProperty("id","velvetOn").isValid()){
  const auto mode=t.getChildWithProperty("id","velvetMode");
  const bool wasVelvet=mode.isValid()&&float(mode.getProperty("value",0))>.5f;
  auto trem=clean.getChildWithProperty("id","tremOn");
  clean.getChildWithProperty("id","velvetOn").setProperty("value",wasVelvet?float(trem.getProperty("value",0)):0.f,nullptr);
  if(wasVelvet)trem.setProperty("value",0.f,nullptr);
 }
 // Wraith's test builds had two level knobs, MIX (wraithMix) and LEVEL
 // (wraithLevel), each giving twice the room at full. There is one now, MIX,
 // kept under LEVEL's ID on a square taper (half is the natural room, full
 // four times it), so the pair is folded into it and such a session's room is
 // as loud as it was. DECAY at zero was no reverb then; it opens on the
 // shortest room, at the level the player set.
 if(t.getChildWithProperty("id","wraithMix").isValid()){
  const auto old=[&](const char* id,float fallback){const auto c=t.getChildWithProperty("id",id);return c.isValid()?float(c.getProperty("value",fallback)):fallback;};
  const float wet=2.f*old("wraithMix",30)*.01f*2.f*old("wraithLevel",50)*.01f;
  clean.getChildWithProperty("id","wraithLevel").setProperty("value",std::clamp(50.f*std::sqrt(std::max(0.f,wet)),0.f,100.f),nullptr);
 }
 // Before schema 6 the sync divisions started on an eighth note, and most
 // saved states still carry it with SYNC off, where it does nothing until
 // SYNC is pressed. Such a division opens on the quarter note a fresh pedal
 // starts on; one saved with its SYNC on keeps what was chosen.
 if(int(t.getProperty("schema",0))<6)
  for(const auto& [division,sync]:{std::pair<const char*,const char*>{"tremDiv","tremSync"},{"delayDiv","delaySync"}}){
   auto d=clean.getChildWithProperty("id",division);const auto on=clean.getChildWithProperty("id",sync);
   if(float(on.getProperty("value",0.f))<.5f&&juce::roundToInt(float(d.getProperty("value",1.f)))==3)d.setProperty("value",1.f,nullptr);
  }
 // FREEZE holds a tail, and a tail is not part of a saved state: a session
 // that reopened frozen would hold silence and block the input.
 clean.getChildWithProperty("id","wraithFreeze").setProperty("value",0.f,nullptr);
 state.replaceState(clean);
 setUserPresetName(xml->getStringAttribute("userPresetName"));
 program=juce::jlimit(0,getNumPrograms()-1,int(t.getProperty("program",0)));
 engine.recalled=true;
 engine.velvetLevels.read(t.getProperty("velvetLevels").toString());   // added to what this one has learned
}

juce::AudioProcessorEditor* RevenantProcessor::createEditor(){return new RevenantEditor(*this);}
#ifndef JEDIPALM_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new RevenantProcessor();}
#endif
