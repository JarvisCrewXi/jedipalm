#include "Processor.h"
#include "Editor.h"
#include "PresetLibrary.h"
#include "ChainPresetData.h"
#include "../Reverb.h"
#include "../EngineMode.h"
#if JEDIPALM_CHAIN_INSTRUMENT
#include "../guitar/Presets.h"
#endif

// Keep one authoritative parameter in each existing processor. These proxies
// expose stable, namespaced DAW automation without duplicating parameter state.
class ChainParameter final : public juce::AudioProcessorParameterWithID,
                             private juce::AudioProcessorParameter::Listener {
public:
    ChainParameter(const juce::String& prefix, juce::AudioProcessorParameterWithID& p)
        : AudioProcessorParameterWithID(juce::ParameterID{prefix.toLowerCase()+"."+p.paramID, 1},
                                        prefix+" / "+p.getName(100), p.getLabel()), target(&p) { p.addListener(this); }
    ~ChainParameter() override { detach(); }
    void detach() { if(target) target->removeListener(this); target = nullptr; }
    float getValue() const override { return target->getValue(); }
    void setValue(float v) override { target->setValueNotifyingHost(v); }
    float getDefaultValue() const override { return target->getDefaultValue(); }
    int getNumSteps() const override { return target->getNumSteps(); }
    bool isDiscrete() const override { return target->isDiscrete(); }
    bool isBoolean() const override { return target->isBoolean(); }
    juce::String getText(float v, int n) const override { return target->getText(v, n); }
    float getValueForText(const juce::String& t) const override { return target->getValueForText(t); }
private:
    juce::AudioProcessorParameter* target;
    void parameterValueChanged(int, float v) override { sendValueChangedMessageToListeners(v); }
    void parameterGestureChanged(int, bool begin) override { if(begin) beginChangeGesture(); else endChangeGesture(); }
};

