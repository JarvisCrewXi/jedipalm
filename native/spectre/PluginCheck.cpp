#include "Editor.h"
#include <iostream>
#include <stdexcept>
using namespace spectre;
namespace L=spectre::layout;
namespace {
void require(bool b,const char* s){if(!b)throw std::runtime_error(s);}
juce::Component* find(juce::Component& c,const juce::String& id){if(c.getComponentID()==id)return &c;for(auto* child:c.getChildren())if(auto* found=find(*child,id))return found;return nullptr;}
void write(const juce::Image& image,const juce::File& file){
 file.getParentDirectory().createDirectory();juce::FileOutputStream out(file);require(out.openedOk(),"Cannot write UI proof");
 out.setPosition(0);out.truncate();juce::PNGImageFormat png;require(png.writeImageToStream(image,out),"Cannot encode UI proof");
}
}
int main(int argc,char** argv){try{juce::ScopedJuceInitialiser_GUI init;auto p=std::make_unique<SpectreProcessor>();
 const auto set=[&](const char* id,float v){auto* q=p->state.getParameter(id);require(q!=nullptr,"Missing parameter");q->setValueNotifyingHost(q->convertTo0to1(v));};
 // Dry passthrough with every pedal off, mono and stereo, at three rates.
 for(int channels:{1,2})for(double rate:{44100.,48000.,96000.}){p->setPlayConfigDetails(channels,channels,rate,64);p->setCurrentProgram(0);p->prepareToPlay(rate,64);juce::AudioBuffer<float> b(channels,64);juce::MidiBuffer m;for(int j=0;j<64;++j)for(int c=0;c<channels;++c)b.setSample(c,j,float(j)*.003f);p->processBlock(b,m);for(int j=0;j<64;++j)require(b.getSample(0,j)==float(j)*.003f,"Dry passthrough failed");p->releaseResources();}
 require(p->getNumPrograms()==18&&p->getProgramName(1)=="Volume Pedal"&&p->getProgramName(8)=="Funk Quack"&&p->getProgramName(11)=="Eighth-Note Wah","Factory presets changed");
 for(int program=0;program<p->getNumPrograms();++program){p->setCurrentProgram(program);juce::MemoryBlock b;p->getStateInformation(b);auto* param=p->state.getParameter("interval");float value=param->getValue();param->setValueNotifyingHost(.95f);p->setStateInformation(b.getData(),int(b.getSize()));require(std::abs(param->getValue()-value)<1e-6f,"Preset did not restore");}

 // Every parameter survives a save and a restore, each id once.
 {juce::StringArray ids;for(auto* q:p->getParameters())if(auto* r=dynamic_cast<juce::RangedAudioParameter*>(q)){require(!ids.contains(r->getParameterID()),"A parameter id is registered twice");ids.add(r->getParameterID());}}
 {auto& params=p->getParameters();std::vector<float> want;juce::StringArray text;
  for(int i=0;i<params.size();++i){params[i]->setValueNotifyingHost(float((i*37+11)%97)/96.f);want.push_back(params[i]->getValue());text.add(params[i]->getCurrentValueAsText());}
  juce::MemoryBlock saved;p->getStateInformation(saved);for(int i=0;i<params.size();++i)params[i]->setValueNotifyingHost(1.f-want[size_t(i)]);
  p->setStateInformation(saved.getData(),int(saved.getSize()));
  for(int i=0;i<params.size();++i)if(params[i]->getCurrentValueAsText()!=text[i]){std::cerr<<params[i]->getName(40)<<": "<<params[i]->getCurrentValueAsText()<<" not "<<text[i]<<"\n";require(false,"A parameter did not restore");}
  p->setCurrentProgram(0);}
 // The sidechain: an optional second input, mono or stereo. With it enabled
 // and carrying the dry guitar, AUTO's ears move to it; the board's output
 // stays the main input's.
 {auto layout=p->getBusesLayout();require(layout.inputBuses.size()==2&&layout.inputBuses[1].isDisabled(),"The sidechain is missing or on by default");
  for(auto side:{juce::AudioChannelSet::mono(),juce::AudioChannelSet::stereo()}){auto l=layout;l.inputBuses.getReference(1)=side;require(p->checkBusesLayoutSupported(l),"A sidechain layout is refused");}
  auto l=layout;l.inputBuses.getReference(0)=juce::AudioChannelSet::mono();l.inputBuses.getReference(1)=juce::AudioChannelSet::stereo();
  require(p->setBusesLayout(l),"Mono in with a stereo sidechain is refused");
  p->setCurrentProgram(0);p->prepareToPlay(48000,128);
  juce::AudioBuffer<float> b(3,128);juce::MidiBuffer m;
  for(int block=0;block<8;++block){for(int i=0;i<128;++i){b.setSample(0,i,.2f);b.setSample(1,i,.1f*std::sin(float(i)*.05f));b.setSample(2,i,b.getSample(1,i));}
   p->processBlock(b,m);for(int i=0;i<128;++i)require(b.getSample(0,i)==.2f&&b.getSample(1,i)==.2f,"The sidechain leaked into the board's output");}
  // An unlicensed board processes nothing, so its ears never run (as on CI).
  require(p->keyActive.load(),"AUTO did not move its ears to the sidechain");
  require(p->setBusesLayout(layout),"Cannot restore the plain layout");p->releaseResources();}
 std::cout<<"sidechain: mono or stereo, listened to and never heard\n";
 // An expression pedal: CC 11 moves the treadle; LEARN takes the next CC moved.
 // The pedal is read while the board processes, which an unlicensed board
 // (a licensed build on CI) never does.
 p->setPlayConfigDetails(2,2,48000,256);p->prepareToPlay(48000,256);
 {
 const auto cc=[&](int number,int value){juce::AudioBuffer<float> b(2,256);b.clear();juce::MidiBuffer m;m.addEvent(juce::MidiMessage::controllerEvent(1,number,value),0);p->processBlock(b,m);};
 const auto settle=[&]{p->postExpression();};
 cc(11,127);settle();require(std::abs(p->state.getRawParameterValue("treadle")->load()-100)<.5f,"CC 11 did not move the treadle");
 p->learning=true;cc(4,0);settle();require(p->expressionCC.load()==4&&!p->learning.load(),"Learn did not take the CC moved");
 require(p->state.getRawParameterValue("treadle")->load()<.5f,"A learnt CC did not move the treadle");
 cc(11,90);settle();require(p->state.getRawParameterValue("treadle")->load()<.5f,"An unlearnt CC moved the treadle");
 {juce::MemoryBlock b;p->getStateInformation(b);p->expressionCC=11;p->setStateInformation(b.getData(),int(b.getSize()));require(p->expressionCC.load()==4,"Learnt CC not saved");}
 p->expressionCC=11;
 std::cout<<"expression pedal: CC drives the treadle, learn and recall work\n";}

 std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());require(editor!=nullptr,"Missing editor");editor->setVisible(true);auto& board=*dynamic_cast<SpectreEditor*>(editor.get());
 const auto advance=[&]{board.advanceVisualsForTesting();};
 const auto snapshot=[&](float scale){return editor->createComponentSnapshot(editor->getLocalBounds(),true,scale);};
 for(int width:{600,1000,1500}){
  editor->setSize(width,juce::roundToInt(width*L::height/L::width));const float scale=float(width)/L::width;
  for(const auto& k:L::knobs){auto* knob=find(*editor,k.param);require(knob!=nullptr,"Missing knob");
   const auto at=editor->getLocalPoint(knob,knob->getLocalBounds().toFloat().getCentre());require(at.getDistanceFrom(juce::Point<float>(k.x,k.y)*scale)<1.5f,"Knob is off its artwork");}
  auto* dial=find(*editor,"swellMode");require(dial!=nullptr,"Missing mode dial");
  require(editor->getLocalPoint(dial,dial->getLocalBounds().toFloat().getCentre()).getDistanceFrom(juce::Point<float>(L::dialX,L::dialY)*scale)<1.5f,"Mode dial is off its artwork");
  auto* shape=find(*editor,"autoShape");require(shape!=nullptr,"Missing shape dial");
  require(editor->getLocalPoint(shape,shape->getLocalBounds().toFloat().getCentre()).getDistanceFrom(juce::Point<float>(L::shapeKnob.x,L::shapeKnob.y)*scale)<1.5f,"Shape dial is off its artwork");
 }
 editor->setSize(int(L::width),int(L::height));
 for(auto id:{"swellOn","shiftOn","filterOn","filterWah","filterMode","filterDown","swellSteady","doppelRise","treadle","expression","swellMode.0","swellMode.5","auto.0","auto.4","autoSync","tap"})require(find(*editor,id)!=nullptr,"Missing control");
 // Clicking a mode lamp selects it.
 if(auto* lamp=dynamic_cast<juce::Button*>(find(*editor,"swellMode.5")))lamp->onClick();
 require(juce::roundToInt(p->state.getRawParameterValue("swellMode")->load())==5,"Mode lamp did not select its mode");
 if(auto* key=dynamic_cast<juce::Button*>(find(*editor,"auto.2")))key->onClick();
 require(juce::roundToInt(p->state.getRawParameterValue("autoSource")->load())==2,"Auto key did not select its source");
 std::cout<<"controls on their artwork at 600, 1000 and 1500 wide\n";

 // Proof images: off, then the whole board on: a halo wash over a fifth.
 const auto play=[&](int blocks){for(int i=0;i<blocks;++i){juce::AudioBuffer<float> b(2,256);for(int j=0;j<256;++j){const float x=.3f*std::sin(float(i*256+j)*.0144f);b.setSample(0,j,x);b.setSample(1,j,x);}juce::MidiBuffer m;p->processBlock(b,m);}advance();};
 // AUTO: the eighth-note wah rocks the treadle heel to toe at 120 bpm with no foot on it.
 {p->setCurrentProgram(11);float lo=1,hi=0;
  for(int i=0;i<200;++i){play(1);const float t=p->treadleNow.load();lo=std::min(lo,t);hi=std::max(hi,t);}
  require(lo<.1f&&hi>.9f,"AUTO CYCLE does not rock the treadle");
  require(std::abs(p->tempoNow.load()-120)<.01f,"AUTO is not at the standalone tempo");
  std::cout<<"AUTO rocks the treadle "<<lo<<" to "<<hi<<" at "<<p->tempoNow.load()<<" bpm\n";}
 p->setCurrentProgram(0);play(10);
 if(argc>1){const juce::File file(argv[1]);write(snapshot(1),file.getSiblingFile("spectre-off.png"));
  p->setCurrentProgram(14);set("shiftOn",1);set("interval",7);set("filterOn",1);set("swellSteady",1);play(70);
  write(snapshot(1),file);write(snapshot(2),file.getSiblingFile(file.getFileNameWithoutExtension()+"@2x.png"));
  set("bypass",1);play(10);write(snapshot(1),file.getSiblingFile("spectre-bypassed.png"));set("bypass",0);
  // AUTO's screen at its longest texts: FOLLOW · RAMP DOWN free, and CYCLE on the beat.
  p->setCurrentProgram(17);play(30);write(snapshot(2),file.getSiblingFile("spectre-auto-follow@2x.png"));
  p->setCurrentProgram(11);play(30);write(snapshot(2),file.getSiblingFile("spectre-auto-cycle@2x.png"));}
 std::cout<<"all wrapper checks passed\n";
 editor.reset();return 0;
}catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}}
