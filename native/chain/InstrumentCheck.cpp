// The Complete Chain Instrument whole: the host's MIDI through GUITAR and
// every stage after it, its buses and parameters, its state, and its six tabs.
//   chain_instrument_check [folder]   (with a folder: pictures of every tab)
#include "Processor.h"
#include "Editor.h"
#include "PresetLibrary.h"
#include "../guitar/Editor.h"
#include "../guitar/Presets.h"
#include "../guitar/Riffs.h"
#include <iostream>
#include <set>
#include <stdexcept>

static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static float db(float x){return 20.f*std::log10(std::max(x,1e-9f));}
// A host playing: its song position moves with the blocks.
struct Transport final:juce::AudioPlayHead {
    juce::int64 at=0;
    juce::Optional<PositionInfo> getPosition()const override{PositionInfo p;p.setBpm(120.);p.setIsPlaying(true);p.setTimeInSamples(at);p.setPpqPosition(double(at)/24000.);return p;}
};
struct Take { std::vector<float> left,right;float inputPeak=0; };
static Take play(ChainProcessor& chain,const guitar::riffs::Riff& riff,double seconds,int block=256){
    Transport transport;chain.setPlayHead(&transport);
    Take t;const auto total=size_t(seconds*48000);t.left.reserve(total);t.right.reserve(total);
    juce::AudioBuffer<float> audio(2,block);juce::MidiBuffer midi;
    for(size_t at=0;at<total;at+=size_t(block)){
        audio.clear();guitar::riffs::block(riff,48000,juce::int64(at),block,midi);transport.at=juce::int64(at);
        chain.processBlock(audio,midi);
        check(midi.isEmpty(),"The chain passed MIDI on to the host");
        t.inputPeak=std::max(t.inputPeak,chain.inputPeak.load());
        for(int i=0;i<block;++i){check(std::isfinite(audio.getSample(0,i))&&std::isfinite(audio.getSample(1,i)),"Non-finite audio");t.left.push_back(audio.getSample(0,i));t.right.push_back(audio.getSample(1,i));}
    }
    chain.setPlayHead(nullptr);
    return t;
}
static float peakOf(const std::vector<float>& x,size_t from=0,size_t to=SIZE_MAX){float p=0;for(size_t i=from;i<std::min(to,x.size());++i)p=std::max(p,std::abs(x[i]));return p;}
static std::unique_ptr<ChainProcessor> fresh(){auto c=std::make_unique<ChainProcessor>();c->setRateAndBufferSizeDetails(48000,256);c->prepareToPlay(48000,256);return c;}

