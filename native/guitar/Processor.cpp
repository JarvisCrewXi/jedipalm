#include "Processor.h"
#include "Editor.h"

GuitarProcessor::GuitarProcessor()
    :AudioProcessor(BusesProperties().withOutput("DI",juce::AudioChannelSet::stereo(),true)),
     state(*this,nullptr,"GUITAR",guitar::parameters::layout()),phrases(guitar::phrases::library()){
    bypass=state.getRawParameterValue("bypass");
    setZones(guitar::Zones{});
    setUserPresetName("Init");   // every control at its default
    merged.ensureSize(16384);
}

bool GuitarProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    return l.inputBuses.isEmpty()&&l.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
}

void GuitarProcessor::prepareToPlay(double rate,int samples){
    // Preparing resets the performer; what was latched stays latched, as a
    // host re-prepares on every sample rate or buffer change.
    const int articulation=engine.articulationKey.load(),overlap=engine.overlapMode.load();
    engine.prepare(rate,samples);
    if(latchWanted.load()<0)latch(articulation,overlap);
    merged.ensureSize(16384);
}

guitar::Zones GuitarProcessor::zones() const noexcept {
    guitar::Zones z;for(size_t i=0;i<z.top.size();++i)z.top[i]=zoneTop[i].load();return z;
}
void GuitarProcessor::setZones(const guitar::Zones& given) noexcept {
    auto z=given;z.tidy();for(size_t i=0;i<z.top.size();++i)zoneTop[i]=z.top[i];
}

guitar::Settings GuitarProcessor::settings() const noexcept {
    guitar::Settings s;
    const auto v=[&](const char* id){return state.getRawParameterValue(id)->load();};
    s.tuning=int(v("tuning"));s.playstyle=guitar::Playstyle(int(v("playstyle")));s.overlap=guitar::Overlap(int(v("overlap")));
    s.doubleTrack=int(v("doubleTrack"));s.latching=int(v("keyswitchMode"))==0;s.keyBase=int(v("keyswitchOctave"))*12;
    s.chordMs=v("chordMs");s.strumMs=v("strum");s.ringOutMs=v("ringOut");s.resetMs=v("pickReset");s.slideMs=v("slideTime");
    s.bendRange=juce::roundToInt(v("bendRange"));s.vibratoRate=v("vibratoRate");s.trimDb=v("trim");s.pickAttack=v("pickAttack")*.01f;
    s.tightnessMs=v("tightness");s.detuneCents=v("detune");s.humanVelocity=v("humanVelocity")*.01f;s.humanTimingMs=v("humanTiming");
    s.noise=v("noise")*.01f;s.fineCents=v("fineTune");s.a4=v("a4");s.chord=int(v("chord"));s.fretMap=int(v("noteMap"))==0;
    s.bendTimeMs=v("bendTime");s.scaleRoot=int(v("scaleRoot"));s.scale=int(v("scale"));s.pattern=int(v("pattern"));
    s.panLeft=v("panLeft")*.01f;s.panRight=v("panRight")*.01f;s.pickup=int(v("pickup"));s.pickupBlend=v("pickupBlend")*.01f;s.tone=v("tone")*.1f;s.pickNoise=v("pickNoise")*.01f;s.scoop=v("scoop")*.01f;
    s.zones=zones();
    return s;
}

void GuitarProcessor::audition(const juce::MidiMessage& m) noexcept {
    if(m.getRawDataSize()>3)return;
    const auto scope=fifo.write(1);
    if(scope.blockSize1>0){auto& slot=pending[size_t(scope.startIndex1)];slot.fill(0);std::copy_n(m.getRawData(),m.getRawDataSize(),slot.begin());}
}

void GuitarProcessor::openPort(){
#if JUCE_MAC
    if(!port)port=juce::MidiOutput::createNewDevice("JediPalm Guitar");
    portLive.store(port!=nullptr,std::memory_order_release);
#endif
}

void GuitarProcessor::press(const juce::MidiMessage& m,double now){
    if(!port||m.getRawDataSize()!=3||!(m.isNoteOn()||m.isNoteOff())){audition(m);return;}
    auto& slot=presses[size_t(pressWrite)%presses.size()];
    if(slot.state.load(std::memory_order_acquire)!=0){audition(m);return;}   // too many in flight
    std::copy_n(m.getRawData(),3,slot.bytes.begin());slot.sent=now;
    slot.key.store(m.getNoteNumber()|(m.isNoteOn()?256:0),std::memory_order_relaxed);
    slot.state.store(1,std::memory_order_release);++pressWrite;
    port->sendMessageNow(m);
}

