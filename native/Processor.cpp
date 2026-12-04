#include "Processor.h"
#include "Editor.h"
#include "EngineMode.h"
using namespace monolith;
namespace { constexpr const char* switchIDs[]={"conditionOn","weightOn","ampOn","cabOn","bypass","phaseA","phaseB","cabA","cabB","voice","reverbType","pitchOn","ampChannel","cabOffA","cabOffB"}; }
juce::AudioProcessorValueTreeState::ParameterLayout MonolithProcessor::layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    // New-instance and host reset defaults follow the current Sovereign revision.
    // Legacy migration below keeps its original neutral fallback values.
    const auto main= factoryPresetState(0);
    const auto initial=[&](const char* id,float fallback){auto child=main.getChildWithProperty("id",id);return child.isValid()?static_cast<float>(child.getProperty("value")):fallback;};
    for(int i=0;i<Boost;++i) if(i!=Transpose && i!=Width && i!=AirCut) {
        const auto& p=parameters[i];juce::NormalisableRange<float> range(p.lo,p.hi,p.step);
        if(p.logarithmic)range.setSkewForCentre(std::sqrt(p.lo*p.hi));
        result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,1},p.name,range,initial(p.id,p.initial),
            juce::AudioParameterFloatAttributes().withLabel(p.unit)));
    }
    for(int i=0;i<7;++i)result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{switchIDs[i],1},switchIDs[i],initial(switchIDs[i],i<4?1.f:0.f)>.5f));
    // Choices only ever grow at the end (Parameters.h): saved indices keep meaning.
    juce::StringArray cabs;for(const auto* name:cabNames)cabs.add(name);
    result.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"cabA",1},"Cabinet A",cabs,int(initial("cabA",0))));
    result.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"cabB",1},"Cabinet B",cabs,int(initial("cabB",1))));
    result.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"voice",1},"Voice",juce::StringArray{"Fracture","Saturated"},int(initial("voice",0))));
    // Append new host parameters; old AU automation ordering remains intact.
    for(int i:{Width,AirCut,Boost,Bite}) {
        const auto& p=parameters[i];juce::NormalisableRange<float> range(p.lo,p.hi,p.step);if(p.logarithmic)range.setSkewForCentre(std::sqrt(p.lo*p.hi));
        result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{p.id,2},p.name,range,initial(p.id,p.initial),juce::AudioParameterFloatAttributes().withLabel(p.unit)));
    }
    const auto& r=parameters[ReverbAmount];
    result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{r.id,3},r.name,juce::NormalisableRange<float>{r.lo,r.hi,r.step},initial(r.id,r.initial)));
    result.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"reverbType",3},"Reverb type",juce::StringArray{"Room","Plate","Church"},int(initial("reverbType",0))));
    const auto& t=parameters[Transpose];
    result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{t.id,4},t.name,juce::NormalisableRange<float>{t.lo,t.hi,t.step},initial(t.id,t.initial),juce::AudioParameterFloatAttributes().withLabel(t.unit)));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"pitchOn",4},"Transpose enabled",initial("pitchOn",0)>.5f,juce::AudioParameterBoolAttributes().withAutomatable(false)));
    // Separate from legacy voicing: old tones and automation keep their sound.
    result.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"ampChannel",5},"Amp channel",juce::StringArray{"Gain CH2","Clean CH1","Breakup CH1.5","High Gain CH3"},0));
    // Independent off flags back the editor's No IR entries, so No IR never
    // takes a cabinet choice index.
    for(const auto* id:{"cabOffA","cabOffB"})result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id,6},juce::String(id)=="cabOffA"?"Cabinet A off":"Cabinet B off",initial(id,0)>.5f));
    // 3.1.1: LOW LATENCY transpose (10 to 20 ms) by default; HI-RES is 3.1.0's spectral transposer (53 ms).
    result.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"pitchMode",7},"Transpose mode",juce::StringArray{"Low latency","Hi-res"},int(initial("pitchMode",0)),juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    return result;
}
MonolithProcessor::MonolithProcessor(bool hostedInChain):AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),inChain(hostedInChain),state(*this,nullptr,"MONOLITH",layout()) {
    for(int i=0;i<Count;++i)values[i]=state.getRawParameterValue(parameters[i].id);
    for(int i=0;i<15;++i)switches[i]=state.getRawParameterValue(switchIDs[i]);
    pitchModeValue=state.getRawParameterValue("pitchMode");
    applyFactoryPreset(0);
    monolith::engineModeStore();  // read the saved mode here, never on the audio thread
    state.addParameterListener("pitchOn",this);
    startTimerHz(30);
}
MonolithProcessor::~MonolithProcessor(){stopTimer();state.removeParameterListener("pitchOn",this);}
void MonolithProcessor::parameterChanged(const juce::String&,float) {
    // UI/session changes on the message thread update PDC immediately. Changes
    // from a host audio thread are picked up by the timer without posting events
    // or making host callbacks from the real-time processing path.
    if(auto* messages=juce::MessageManager::getInstanceWithoutCreating())if(messages->isThisTheMessageThread())timerCallback();
}
bool MonolithProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto in=l.getMainInputChannelSet(),out=l.getMainOutputChannelSet();
    return (in==juce::AudioChannelSet::mono() || in==juce::AudioChannelSet::stereo())
        && (out==in || (in==juce::AudioChannelSet::mono() && out==juce::AudioChannelSet::stereo()));
}
void MonolithProcessor::prepareToPlay(double rate,int block) {engine.prepare(rate,juce::jmax(32,block));baseLatency=engine.latency();transposeLatency=engine.pitchLatency(pitchMode());setLatencySamples(baseLatency.load()+(switches[11]->load()>.5f?transposeLatency.load():0));currentRate=rate;}
void MonolithProcessor::timerCallback() {
    transposeLatency=engine.pitchLatency(pitchMode());
    const int latency=baseLatency.load()+(switches[11]->load()>.5f?transposeLatency.load():0);
    if(getLatencySamples()!=latency)setLatencySamples(latency);
}
Settings MonolithProcessor::settings() const {
    Settings s;for(int i=0;i<Count;++i)if(values[i])s.value[i]=values[i]->load(std::memory_order_relaxed);
    s.condition=switches[0]->load()>0.5f;s.weight=switches[1]->load()>0.5f;s.amp=switches[2]->load()>0.5f;s.cab=switches[3]->load()>0.5f;s.enabled=switches[4]->load()<0.5f;
    s.phaseA=switches[5]->load()>0.5f;s.phaseB=switches[6]->load()>0.5f;
    s.cabA=static_cast<int>(switches[7]->load());s.cabB=static_cast<int>(switches[8]->load());s.voice=static_cast<int>(switches[9]->load());s.reverbType=static_cast<int>(switches[10]->load());s.pitchOn=switches[11]->load()>.5f;const int channelIndex=juce::jlimit(0,3,int(switches[12]->load()));s.ampChannel=channelIndex==3?1:channelIndex==0?0:channelIndex+1;s.cabOffA=switches[13]->load()>.5f;s.cabOffB=switches[14]->load()>.5f;
    s.engineMode=monolith::engineMode();s.pitchMode=pitchMode();
    return s;
}
void MonolithProcessor::processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) {
    midi.clear();engine.process(audio,getTotalNumInputChannels(),settings());inputMeter=engine.inputPeak();outputMeter=engine.outputPeak();ampMeter=engine.ampPeak();
}
void MonolithProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) {
    midi.clear();auto s=settings();s.enabled=false;engine.process(audio,getTotalNumInputChannels(),s);inputMeter=engine.inputPeak();outputMeter=engine.outputPeak();ampMeter=engine.ampPeak();
}
juce::AudioProcessorParameter* MonolithProcessor::getBypassParameter() const {return state.getParameter("bypass");}
juce::Result MonolithProcessor::loadIR(int slot,const juce::File& file) {
    if(slot<0 || slot>1)return juce::Result::fail("Invalid cabinet slot.");
    CabinetSlot::Asset asset;auto result=CabinetSlot::readFile(file,asset);
    if(result.wasOk()) {
        engine.customCabinet(slot).install(std::move(asset));
        auto* parameter=state.getParameter(slot==0?"cabA":"cabB");
        parameter->beginChangeGesture();parameter->setValueNotifyingHost(parameter->convertTo0to1(float(customCab)));parameter->endChangeGesture();
        auto* off=state.getParameter(slot==0?"cabOffA":"cabOffB");off->beginChangeGesture();off->setValueNotifyingHost(0);off->endChangeGesture();
    }
    {std::lock_guard lock(assetMessageMutex);lastAssetError=result.getErrorMessage();}
    return result;
}
void MonolithProcessor::clearIR(int slot) {
    engine.customCabinet(slot).install({});
    auto* parameter=state.getParameter(slot==0?"cabA":"cabB");
    parameter->beginChangeGesture();parameter->setValueNotifyingHost(parameter->convertTo0to1(0));parameter->endChangeGesture();
    std::lock_guard lock(assetMessageMutex);lastAssetError.clear();
}
void MonolithProcessor::applyFactoryPreset(int index) {
    if(index<0||index>=static_cast<int>(factoryPresets().size()))return;
    const auto& preset=factoryPresets()[static_cast<size_t>(index)];
    setStateInformation(preset.data,preset.size);
    factoryIndex=index;
}
void MonolithProcessor::setUserPresetName(const juce::String& name) {
    std::lock_guard lock(assetMessageMutex);userPresetName=name;factoryIndex=-1;
}
juce::String MonolithProcessor::currentPresetName() const {
    std::lock_guard lock(assetMessageMutex);
    if(userPresetName.isNotEmpty())return userPresetName;
    const int index=factoryIndex.load();
    return index>=0?juce::String(factoryPresets()[static_cast<size_t>(index)].name):juce::String("Session tone");
}
void MonolithProcessor::getStateInformation(juce::MemoryBlock& dest) {
    auto tree=state.copyState();tree.setProperty("schema",8,nullptr);
    tree.setProperty("ch1Model","ch1-clean-take2-v1",nullptr);tree.setProperty("ch15Model","ch15-mild-take2-v1",nullptr);
    tree.setProperty("ch3Model","ch3-take1-v1:8f4c75578f1ef19b",nullptr);
    const int index=factoryIndex.load();tree.setProperty("factoryPreset",index>=0?factoryPresets()[static_cast<size_t>(index)].id:"",nullptr);
    {std::lock_guard lock(assetMessageMutex);tree.setProperty("userPresetName",userPresetName,nullptr);}
    // Copy rather than add asset children to the live parameter tree.
    while(tree.getChildWithName("IR").isValid())tree.removeChild(tree.getChildWithName("IR"),nullptr);
    for(int i=0;i<2;++i){auto snapshot=engine.customCabinet(i).save();juce::ValueTree asset("IR");asset.setProperty("name",snapshot.name,nullptr);asset.setProperty("data",snapshot.bytes.getSize()==0?juce::String{}:snapshot.bytes.toBase64Encoding(),nullptr);asset.setProperty("slot",i,nullptr);tree.addChild(asset,-1,nullptr);}
    if(auto xml=tree.createXml())copyXmlToBinary(*xml,dest);
}
void MonolithProcessor::setStateInformation(const void* data,int size) {
    // Bound input before parsing embedded assets; invalid state is rejected intact.
    if(size<1 || size>24*1024*1024)return;
    if(auto xml=getXmlFromBinary(data,size))if(xml->hasTagName("MONOLITH")) {
        auto tree=juce::ValueTree::fromXml(*xml);
        std::array<CabinetSlot::Asset,2> assets;
        std::array<bool,2> seen{};
        for(const auto& child:tree)if(child.hasType("IR")) {
            const int slot=child.getProperty("slot",-1);
            const auto encoded=child.getProperty("data").toString();
            juce::Result result=juce::Result::ok();
            if(slot<0 || slot>1 || seen[static_cast<size_t>(juce::jlimit(0,1,slot))])result=juce::Result::fail("Invalid embedded IR slot.");
            else {
                seen[static_cast<size_t>(slot)]=true;
                if(encoded.isNotEmpty()) {
                    juce::MemoryBlock bytes;
                    if(encoded.length()>12*1024*1024 || !bytes.fromBase64Encoding(encoded))result=juce::Result::fail("Invalid embedded IR data.");
                    else result=CabinetSlot::decode(bytes,child.getProperty("name").toString(),assets[static_cast<size_t>(slot)]);
                }
            }
            if(result.failed()){std::lock_guard lock(assetMessageMutex);lastAssetError=result.getErrorMessage();return;}
        }
        // Old schema has no IR children: restore empty custom slots consistently.
        for(int i=0;i<2;++i)engine.customCabinet(i).install(std::move(assets[static_cast<size_t>(i)]));
        while(tree.getChildWithName("IR").isValid())tree.removeChild(tree.getChildWithName("IR"),nullptr);
        for(int i:{Width,AirCut,Boost,Bite,ReverbAmount,Transpose})if(!tree.getChildWithProperty("id",parameters[i].id).isValid()){juce::ValueTree parameter("PARAM");parameter.setProperty("id",parameters[i].id,nullptr);parameter.setProperty("value",parameters[i].initial,nullptr);tree.addChild(parameter,-1,nullptr);}
        if(!tree.getChildWithProperty("id","reverbType").isValid()){juce::ValueTree parameter("PARAM");parameter.setProperty("id","reverbType",nullptr);parameter.setProperty("value",0,nullptr);tree.addChild(parameter,-1,nullptr);}
        if(!tree.getChildWithProperty("id","pitchOn").isValid()){juce::ValueTree parameter("PARAM");parameter.setProperty("id","pitchOn",nullptr);parameter.setProperty("value",0,nullptr);tree.addChild(parameter,-1,nullptr);}
        // Every pre-channel preset is CH2, including ones saved with Saturated.
        if(!tree.getChildWithProperty("id","ampChannel").isValid()){juce::ValueTree parameter("PARAM");parameter.setProperty("id","ampChannel",nullptr);parameter.setProperty("value",0,nullptr);tree.addChild(parameter,-1,nullptr);}
        for(const auto* id:{"cabOffA","cabOffB","pitchMode"})if(!tree.getChildWithProperty("id",id).isValid()){juce::ValueTree parameter("PARAM");parameter.setProperty("id",id,nullptr);parameter.setProperty("value",0,nullptr);tree.addChild(parameter,-1,nullptr);}
        int index=-1;const auto id=tree.getProperty("factoryPreset").toString();
        for(size_t i=0;i<factoryPresets().size();++i)if(id==factoryPresets()[i].id)index=static_cast<int>(i);
        // Keep old normalized automation endpoints: 0=CH2, 1=CH3.
        // Old preset files store raw choice 1 for CH3; migrate that raw value.
        if(int(tree.getProperty("schema",0))<8){auto channel=tree.getChildWithProperty("id","ampChannel");if(int(channel.getProperty("value",0))==1)channel.setProperty("value",3,nullptr);}
        tree.setProperty("schema",8,nullptr);
        state.replaceState(tree);
        std::lock_guard lock(assetMessageMutex);
        userPresetName=tree.getProperty("userPresetName").toString();
        factoryIndex=userPresetName.isNotEmpty()?-1:index;lastAssetError.clear();
    }
}
juce::AudioProcessorEditor* MonolithProcessor::createEditor() {return new MonolithEditor(*this);}

#ifndef JEDIPALM_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {return new MonolithProcessor();}

#endif