juce::AudioProcessor::BusesProperties ChainProcessor::chainBuses() {
    // The instrument makes its own guitar: no input, only the chain's sound out.
    if constexpr(chain_stages::instrument) return BusesProperties().withOutput("Epic Sound", juce::AudioChannelSet::stereo(), true);
    return BusesProperties()
        .withInput("Guitar DI", juce::AudioChannelSet::mono(), true)
        .withOutput("Epic Sound", juce::AudioChannelSet::stereo(), true);
}
ChainProcessor::ChainProcessor() : AudioProcessor(chainBuses()) {
    addParameter(bypass = new juce::AudioParameterBool(juce::ParameterID{"chain.bypass",1}, "Bypass complete chain", false));
    for(auto* stage : stages) for(auto* p : stage->getParameters()) {
        if(auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*>(p)) {
            auto* proxy = new ChainParameter(stage->getName(), *identified);
            addParameter(proxy); forwarded.push_back(proxy);
        }
    }
    revenant.getBypassParameter()->setValueNotifyingHost(1);
    revenant.getStateInformation(defaultRevenantState);
    // Spectre joins switched off, so every chain saved before it sounds the same.
    spectre.getBypassParameter()->setValueNotifyingHost(1);
    spectre.getStateInformation(defaultSpectreState);
#if JEDIPALM_CHAIN_INSTRUMENT
    guitar.getStateInformation(defaultGuitarState);
#endif
    spectreMidi.ensureSize(8192);
    pedal=chain_footswitch::Settings::load(pedalFile);
    footswitch.wants=[this](const juce::String& name,bool pickedPresent){ return pedal.wants(name,pickedPresent); };
    footswitch.picked=[this]{ return pedal.device; };
    footswitch.onMessage=[this](const juce::MidiMessage& m){ footswitchMessage(m,juce::Time::getMillisecondCounterHiRes()); };
    // AUTO LEVEL: Aftermath's held gain, driven from here.
    levelWatched=chain_level::watch(std::vector<juce::AudioProcessor*>(stages.begin(),stages.end()));
    if(wrapperType!=wrapperType_Undefined)levelStore.use(chain_level::Store::defaultFile());   // checks and tools: in memory
    aftermath.autoLevel().active=true;
    if(auto* channel=monolith.state.getParameter("ampChannel"))channel->addListener(this);
    updateLevel(true);
    startTimerHz(30);
}
ChainProcessor::~ChainProcessor() {
    stopTimer();
    if(auto* channel=monolith.state.getParameter("ampChannel"))channel->removeListener(this);
    levelStore.save();
    // AudioProcessor owns the proxy objects, and destroys them after our children.
    for(auto* proxy : forwarded) proxy->detach();
}
bool ChainProcessor::isBusesLayoutSupported(const BusesLayout& b) const {
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
    if constexpr(chain_stages::instrument) return in.isDisabled() && out == juce::AudioChannelSet::stereo();
    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo())
        && (out == in || out == juce::AudioChannelSet::stereo());
}
void ChainProcessor::prepareToPlay(double sr, int samples) {
    rate = sr; blockSize = samples;
    load.reset(sr,samples); for(auto& stage : stageLoad) stage.reset(sr,samples);
    for(size_t i=0; i<stages.size(); ++i) {
        auto* p = stages[i];
        // Lifeblood takes the player's DI; in the instrument, GUITAR's, in
        // stereo for its two takes (a single take is the same on both sides).
        const auto first = chain_stages::instrument ? juce::AudioChannelSet::stereo() : getChannelLayoutOfBus(true,0);
        const auto in = i == 0 ? first : getChannelLayoutOfBus(false,0);
        // The main buses; any other (Spectre's sidechain) off: the chain feeds
        // that itself. GUITAR has no input at all.
        BusesLayout b=p->getBusesLayout(); b.outputBuses.set(0,getChannelLayoutOfBus(false,0));
        if(!b.inputBuses.isEmpty()) b.inputBuses.set(0,in);
        for(int extra=1;extra<b.inputBuses.size();++extra) b.inputBuses.set(extra,juce::AudioChannelSet::disabled());
        const bool accepted=p->setBusesLayout(b);
        jassert(accepted); juce::ignoreUnused(accepted);
        p->setRateAndBufferSizeDetails(sr,samples);
        p->prepareToPlay(sr,samples);
    }
    // Room for a block bigger than promised (hosts do send them), so the
    // audio thread never has to allocate.
    const int roomy=std::max(samples,8192);
    keyLine.setSize(2,int(sr)+roomy+1);keyLine.clear();spectreKey.setSize(2,roomy);spectreKey.clear();keyWrite=0;
    routeFadeLength=std::max(1,int(sr*.008));routeGain=1;routeStage=0;routeFresh=true;
    spectreMidi.ensureSize(8192);
    updateLatency();
}
int ChainProcessor::spectreKeyDelay() const {
    // Lifeblood, and the amp if it comes before Spectre's first pedal.
    // Revenant's pedals look ahead at nothing and add none.
    int before=lifeblood.getLatencySamples()+revenant.getLatencySamples();
    for(int block : routeNow){
        if(chain_routing::board(block)==chain_routing::spectreBoard) break;
        if(block==chain_routing::amp) before+=monolith.getLatencySamples();
    }
    return before;
}
void ChainProcessor::releaseResources() { for(auto* p : stages) p->releaseResources(); }
void ChainProcessor::updateLatency() {
    int total=0; for(auto* p : stages) total+=p->getLatencySamples();
    if(total!=getLatencySamples()) setLatencySamples(total);
    // The looper lines its loops up against the whole delay from a note
    // being played to its being heard: the device's round trip (the
    // standalone app's device is ours to ask; a DAW's is not) and the stages
    // after Lifeblood.
    int roundTrip=0;
    if(deviceManager) if(auto* device=deviceManager->getCurrentAudioDevice()) roundTrip=device->getInputLatencyInSamples()+device->getOutputLatencyInSamples();
    lifeblood.setLooperTiming(roundTrip,total-lifeblood.getLatencySamples());
}
void ChainProcessor::processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer& m) { run(b,m,bypass->get()); }
void ChainProcessor::processBlockBypassed(juce::AudioBuffer<float>& b, juce::MidiBuffer& m) { run(b,m,true); }
void ChainProcessor::run(juce::AudioBuffer<float>& b, juce::MidiBuffer& m, bool off) {
    juce::ScopedNoDenormals denormals;
    const int samples=b.getNumSamples();
    const auto clock=[]{ return juce::Time::getMillisecondCounterHiRes(); };
    struct Measure { juce::AudioProcessLoadMeasurer& load; int samples; double start;
        ~Measure(){ if(samples>0) load.registerRenderTime(juce::Time::getMillisecondCounterHiRes()-start,samples); } } total{load,samples,clock()};
    std::array<double,stageCount> spent{};
#if JEDIPALM_CHAIN_INSTRUMENT
    // GUITAR plays the host's notes into the chain first, so the input meter,
    // Spectre's ears, Lifeblood's tuner and the looper all hear the DI. It
    // plays through a bypassed chain too: the dry guitar.
    {const double start=clock();guitar.setPlayHead(getPlayHead());guitar.render(b,m);spent[size_t(chain_stages::guitarIndex)]+=clock()-start;}
    const int diChannels=std::min(2,b.getNumChannels());
#else
    const int diChannels=getTotalNumInputChannels();
#endif
    float input=0; for(int c=0;c<diChannels;++c) input=std::max(input,b.getMagnitude(c,0,b.getNumSamples()));
    inputPeak=input;
    // Spectre's treadle answers the host's expression controller in the
    // instrument; no other stage takes MIDI.
    spectreMidi.clear();
    if constexpr(chain_stages::instrument) for(const auto e:m) if(e.numBytes==3&&(e.data[0]&0xf0)==0xb0) spectreMidi.addEvent(e.data,3,e.samplePosition);
    m.clear();
    // A new route waits for the sound to dip out (below); a chain that has not
    // played yet, or a bypassed one, takes it at once.
    {const auto wanted=chain_routing::unpack(routeWanted.load());
     if(routeStage==0&&wanted!=routeNow){if(routeFresh||off)routeNow=wanted;else routeStage=1;}
     routeFresh=false;routeHeard=chain_routing::pack(routeNow);}
    // Spectre's key: the DI as it arrives, read back behind everything in front of Spectre.
    // A block bigger than promised grows it, once per size; Spectre reads it
    // to the block's end, so it is always the block's length.
    if(spectreKey.getNumSamples()<samples) spectreKey.setSize(2,samples,false,false,true);
    if(keyLine.getNumSamples()<=samples+1)spectreKey.clear(0,samples);   // a block over a second long: no key this time
    else{
        const int line=keyLine.getNumSamples(),inputs=std::max(1,std::min(2,diChannels));
        const int delay=juce::jlimit(0,line-samples-1,spectreKeyDelay());
        for(int c=0;c<2;++c){
            const float* in=b.getReadPointer(std::min(c,inputs-1));float* store=keyLine.getWritePointer(c);float* out=spectreKey.getWritePointer(c);
            for(int i=0;i<samples;++i){store[(keyWrite+i)%line]=in[i];out[i]=store[(keyWrite+i-delay+line)%line];}
        }
        keyWrite=(keyWrite+samples)%line;
    }
    // Lifeblood > the route > Aftermath. Tabs never change routing. Each
    // board keeps its own tempo (the host's in a DAW): Revenant does not
    // follow the loops'.
    const auto whole=[&](juce::AudioProcessor& stage,int index){
        stage.setPlayHead(getPlayHead());
        const double start=clock();
        if(off) stage.processBlockBypassed(b,m); else stage.processBlock(b,m);
        spent[size_t(index)]+=clock()-start;
    };
    whole(lifeblood,0);
    runRoute(b,m,off,spent);
    whole(aftermath,2);
    // Moving a pedal or the amp: out over 8 ms, the new route, back in.
    if(routeStage!=0){
        const float step=1.f/float(routeFadeLength);
        for(int i=0;i<samples;++i){
            routeGain=routeStage==1?std::max(0.f,routeGain-step):std::min(1.f,routeGain+step);
            const float g=routeGain*routeGain*(3-2*routeGain);
            for(int c=0;c<b.getNumChannels();++c)b.setSample(c,i,b.getSample(c,i)*g);
        }
        if(routeStage==1&&routeGain<=0){routeNow=chain_routing::unpack(routeWanted.load());routeStage=2;}
        else if(routeStage==2&&routeGain>=1)routeStage=0;
    }
    // The looper set after the amp records and plays here, at the very end,
    // and the click goes on last of all: never recorded, never coloured.
    const double looperStart=clock();
    lifeblood.processLooperAtEnd(b);
    lifeblood.addLooperClick(b);
    spent[0]+=clock()-looperStart;
    if(samples>0) for(size_t i=0;i<spent.size();++i) stageLoad[i].registerRenderTime(spent[i],samples);
    float output=0; for(int c=0;c<b.getNumChannels();++c) output=std::max(output,b.getMagnitude(c,0,b.getNumSamples()));
    outputPeak=output;
}
// The amp and the boards' pedals, in the route's order. Each run of a
// board's pedals side by side is one pass of that board; a board split
// across the amp runs in two or more passes inside one block (begin,
// passes, finish). Blocks longer than the boards hold are taken in pieces.
void ChainProcessor::runRoute(juce::AudioBuffer<float>& b,juce::MidiBuffer& m,bool off,std::array<double,chain_stages::count>& spent){
    const auto clock=[]{ return juce::Time::getMillisecondCounterHiRes(); };
    const int n=b.getNumSamples(),room=std::max(1,std::min(revenant.routedCapacity(),spectre.routedCapacity()));
    // How many passes each board makes, so its last one gives OUTPUT.
    std::array<int,3> passes{};
    for(int i=0;i<chain_routing::count;++i)if(i==0||chain_routing::board(routeNow[size_t(i)])!=chain_routing::board(routeNow[size_t(i-1)]))++passes[size_t(chain_routing::board(routeNow[size_t(i)]))];
    for(auto* stage:{static_cast<juce::AudioProcessor*>(&monolith),static_cast<juce::AudioProcessor*>(&revenant),static_cast<juce::AudioProcessor*>(&spectre)})stage->setPlayHead(getPlayHead());
    for(int at=0;at<n;at+=room){
        const int length=std::min(room,n-at);
        juce::AudioBuffer<float> part(b.getArrayOfWritePointers(),b.getNumChannels(),at,length);
        juce::AudioBuffer<float> key(spectreKey.getArrayOfWritePointers(),2,at,length);
        {const double start=clock();revenant.beginRouted(length,off);spent[3]+=clock()-start;}
        {const double start=clock();spectre.beginRouted(length,spectreMidi,&key,off);spent[4]+=clock()-start;}
        spectreMidi.clear();   // the treadle's controllers belong to the first piece
        std::array<int,3> done{};
        for(int i=0;i<chain_routing::count;){
            const int board=chain_routing::board(routeNow[size_t(i)]);
            int end=i+1;
            if(board!=chain_routing::monolithBoard)while(end<chain_routing::count&&chain_routing::board(routeNow[size_t(end)])==board)++end;
            const double start=clock();
            if(board==chain_routing::monolithBoard){
                if(off) monolith.processBlockBypassed(part,m); else monolith.processBlock(part,m);
                spent[1]+=clock()-start;
            } else {
                std::array<int,chain_routing::count> pedals{};
                for(int k=i;k<end;++k)pedals[size_t(k-i)]=chain_routing::pedalOf(routeNow[size_t(k)]);
                auto& count=done[size_t(board)];
                const bool firstPass=count==0,lastPass=++count==passes[size_t(board)];
                if(board==chain_routing::revenantBoard){revenant.runRouted(part,pedals.data(),end-i,firstPass,lastPass);spent[3]+=clock()-start;}
                else {spectre.runRouted(part,pedals.data(),end-i,firstPass,lastPass);spent[4]+=clock()-start;}
            }
            i=end;
        }
        {const double start=clock();revenant.finishRouted();spent[3]+=clock()-start;}
        {const double start=clock();spectre.finishRouted();spent[4]+=clock()-start;}
    }
}
juce::String ChainProcessor::presetName() const { juce::ScopedLock lock(const_cast<ChainProcessor*>(this)->nameLock); return name; }
void ChainProcessor::getStateInformation(juce::MemoryBlock& out) {
    // Schema 4 adds GUITAR as stage 5. The effect writes it only for a chain
    // the instrument made, so its own chains stay schema 3.
#if JEDIPALM_CHAIN_INSTRUMENT
    const bool sixth=true;
#else
    juce::MemoryBlock carried;{juce::ScopedLock guard(nameLock);carried=guitarState;}
    const bool sixth=carried.getSize()>0;
#endif
    juce::XmlElement root("JEDIPALM_CHAIN"); root.setAttribute("schema",sixth?4:3); root.setAttribute("name",presetName());
    root.setAttribute("tab",selectedTab.load()); root.setAttribute("bypass",bypass->get());
    root.setAttribute("route",chain_routing::text(route()));
    root.setAttribute("autoLevel",autoLevel());
    if(footswitch.followsAlways())root.setAttribute("followFootswitch",true);   // read back by a session only
    for(size_t i=0;i<stages.size();++i) {
        juce::MemoryBlock state; stages[i]->getStateInformation(state);
        auto* element=root.createNewChildElement("STAGE"); element->setAttribute("id",int(i));
        element->addTextElement(state.toBase64Encoding());
    }
#if !JEDIPALM_CHAIN_INSTRUMENT
    if(sixth){auto* element=root.createNewChildElement("STAGE");element->setAttribute("id",chain_stages::guitarIndex);element->addTextElement(carried.toBase64Encoding());}
#endif
    copyXmlToBinary(root,out);
}
bool ChainProcessor::restore(const void* data, int bytes, bool session) {
    if(bytes<=0 || bytes>48*1024*1024) return false;
    auto xml=getXmlFromBinary(data,bytes);
    // Schema 1: three stages; 2: Revenant added; 3: Spectre added; 4: GUITAR added.
    const int schema=xml?xml->getIntAttribute("schema"):0;
    if(!xml || !xml->hasTagName("JEDIPALM_CHAIN") || schema<1 || schema>4) return false;
    const int count=schema==4?6:schema+2;
    std::array<juce::MemoryBlock,6> states; std::array<bool,6> found{};
    const std::array<const char*,6> tags{"LIFEBLOOD","MONOLITH","AFTERMATH","REVENANT","SPECTRE","GUITAR"};
    for(auto* e=xml->getFirstChildElement();e;e=e->getNextElement()) {
        int id=e->getIntAttribute("id",-1);
        if(!e->hasTagName("STAGE") || id<0 || id>=count || found[size_t(id)]) return false;
        if(!states[size_t(id)].fromBase64Encoding(e->getAllSubText())) return false;
        auto child=getXmlFromBinary(states[size_t(id)].getData(),int(states[size_t(id)].getSize()));
        if(!child || !child->hasTagName(tags[size_t(id)])) return false;
        found[size_t(id)]=true;
    }
    if(!std::all_of(found.begin(),found.begin()+count,[](bool b){return b;})) return false;
    // Recalled while the audio runs, as each board is on its own: every one
    // takes its state through its parameters' atomics, and Monolith hands
    // its IRs over lock-free. Holding the callback lock here stalled the
    // audio for the whole recall (five boards parsed, IRs decoded), a
    // dropout on every preset change from the footswitch.
#if JEDIPALM_CHAIN_INSTRUMENT
    // GUITAR's neck view is the player's: a session brings back its own, a
    // preset keeps the one on the screen. So is its key setup (keyswitches,
    // the note map, A4, its power switch), which GUITAR's own presets never
    // move either: recorded MIDI must play the same strings after a switch.
    const bool audience=guitar.audienceView();
    std::vector<std::pair<juce::RangedAudioParameter*,float>> keySetup;
    for(auto* p:guitar.getParameters())if(auto* r=dynamic_cast<juce::RangedAudioParameter*>(p);r&&guitar::presets::playerSetup(r->paramID))keySetup.push_back({r,r->getValue()});
#endif
    levelHeldBack=true;   // half a chain is not settings to look up
    // The expression pedal learned on this rig is the rig's: a footswitch
    // preset, a factory chain or an import keeps it. A session brings its own.
    const int pedalCC=spectre.expressionCC.load();
    for(int i=0;i<std::min(count,stageCount);++i) stages[size_t(i)]->setStateInformation(states[size_t(i)].getData(),int(states[size_t(i)].getSize()));
    if(count<4)revenant.setStateInformation(defaultRevenantState.getData(),int(defaultRevenantState.getSize()));
    if(count<5)spectre.setStateInformation(defaultSpectreState.getData(),int(defaultSpectreState.getSize()));
    if(!session)spectre.expressionCC=pedalCC;
#if JEDIPALM_CHAIN_INSTRUMENT
    // A chain from the effect: GUITAR as it comes.
    if(count<6)guitar.setStateInformation(defaultGuitarState.getData(),int(defaultGuitarState.getSize()));
    if(!session||count<6){guitar.setAudienceView(audience);for(const auto& [r,v]:keySetup)if(r->getValue()!=v)r->setValueNotifyingHost(v);}
#else
    juce::ignoreUnused(session);
    {juce::ScopedLock guard(nameLock);guitarState=count==6?states[5]:juce::MemoryBlock{};}
#endif
    moveAmbienceToRevenant(states[0]);
    bypass->setValueNotifyingHost(xml->getBoolAttribute("bypass")?1.f:0.f);
    // A chain saved before routing, or with a route this build cannot read,
    // plays in the standard order.
    setRoute(chain_routing::parse(xml->getStringAttribute("route")).value_or(chain_routing::standard));
    // AUTO LEVEL is on for every chain saved before it, and for any saved with it on.
    setAutoLevel(xml->getBoolAttribute("autoLevel",true));
    if(session)footswitch.setFollowAlways(xml->getBoolAttribute("followFootswitch"));   // the pedal's timer opens or closes it
    {const int tab=xml->getIntAttribute("tab",defaultTab);selectedTab=tab>=0&&tab<stageCount?tab:defaultTab;}
    {juce::ScopedLock guard(nameLock);name=xml->getStringAttribute("name","My Complete Chain").substring(0,100);}
    levelHeldBack=false;
    updateLevel(true);
    return true;
}
void ChainProcessor::setStateInformation(const void* p,int n) { restore(p,n,true); }
// AUTO LEVEL. What Aftermath learned for the settings playing is kept; new
// settings are looked up, so ones heard before come in at their level in the
// same block as the switch. Unknown ones after a preset or channel switch
// start at their own level (fresh); after a knob, at the level they had.
void ChainProcessor::updateLevel(bool switched) {
    std::lock_guard<std::mutex> guard(levelLock);
    auto& held=aftermath.autoLevel();
    held.on=autoLevelOn.load();
    held.paused=lifeblood.looper().running.load();   // loops playing are not the settings' sound
    if(levelEpoch>0&&!held.known.load()&&held.learnedEpoch.load()==levelEpoch){
        const float heard=held.learned.load();levelStore.keep(levelPrint,heard);held.loudness=heard;held.known=true;
    }
    const auto print=settingsPrint();
    if(levelEpoch>0&&print==levelPrint)return;
    levelPrint=print;
    if(const auto heard=levelStore.find(print)){held.loudness=*heard;held.known=true;held.fresh=false;}
    else{held.known=false;held.fresh=switched;}
    held.epoch=++levelEpoch;
}
// What AUTO LEVEL knows the settings by: every knob and the route, and what
// moves the loudness without a knob, Monolith's custom IRs and its MODE. Those
// two count only away from their defaults, so levels learned before keep
// their prints. Message thread.
std::uint64_t ChainProcessor::settingsPrint() {
    auto print=chain_level::fingerprint(levelWatched,routeWanted.load());
    for(int slot=0;slot<2;++slot)if(const auto ir=monolith.irName(slot);ir.isNotEmpty())print=chain_level::mix(print,std::uint64_t(std::hash<std::string>{}(ir.toStdString()))+std::uint64_t(slot));
    if(const int mode=monolith::engineMode();mode!=monolith::QualityMode)print=chain_level::mix(print,0x6d6f6465ull+std::uint64_t(mode));
    return print;
}
// The amp's channel moved from a screen (Monolith's own switch): at once, not
// on the next tick. From the host's automation it waits for the timer, as
// nothing that locks may run on the audio thread.
void ChainProcessor::parameterValueChanged(int,float) {
    if(!levelHeldBack.load()&&juce::MessageManager::existsAndIsCurrentThread())updateLevel(true);
}
// Chains saved before the looper kept ECHO and SPACE on Lifeblood. They live
// on Revenant now, as its DELAY and WRAITH, so an old chain's are carried
// across into whichever of those is free, at the same time, repeats and tone
// and at the same level. A Revenant pedal already in use is never taken over,
// nor a Revenant that was set up and then switched off.
void ChainProcessor::moveAmbienceToRevenant(const juce::MemoryBlock& lifebloodState){
    auto xml=getXmlFromBinary(lifebloodState.getData(),int(lifebloodState.getSize()));
    if(!xml||xml->getIntAttribute("schema",0)>=4)return;
    const auto old=[&](const char* id,float fallback){
        for(auto* p=xml->getFirstChildElement();p;p=p->getNextElement())if(p->hasTagName("PARAM")&&p->getStringAttribute("id")==id)return float(p->getDoubleAttribute("value",fallback));
        return fallback;};
    const bool echo=old("delayOn",1)>.5f&&old("delayMix",0)>.001f,space=old("spaceOn",1)>.5f&&old("space",0)>.001f;
    if(!echo&&!space)return;
    auto& rs=revenant.state;
    const auto on=[&](const char* id){return rs.getRawParameterValue(id)->load()>.5f;};
    const auto set=[&](const char* id,float value){if(auto* p=rs.getParameter(id))p->setValueNotifyingHost(p->convertTo0to1(value));};
    const bool sleeping=on("bypass");
    bool used=false;for(auto* id:{"chorusOn","flangerOn","tremOn","delayOn","velvetOn","wraithOn"})used|=on(id);
    if(sleeping&&used)return;
    bool moved=false;
    if(echo&&!on("delayOn")){
        // Lifeblood's echo was .45 x (ECHO / 10)^1.6 of the repeat; Revenant's MIX is the repeat's gain.
        set("delayTime",old("time",320));set("delayFeedback",old("feedback",25));set("delayTone",old("tone",3800));
        set("delayMix",100.f*.45f*std::pow(juce::jlimit(0.f,1.f,old("delayMix",0)*.1f),1.6f));
        set("delayMode",old("echoType",0)>.5f?2.f:0.f);set("delaySync",0);set("delayOn",1);moved=true;
    }
    if(space&&!on("wraithOn")){
        // Room, Plate and Church had RT60s of .65, 1.45 and 2.8 s. Per unit of
        // send, their tails measure .73, .74 and .60 of Wraith's natural room at
        // these settings (a strummed burst, 100 to 700 ms after it). Wraith's
        // MIX (ID wraithLevel) is on a square taper: 50 is its natural room.
        const int type=juce::jlimit(0,2,juce::roundToInt(old("reverbType",0)));
        constexpr std::array<float,3> decay{.75f,1.67f,3.22f},tone{50,58,42},level{.731f,.745f,.597f};
        set("wraithMode",type==2?2.f:0.f);set("wraithDecay",decay[size_t(type)]);set("wraithTone",tone[size_t(type)]);
        set("wraithBloom",0);set("wraithShimmer",0);set("wraithFreeze",0);
        set("wraithLevel",50.f*std::sqrt(monolith::Reverb::send(old("space",0))*level[size_t(type)]));
        set("wraithDuck",old("duck",40)>=50?1.f:0.f);set("wraithOn",1);moved=true;
    }
    if(moved&&sleeping)set("bypass",0);
}
juce::Result ChainProcessor::loadPreset(const juce::File& f,const juce::File& libraryRoot) {
    juce::MemoryBlock b;if(f.getSize()>48*1024*1024||!f.loadFileAsData(b))return juce::Result::fail("Cannot read chain preset.");
    std::vector<chain_presets::Entry> files;auto result=chain_presets::named(b,f.getFileNameWithoutExtension(),files,libraryRoot);
    if(result.failed())return result;
    // A chain from the library has filed its plugins' presets already: loading
    // it puts back only those since lost, never over one the player has since
    // saved in that plugin under the same name (nor rewrites megabytes of IRs
    // on every load). An import from outside files them all, as a save does.
    if(f.isAChildOf(chain_presets::directory(libraryRoot)))files.erase(std::remove_if(files.begin(),files.end(),[](const chain_presets::Entry& e){return e.file.existsAsFile();}),files.end());
    auto catalog=chain_presets::catalogFile(f,b,libraryRoot);if(catalog!=juce::File{}&&catalog!=f)files.push_back({catalog,b});result=chain_presets::write(files);if(result.failed())return result;
    return restore(b.getData(),int(b.getSize()))?juce::Result::ok():juce::Result::fail("Invalid chain preset.");
}
juce::Result ChainProcessor::savePreset(const juce::File& f,const juce::File& libraryRoot,bool replaceSameName) {
    juce::MemoryBlock b;getStateInformation(b);std::vector<chain_presets::Entry> files;
    auto result=chain_presets::named(b,f.getFileNameWithoutExtension(),files,libraryRoot);if(result.failed())return result;
    files.push_back({f,b});auto catalog=chain_presets::catalogFile(f,b,libraryRoot);if(catalog!=juce::File{}&&catalog!=f)files.push_back({catalog,b});result=chain_presets::write(files);if(result.failed())return result;
    // Only once the new copy is safely on disk: drop older copies of the same
    // name, which a channel change would otherwise strand in another folder.
    if(replaceSameName){
        juce::Array<juce::File> written;for(const auto& e:files)written.add(e.file);
        for(const auto& stale:chain_presets::matching(f.getFileNameWithoutExtension(),libraryRoot))if(!written.contains(stale))stale.deleteFile();
    }
    const auto xml=getXmlFromBinary(b.getData(),int(b.getSize()));const auto savedName=xml->getStringAttribute("name");
    lifeblood.setUserPresetName(savedName);monolith.setUserPresetName(savedName);aftermath.setUserPresetName(savedName);revenant.setUserPresetName(savedName);spectre.setUserPresetName(savedName);
#if JEDIPALM_CHAIN_INSTRUMENT
    guitar.setUserPresetName(savedName);
#endif
    {juce::ScopedLock lock(nameLock);name=savedName;}return juce::Result::ok();
}
juce::MemoryBlock ChainProcessor::factoryPresetData(int index) const {
 juce::MemoryBlock out;if(index<0||index>=int(chain_presets::factoryTones.size()))return out;
 const auto& tone=chain_presets::factoryTones[size_t(index)];int size=0;const char* data=nullptr;
 for(int i=0;i<ChainPresetData::namedResourceListSize&&!data;++i)
  if(juce::String(ChainPresetData::originalFilenames[i])==tone.file)data=ChainPresetData::getNamedResource(ChainPresetData::namedResourceList[i],size);
 if(!data||size<=0)return out;
 out.append(data,size_t(size));
 if(!chain_presets::renamed(out,tone.name))out.reset();
 return out;
}
int ChainProcessor::ampChannelGroup() const {
    const int choice=juce::roundToInt(monolith.state.getRawParameterValue("ampChannel")->load());
    for(int g=0;g<4;++g)if(chain_presets::channelChoices[size_t(g)]==choice)return g;
    return 0;
}
// The amp's own channel switch: instant, and nothing else in the chain moves.
void ChainProcessor::setAmpChannel(int group) {
    if(auto* p=monolith.state.getParameter("ampChannel")) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(float(chain_presets::channelChoices[size_t(juce::jlimit(0,3,group))])));
        p->endChangeGesture();
    }
    updateLevel(true);
}
std::vector<ChainProcessor::PresetEntry> ChainProcessor::presetMenuOrder() const {
    std::vector<PresetEntry> order;
    std::array<std::vector<PresetEntry>,4> own;
    for(const auto& f:chain_presets::list(presetLibraryRoot)) {
        const int g=chain_presets::categoryOf(f); if(g>=0)own[size_t(g)].push_back({-1,f,f.getFileNameWithoutExtension(),g});
    }
    for(int g=0;g<4;++g) {
        for(int i=chain_presets::factoryGroupStart[size_t(g)];i<chain_presets::factoryGroupStart[size_t(g)+1];++i)
            order.push_back({i,{},chain_presets::factoryTones[size_t(i)].name,g});
        for(auto& e:own[size_t(g)])order.push_back(e);
    }
    return order;
}
// A switch holds a name. Saving a chain under a factory chain's name (Meaty
// at -1 dB) files the player's own copy beside it, and the menu shows both;
// the switch loads the player's, never the factory one it was saved over.
bool ChainProcessor::recallPreset(const juce::String& wanted) {
    if(wanted.isEmpty())return false;
    int factory=-1;
    for(const auto& e:presetMenuOrder()) {
        if(e.name!=wanted)continue;
        if(e.factory>=0){if(factory<0)factory=e.factory;continue;}
        juce::MemoryBlock b; return e.file.loadFileAsData(b)&&restore(b.getData(),int(b.getSize()));
    }
    return factory>=0&&applyFactoryPreset(factory);
}
void ChainProcessor::footswitchMessage(const juce::MidiMessage& m,double nowMs) {
    using chain_footswitch::Trigger;
    if(learning>=0) {
        const auto t=Trigger::from(m); if(t.kind==Trigger::none)return;   // a release, while learning
        for(auto& other:pedal.switches)if(other==t)other={};               // one switch per message
        pedal.switches[size_t(learning)]=t; learning=-1; pedal.save(pedalFile);
        return;
    }
    // Which switch went down, and past bank 1 (C+D on a Chocolate Plus: four
    // programs to a bank) which program. Bank 1 (PC 0-3) is the amp channels,
    // banks 2 to 10 (PC 4-39) presets, bank 11 (PC 40-43) the looper.
    int sw=-1,program=-1;
    for(size_t i=0;i<4;++i) {
        const int edge=pedal.switches[i].edge(m); if(edge==0)continue;
        if(edge<0){holding[i]=false;return;}
        sw=int(i);break;
    }
    if(sw<0&&m.isProgramChange()){
        const int pc=m.getProgramChangeNumber();
        if(pc<chain_footswitch::Settings::firstBankProgram||pc>chain_footswitch::Settings::looperLastProgram)return;   // past bank 11: nothing
        sw=pc%4;program=pc;
    }
    if(sw<0){
        // The pedal's expression input (an EX-P in the Chocolate's EXP jack) is
        // Spectre's treadle: its CC, or the next one moved while EXP learns.
        if(m.isController()){
            const int number=m.getControllerNumber();
            if(spectre.learning.exchange(false)) spectre.expressionCC=number;
            if(number==spectre.expressionCC.load()){ spectre.lastExpression=m.getControllerValue(); spectre.setTreadle(float(m.getControllerValue())*100.f/127.f); }
        }
        return;
    }
    // B+C, on any bank, goes to the looper, and B+C on the looper goes back to
    // the bank before. The pedal keeps its own bank and display, so until it
    // moves (A+B, C+D) the chain plays the bank B+C chose for its switches.
    // Bank 11 (040-043) is the looper too.
    constexpr int looperBank=chain_footswitch::Settings::looperFirstProgram/4;
    const int physical=program>=0?program/4:0;
    if(physical!=overrideFrom)overrideBank=-1;   // the pedal moved: its own bank again
    const int bank=overrideBank>=0?overrideBank:physical;
    const size_t i=size_t(sw);const bool pair=sw==1||sw==2;
    if(pair&&nowMs-pressedAt[3-i]<=comboMs){
        pressedAt.fill(-1e9);pendingAt.fill(0);holding.fill(false);overrideFrom=physical;
        if(bank==looperBank){looperMode=false;overrideBank=lastBank==physical?-1:lastBank;}
        else{
            if(channelBeforePair>=0)setAmpChannel(channelBeforePair);   // the first of the two changed it
            lastBank=bank;overrideBank=looperBank;looperMode=true;selectedTab=0;   // Lifeblood's tab, where the loops show
        }
        channelBeforePair=-1;
        return;
    }
    pressedAt[i]=nowMs;channelBeforePair=-1;
    // B and C wait out the combo window where acting at once could not be
    // taken back: the looper's STOP and UNDO, and a preset load. A and D, and
    // the amp channels (put back if it was B+C), act at once.
    if(bank==looperBank){
        if(!looperMode.exchange(true))selectedTab=0;
        if(pair){pendingAt[i]=nowMs;pendingProgram[i]=-1;}else looperSwitch(sw);
        return;
    }
    looperMode=false;lastBank=bank;
    if(bank>0){
        const int p=bank*4+sw;
        if(pair){pendingAt[i]=nowMs;pendingProgram[i]=p;}else loadBankProgram(p);
        return;
    }
    if(pair)channelBeforePair=ampChannelGroup();
    setAmpChannel(sw);
    holding[size_t(sw)]=pedal.switches[size_t(sw)].kind!=Trigger::program&&pedal.hold[size_t(sw)].isNotEmpty(); downAt[size_t(sw)]=nowMs;
}
void ChainProcessor::footswitchHolds(double nowMs) {
    for(size_t i=0;i<4;++i)if(holding[i]&&nowMs-downAt[i]>=pedal.holdMs){ holding[i]=false; recallPreset(pedal.hold[i]); }
    for(size_t i=0;i<4;++i)if(pendingAt[i]>0&&nowMs-pendingAt[i]>comboMs){
        pendingAt[i]=0;
        if(looperMode)looperSwitch(int(i));else if(pendingProgram[i]>=0)loadBankProgram(pendingProgram[i]);
    }
}
// A bank switch: the preset put on it in FOOTSWITCH; one with none loads the
// PRESETS menu's in order, bank 2 its first four, bank 3 the next. A switch
// whose preset has gone (deleted, renamed) loads nothing: some other sound
// arriving under the player's foot, with no sign why, is worse than none.
void ChainProcessor::loadBankProgram(int pc) {
    if(const auto assigned=pedal.presetFor(pc);assigned.isNotEmpty()){recallPreset(assigned);return;}
    const auto order=presetMenuOrder();const auto k=size_t(pc-chain_footswitch::Settings::firstBankProgram);
    if(k<order.size()){
        const auto& e=order[k];juce::MemoryBlock b;
        if(e.factory>=0)applyFactoryPreset(e.factory);else if(e.file.loadFileAsData(b))restore(b.getData(),int(b.getSize()));
    }
}
// LOOPER MODE's switches. There is no clear: UNDO, pressed again, takes the
// loops away newest first.
//   A  REC: records the next loop (after the count-in); stopped, plays the loops
//   B  PLAY/STOP
//   C  UNDO: removes the newest loop
//   D  the newest loop's pad: mutes and unmutes it (finishes it early while it
//      records, cancels it while it waits)
void ChainProcessor::looperSwitch(int index) {
    using Cmd=lifeblood::Looper::Cmd;
    const auto& view=lifeblood.looper();
    switch(index){
        case 0: lifeblood.loop(Cmd::RecPlay); break;
        case 1: if(view.running.load())lifeblood.loop(Cmd::Stop);else if(view.locked.load())lifeblood.loop(Cmd::RecPlay); break;
        case 2: lifeblood.loop(Cmd::Undo); break;
        case 3: lifeblood.loop(Cmd::PadNewest); break;
        default: break;
    }
}
void ChainProcessor::setFootswitchSettings(const chain_footswitch::Settings& s) {
    const bool newDevice=s.device!=pedal.device;
    pedal=s; pedal.save(pedalFile); holding.fill(false);
    if(newDevice)footswitch.rescan();
}
void ChainProcessor::useFootswitchFile(const juce::File& f) { pedalFile=f; pedal=chain_footswitch::Settings::load(f); }
bool ChainProcessor::applyFactoryPreset(int index){auto b=factoryPresetData(index);return b.getSize()>0&&restore(b.getData(),int(b.getSize()));}
juce::AudioProcessorEditor* ChainProcessor::createEditor() { return new ChainEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChainProcessor(); }