void GuitarProcessor::pumpPresses(double now){
    // In order, so a fallback plays a click's force-string key before its note.
    while(pressRead<pressWrite){
        auto& slot=presses[size_t(pressRead)%presses.size()];
        int st=slot.state.load(std::memory_order_acquire);
        if(st==1&&now-slot.sent<echoMs)break;
        if(st==1&&slot.state.compare_exchange_strong(st,0)){audition(juce::MidiMessage(slot.bytes[0],slot.bytes[1],slot.bytes[2]));++fallbacks;}
        else slot.state.store(0,std::memory_order_release);
        ++pressRead;
    }
}

void GuitarProcessor::matchEchoes(const juce::MidiBuffer& midi) noexcept {
    for(const auto e:midi){
        if(e.numBytes<3)continue;
        const int status=e.data[0]&0xf0;
        if(status!=0x80&&status!=0x90)continue;
        const int key=(e.data[1]&0x7f)|(status==0x90&&e.data[2]>0?256:0);
        for(auto& slot:presses){
            int st=1;
            if(slot.state.load(std::memory_order_acquire)==1&&slot.key.load(std::memory_order_relaxed)==key&&slot.state.compare_exchange_strong(st,2))break;
        }
    }
}

void GuitarProcessor::render(juce::AudioBuffer<float>& b,const juce::MidiBuffer& midi) noexcept {
    const int samples=b.getNumSamples();
    if(b.getNumChannels()<2||samples<=0)return;
    if(portLive.load(std::memory_order_acquire))matchEchoes(midi);
    // The host's song position seeds the humanizing while it plays, so a
    // bounce repeats exactly; stopped, the engine's own clock does.
    std::int64_t seed=-1;
    auto s=settings();
    if(auto* head=getPlayHead())if(const auto position=head->getPosition()){
        if(const auto bpm=position->getBpm())s.bpm=*bpm;
        if(position->getIsPlaying()){
            if(const auto at=position->getTimeInSamples())seed=*at;
            // STRUM follows the host's sixteenths while it plays.
            if(const auto ppq=position->getPpqPosition()){s.ppq=*ppq;s.barPpq=position->getPpqPositionOfLastBarStart().orFallback(0.);}
        }
    }
    const juce::MidiBuffer* events=&midi;
    const int latched=latchWanted.load(std::memory_order_relaxed)>=0?latchWanted.exchange(-1,std::memory_order_acq_rel):-1;
    if(fifo.getNumReady()>0||previewNow>=0||previewWanted.load(std::memory_order_acquire)>=0||latched>=0){
        merged.clear();
        const auto scope=fifo.read(fifo.getNumReady());
        const auto take=[&](int start,int count){for(int i=0;i<count;++i){const auto& d=pending[size_t(start+i)];
            const int size=juce::MidiMessage::getMessageLengthFromFirstByte(d[0]);merged.addEvent(d.data(),size,0);}};
        take(scope.startIndex1,scope.blockSize1);take(scope.startIndex2,scope.blockSize2);
        for(const auto e:midi)merged.addEvent(e.data,e.numBytes,e.samplePosition);
        previewInto(s,samples);
        if(latched>=0)latchInto(latched,s.keyBase);
        events=&merged;
    }
    engine.process(b.getWritePointer(0),b.getWritePointer(1),samples,*events,s,seed);
    if(bypass->load()>.5f){b.clear(0,0,samples);b.clear(1,0,samples);}
}

void GuitarProcessor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){juce::ScopedNoDenormals denormals;render(b,m);m.clear();}
void GuitarProcessor::processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){render(b,m);b.clear();m.clear();}
juce::AudioProcessorParameter* GuitarProcessor::getBypassParameter() const {return state.getParameter("bypass");}

void GuitarProcessor::getStateInformation(juce::MemoryBlock& out){
    auto tree=state.copyState();
    auto xml=tree.createXml();
    xml->setAttribute("schema",1);
    juce::StringArray tops;for(int t:zones().top)tops.add(juce::String(t));
    xml->setAttribute("zones",tops.joinIntoString(","));
    {juce::ScopedLock l(presetLock);xml->setAttribute("userPresetName",userPresetName);}
    xml->setAttribute("neckView",audienceView()?"audience":"player");
    // The articulation lit on the tab (a preset's PM TIGHT, OPEN...) is not a
    // parameter: saved here, a session reopens playing it.
    xml->setAttribute("articulation",std::clamp(engine.articulationKey.load(),0,guitar::keys::legato-1));
    copyXmlToBinary(*xml,out);
}

void GuitarProcessor::setStateInformation(const void* data,int bytes){
    auto xml=getXmlFromBinary(data,bytes);
    if(!xml||!xml->hasTagName(state.state.getType()))return;
    guitar::Zones z;
    juce::StringArray tops;tops.addTokens(xml->getStringAttribute("zones"),",",{});
    if(tops.size()==int(z.top.size()))for(size_t i=0;i<z.top.size();++i)z.top[i]=tops[int(i)].getIntValue();
    setZones(z);
    {juce::ScopedLock l(presetLock);userPresetName=xml->getStringAttribute("userPresetName").substring(0,100);}
    setAudienceView(xml->getStringAttribute("neckView")=="audience");   // a session from before it: the player's view
    state.replaceState(juce::ValueTree::fromXml(*xml));
    if(xml->hasAttribute("articulation"))latch(xml->getIntAttribute("articulation"),int(state.getRawParameterValue("overlap")->load()));
}

