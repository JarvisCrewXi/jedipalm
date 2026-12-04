#include "Editor.h"
#include <iostream>
#include <stdexcept>
using namespace revenant;
namespace L=revenant::layout;
namespace {
void require(bool b,const char* s){if(!b)throw std::runtime_error(s);}
// Host parameter order as 0.1.13 shipped it. Sessions automate by these
// indexes, so V3 may only append.
constexpr const char* legacyOrder[]={"tunerRef","chorusRate","chorusDepth","chorusMix","chorusTone","flangerRate","flangerDepth","flangerRegen","flangerManual",
 "tremRate","tremDepth","tremShape","tremSpread","delayTime","delayFeedback","delayMix","delayTone","delayMod","input","output",
 "tunerOn","chorusOn","flangerOn","tremOn","delayOn","chorusMode","flangerMode","tremMode","delayMode","tremDiv","delayDiv","tunerDisplay",
 "tremSync","delaySync","delayPing","tunerMute","bypass","tapBpm","velvetDrive","velvetBody","velvetSmooth","velvetMix","velvetMode","velvetOn"};
constexpr const char* wraithOrder[]={"wraithLevel","wraithDecay","wraithBloom","wraithShimmer","wraithTone","wraithMode","wraithFreeze","wraithDuck","wraithOn"};
constexpr std::array<const char*,6> pedalSwitch{"chorusOn","flangerOn","delayOn","velvetOn","tremOn","wraithOn"};
juce::Component* find(juce::Component& c,const juce::String& id){if(c.getComponentID()==id)return &c;for(auto* child:c.getChildren())if(auto* found=find(*child,id))return found;return nullptr;}
// Mean and peak brightness of a board region in a snapshot taken at `scale`.
std::pair<float,float> light(const juce::Image& image,juce::Rectangle<float> area,float scale){
 const auto r=(area*scale).getSmallestIntegerContainer().getIntersection(image.getBounds());double sum=0;float peak=0;
 for(int y=r.getY();y<r.getBottom();++y)for(int x=r.getX();x<r.getRight();++x){const float v=image.getPixelAt(x,y).getPerceivedBrightness();sum+=v;peak=std::max(peak,v);}
 return {float(sum/std::max(1,r.getWidth()*r.getHeight())),peak};
}
juce::Rectangle<float> spriteBox(const std::string& id){const auto* s=L::sprite(id);require(s!=nullptr,"Missing lit sprite");return {s->at.x,s->at.y,s->at.w,s->at.h};}
void write(const juce::Image& image,const juce::File& file){
 file.getParentDirectory().createDirectory();juce::FileOutputStream out(file);require(out.openedOk(),"Cannot write UI proof");
 out.setPosition(0);out.truncate();juce::PNGImageFormat png;require(png.writeImageToStream(image,out),"Cannot encode UI proof");
}
}
int main(int argc,char** argv){try{juce::ScopedJuceInitialiser_GUI init;auto p=std::make_unique<RevenantProcessor>();
 for(int channels:{1,2})for(double rate:{44100.,48000.,96000.}){p->setPlayConfigDetails(channels,channels,rate,64);p->setCurrentProgram(0);p->prepareToPlay(rate,64);juce::AudioBuffer<float> b(channels,64);juce::MidiBuffer m;for(int j=0;j<64;++j)for(int c=0;c<channels;++c)b.setSample(c,j,float(j)*.003f);p->processBlock(b,m);for(int j=0;j<64;++j)require(std::abs(b.getSample(0,j)-float(j)*.003f)<1e-7f,"Dry passthrough failed");p->releaseResources();}
 require(p->getNumPrograms()==11&&p->getProgramName(5)=="Velvet Current"&&p->getProgramName(7)=="Wraith Plate","Factory presets changed");
 for(int program=0;program<p->getNumPrograms();++program){p->setCurrentProgram(program);juce::MemoryBlock b;p->getStateInformation(b);auto* param=p->state.getParameter("delayTime");float value=param->getValue();param->setValueNotifyingHost(.95f);p->setStateInformation(b.getData(),int(b.getSize()));require(std::abs(param->getValue()-value)<1e-6f,"Preset did not restore");}
 // Old parameter indexes are unchanged; Wraith is appended, and sorts last in AU hosts.
 const auto& hosted=p->getParameters();require(hosted.size()==int(std::size(legacyOrder)+std::size(wraithOrder)),"Unexpected host parameter count");
 for(int i=0;i<hosted.size();++i){auto* withId=dynamic_cast<juce::AudioProcessorParameterWithID*>(hosted[i]);require(withId!=nullptr,"Parameter without an ID");
  const auto at=size_t(i);const auto wraithStart=std::size(legacyOrder);
  require(withId->paramID==(at<wraithStart?legacyOrder[at]:wraithOrder[at-wraithStart]),"Legacy host parameter indexes moved");
  require(withId->getVersionHint()==(at<wraithStart?1:2),"New parameters must carry a later AU version hint");}
 require(hosted[LegacyCount]->getName(100)=="Tuner (retired)","Retired tuner switch is not labelled");
 const auto loadTree=[&](const juce::ValueTree& t){juce::MemoryBlock b;juce::AudioProcessor::copyXmlToBinary(*t.createXml(),b);p->setStateInformation(b.getData(),int(b.getSize()));};
 p->setCurrentProgram(5);auto legacy=p->state.copyState();
 for(auto id:{"velvetDrive","velvetBody","velvetSmooth","velvetMix","velvetMode","velvetOn"})legacy.removeChild(legacy.getChildWithProperty("id",id),nullptr);
 for(auto id:wraithOrder)legacy.removeChild(legacy.getChildWithProperty("id",id),nullptr);
 legacy.getChildWithProperty("id","tremOn").setProperty("value",1.f,nullptr);
 legacy.getChildWithProperty("id","tremDepth").setProperty("value",73.f,nullptr);
 legacy.setProperty("schema",1,nullptr);loadTree(legacy);
 require(p->state.getRawParameterValue("tremOn")->load()>.5f&&p->state.getRawParameterValue("velvetOn")->load()<.5f,"Original Tremolo preset changed active pedal");
 require(std::abs(p->state.getRawParameterValue("tremDepth")->load()-73)<1e-4f,"Original Tremolo controls lost");
 p->setCurrentProgram(5);auto previousVelvet=p->state.copyState();
 previousVelvet.removeChild(previousVelvet.getChildWithProperty("id","velvetOn"),nullptr);
 for(auto id:wraithOrder)previousVelvet.removeChild(previousVelvet.getChildWithProperty("id",id),nullptr);
 previousVelvet.getChildWithProperty("id","tremOn").setProperty("value",1.f,nullptr);
 previousVelvet.setProperty("schema",2,nullptr);loadTree(previousVelvet);
 require(p->state.getRawParameterValue("tremOn")->load()<.5f&&p->state.getRawParameterValue("velvetOn")->load()>.5f,"Earlier Velvet preset did not move to independent pedal");
 require(std::abs(p->state.getRawParameterValue("velvetBody")->load()-45)<1e-4f,"Velvet knobs did not restore");
 p->state.getParameter("tremOn")->setValueNotifyingHost(1);auto both=p->state.copyState();loadTree(legacy);loadTree(both);
 require(p->state.getRawParameterValue("tremOn")->load()>.5f&&p->state.getRawParameterValue("velvetOn")->load()>.5f,"Six-pedal state did not retain both switches");
 // A 0.1.13 session knows nothing of Wraith: it opens with Wraith off and
 // every pedal it did know exactly as it was saved.
 p->setCurrentProgram(4);p->state.getParameter("wraithOn")->setValueNotifyingHost(1);auto v2=p->state.copyState();
 for(auto id:wraithOrder)v2.removeChild(v2.getChildWithProperty("id",id),nullptr);
 v2.getChildWithProperty("id","delayTime").setProperty("value",512.f,nullptr);v2.setProperty("schema",3,nullptr);loadTree(v2);
 require(p->state.getRawParameterValue("wraithOn")->load()<.5f,"An earlier session opened with Wraith engaged");
 require(std::abs(p->state.getRawParameterValue("wraithDecay")->load()-parameters[WraithDecay].initial)<1e-3f,"Wraith did not start from its defaults");
 require(std::abs(p->state.getRawParameterValue("delayTime")->load()-512)<1e-3f,"Earlier session lost its delay time");
 // A session from Wraith's test builds had MIX and LEVEL, each twice the room
 // at full, and WARMTH. It keeps its other Wraith settings and opens with the
 // one MIX (ID wraithLevel) giving the room it had (MIX 30 and LEVEL 50 is 0.6
 // of the natural room); WARMTH is ignored. DECAY at zero, no reverb then,
 // opens on the shortest room at the level the player set.
 const auto testBuild=[&](float decay,float mix,float level){
  p->setCurrentProgram(7);p->state.getParameter("wraithOn")->setValueNotifyingHost(1);auto t=p->state.copyState();
  t.getChildWithProperty("id","wraithDecay").setProperty("value",decay,nullptr);t.getChildWithProperty("id","wraithLevel").setProperty("value",level,nullptr);
  const std::array<std::pair<const char*,float>,2> retired{{{"wraithMix",mix},{"wraithWarmth",80.f}}};
  for(const auto& [id,value]:retired){juce::ValueTree param("PARAM");param.setProperty("id",id,nullptr).setProperty("value",value,nullptr);t.appendChild(param,nullptr);}
  loadTree(t);};
 testBuild(6.25f,30,50);
 require(std::abs(p->state.getRawParameterValue("wraithLevel")->load()-50*std::sqrt(.6f))<.06f,"A test-build session's room changed level");
 require(std::abs(p->state.getRawParameterValue("wraithDecay")->load()-6.25f)<1e-3f&&p->state.getRawParameterValue("wraithOn")->load()>.5f,"A test-build session lost its Wraith settings");
 testBuild(0,100,100);
 require(std::abs(p->state.getRawParameterValue("wraithLevel")->load()-100)<.01f&&std::abs(p->state.getRawParameterValue("wraithDecay")->load()-parameters[WraithDecay].lo)<1e-3f,"A test-build session at zero DECAY did not open on the shortest room at its level");
 // States saved before schema 6 left the old eighth-note default in place with
 // SYNC off; they open on the quarter note. A division chosen with SYNC on is
 // kept, and so is any division a current state saved.
 {
  p->setCurrentProgram(0);auto old=p->state.copyState();old.setProperty("schema",5,nullptr);
  old.getChildWithProperty("id","tremDiv").setProperty("value",3.f,nullptr);old.getChildWithProperty("id","tremSync").setProperty("value",0.f,nullptr);
  old.getChildWithProperty("id","delayDiv").setProperty("value",3.f,nullptr);old.getChildWithProperty("id","delaySync").setProperty("value",1.f,nullptr);
  loadTree(old);
  require(juce::roundToInt(p->state.getRawParameterValue("tremDiv")->load())==1,"An old eighth-note default with SYNC off did not open on a quarter note");
  require(juce::roundToInt(p->state.getRawParameterValue("delayDiv")->load())==3,"An eighth note chosen with SYNC on was changed");
  old.setProperty("schema",6,nullptr);loadTree(old);
  require(juce::roundToInt(p->state.getRawParameterValue("tremDiv")->load())==3,"A current state's division was changed");
 }
 p->state.getParameter("wraithFreeze")->setValueNotifyingHost(1);p->setCurrentProgram(7);
 require(p->state.getRawParameterValue("wraithFreeze")->load()<.5f,"A preset loaded holding FREEZE");
 p->state.getParameter("wraithFreeze")->setValueNotifyingHost(1);{juce::MemoryBlock frozen;p->getStateInformation(frozen);p->setStateInformation(frozen.getData(),int(frozen.getSize()));}
 require(p->state.getRawParameterValue("wraithFreeze")->load()<.5f,"A session reopened holding FREEZE");
 std::cout<<"PASS: 0.1.13 host parameter order, original Tremolo, earlier Velvet, pre-Wraith and Wraith test-build sessions, quarter-note sync, FREEZE-free presets and sessions\n";
 if(argc>2){
  juce::MemoryBlock original;require(juce::File(argv[2]).loadFileAsData(original),"Cannot read supplied user preset");
  auto xml=juce::AudioProcessor::getXmlFromBinary(original.getData(),int(original.getSize()));require(xml&&xml->hasTagName("REVENANT"),"Invalid supplied Revenant preset");
  auto tree=juce::ValueTree::fromXml(*xml);p->setStateInformation(original.getData(),int(original.getSize()));
  const auto mode=tree.getChildWithProperty("id","velvetMode");const bool wasVelvet=mode.isValid()&&float(mode.getProperty("value",0))>.5f;
  for(const auto& c:tree)if(c.hasType("PARAM")){auto id=c.getProperty("id").toString();if(id=="velvetMode"||(wasVelvet&&id=="tremOn"))continue;if(auto* v=p->state.getRawParameterValue(id))require(std::abs(v->load()-float(c.getProperty("value")))<.001f,"Supplied user preset changed a saved setting");}
  require(std::abs(p->state.getRawParameterValue("velvetOn")->load()-(wasVelvet?float(tree.getChildWithProperty("id","tremOn").getProperty("value",0)):0.f))<1e-4f,"Legacy user preset unexpectedly enabled Velvet");
  std::cout<<"PASS: supplied user preset retained its existing controls; no source file modified\n";
 }

 std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());require(editor!=nullptr,"Missing editor");editor->setVisible(true);auto& board=*dynamic_cast<RevenantEditor*>(editor.get());
 const auto advance=[&]{board.advanceVisualsForTesting();};
 // TEMPO in the footer, Revenant's own: typed to a tenth of a BPM within
 // range, it turns the delay's SYNC on; Escape leaves it.
 {juce::Component* found=nullptr;std::function<void(juce::Component&)> find=[&](juce::Component& c){if(c.getComponentID()=="tempo")found=&c;for(auto* k:c.getChildren())find(*k);};find(board);
  auto* tempo=dynamic_cast<jedipalm::TempoWindow*>(found);require(tempo!=nullptr,"No TEMPO window in the footer");
  const auto value=[&](const char* id){return p->state.getRawParameterValue(id)->load();};
  const auto put=[&](const char* id,float v){auto* q=p->state.getParameter(id);q->setValueNotifyingHost(q->convertTo0to1(v));};
  const float syncWas=value("delaySync");put("delaySync",0);
  tempo->typeForTesting("97.34",true);require(std::abs(value("tapBpm")-97.3f)<.01f&&value("delaySync")>.5f,"A typed tempo was not set, or did not sync the delay");
  tempo->typeForTesting("150",false);require(std::abs(value("tapBpm")-97.3f)<.01f,"Escape changed the tempo");
  tempo->typeForTesting("999",true);require(std::abs(value("tapBpm")-260.f)<.01f,"A typed tempo went past the top");
  put("tapBpm",120);put("delaySync",syncWas);
  std::cout<<"PASS: TEMPO typed in the footer, to a tenth, within range, syncing the delay\n";}
 const auto snapshot=[&](float scale){return editor->createComponentSnapshot(editor->getLocalBounds(),true,scale);};
 // One board at every size: the controls stay on their artwork.
 for(int width:{600,1000,1500}){
  editor->setSize(width,juce::roundToInt(width*L::height/L::width));const float scale=float(width)/L::width;
  for(const auto& k:L::knobs){auto* knob=find(*editor,k.param);require(knob!=nullptr,"Missing knob");
   const auto at=editor->getLocalPoint(knob,knob->getLocalBounds().toFloat().getCentre());require(at.getDistanceFrom(juce::Point<float>(k.x,k.y)*scale)<1.5f,"Knob is off its artwork");}
 }
 editor->setSize(int(L::width),int(L::height));
 // Every control answers a click at its centre, and the footswitches are
 // the six the Chain expects: three per row.
 int feet=0,top=0;
 std::vector<juce::String> ids;for(const auto& k:L::knobs)ids.push_back(k.param);for(const auto& s:L::sliders)ids.push_back(s.param);
 for(auto* id:pedalSwitch)ids.push_back(id);for(auto* id:{"delayTap","wraithFreeze","wraithMode.0","wraithMode.1","wraithMode.2","wraithDuck","delaySync","tremSync","tremDiv","delayDiv"})ids.push_back(id);
 for(const auto& id:ids){auto* control=find(*editor,id);require(control!=nullptr,"Missing control");
  for(auto* c=control;c!=editor.get();c=c->getParentComponent())require(c->isVisible(),"Hidden control");
  const auto centre=editor->getLocalPoint(control,control->getLocalBounds().getCentre());if(auto* hit=editor->getComponentAt(centre);hit!=control&&!control->isParentOf(hit))throw std::runtime_error((id+" is covered at its centre by "+(hit?hit->getName()+" "+hit->getComponentID():juce::String("nothing"))).toStdString());
  if(bool(control->getProperties()["foot"])){++feet;if(centre.y<600)++top;}}
 require(feet==6&&top==3,"Expected six footswitches, three per row");
 const auto set=[&](const char* id,float v){auto* parameter=p->state.getParameter(id);parameter->setValueNotifyingHost(parameter->convertTo0to1(v));};
 {
  p->setCurrentProgram(0);p->prepareToPlay(48000,128);
  require(juce::roundToInt(p->state.getRawParameterValue("delayDiv")->load())==1&&juce::roundToInt(p->state.getRawParameterValue("tremDiv")->load())==1,"Sync divisions do not start at a quarter note");
  set("delaySync",1);set("tremSync",1);set("delayTime",380);set("tremRate",4.6f);
  auto* delay=dynamic_cast<juce::Label*>(find(*editor,"delayTime.readout"));auto* trem=dynamic_cast<juce::Label*>(find(*editor,"tremRate.readout"));
  require(delay&&trem,"Missing tempo readouts");
  for(float bpm:{120.f,60.f}){
   set("tapBpm",bpm);juce::AudioBuffer<float> silence(2,128);juce::MidiBuffer midi;
   for(int block=0;block<600;++block){silence.clear();p->processBlock(silence,midi);if(block%12==0)advance();}
   advance();
   require(std::abs(delay->getText().getDoubleValue()-60000./bpm)<1.,"Delay display does not follow tapped tempo");
   require(std::abs(trem->getText().getDoubleValue()-bpm/60.)<.05,"Tremolo display does not follow tapped tempo");
  }
  require(std::abs(p->state.getRawParameterValue("delayTime")->load()-380)<.01f,"Sync overwrote manual delay time");
  set("delaySync",0);set("tremSync",0);advance();
  require(std::abs(delay->getText().getDoubleValue()-380)<1e-6,"Manual delay display did not return");
  for(auto id:{"velvetDrive","velvetBody","velvetSmooth","velvetMix","wraithLevel","wraithBloom","wraithShimmer","wraithTone"}){auto* control=dynamic_cast<juce::Slider*>(find(*editor,id));require(control!=nullptr,"Missing knob");control->setValue(63,juce::sendNotificationSync);require(std::abs(p->state.getRawParameterValue(id)->load()-63)<.01f,"Knob is not attached");}
  dynamic_cast<juce::Slider*>(find(*editor,"wraithDecay"))->setValue(8,juce::sendNotificationSync);require(std::abs(p->state.getRawParameterValue("wraithDecay")->load()-8)<.01f,"Decay knob is not attached");
  dynamic_cast<juce::Slider*>(find(*editor,"delayMode"))->setValue(2,juce::sendNotificationSync);require(p->state.getRawParameterValue("delayMode")->load()>1.5f,"Delay voicing switch is not attached");
  for(int mode:{2,1,0}){dynamic_cast<juce::Button*>(find(*editor,"wraithMode."+juce::String(mode)))->onClick();require(juce::roundToInt(p->state.getRawParameterValue("wraithMode")->load())==mode,"Wraith mode lamp is not attached");}
  for(auto id:{"wraithFreeze","wraithDuck","wraithOn"}){dynamic_cast<juce::Button*>(find(*editor,id))->setToggleState(true,juce::sendNotificationSync);require(p->state.getRawParameterValue(id)->load()>.5f,"Wraith switch is not attached");
   dynamic_cast<juce::Button*>(find(*editor,id))->setToggleState(false,juce::sendNotificationSync);}
  // TAP counts presses: two half a second apart are 120 BPM, and tapping
  // puts the delay in sync so it follows them.
  set("delaySync",0);set("tapBpm",90);juce::Thread::sleep(2100);
  auto* tap=dynamic_cast<juce::Button*>(find(*editor,"delayTap"));tap->onClick();
  require(std::abs(p->state.getRawParameterValue("tapBpm")->load()-90)<.01f&&p->state.getRawParameterValue("delaySync")->load()<.5f,"One tap changed the tempo");
  juce::Thread::sleep(500);tap->onClick();
  require(std::abs(p->state.getRawParameterValue("tapBpm")->load()-120)<8,"TAP does not set the tempo");
  require(p->state.getRawParameterValue("delaySync")->load()>.5f,"Tapping did not put the delay in sync");
  std::cout<<"PASS: tempo readouts follow 120/60 BPM and preserve manual settings; Velvet and Wraith controls attached; TAP sets tempo\n";
 }
 // Proofs: the whole board lit and playing, at 1x and at the art's 2x.
 p->setCurrentProgram(7);for(auto* id:pedalSwitch)set(id,1);set("delaySync",1);set("wraithLevel",60);p->prepareToPlay(48000,128);
 const auto play=[&](int blocks){juce::AudioBuffer<float> tone(2,128);juce::MidiBuffer midi;for(int block=0;block<blocks;++block){for(int i=0;i<128;++i)for(int c=0;c<2;++c)tone.setSample(c,i,(block%180<90?.15f:0.f)*std::sin(float(block*128+i)*juce::MathConstants<float>::twoPi*110.f/48000.f));p->processBlock(tone,midi);if(block%12==0)advance();}advance();};
 play(450);
 if(argc>1){const juce::File file(argv[1]);write(snapshot(1),file);write(snapshot(2),file.getSiblingFile(file.getFileNameWithoutExtension()+"@2x.png"));}
 // The Complete Chain hosts the same board in its Revenant tab.
 if(argc>1){
  auto chained=std::make_unique<RevenantProcessor>(true);chained->prepareToPlay(48000,128);
  std::unique_ptr<juce::AudioProcessorEditor> chainEditor(chained->createEditor());require(chainEditor!=nullptr,"No Chain editor");
  require(chained->isHostedInChain(),"Chain processor did not select the hosted layout");
  chainEditor->setSize(int(L::width),int(L::height));
  require(find(*chainEditor,"section-action")!=nullptr&&find(*chainEditor,"section-action")->isVisible(),"Chain header has no SETUP");
  const juce::File file(argv[1]);write(chainEditor->createComponentSnapshot(chainEditor->getLocalBounds(),true,1.f),file.getSiblingFile(file.getFileNameWithoutExtension()+"-chain.png"));}
 // Power state as the player sees it: status bars, rings and jewels, and
 // both screens, dark when a pedal is off or the board is bypassed.
 const auto setPower=[&](bool on){for(auto* id:switches)set(id,on?1.f:0.f);set("tunerOn",0);advance();};
 const auto quiet=[&](double seconds){juce::AudioBuffer<float> silence(2,128);juce::MidiBuffer midi;for(int block=0;block<int(seconds*48000/128);++block){silence.clear();p->processBlock(silence,midi);if(block%12==0)advance();}advance();};
 setPower(false);quiet(p->state.getRawParameterValue("wraithDecay")->load()+3);const auto dark=snapshot(1);
 setPower(true);play(200);const auto lit=snapshot(1);
 set("bypass",1);advance();const auto bypassed=snapshot(1);set("bypass",0);
 // Wraith's trails outlive its switch: the screen keeps showing the tail.
 set("wraithOn",0);advance();const auto trails=snapshot(1);
 {const juce::Rectangle<float> screen{L::pedals[5].screen.x,L::pedals[5].screen.y,L::pedals[5].screen.w,L::pedals[5].screen.h};
  // The tail is drawn from the audio, and a licensed build's test process has
  // no licence, so it processes silence and there is no tail to draw.
  require(light(trails,screen,1).second>light(dark,screen,1).second+.2f,"Wraith's screen dropped a ringing tail");
  require(light(trails,spriteBox("wraith.bar.top"),1).first<light(dark,spriteBox("wraith.bar.top"),1).first+.01f,"Wraith's status bar stayed lit after switching off");}
 if(argc>1){const juce::File file(argv[1]);for(auto entry:{std::make_pair("-off",dark),std::make_pair("-on",lit),std::make_pair("-bypassed",bypassed)})write(entry.second,file.getSiblingFile(file.getFileNameWithoutExtension()+entry.first+".png"));}
 for(const auto& pedal:L::pedals){const std::string id=pedal.id;
  for(auto part:{".bar.top",".bar.bottom",".ring"}){const auto area=spriteBox(id+part);
   const auto off=light(dark,area,1),on=light(lit,area,1),bypass=light(bypassed,area,1);
   if(!(on.first>off.first+.05f))throw std::runtime_error(id+part+": engaged lights did not come on (mean "+std::to_string(off.first)+" -> "+std::to_string(on.first)+", peak "+std::to_string(off.second)+" -> "+std::to_string(on.second)+")");
   // Bypassed, an engaged pedal shows at standby: visibly on, clearly not live.
   if(!(bypass.first>off.first+.12f*(on.first-off.first)&&bypass.first<off.first+.6f*(on.first-off.first)))throw std::runtime_error(id+part+": bypassed lights not at standby (off "+std::to_string(off.first)+", bypassed "+std::to_string(bypass.first)+", on "+std::to_string(on.first)+")");}
 }
 for(const auto& pedal:{L::pedals[2],L::pedals[5]}){const juce::Rectangle<float> screen{pedal.screen.x,pedal.screen.y,pedal.screen.w,pedal.screen.h};
  const auto off=light(dark,screen,1),on=light(lit,screen,1),bypass=light(bypassed,screen,1);
  if(!(on.second>off.second+.25f))throw std::runtime_error(std::string(pedal.id)+" screen stayed dark (mean "+std::to_string(off.first)+" -> "+std::to_string(on.first)+", peak "+std::to_string(off.second)+" -> "+std::to_string(on.second)+")");require(bypass.second<off.second+.05f,"A bypassed screen stayed lit");}
 std::cout<<"PASS: lights dark when off, at standby when the board is bypassed, lit when engaged; both screens dark unless live\n";
 std::cout<<"PASS: Revenant wrapper mono/stereo, presets, controls, editor sizes\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
