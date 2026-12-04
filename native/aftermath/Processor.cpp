#include "Processor.h"
#include "Editor.h"
using namespace aftermath;
juce::AudioProcessorValueTreeState::ParameterLayout AftermathProcessor::layout(){juce::AudioProcessorValueTreeState::ParameterLayout l;
 auto addFloat=[&](const Parameter& p){juce::NormalisableRange<float> r(p.lo,p.hi,p.step);if(p.mid>0)r.setSkewForCentre(p.mid);l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,1},p.name,r,p.initial,juce::AudioParameterFloatAttributes().withLabel(p.unit)));};for(int i=0;i<LegacyCount;++i)addFloat(parameters[size_t(i)]);
 for(int i=0;i<5;++i){l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{unitIDs[size_t(i)],1},juce::String(unitNames[size_t(i)])+" enabled",true));l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{dynIDs[size_t(i)],1},"Band "+juce::String(i+1)+" dynamic",false));}
 l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"character",1},"Harmonic character",juce::StringArray{"Silk","Iron","Edge"},1));
 for(const auto& [id,name,on]:{std::tuple{"bypass","Bypass",false},std::tuple{"levelMatch","Level match",false},std::tuple{"monoCheck","Mono check",false},std::tuple{"autoRelease","Automatic release",true}})l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id,1},name,on));
 for(int i=LegacyCount;i<ExistingCount;++i)addFloat(parameters[size_t(i)]);
 juce::StringArray shapes;for(auto name:filterNames)shapes.add(name);
 for(int i=0;i<maxBands;++i){auto n="Band "+juce::String(i+1);if(i>=5)l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{dynIDs[size_t(i)],1},n+" dynamic",false));l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{bandIDs[size_t(i)],1},n+" active",i<5));l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{typeIDs[size_t(i)],1},n+" shape",shapes,0));l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{slopeIDs[size_t(i)],1},n+" cut slope",juce::StringArray{"12 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct"},0));}
 // Append new controls after every existing host parameter.
 for(int i=ExistingCount;i<PreviousCount;++i)addFloat(parameters[size_t(i)]);
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"destructionMode",1},"Destruction mode (retired)",true));addFloat(parameters[DestructionMix]);addFloat(parameters[Grit]);
 for(int i=ImpactPunch;i<Count;++i)addFloat(parameters[size_t(i)]);
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"impactOn",1},"Impact enabled",true));return l;
}
AftermathProcessor::AftermathProcessor(bool hostedInChain):AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),inChain(hostedInChain),state(*this,nullptr,"AFTERMATH",layout()){
 for(int i=0;i<Count;++i)params[size_t(i)]=state.getRawParameterValue(parameters[size_t(i)].id);for(int i=0;i<6;++i){ons[size_t(i)]=state.getRawParameterValue(unitIDs[size_t(i)]);}for(int b=0;b<maxBands;++b){dyns[size_t(b)]=state.getRawParameterValue(dynIDs[size_t(b)]);bands[size_t(b)]=state.getRawParameterValue(bandIDs[size_t(b)]);types[size_t(b)]=state.getRawParameterValue(typeIDs[size_t(b)]);slopes[size_t(b)]=state.getRawParameterValue(slopeIDs[size_t(b)]);}int i=0;for(const char* id:{"character","bypass","levelMatch","monoCheck","autoRelease","destructionMode"})extras[size_t(i++)]=state.getRawParameterValue(id);
}
bool AftermathProcessor::isBusesLayoutSupported(const BusesLayout& l)const{auto in=l.getMainInputChannelSet(),out=l.getMainOutputChannelSet();return (in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo())&&(out==in||(in==juce::AudioChannelSet::mono()&&out==juce::AudioChannelSet::stereo()));}
void AftermathProcessor::prepareToPlay(double sr,int n){engine.analysis=&analysis;engine.prepare(sr,n);setLatencySamples(engine.latency());}
Settings AftermathProcessor::settings()const{Settings s;for(int i=0;i<Count;++i)s.v[size_t(i)]=params[size_t(i)]->load();for(int i=0;i<6;++i){s.on[size_t(i)]=ons[size_t(i)]->load()>.5f;}for(int b=0;b<maxBands;++b){s.dynamic[size_t(b)]=dyns[size_t(b)]->load()>.5f;s.bandOn[size_t(b)]=bands[size_t(b)]->load()>.5f;s.type[size_t(b)]=int(types[size_t(b)]->load());s.slope[size_t(b)]=int(slopes[size_t(b)]->load());}s.character=int(extras[0]->load());s.bypass=extras[1]->load()>.5f;s.match=extras[2]->load()>.5f&&!inChain;/* in the Complete Chain the key is the chain's AUTO LEVEL */s.mono=extras[3]->load()>.5f;s.autoRelease=extras[4]->load()>.5f;s.destruction=true;return s;}
void AftermathProcessor::run(juce::AudioBuffer<float>& b,juce::MidiBuffer& m,bool off){m.clear();auto s=settings();s.bypass|=off;engine.process(b,getTotalNumInputChannels(),s);}
void AftermathProcessor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,false);}void AftermathProcessor::processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){run(b,m,true);}
void AftermathProcessor::set(const juce::String& id,float value){if(auto* p=state.getParameter(id)){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(value));p->endChangeGesture();}}
void AftermathProcessor::setCurrentProgram(int i){if(i<0||i>=getNumPrograms())return;setUserPresetName({});auto s=preset(i);for(int k=0;k<Count;++k)set(parameters[size_t(k)].id,s.v[size_t(k)]);for(int k=0;k<6;++k){set(unitIDs[size_t(k)],s.on[size_t(k)]?1.f:0.f);}for(int b=0;b<maxBands;++b){set(dynIDs[size_t(b)],s.dynamic[size_t(b)]?1.f:0.f);set(bandIDs[size_t(b)],s.bandOn[size_t(b)]?1.f:0.f);set(typeIDs[size_t(b)],float(s.type[size_t(b)]));set(slopeIDs[size_t(b)],float(s.slope[size_t(b)]));}set("character",float(s.character));set("levelMatch",0);set("monoCheck",0);set("bypass",0);set("autoRelease",1);set("destructionMode",s.destruction?1.f:0.f);program=i;engine.recalled=true;}
void AftermathProcessor::getStateInformation(juce::MemoryBlock& b){auto t=state.copyState();t.setProperty("userPresetName",getUserPresetName(),nullptr);t.setProperty("program",program.load(),nullptr);t.setProperty("schema",5,nullptr);copyXmlToBinary(*t.createXml(),b);}
void AftermathProcessor::setStateInformation(const void* data,int bytes){if(bytes<=0||bytes>1024*1024)return;auto xml=getXmlFromBinary(data,bytes);if(!xml||!xml->hasTagName("AFTERMATH"))return;auto t=juce::ValueTree::fromXml(*xml),clean=state.copyState();// Missing parameters in older sessions use defaults, never the current session.
 for(auto c:clean){if(auto* p=state.getParameter(c.getProperty("id").toString()))c.setProperty("value",p->convertFrom0to1(p->getDefaultValue()),nullptr);}
 for(const auto& c:t){if(!c.hasType("PARAM"))continue;auto id=c.getProperty("id").toString();auto* p=state.getParameter(id);if(!p)continue;if(!c.hasProperty("value"))return;float v=float(c.getProperty("value"));if(!std::isfinite(v))return;auto dest=clean.getChildWithProperty("id",id);if(dest.isValid())dest.setProperty("value",p->convertFrom0to1(std::clamp(p->convertTo0to1(v),0.f,1.f)),nullptr);}
 // Width/mode IDs remain reserved for host automation, but cannot restore the
 // removed widener. Old width sessions start with the new Destruction controls at their neutral defaults.
 const auto oldMode=t.getChildWithProperty("id","destructionMode");
 if(!oldMode.isValid()||float(oldMode.getProperty("value",0))<.5f){for(int i=Strength;i<=Grit;++i)clean.getChildWithProperty("id",parameters[size_t(i)].id).setProperty("value",parameters[size_t(i)].initial,nullptr);}
 clean.getChildWithProperty("id","destructionMode").setProperty("value",1.f,nullptr);
 state.replaceState(clean);setUserPresetName(xml->getStringAttribute("userPresetName"));program=juce::jlimit(0,getNumPrograms()-1,int(t.getProperty("program",0)));engine.recalled=true;}
juce::AudioProcessorEditor* AftermathProcessor::createEditor(){return new AftermathEditor(*this);}
#ifndef JEDIPALM_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new AftermathProcessor();}

#endif