void GuitarProcessor::latch(int articulation,int overlap) noexcept {
    latchWanted.store(std::clamp(articulation,0,guitar::keys::legato-1)|std::clamp(overlap,0,3)<<4,std::memory_order_release);
}
void GuitarProcessor::latchInto(int wanted,int keyBase) noexcept {
    const int articulation=wanted&15,overlap=wanted>>4;juce::ignoreUnused(keyBase);
    // Set, not pressed: with Momentary keyswitches a press let go in the same
    // instant undid itself, and a preset's articulation never applied.
    engine.latch(articulation,overlap);
    if(previewNow>=0){previewArticulation=articulation;previewOverlap=overlap;}
}

// PATTERNS: the phrase auditioning, looped, at the host's tempo while it
// plays and its own otherwise. It never reaches the DAW's MIDI input.
void GuitarProcessor::previewInto(guitar::Settings& s,int samples) noexcept {
    const int wanted=previewWanted.load(std::memory_order_acquire);
    if(wanted!=previewNow){
        if(previewNow>=0){
            // Let the last phrase go: its keys, its strings, and its latched
            // keyswitches back to what the player had before it.
            for(int k=0;k<128;++k)if(previewHeld[size_t(k)]){merged.addEvent(juce::MidiMessage::noteOff(1,k),0);previewHeld[size_t(k)]=false;}
            merged.addEvent(juce::MidiMessage::controllerEvent(1,123,0),0);
            for(int k:{previewArticulation,guitar::keys::legato+previewOverlap}){merged.addEvent(juce::MidiMessage::noteOn(1,s.keyBase+k,juce::uint8(100)),0);merged.addEvent(juce::MidiMessage::noteOff(1,s.keyBase+k),0);}
        } else if(wanted>=0){
            previewArticulation=std::clamp(engine.articulationKey.load(),0,guitar::keys::legato-1);
            previewOverlap=std::clamp(engine.overlapMode.load(),0,3);
        }
        previewNow=wanted>=0&&wanted<int(phrases.size())?wanted:-1;previewAt=0;
    }
    if(previewNow<0)return;
    s.pattern=0;s.chord=0;   // the phrase plays its own notes
    const auto& p=phrases[size_t(previewNow)];
    const double perSample=(s.ppq>=0?s.bpm:p.bpm)/60./std::max(1.,getSampleRate());
    struct Event { int offset,rank; juce::uint8 status,key,velocity; };
    std::array<Event,256> events{};int n=0;
    // The block may run past the phrase's end: the rest is its start again.
    const auto gather=[&](double from,double to,int first){
        for(const auto& note:p.notes){
            const int key=guitar::phrases::keyOf(note,s);if(key<0)continue;
            const double off=std::fmod(note.beat+note.length,p.beats);
            const bool control=note.kind==guitar::phrases::Note::keyswitch||note.kind==guitar::phrases::Note::technique;
            const auto at=[&](double beat){return std::clamp(first+int((beat-from)/perSample),0,samples-1);};
            if(n<int(events.size())&&note.beat>=from&&note.beat<to)events[size_t(n++)]={at(note.beat),control?1:2,0x90,juce::uint8(key),juce::uint8(std::clamp(note.velocity,1,127))};
            if(n<int(events.size())&&off>=from&&off<to)events[size_t(n++)]={at(off),0,0x80,juce::uint8(key),0};
        }
    };
    const double to=previewAt+perSample*samples;
    gather(previewAt,std::min(to,p.beats),0);
    if(to>=p.beats)gather(0,to-p.beats,int((p.beats-previewAt)/perSample));
    previewAt=std::fmod(to,p.beats);previewPosition.store(previewAt/p.beats);
    // Same-sample events: note-offs, then keyswitches and techniques, then notes.
    std::sort(events.begin(),events.begin()+n,[](const Event& a,const Event& b){return a.offset!=b.offset?a.offset<b.offset:a.rank<b.rank;});
    for(int i=0;i<n;++i){
        const auto& e=events[size_t(i)];
        const juce::uint8 bytes[3]{juce::uint8(e.status|0),e.key,e.status==0x90?e.velocity:juce::uint8(0)};
        merged.addEvent(bytes,3,e.offset);
        previewHeld[e.key]=e.status==0x90;
    }
}

juce::AudioProcessorEditor* GuitarProcessor::createEditor(){return new GuitarEditor(*this);}