int main(int argc,char** argv){
    juce::ScopedJuceInitialiser_GUI gui;
    try{
        // ── 1. What the host sees: an instrument, MIDI in, stereo out, no input.
        {auto chain=fresh();
         check(chain->getBusCount(true)==0&&chain->getBusCount(false)==1&&chain->getMainBusNumOutputChannels()==2,"The instrument has the wrong buses");
         check(chain->acceptsMidi()&&!chain->producesMidi(),"The instrument does not take MIDI");
         check(ChainProcessor::stageCount==6&&ChainProcessor::signalOrder[0]==chain_stages::guitarIndex,"GUITAR is not the first stage");
         check(chain->selectedTab.load()==chain_stages::guitarIndex,"The instrument does not open on GUITAR");
         // Every other stage's automation keeps its slot; GUITAR's come after them all.
         const auto& params=chain->getParameters();int firstGuitar=-1,lastOther=-1;
         for(int i=0;i<params.size();++i)if(auto* p=dynamic_cast<juce::AudioProcessorParameterWithID*>(params[i])){
             if(p->paramID.startsWith("guitar."))firstGuitar=firstGuitar<0?i:firstGuitar;else lastOther=i;}
         check(firstGuitar>lastOther&&dynamic_cast<juce::AudioProcessorParameterWithID*>(params[0])->paramID=="chain.bypass","GUITAR's parameters are not appended last");
         bool tuning=false;for(auto* p:params)if(auto* q=dynamic_cast<juce::AudioProcessorParameterWithID*>(p))tuning|=q->paramID=="guitar.tuning";
         check(tuning,"guitar.tuning is not exposed to the host");
         check(chain->getLatencySamples()==chain->lifeblood.getLatencySamples()+chain->monolith.getLatencySamples()+chain->aftermath.getLatencySamples()+chain->revenant.getLatencySamples()+chain->spectre.getLatencySamples(),
               "GUITAR changed the reported latency");
         std::cout<<"an instrument: no input, stereo out, MIDI in; "<<params.size()<<" parameters, GUITAR's last; latency "<<chain->getLatencySamples()<<" samples\n";}

        // ── 2. Notes in, the whole chain's sound out: the meters hear the DI.
        {auto chain=fresh();
         auto riff=guitar::riffs::chugs(160,2.5);for(auto& e:riff)e.seconds+=.5;
         const auto t=play(*chain,riff,3.5);
         const float before=peakOf(t.left,0,size_t(.45*48000)),during=peakOf(t.left,size_t(.5*48000));
         std::cout<<"silence before the riff "<<db(before)<<" dBFS, the riff through the chain "<<db(during)<<" dBFS, DI meter "<<db(t.inputPeak)<<" dBFS\n";
         {
             check(before<std::pow(10.f,-50.f/20.f),"The instrument makes sound with no notes");
             check(during>std::pow(10.f,-30.f/20.f)&&during<1.2f,"The riff did not come through the chain at a sensible level");
             check(t.inputPeak>.05f,"The input meter does not see GUITAR's DI");
         }}

        // ── 3. Two bounces of the same MIDI are the same samples.
        {auto a=fresh(),b=fresh();
         for(auto* c:{a.get(),b.get()}){c->guitar.state.getParameter("humanVelocity")->setValueNotifyingHost(.5f);c->guitar.state.getParameter("humanTiming")->setValueNotifyingHost(.3f);}
         const auto riff=guitar::riffs::chordsAndLead();
         const auto x=play(*a,riff,7.5),y=play(*b,riff,7.5);
         check(x.left==y.left&&x.right==y.right,"Two bounces of the same MIDI differ");
         std::cout<<"two bounces through the whole chain are identical, humanized\n";}

        // ── 4. CC11 moves Spectre's treadle; nothing else reaches the stages.
        {auto chain=fresh();guitar::riffs::Riff r;guitar::riffs::controller(r,.01,11,127);
         play(*chain,r,.05);
         check(chain->spectre.lastExpression.load()==127,"CC11 did not reach Spectre's treadle");
         std::cout<<"CC11 reaches Spectre's treadle\n";}

        // ── 5. State: schema 4 with GUITAR as stage 5; an effect chain loads with GUITAR as it comes.
        {auto chain=fresh();
         auto* tuning=chain->guitar.state.getParameter("tuning");tuning->setValueNotifyingHost(tuning->convertTo0to1(5));
         auto zones=chain->guitar.zones();zones.top[2]=50;chain->guitar.setZones(zones);
         juce::MemoryBlock saved;chain->getStateInformation(saved);
         auto xml=juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize()));
         int stages=0;for(auto* e=xml->getFirstChildElement();e;e=e->getNextElement())++stages;
         check(xml->getIntAttribute("schema")==4&&stages==6,"The instrument does not save schema 4 with six stages");
         auto other=fresh();other->setStateInformation(saved.getData(),int(saved.getSize()));
         check(juce::roundToInt(other->guitar.state.getRawParameterValue("tuning")->load())==5&&other->guitar.zones().top[2]==50,"GUITAR's settings did not come back");
         // The player's key setup stays through any chain, as through GUITAR's own presets.
         auto* octave=other->guitar.state.getParameter("keyswitchOctave");const float octaveWas=octave->getValue();
         octave->setValueNotifyingHost(octaveWas<.5f?1.f:0.f);const float octaveSet=octave->getValue();
         check(other->applyFactoryPreset(0),"A factory chain did not load");
         check(juce::roundToInt(other->guitar.state.getRawParameterValue("tuning")->load())==0&&other->guitar.zones().top[2]==44,"An effect chain did not reset GUITAR");
         check(octave->getValue()==octaveSet,"A chain preset moved GUITAR's keyswitch octave");
         other->setStateInformation(saved.getData(),int(saved.getSize()));
         check(octave->getValue()==octaveWas,"A session did not bring back its own keyswitch octave");
         // The preset library files a schema-4 chain, and loads it back.
         const auto root=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("jedipalm-instrument-check");root.deleteRecursively();
         chain->presetLibraryRoot=root;
         check(chain->savePreset(chain_presets::directory(root).getChildFile("Eight Strings.jpchain"),root).wasOk(),"An instrument chain did not save");
         auto loaded=fresh();loaded->presetLibraryRoot=root;
         check(loaded->loadPreset(chain_presets::directory(root).getChildFile("Eight Strings.jpchain"),root).wasOk()&&juce::roundToInt(loaded->guitar.state.getRawParameterValue("tuning")->load())==5,"An instrument chain did not load back");
         root.deleteRecursively();
         std::cout<<"state: schema 4, GUITAR restored; effect chains load with GUITAR's defaults; the library saves and loads it\n";}

        // ── 6. GUITAR's power switch silences it; bypassing the chain leaves the dry guitar.
        {auto chain=fresh();
         chain->guitar.getBypassParameter()->setValueNotifyingHost(1);
         const auto off=play(*chain,guitar::riffs::chugs(160,1),1);
         check(peakOf(off.left)<std::pow(10.f,-50.f/20.f),"GUITAR switched off still plays");
         auto dry=fresh();dry->getBypassParameter()->setValueNotifyingHost(1);
         const auto t=play(*dry,guitar::riffs::chugs(160,1),1.2);
         check(peakOf(t.left)>.05f,"Bypassing the chain silenced the guitar");
         std::cout<<"GUITAR off is silent; BYPASS ALL plays the dry DI\n";}

        // ── 6b. Clicks on the tab go out through the "JediPalm Guitar" port and
        //        play when the DAW sends them back; one it never sends back plays
        //        here after echoMs. Without the port (Windows) a click plays at once.
        {auto chain=fresh();auto& g=chain->guitar;g.openPort();
         juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;
         const auto run=[&](std::initializer_list<juce::MidiMessage> host){midi.clear();for(const auto& m:host)midi.addEvent(m,0);audio.clear();chain->processBlock(audio,midi);};
         const int force=guitar::keys::forceString+guitar::maxStrings-1-5;   // string 6
         const auto on=[&](int key){return juce::MidiMessage::noteOn(1,key,juce::uint8(100));};
         const auto off=[&](int key){return juce::MidiMessage::noteOff(1,key);};
         const int key=guitar::keyOfPitch(47,g.settings());   // B1, in the default note map
         const auto down=[&](double t){g.press(on(force),t);g.press(on(key),t);};
         const auto up=[&](double t){g.press(off(key),t);g.press(off(force),t);};
         const auto sounding=[&]{return g.engine.view[5].note.load();};
         down(0);run({});
         if(g.portOpen()){
             check(sounding()<0,"A click sent to the DAW also played at once");
             g.pumpPresses(GuitarProcessor::echoMs*.5);run({});
             check(sounding()<0&&g.fallbacks==0,"A click played here before the DAW had its chance");
             g.pumpPresses(GuitarProcessor::echoMs+10);run({});
             check(sounding()==47&&g.fallbacks==2,"A click the DAW never sent back did not play, on its string");
             up(200);g.pumpPresses(200+GuitarProcessor::echoMs+10);for(int i=0;i<40;++i)run({});
             down(1000);run({on(force),on(key)});
             check(sounding()==47,"A click the DAW sent back did not play on its string");
             up(1010);run({off(key),off(force)});g.pumpPresses(1010+GuitarProcessor::echoMs+10);
             check(g.fallbacks==4,"A click the DAW sent back also played here");
             std::cout<<"clicks: out through the \"JediPalm Guitar\" port, back from the DAW on their string; played here when the DAW is silent\n";
         } else {
             check(sounding()==47,"Without a MIDI port a click did not play at once, on its string");
             up(10);run({});
             std::cout<<"clicks: no virtual MIDI port here; they play at once, on their string\n";
         }}

        // ── 6c. The articulation keys on the tab (the same presses as a click)
        //        choose what plays: each lights the engine's articulation, and a
        //        palm mute dies where an open note rings.
        {auto chain=fresh();auto& g=chain->guitar;g.openPort();
         juce::AudioBuffer<float> audio(2,512);juce::MidiBuffer midi;double t=0;
         const auto run=[&]{midi.clear();audio.clear();chain->processBlock(audio,midi);return audio;};
         const auto tap=[&](int key,int velocity=100){
             g.press(juce::MidiMessage::noteOn(1,key,juce::uint8(velocity)),t);g.press(juce::MidiMessage::noteOff(1,key),t+1);
             t+=GuitarProcessor::echoMs+20;g.pumpPresses(t);run();};
         const int base=g.settings().keyBase;
         for(int k=0;k<guitar::keys::articulationKeys;++k){
             tap(base+k);
             if(k<guitar::keys::legato)check(g.engine.articulationKey.load()==k,"An articulation key on the tab did not choose its articulation");
             else check(g.engine.overlapMode.load()==k-guitar::keys::legato,"An overlap key on the tab did not choose its overlap");
         }
         const auto ring=[&](int articulation){
             tap(base+articulation);tap(base+guitar::keys::legato);
             g.press(juce::MidiMessage::noteOn(1,guitar::keyOfPitch(47,g.settings()),juce::uint8(100)),t);t+=GuitarProcessor::echoMs+20;g.pumpPresses(t);
             double late=0;for(int b=0;b<40;++b){const auto& a=run();if(b>=30)late+=a.getRMSLevel(0,0,a.getNumSamples());}
             g.press(juce::MidiMessage::noteOff(1,guitar::keyOfPitch(47,g.settings())),t);t+=GuitarProcessor::echoMs+20;g.pumpPresses(t);
             for(int b=0;b<60;++b)run();
             return late;};
         const double open=ring(guitar::keys::open),tight=ring(guitar::keys::muteTight);
         check(open>tight*10,"PM TIGHT from the tab did not mute against OPEN");
         std::cout<<"articulation keys on the tab choose all eight articulations and four overlaps; PM TIGHT dies where OPEN rings\n";}

        // ── 7. Six tabs in signal order, GUITAR first, each plugin at its own shape.
        {auto chain=fresh();ChainEditor editor(*chain);editor.setNativeSizing(false);editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);
         std::vector<std::pair<int,juce::String>> keys;
         for(auto* child:editor.getChildren())if(auto* b=dynamic_cast<chain_ui::HardwareTab*>(child))keys.push_back({b->getX(),b->getButtonText()});
         std::sort(keys.begin(),keys.end());
         check(keys.size()==6&&keys[0].second=="GUITAR"&&keys[1].second=="LIFEBLOOD"&&keys[5].second=="AFTERMATH","The tabs are not GUITAR then the chain in signal order");
         for(int tab=0;tab<ChainProcessor::stageCount;++tab){
             editor.select(tab);
             auto* stage=editor.findChildWithID("chain-stage");check(stage!=nullptr,"Missing plugin stage");
             juce::AudioProcessorEditor* active=nullptr;for(auto* child:stage->getChildren())if(auto* e=dynamic_cast<juce::AudioProcessorEditor*>(child);e&&e->isVisible())active=e;
             check(active&&active->getX()>=0&&active->getRight()<=stage->getWidth()&&(tab!=chain_stages::guitarIndex||active->getY()==0),"A plugin extends outside the window, or GUITAR's header is hidden");
             const double aspect=tab==chain_stages::guitarIndex?double(GuitarEditor::nativeWidth)/GuitarEditor::nativeHeight:tab==2?1040./1214.:1000./1194.;
             check(std::abs(active->getWidth()/aspect-active->getHeight())<3,"A plugin is stretched");
             if(tab==chain_stages::guitarIndex){
                 auto* g=dynamic_cast<GuitarEditor*>(active);check(g!=nullptr,"The GUITAR tab is not the guitar editor");
                 // Play a chord so the fretboard shows it.
                 guitar::riffs::Riff r;for(int k:{24,31,36})guitar::riffs::note(r,.01,2.,k,96);   // C0 up: a power chord on the lowest string
                 Transport transport;chain->setPlayHead(&transport);juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;
                 for(int b=0;b<20;++b){audio.clear();guitar::riffs::block(r,48000,b*256,256,midi);transport.at=b*256;chain->processBlock(audio,midi);}
                 chain->setPlayHead(nullptr);g->advanceVisualsForTesting();
                 int lit=0;for(const auto& v:chain->guitar.engine.view)lit+=v.note.load()>=0;
                 check(lit==3,"The fretboard does not show the chord being played");
             }
             editor.advanceVisualsForTesting();
             const auto picture=[&](const juce::String& name){
                 if(argc<=1)return;
                 juce::File folder(argv[1]);folder.createDirectory();
                 auto shot=editor.createComponentSnapshot(editor.getLocalBounds(),true,1.f);
                 auto stream=folder.getChildFile(name+".png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);
             };
             picture("instrument-"+juce::String(tab));
             if(tab==chain_stages::guitarIndex)if(auto* g=dynamic_cast<GuitarEditor*>(active)){
                 // Every page, and a scale darkening the neck and the keys.
                 for(int page=0;page<GuitarEditor::pageCount;++page){
                     g->showPage(page);
                     check(g->currentPage()==page,"A GUITAR page did not open");
                     g->advanceVisualsForTesting();picture("instrument-guitar-page-"+juce::String(page));
                 }
                 g->showPage(GuitarEditor::performance);
                 auto& state=chain->guitar.state;
                 state.getParameter("scaleRoot")->setValueNotifyingHost(state.getParameter("scaleRoot")->convertTo0to1(9));
                 state.getParameter("scale")->setValueNotifyingHost(state.getParameter("scale")->convertTo0to1(11));
                 g->advanceVisualsForTesting();picture("instrument-guitar-scale");
                 state.getParameter("scale")->setValueNotifyingHost(0);
             }
         }
         // ROUTING with GUITAR in front of Lifeblood: thirteen keys in the row.
         editor.openRouting();auto* routing=editor.routingPanel();
         check(routing!=nullptr,"ROUTING does not open in the instrument");
         if(routing!=nullptr&&argc>1){
             routing->settleForTesting();
             auto shot=editor.createComponentSnapshot(editor.getLocalBounds(),true,1.f);
             auto stream=juce::File(argv[1]).getChildFile("instrument-routing.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);
         }
         std::cout<<"six tabs, GUITAR first; every plugin fits at its own shape; the fretboard shows what plays\n";}

        // ── 8. GUITAR's presets: every factory one sets the tab exactly as written,
        // the player's own save and come back, a session remembers the name, and
        // none moves the player's key setup.
        {auto chain=fresh();auto& g=chain->guitar;auto& st=g.state;
         namespace gp=guitar::presets;
         const auto expect=[](bool ok,const juce::String& message){if(!ok)throw std::runtime_error(message.toStdString());};
         const auto run=[&]{juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;chain->processBlock(audio,midi);};
         const auto plain=[&](const juce::String& id){return st.getRawParameterValue(id)->load();};
         const auto set=[&](const char* id,float v){auto* p=st.getParameter(id);p->setValueNotifyingHost(p->convertTo0to1(v));};
         check(g.getUserPresetName()=="Init","A fresh GUITAR is not named Init");
         // The player's setup: keyswitches an octave up, concert pitch, tuned to A 432.
         set("keyswitchOctave",1);set("noteMap",1);set("a4",432);
         std::set<juce::String> names;
         for(int i=0;i<int(gp::factory.size());++i){
             const auto& f=gp::factory[size_t(i)];const juce::String name(f.name);
             expect(names.insert(name).second,"Two factory presets are called "+name);
             expect(i==0?juce::String(f.group).isEmpty():std::any_of(gp::groups.begin(),gp::groups.end(),[&](const char* x){return juce::String(x)==f.group;}),name+" is in no group of the menu");
             gp::Preset p;const auto made=gp::factoryPreset(st,i,p);
             expect(made.wasOk(),"A factory preset names something GUITAR does not have: "+made.getErrorMessage());
             // Every control, the zones and the keys moved off first, so nothing passes by staying put.
             for(auto* r:gp::controls(st))r->setValueNotifyingHost(r->getDefaultValue()<.5f?.93f:.07f);
             g.setZones(guitar::Zones{{5,10,20,30,40,50}});g.latch(guitar::keys::dead,3);run();
             expect(g.engine.articulationKey.load()==guitar::keys::dead&&g.engine.overlapMode.load()==3,"The keys a preset latches did not reach the player");
             gp::apply(g,p);run();
             std::set<juce::String> named;
             for(const auto& x:f.set){
                 if(x.id==nullptr)break;
                 named.insert(x.id);
                 if(auto* c=dynamic_cast<juce::AudioParameterChoice*>(st.getParameter(x.id)))expect(c->getCurrentChoiceName()==x.value,name+": "+x.id+" is "+c->getCurrentChoiceName()+", not "+x.value);
                 else expect(std::abs(plain(x.id)-juce::String(x.value).getFloatValue())<.01f,name+": "+x.id+" is "+juce::String(plain(x.id))+", not "+x.value);
             }
             for(auto* r:gp::controls(st))if(!named.count(r->paramID))expect(std::abs(r->getValue()-r->getDefaultValue())<1e-5f,name+" left "+r->paramID+" off its default");
             expect(g.zones().top==guitar::Zones{}.top,name+" did not put the velocity zones back");
             expect(g.engine.articulationKey.load()==f.articulation,name+" did not latch "+juce::String(f.articulation));
             expect(g.engine.overlapMode.load()==juce::roundToInt(plain("overlap")),name+" did not latch its overlap");
             expect(juce::roundToInt(plain("keyswitchOctave"))==1&&juce::roundToInt(plain("noteMap"))==1&&juce::roundToInt(plain("keyswitchMode"))==0&&plain("bypass")<.5f&&std::abs(plain("a4")-432)<.05f,name+" moved the player's key setup or tuning reference");
             expect(g.getUserPresetName()==name,name+" did not name itself");
         }
         {set("keyswitchMode",1);gp::Preset p;gp::factoryPreset(st,1,p);gp::apply(g,p);run();
          check(juce::roundToInt(plain("keyswitchMode"))==1,"A preset moved the keyswitch mode");set("keyswitchMode",0);}
         // The player's own, in a folder of its own: saved, loaded back over Init.
         const auto root=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("jedipalm-guitar-presets-check");root.deleteRecursively();
         gp::Preset lead;gp::factoryPreset(st,gp::factoryIndex("Legato Lead"),lead);gp::apply(g,lead);run();
         set("strum",37.5f);set("trim",-3);auto zones=g.zones();zones.top[2]=50;g.setZones(zones);g.latch(guitar::keys::pinch,1);run();
         const auto file=gp::fileFor("My Lead",root);
         check(gp::save(gp::capture(g,"My Lead"),file).wasOk(),"A GUITAR preset did not save");
         {const auto xml=juce::XmlDocument::parse(file);
          check(xml&&xml->hasTagName("JEDIPALM_GUITAR_PRESET")&&xml->getIntAttribute("version")==1&&xml->getStringAttribute("name")=="My Lead","A saved GUITAR preset is not tagged, versioned and named");
          bool setup=false;for(auto* e:xml->getChildWithTagNameIterator("PARAM"))setup|=gp::playerSetup(e->getStringAttribute("id"));
          check(!setup,"A saved GUITAR preset holds the player's key setup");}
         gp::Preset init;gp::factoryPreset(st,0,init);gp::apply(g,init);run();
         check(std::abs(plain("strum")-20)<.01f&&g.engine.articulationKey.load()==guitar::keys::velocityMode,"Init did not clear the tab");
         gp::Preset back;check(gp::load(file,st,back).wasOk(),"A saved GUITAR preset did not load");
         gp::apply(g,back);run();
         check(std::abs(plain("strum")-37.5f)<.01f&&std::abs(plain("trim")+3)<.01f&&g.zones().top[2]==50
               &&guitar::parameters::tuningNames()[juce::roundToInt(plain("tuning"))]=="7-string B standard"&&juce::String(guitar::scales[size_t(juce::roundToInt(plain("scale")))].name)=="Natural minor",
               "A saved GUITAR preset did not come back as it was");
         check(g.engine.articulationKey.load()==guitar::keys::pinch&&g.engine.overlapMode.load()==1&&juce::roundToInt(plain("overlap"))==1,"A saved GUITAR preset did not bring back its articulation and overlap");
         check(g.getUserPresetName()=="My Lead"&&juce::roundToInt(plain("keyswitchOctave"))==1&&juce::roundToInt(plain("noteMap"))==1,"A saved GUITAR preset did not name itself, or moved the key setup");
         check(gp::list(root).size()==1&&gp::list(root)[0]==file,"The preset folder does not list the saved preset");
         // Saved again over itself: one file, the new values, nothing left beside it.
         set("strum",12);check(gp::save(gp::capture(g,"My Lead"),file).wasOk(),"A GUITAR preset did not save over itself");
         check(gp::directory(root).getNumberOfChildFiles(juce::File::findFilesAndDirectories)==1,"Replacing a GUITAR preset left another file beside it");
         {gp::Preset again;check(gp::load(file,st,again).wasOk()&&std::abs(again.values["strum"]-12)<.01f,"Replacing a GUITAR preset did not replace it");}
         // A file that is not one is refused.
         {const auto bad=gp::directory(root).getChildFile("Broken.jpguitar");bad.replaceWithText("<LIFEBLOOD/>");
          gp::Preset refused;check(gp::load(bad,st,refused).failed(),"A file that is not a GUITAR preset loaded");}
         root.deleteRecursively();
         // A session remembers the preset's name; one saved before presets loads as it did.
         {juce::MemoryBlock session;g.getStateInformation(session);
          GuitarProcessor reopened;reopened.setStateInformation(session.getData(),int(session.getSize()));
          check(reopened.getUserPresetName()=="My Lead"&&std::abs(reopened.state.getRawParameterValue("strum")->load()-12)<.01f,"A session did not remember its GUITAR preset");
          auto xml=juce::AudioProcessor::getXmlFromBinary(session.getData(),int(session.getSize()));xml->removeAttribute("userPresetName");
          juce::MemoryBlock old;juce::AudioProcessor::copyXmlToBinary(*xml,old);
          GuitarProcessor older;older.setStateInformation(old.getData(),int(old.getSize()));
          check(older.getUserPresetName().isEmpty()&&std::abs(older.state.getRawParameterValue("strum")->load()-12)<.01f,"A session from before GUITAR presets did not load");}
         // The tab: PRESET and SAVE in the header, clear of every other control, naming the preset.
         {ChainEditor editor(*chain);editor.setNativeSizing(false);editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);editor.select(chain_stages::guitarIndex);
          GuitarEditor* tab=nullptr;for(auto* c:editor.findChildWithID("chain-stage")->getChildren())if(auto* e=dynamic_cast<GuitarEditor*>(c);e&&e->isVisible())tab=e;
          check(tab!=nullptr,"The GUITAR tab did not open");
          auto* menu=dynamic_cast<juce::Button*>(tab->findChildWithID("guitar-preset"));auto* save=dynamic_cast<juce::Button*>(tab->findChildWithID("guitar-preset-save"));
          check(menu&&save&&menu->isVisible()&&save->isVisible()&&save->getButtonText()=="SAVE","The GUITAR tab has no PRESET menu and SAVE key");
          for(auto* c:tab->getChildren())if(c!=menu&&c!=save&&c->isVisible())check(!c->getBounds().intersects(menu->getBounds())&&!c->getBounds().intersects(save->getBounds()),"PRESET or SAVE overlaps another control");
          check(!menu->getBounds().intersects(save->getBounds())&&menu->getBottom()<tab->findChildWithID("guitar-fretboard")->getY(),"PRESET and SAVE are not side by side in the header");
          tab->advanceVisualsForTesting();
          check(menu->getButtonText()=="My Lead","The PRESET menu does not show the preset");
          gp::Preset p;gp::factoryPreset(st,gp::factoryIndex("Djent 8"),p);tab->loadPreset(p);
          check(menu->getButtonText()=="Djent 8","The PRESET menu does not follow a preset loaded from it");
          g.setUserPresetName("My Song");tab->advanceVisualsForTesting();
          check(menu->getButtonText()=="My Song","The PRESET menu does not follow a chain naming the tab");}
         // A session reopens playing the articulation its preset latched, and a host
         // re-preparing it (a rate or buffer change) keeps it, in either keyswitch mode.
         for(int mode:{0,1}){auto gtr=std::make_unique<GuitarProcessor>();gtr->setRateAndBufferSizeDetails(48000,256);gtr->prepareToPlay(48000,256);
          if(auto* m=gtr->state.getParameter("keyswitchMode"))m->setValueNotifyingHost(m->convertTo0to1(float(mode)));
          juce::AudioBuffer<float> b(2,256);juce::MidiBuffer none;
          gtr->latch(guitar::keys::muteTight,0);gtr->processBlock(b,none);
          check(gtr->engine.articulationKey.load()==guitar::keys::muteTight,"A preset's articulation did not latch");
          gtr->prepareToPlay(44100,512);b.setSize(2,512);gtr->processBlock(b,none);
          check(gtr->engine.articulationKey.load()==guitar::keys::muteTight,"Re-preparing GUITAR forgot its latched articulation");
          juce::MemoryBlock saved;gtr->getStateInformation(saved);
          auto reopened=std::make_unique<GuitarProcessor>();reopened->setStateInformation(saved.getData(),int(saved.getSize()));
          reopened->setRateAndBufferSizeDetails(48000,256);reopened->prepareToPlay(48000,256);b.setSize(2,256);reopened->processBlock(b,none);
          check(reopened->engine.articulationKey.load()==guitar::keys::muteTight,"A session did not reopen playing its articulation");}
         std::cout<<"GUITAR presets: "<<gp::factory.size()<<" factory presets set the tab as written; the player's own save, replace and load back; sessions keep the name; the key setup never moves\n";}

        // ── 9. The neck turned round (AUDIENCE VIEW) and as wide as its strings,
        //       read back from its pixels in both views for eight, seven and six
        //       strings: only the tuning's strings, evenly across the board from
        //       edge to edge, the lowest on the bass side and fret 24 away from
        //       the nut; a click where a string and fret are drawn plays exactly
        //       them. The view is the player's: a session keeps it, no preset
        //       moves it.
        {auto chain=fresh();auto& g=chain->guitar;
         ChainEditor editor(*chain);editor.setNativeSizing(false);editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);editor.select(chain_stages::guitarIndex);
         GuitarEditor* tab=nullptr;for(auto* c:editor.findChildWithID("chain-stage")->getChildren())if(auto* e=dynamic_cast<GuitarEditor*>(c);e&&e->isVisible())tab=e;
         check(tab!=nullptr,"The GUITAR tab did not open");
         auto* neck=tab->findChildWithID("guitar-fretboard");
         auto* flip=neck!=nullptr?dynamic_cast<juce::Button*>(neck->findChildWithID("guitar-neck-flip")):nullptr;
         check(neck&&flip&&flip->isVisible()&&flip->onClick!=nullptr,"The neck has no AUDIENCE VIEW key");
         check(!g.audienceView()&&!flip->getToggleState(),"The neck does not open as the player sees it");
         const auto expect=[](bool ok,const juce::String& message){if(!ok)throw std::runtime_error(message.toStdString());};
         const auto run=[&](int blocks){juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;for(int b=0;b<blocks;++b){audio.clear();midi.clear();chain->processBlock(audio,midi);}};
         const auto tuneTo=[&](const juce::String& name){
             int index=-1;for(size_t i=0;i<guitar::tunings.size();++i)if(name==guitar::tunings[i].name)index=int(i);
             expect(index>=0,"No tuning called "+name);
             auto* p=g.state.getParameter("tuning");p->setValueNotifyingHost(p->convertTo0to1(float(index)));
             return guitar::tuning(index);};
         // The neck from its pixels: steel, nickel, bone and binding are grey
         // or cream; the ebony is dark and red-brown.
         const auto metal=[](juce::Colour c){return std::max({c.getRed(),c.getGreen(),c.getBlue()})>80&&float(c.getBlue())>.7f*float(c.getRed());};
         struct Run { float centre,width; };
         const auto runs=[&](const juce::Image& im,bool down,int at,int from,int to){
             std::vector<Run> out;int start=-1;
             for(int k=from;k<=to;++k){
                 const bool on=k<to&&metal(down?im.getPixelAt(at,k):im.getPixelAt(k,at));
                 if(on&&start<0)start=k;
                 if(!on&&start>=0){out.push_back({.5f*float(start+k),float(k-start)});start=-1;}
             }
             return out;};
         struct Neck { std::vector<float> rows,widths;std::array<float,25> fret{};float top=0,bottom=0; };
         const auto read=[&](bool audience,int strings,const juce::String& what){
             g.engine.reset();g.engine.hand.store(0);   // nothing ringing, no hand bracket over the frets
             tab->advanceVisualsForTesting();
             const auto im=neck->createComponentSnapshot(neck->getLocalBounds(),true,1.f);
             const int w=im.getWidth(),h=im.getHeight(),names=juce::roundToInt(52.f*float(w)/968.f);
             Neck n;
             // Along a row between two strings: the nut, then the 24 frets (the
             // last with the binding round the board's end), from the nut out.
             std::vector<Run> along;
             for(int y=h/5;y<h*4/5&&along.empty();++y){
                 auto r=runs(im,false,y,audience?0:names,audience?w-names:w);
                 if(r.size()>=25&&r.size()<=26&&std::all_of(r.begin(),r.end(),[](const Run& x){return x.width<=10;}))along=r;}
             expect(!along.empty(),what+": no row across the neck shows its nut and 24 frets");
             if(audience)std::reverse(along.begin(),along.end());
             n.fret[0]=audience?along[0].centre-along[0].width*.5f:along[0].centre+along[0].width*.5f;   // the nut's face
             for(size_t f=1;f<=24;++f)n.fret[f]=along[f].centre;
             // Down the middle of fret 13 (no dot, no number): binding, strings, binding.
             const auto across=runs(im,true,juce::roundToInt((n.fret[12]+n.fret[13])*.5f),0,h);
             expect(int(across.size())==strings+2,what+": "+juce::String(int(across.size())-2)+" strings drawn");
             n.top=across.front().centre;n.bottom=across.back().centre;
             for(size_t i=1;i+1<across.size();++i){n.rows.push_back(across[i].centre);n.widths.push_back(across[i].width);}
             return n;};
         const auto mouse=[&](juce::Point<float> at,bool dragged=false){const auto when=juce::Time::getCurrentTime();
             return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),at,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,neck,neck,when,at,when,1,dragged);};
         const auto pump=[&]{g.pumpPresses(juce::Time::getMillisecondCounterHiRes()+GuitarProcessor::echoMs+1);run(12);};
         // The one string sounding and its fret, or {-1,-1} for none, {-2,-2} for more.
         const auto sounding=[&]{juce::Point<int> p{-1,-1};int count=0;
             for(int i=0;i<guitar::maxStrings;++i)if(g.engine.view[size_t(i)].note.load()>=0){++count;p={i,g.engine.view[size_t(i)].fret.load()};}
             return count>1?juce::Point<int>{-2,-2}:p;};
         std::map<int,float> spans;int clicks=0;
         for(const juce::String name:{"8-string F# standard","7-string B standard","6-string E standard"}){
             const auto& t=tuneTo(name);const int strings=t.strings;
             for(const bool audience:{false,true}){
                 if(g.audienceView()!=audience)flip->onClick();
                 expect(g.audienceView()==audience&&flip->getToggleState()==audience,"The AUDIENCE VIEW key did not turn the neck");
                 const juce::String what=name+(audience?", audience view":", player view");
                 const auto n=read(audience,strings,what);
                 // Fret 24 at the far end from the nut: on the right as the player
                 // sees it, on the left turned round; the lowest (thickest) string
                 // at the foot as the player sees it, on top turned round.
                 expect(audience?n.fret[24]<n.fret[0]:n.fret[24]>n.fret[0],what+": fret 24 is on the nut's side");
                 expect(audience?n.widths.front()>n.widths.back():n.widths.front()<n.widths.back(),what+": the strings are in the wrong order");
                 // Evenly spread, the outer strings as near the binding as half a
                 // string's spacing and a little: no lane of bare wood.
                 const float gap=(n.rows.back()-n.rows.front())/float(strings-1),above=n.rows.front()-n.top,below=n.bottom-n.rows.back();
                 for(size_t i=1;i<n.rows.size();++i)expect(std::abs(n.rows[i]-n.rows[i-1]-gap)<1.5f,what+": the strings are not evenly spaced");
                 expect(above<.8f*gap&&below<.8f*gap&&std::abs(above-below)<2.f,what+": a lane of bare wood beside the outer strings ("+juce::String(above,1)+" and "+juce::String(below,1)+" px for a "+juce::String(gap,1)+" px spacing)");
                 spans[strings]=n.bottom-n.top;
                 // The key: under the neck and its strings' names, at the nut's
                 // end and short of the nut, inside the neck's bay.
                 const auto key=flip->getBounds().toFloat();
                 expect(key.getY()>n.bottom+1&&key.getY()>n.rows.back()+8,what+": the AUDIENCE VIEW key is on the neck or its names");
                 expect(audience?key.getX()>n.fret[0]:key.getRight()<n.fret[0],what+": the AUDIENCE VIEW key is not at the nut's end, clear of the board");
                 {const float u=float(tab->getWidth())/float(GuitarEditor::nativeWidth);
                  expect(juce::Rectangle<float>(10*u,108*u,980*u,364*u).contains(tab->getLocalArea(neck,key)),what+": the AUDIENCE VIEW key is outside the neck's bay");}
                 // Clicks where the corners and a few others are drawn.
                 for(const auto [s,f]:std::initializer_list<std::pair<int,int>>{{strings-1,1},{0,24},{0,1},{strings-1,24},{strings/2,12},{1,5},{strings-2,3}}){
                     const juce::Point<float> at{(n.fret[size_t(f-1)]+n.fret[size_t(f)])*.5f,n.rows[size_t(audience?strings-1-s:s)]};
                     g.engine.reset();neck->mouseDown(mouse(at));pump();
                     const auto played=sounding();const int note=played.x>=0?g.engine.view[size_t(played.x)].note.load():-1;
                     neck->mouseUp(mouse(at));pump();
                     expect(played==juce::Point<int>(s,f)&&note==t.open[size_t(s)]+f,what+": a click on string "+juce::String(s+1)+" fret "+juce::String(f)+" played string "+juce::String(played.x+1)+" fret "+juce::String(played.y));
                     ++clicks;
                 }
                 // Dragged along a string, the next fret; across, the next string.
                 {const auto spot=[&](int s,int f){return juce::Point<float>{(n.fret[size_t(f-1)]+n.fret[size_t(f)])*.5f,n.rows[size_t(audience?strings-1-s:s)]};};
                  g.engine.reset();neck->mouseDown(mouse(spot(2,5)));pump();
                  neck->mouseDrag(mouse(spot(2,6),true));pump();
                  expect(g.engine.view[2].note.load()==t.open[2]+6,what+": dragging along string 3 did not reach fret 6");
                  neck->mouseDrag(mouse(spot(3,6),true));pump();
                  expect(g.engine.view[3].note.load()==t.open[3]+6,what+": dragging across to string 4 did not play it");
                  neck->mouseUp(mouse(spot(3,6)));neck->mouseExit(mouse(spot(3,6)));pump();}
             }
         }
         check(spans[6]<spans[7]&&spans[7]<spans[8],"The neck is not narrower for fewer strings");
         // Pictures: turned round with notes ringing and the mouse over the
         // neck, and a six-string as the player sees it.
         if(argc>1){
             const auto shoot=[&](const juce::String& file){
                 tab->advanceVisualsForTesting();editor.advanceVisualsForTesting();
                 juce::File folder(argv[1]);folder.createDirectory();
                 auto shot=editor.createComponentSnapshot(editor.getLocalBounds(),true,1.f);
                 auto stream=folder.getChildFile(file).createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);};
             const auto ring=[&](std::initializer_list<int> keys){
                 guitar::riffs::Riff r;for(int k:keys)guitar::riffs::note(r,.01,2.,k,96);
                 Transport transport;chain->setPlayHead(&transport);juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;
                 for(int b=0;b<20;++b){audio.clear();guitar::riffs::block(r,48000,b*256,256,midi);transport.at=b*256;chain->processBlock(audio,midi);}
                 chain->setPlayHead(nullptr);};
             for(const bool audience:{true,false}){
                 const auto& t=tuneTo(audience?"8-string F# standard":"6-string E standard");
                 if(g.audienceView()!=audience)flip->onClick();
                 const auto n=read(audience,t.strings,"picture");
                 ring({24,31,36,47});
                 const juce::Point<float> over{(n.fret[6]+n.fret[7])*.5f,n.rows[size_t(audience?t.strings-2:1)]};   // string 2, fret 7
                 neck->mouseMove(mouse(over));
                 shoot(audience?"instrument-guitar-flipped.png":"instrument-guitar-6string.png");
                 neck->mouseExit(mouse(over));
             }
         }
         // The view is the player's: a session keeps it, one from before it
         // opens as the player sees it, and no preset moves it.
         tuneTo("8-string F# standard");
         if(!g.audienceView())flip->onClick();
         {juce::MemoryBlock session;chain->getStateInformation(session);
          auto other=fresh();other->setStateInformation(session.getData(),int(session.getSize()));
          check(other->guitar.audienceView(),"A session did not keep AUDIENCE VIEW");
          juce::MemoryBlock alone;g.getStateInformation(alone);
          auto xml=juce::AudioProcessor::getXmlFromBinary(alone.getData(),int(alone.getSize()));
          check(xml!=nullptr&&xml->getStringAttribute("neckView")=="audience","GUITAR's state does not name its neck view");
          GuitarProcessor reopened;reopened.setStateInformation(alone.getData(),int(alone.getSize()));
          check(reopened.audienceView(),"GUITAR's own state did not keep AUDIENCE VIEW");
          xml->removeAttribute("neckView");juce::MemoryBlock old;juce::AudioProcessor::copyXmlToBinary(*xml,old);
          GuitarProcessor older;older.setAudienceView(true);older.setStateInformation(old.getData(),int(old.getSize()));
          check(!older.audienceView()&&juce::roundToInt(older.state.getRawParameterValue("tuning")->load())==0,"A session from before the neck view did not open as the player sees it");
          // A GUITAR preset, a factory chain and a chain saved in the player's view.
          namespace gp=guitar::presets;
          gp::Preset p;gp::factoryPreset(g.state,gp::factoryIndex("Clean Strummer"),p);tab->loadPreset(p);run(2);
          check(g.audienceView()&&juce::roundToInt(g.state.getRawParameterValue("tuning")->load())==14,"A GUITAR preset moved the neck view");
          check(chain->applyFactoryPreset(0)&&g.audienceView(),"A factory chain moved the neck view");
          const auto root=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("jedipalm-neck-view-check");root.deleteRecursively();
          other->guitar.setAudienceView(false);other->presetLibraryRoot=root;chain->presetLibraryRoot=root;
          const auto file=chain_presets::directory(root).getChildFile("Player View.jpchain");
          check(other->savePreset(file,root).wasOk(),"A chain did not save");
          check(chain->loadPreset(file,root).wasOk()&&g.audienceView(),"A chain preset moved the neck view");
          root.deleteRecursively();
          // A session in the player's view, loaded under the open tab, turns it back, key and all.
          juce::MemoryBlock player;other->getStateInformation(player);chain->setStateInformation(player.getData(),int(player.getSize()));
          check(!g.audienceView(),"A session did not bring back its own neck view");
          tab->advanceVisualsForTesting();neck->createComponentSnapshot(neck->getLocalBounds(),true,1.f);
          check(!flip->getToggleState()&&flip->getBounds().getCentreX()<neck->getWidth()/2,"The AUDIENCE VIEW key did not follow a session's view");}
         std::cout<<"the neck: player and audience views for 8, 7 and 6 strings, every string evenly across a board its own width; "<<clicks<<" clicks play the string and fret drawn under them; "
                    "the view survives a session and no preset moves it\n";}

        std::cout<<"all instrument checks passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
}
