#include "Processor.h"
#include "Editor.h"
#include <span>
#include <cstring>
using namespace lifeblood;
juce::AudioProcessorValueTreeState::ParameterLayout LifebloodProcessor::layout(){juce::AudioProcessorValueTreeState::ParameterLayout l;
 for(const auto& p:std::span(parameters).first(Bass))l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,1},p.name,juce::NormalisableRange<float>{p.lo,p.hi,p.step},p.initial,juce::AudioParameterFloatAttributes().withLabel(p.unit)));
 for(size_t i=0;i<size_t(TunerSwitch);++i)l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{switches[i],1},switchNames[i],switchDefaults[i]));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"echoType",1},"Echo character (retired)",juce::StringArray{"Warm echo","Clear delay"},0));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"reverbType",1},"Reverb character (retired)",juce::StringArray{"Room","Plate","Church"},0));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass",1},"Bypass",false));
 for(int i=Bass;i<TunerRef;++i){const auto& p=parameters[size_t(i)];l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,i<=Treble?2:3},p.name,juce::NormalisableRange<float>{p.lo,p.hi,p.step},p.initial,juce::AudioParameterFloatAttributes().withLabel(p.unit)));}
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"eqOn",3},"Equalizer enabled",true));
 // Appended last: indices 0-41 belong to sessions saved before the tuner.
 {const auto& p=parameters[size_t(TunerRef)];l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,4},p.name,juce::NormalisableRange<float>{p.lo,p.hi,p.step},p.initial,juce::AudioParameterFloatAttributes().withLabel(p.unit)));}
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{switches[size_t(TunerSwitch)],4},switchNames[size_t(TunerSwitch)],switchDefaults[size_t(TunerSwitch)]));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"tunerMute",4},"Mute while tuning",true));
 // V3: the LOOPER, appended so every earlier host parameter keeps its index.
 for(int i=LoopTempo;i<Count;++i){const auto& p=parameters[size_t(i)];l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,5},p.name,juce::NormalisableRange<float>{p.lo,p.hi,p.step},p.initial,juce::AudioParameterFloatAttributes().withLabel(p.unit)));}
 // A bar or two of click: time to press REC and get both hands on the guitar.
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"loopCount",5},"Count-in",juce::StringArray{"4 beats","8 beats"},1));
 // 3.1 adds CUSTOM as a last choice; saved choices keep their numbers.
 {juce::StringArray bars;for(auto* b:loopBarNames)bars.add(b);bars.add("Custom");l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"loopBars",5},"Loop length",bars,2));}
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"loopPoint",5},"Loop point",juce::StringArray{"Before the amp","After the amp"},1));
 // 3.1, appended: CUSTOM's bars, and the click's switch (AUTO until pressed).
 l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"loopBarsCustom",6},"Custom loop length",1,customBarsMax,3,juce::AudioParameterIntAttributes().withLabel(" bars")));
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"loopClickOn",6},"Click switch",juce::StringArray{"Auto","On","Off"},0,juce::AudioParameterChoiceAttributes().withAutomatable(false)));
 return l;
}
LifebloodProcessor::LifebloodProcessor(bool hostedInChain):AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),inChain(hostedInChain),state(*this,nullptr,"LIFEBLOOD",layout()){
 for(int i=0;i<Count;++i)values[size_t(i)]=state.getRawParameterValue(parameters[size_t(i)].id);for(size_t i=0;i<switches.size();++i)toggles[i]=state.getRawParameterValue(switches[i]);bypass=state.getRawParameterValue("bypass");tunerMute=state.getRawParameterValue("tunerMute");
 loopCount=state.getRawParameterValue("loopCount");loopPoint=state.getRawParameterValue("loopPoint");loopClickOn=state.getRawParameterValue("loopClickOn");
 collector.startTimerHz(4);
}
bool LifebloodProcessor::isBusesLayoutSupported(const BusesLayout& l)const{auto in=l.getMainInputChannelSet(),out=l.getMainOutputChannelSet();return(in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo())&&(out==in||(in==juce::AudioChannelSet::mono()&&out==juce::AudioChannelSet::stereo()));}
void LifebloodProcessor::prepareToPlay(double sr,int n){engine.analysis=&analysis;analysis.rate=sr;engine.prepare(sr,std::max(32,n));setLatencySamples(engine.latency());loopEngine.prepare(sr);}
Settings LifebloodProcessor::settings()const{Settings s;for(int i=0;i<Count;++i)s.value[size_t(i)]=values[size_t(i)]->load();for(size_t i=0;i<switches.size();++i)s.on[i]=toggles[i]->load()>.5f;s.bypass=bypass->load()>.5f;s.eqEnabled=state.getRawParameterValue("eqOn")->load()>.5f;s.tunerMute=tunerMute->load()>.5f;return s;}
void LifebloodProcessor::run(juce::AudioBuffer<float>& b,juce::MidiBuffer& m,bool off){juce::ScopedNoDenormals noDenormals;m.clear();auto s=settings();s.bypass|=off;engine.process(b,getTotalNumInputChannels(),s);inPeak=engine.inputPeak;outPeak=engine.outputPeak;reduction=engine.reduction;lift=engine.lift;guard=engine.guardReduction;
 Analysis::peak(analysis.input,engine.inputPeak);Analysis::peak(analysis.output,engine.outputPeak);Analysis::peak(analysis.dynOutput,engine.dynamicsPeak);Analysis::peak(analysis.gr,engine.reduction);Analysis::peak(analysis.sustain,engine.lift);Analysis::peak(analysis.guard,engine.guardReduction);
 // The looper ignores BYPASS: loops are part of the performance, not the tone.
 looperBlock(b);
}
void LifebloodProcessor::looperBlock(juce::AudioBuffer<float>& b)noexcept{
 // The host's tempo when it sends one, else the board's. Either way it only
 // counts until the first loop is recorded; then the loops keep their own.
 double bpm=double(values[LoopTempo]->load());bool host=false;
 if(auto* head=getPlayHead())if(const auto position=head->getPosition())if(const auto hosted=position->getBpm();hosted&&*hosted>=30.&&*hosted<=300.){bpm=*hosted;host=true;}
 loopTempoFromHost=host;
 loopSettings.bpm=bpm;loopSettings.countBeats=loopCount->load()<.5f?4:8;loopSettings.click=values[LoopClick]->load()*.01f;
 loopSettings.clickMode=juce::jlimit(0,2,juce::roundToInt(loopClickOn->load()));
 for(size_t k=0;k<4;++k){const float v=values[size_t(LoopLevel1)+k]->load()*.01f;loopSettings.level[k]=v*v;}
 if(!loopEngine.isLocked())loopAfterAmp=inChain&&loopPoint->load()>.5f;
 // A note reaches the looper after the round trip and Lifeblood's own
 // processing. Set before the amp, what the looper plays is still delayed by
 // the stages after it, so it plays that much early; set after it, it sits
 // at the very end and records the later stages' delay instead.
 const int trip=loopRoundTrip.load(std::memory_order_relaxed),later=loopLaterStages.load(std::memory_order_relaxed),own=getLatencySamples();
 if(loopAfterAmp)loopEngine.setLatency(trip+own+later,0);else loopEngine.setLatency(trip+own,later);
 if(!loopAfterAmp)runLooper(b);
 if(!inChain)addLooperClick(b);
}
void LifebloodProcessor::runLooper(juce::AudioBuffer<float>& b)noexcept{
 juce::ScopedNoDenormals noDenormals;   // the looper runs after the engine's own guard has gone
 if(b.getNumChannels()<1)return;
 loopEngine.process(b.getWritePointer(0),b.getNumChannels()>1?b.getWritePointer(1):nullptr,b.getNumSamples(),loopSettings);
}
void LifebloodProcessor::processLooperAtEnd(juce::AudioBuffer<float>& b)noexcept{if(loopAfterAmp)runLooper(b);}
void LifebloodProcessor::addLooperClick(juce::AudioBuffer<float>& b)noexcept{
 if(b.getNumChannels()<1)return;
 loopEngine.addClick(b.getWritePointer(0),b.getNumChannels()>1?b.getWritePointer(1):nullptr,b.getNumSamples());
}
int LifebloodProcessor::loopBars()const{
 const int choice=juce::roundToInt(state.getRawParameterValue("loopBars")->load());
 if(choice==LoopBarsCustom)return juce::jlimit(1,customBarsMax,juce::roundToInt(state.getRawParameterValue("loopBarsCustom")->load()));
 return loopBarChoices[size_t(juce::jlimit(0,int(loopBarChoices.size())-1,choice))];
}
void LifebloodProcessor::loop(lifeblood::Looper::Cmd cmd,int which){loopEngine.send(cmd,which,loopBars());}
juce::Result LifebloodProcessor::exportLoops(const juce::File& file){
 if(!holdingLoops())return juce::Result::fail("Record a loop first.");
 // The audio thread answers at the top of its next block.
 const int ask=loopEngine.askForMix();
 for(int waited=0;!loopEngine.mixReady(ask);waited+=5){   // up to a seam's fold (3 s) after a loop was recorded
  if(waited>=4000)return juce::Result::fail("The loops are not playing, so there is nothing to export. Start the audio and try again.");
  juce::Thread::sleep(5);
 }
 juce::Result result=juce::Result::fail("Every loop is muted, so there is nothing to export.");
 loopEngine.withMix(ask,[&](const Mixdown& mix){
  const int64_t length=mix.length();constexpr int chunk=8192;
  juce::AudioBuffer<float> buffer(2,chunk);
  // Never clip: a mix louder than full scale is turned down to just under it.
  float peak=0;
  for(int64_t at=0;at<length;at+=chunk){const int n=int(std::min<int64_t>(chunk,length-at));mix.render(at,n,buffer.getWritePointer(0),buffer.getWritePointer(1));peak=std::max({peak,buffer.getMagnitude(0,0,n),buffer.getMagnitude(1,0,n)});}
  const float gain=peak>.999f?.999f/peak:1.f;
  const double bpm=4*60.*mix.rate/double(mix.barSamples);
  file.getParentDirectory().createDirectory();
  juce::TemporaryFile temp(file);
  std::unique_ptr<juce::OutputStream> stream=std::make_unique<juce::FileOutputStream>(temp.getFile());
  if(static_cast<juce::FileOutputStream*>(stream.get())->failedToOpen()){result=juce::Result::fail("Could not write to "+file.getParentDirectory().getFullPathName()+".");return;}
  // The ACID chunk tells a DAW the loop's tempo and length in beats.
  const auto options=juce::AudioFormatWriterOptions{}.withSampleRate(mix.rate).withNumChannels(2).withBitsPerSample(24)
   .withMetadata(juce::WavAudioFormat::acidOneShot,"0").withMetadata(juce::WavAudioFormat::acidRootSet,"0").withMetadata(juce::WavAudioFormat::acidStretch,"1")
   .withMetadata(juce::WavAudioFormat::acidDiskBased,"1").withMetadata(juce::WavAudioFormat::acidizerFlag,"1").withMetadata(juce::WavAudioFormat::acidRootNote,"60")
   .withMetadata(juce::WavAudioFormat::acidBeats,juce::String(mix.bars()*Looper::beatsPerBar)).withMetadata(juce::WavAudioFormat::acidNumerator,"4")
   .withMetadata(juce::WavAudioFormat::acidDenominator,"4").withMetadata(juce::WavAudioFormat::acidTempo,juce::String(bpm,3));
  auto writer=juce::WavAudioFormat().createWriterFor(stream,options);
  if(!writer){result=juce::Result::fail("Could not create the WAV file.");return;}
  for(int64_t at=0;at<length;at+=chunk){
   const int n=int(std::min<int64_t>(chunk,length-at));mix.render(at,n,buffer.getWritePointer(0),buffer.getWritePointer(1));buffer.applyGain(0,n,gain);
   if(!writer->writeFromAudioSampleBuffer(buffer,0,n)){result=juce::Result::fail("Could not finish writing the WAV file.");return;}
  }
  writer.reset();
  result=temp.overwriteTargetFileWithTemporary()?juce::Result::ok():juce::Result::fail("Could not save "+file.getFileName()+".");
 });
 return result;
}
// A tempo tapped while loops play would mean nothing: they keep their own.
void LifebloodProcessor::tapLoopTempo(){
 if(holdingLoops()||loopTempoFromHost.load())return;
 const double bpm=loopTap.tap(juce::Time::getMillisecondCounterHiRes());
 if(bpm<=0)return;
 if(auto* p=state.getParameter("loopTempo")){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(float(juce::jlimit(40.,240.,bpm))));p->endChangeGesture();}
}
void LifebloodProcessor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,false);}void LifebloodProcessor::processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,true);}
juce::AudioProcessorParameter* LifebloodProcessor::getBypassParameter()const{return state.getParameter("bypass");}
void LifebloodProcessor::setCurrentProgram(int i){if(i<0||i>=getNumPrograms())return;setUserPresetName({});const auto s=preset(i);const auto set=[&](const char* id,float value){auto* p=state.getParameter(id);p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(value));p->endChangeGesture();};
 for(int p=0;p<PresetEnd;++p)set(parameters[size_t(p)].id,s.value[size_t(p)]);for(size_t p=0;p<switches.size();++p)set(switches[p],s.on[p]?1.f:0.f);set("bypass",0);set("eqOn",1);program=i;
}
void LifebloodProcessor::getStateInformation(juce::MemoryBlock& b){auto t=state.copyState();t.setProperty("userPresetName",getUserPresetName(),nullptr);t.setProperty("program",program.load(),nullptr);t.setProperty("schema",4,nullptr);copyXmlToBinary(*t.createXml(),b);}
void LifebloodProcessor::setStateInformation(const void* data,int n){if(n<=0||n>1024*1024)return;auto xml=getXmlFromBinary(data,n);if(!xml||!xml->hasTagName("LIFEBLOOD"))return;auto t=juce::ValueTree::fromXml(*xml);auto clean=state.copyState();
 // Validate an entire snapshot before replacement; tolerate absent future fields.
 for(const auto& child:t)if(child.hasType("PARAM")){auto id=child.getProperty("id").toString();auto* p=state.getParameter(id);if(!p)continue;if(!child.hasProperty("value"))return;const float value=float(child.getProperty("value"));if(!std::isfinite(value))return;auto target=clean.getChildWithProperty("id",id);if(target.isValid())target.setProperty("value",p->convertFrom0to1(std::clamp(p->convertTo0to1(value),0.f,1.f)),nullptr);}
 for(int i=Bass;i<Count;++i)if(!t.getChildWithProperty("id",parameters[size_t(i)].id).isValid())clean.getChildWithProperty("id",parameters[size_t(i)].id).setProperty("value",parameters[size_t(i)].initial,nullptr);
 for(const char* id:{"tunerOn","tunerMute"})if(!t.getChildWithProperty("id",id).isValid())clean.getChildWithProperty("id",id).setProperty("value",std::strcmp(id,"tunerOn")==0?0.f:1.f,nullptr);
 for(auto [id,initial]:{std::pair{"loopCount",1.f},std::pair{"loopBars",2.f},std::pair{"loopPoint",1.f},std::pair{"loopBarsCustom",3.f}})if(!t.getChildWithProperty("id",id).isValid())clean.getChildWithProperty("id",id).setProperty("value",initial,nullptr);
 // The click's switch belongs to the loops being played now, not to a preset
 // or a saved session (which never brings loops back): it stays as it is.
 clean.getChildWithProperty("id","loopClickOn").setProperty("value",loopClickOn->load(),nullptr);
 if(!t.getChildWithProperty("id","eqOn").isValid())clean.getChildWithProperty("id","eqOn").setProperty("value",float(clean.getChildWithProperty("id","preOn").getProperty("value",1)),nullptr);
 state.replaceState(clean);setUserPresetName(xml->getStringAttribute("userPresetName"));program=juce::jlimit(0,getNumPrograms()-1,int(t.getProperty("program",0)));
}
juce::AudioProcessorEditor* LifebloodProcessor::createEditor(){return new LifebloodEditor(*this);}
#ifndef JEDIPALM_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new LifebloodProcessor();}

#endif
