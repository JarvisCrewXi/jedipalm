#include "../Processor.h"
#include "../AmpArtwork.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
#include <stdexcept>
void require(bool b,const char* m){if(!b)throw std::runtime_error(m);}
juce::Component* find(juce::Component& c,const juce::String& name){if(c.getName()==name)return &c;for(auto* child:c.getChildren())if(auto* f=find(*child,name))return f;return nullptr;}
void save(juce::Component& c,const juce::File& f,juce::Rectangle<int> bounds={},float scale=1.f){auto out=f.createOutputStream();require(out!=nullptr,"Cannot save preview");out->setPosition(0);out->truncate();juce::PNGImageFormat().writeImageToStream(c.createComponentSnapshot(bounds.isEmpty()?c.getLocalBounds():bounds,true,scale),*out);}
int main(int argc,char** argv){try {
 juce::ScopedJuceInitialiser_GUI gui;require(argc==3,"Supply plugin and preview directory");juce::File dir(argv[2]);dir.createDirectory();
 auto processor=std::make_unique<MonolithProcessor>();processor->prepareToPlay(48000,128);
 auto editor=std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditorIfNeeded());require(editor!=nullptr,"Missing editor");
 editor->setSize(900,1075);
 auto* surface=find(*editor,"Monolith amplifier photograph")->getParentComponent();
 const char* names[]={"Drive","Bass","Mid","Treble","Depth","Presence","Bite","Boost"};
 for(const auto* name:names){auto* slider=dynamic_cast<juce::Slider*>(find(*surface,name));require(slider!=nullptr&&slider->isVisible(),"Missing amp control");require(bool(slider->getProperties()["ampHardware"]),"Amp knob not connected to rendered face");
  const double previous=slider->getValue();slider->setValue(slider->getMaximum(),juce::sendNotificationSync);
  bool matched=false;for(auto* p:processor->getParameters())if(p->getName(128)==name){require(std::abs(p->getValue()-1.f)<.001f,"Knob did not update processor");matched=true;}
  require(matched,"Parameter not found");slider->setValue(previous,juce::sendNotificationSync);
 }
 require(!find(*surface,"Sag")->isVisible(),"Sag must be preserved but hidden");
 for(const char* name:{"Blend","Low cut","High cut","Reverb"}) {
  auto* slider=dynamic_cast<juce::Slider*>(find(*surface,name));require(slider!=nullptr&&slider->isVisible(),"Missing cabinet/reverb control");
  require(slider->getSliderStyle()==juce::Slider::RotaryVerticalDrag,"Cabinet/reverb control is not rotary");
  const double previous=slider->getValue();slider->setValue(slider->getMaximum(),juce::sendNotificationSync);
  bool matched=false;for(auto* parameter:processor->getParameters())if(parameter->getName(128)==name){require(std::abs(parameter->getValue()-1.f)<.001f,"Moved control lost parameter binding");matched=true;}
  require(matched,"Moved parameter not found");slider->setValue(previous,juce::sendNotificationSync);
 }
 require(find(*surface,"Low cut")->getY()>find(*surface,"Input")->getBottom(),"Low cut is not below Trim");
 require(find(*surface,"High cut")->getY()>find(*surface,"Output")->getBottom(),"High cut is not below Level");
 require(find(*surface,"Blend")->getBounds().getCentreX()==find(*surface,"Reverb")->getBounds().getCentreX(),"Blend and Reverb are not aligned");
 dynamic_cast<juce::Button*>(find(*surface,"CHURCH"))->onClick();
 require(processor->state.getRawParameterValue("reverbType")->load()==2.f,"Church mode did not engage");
 dynamic_cast<juce::Button*>(find(*surface,"Amp channel 2"))->onClick();
 save(*editor,dir.getChildFile("monolith-amp-ui.png"));
 editor->setSize(590,704);save(*editor,dir.getChildFile("monolith-amp-small.png"));
 for(auto* child:surface->getChildren())if(child->isVisible())require(surface->getLocalBounds().contains(child->getBounds()),"Control outside editor surface");
 auto* channel=dynamic_cast<juce::Button*>(find(*surface,"Amp channel 3"));require(channel!=nullptr,"Missing channel switch");
 const auto sag=processor->state.getRawParameterValue("sag")->load();
 channel->onClick();require(processor->state.getRawParameterValue("ampChannel")->load()==3.f,"Channel switch did not engage CH3");
 editor->setSize(900,1075);save(*editor,dir.getChildFile("monolith-amp-ch3-ui.png"));
 dynamic_cast<juce::Button*>(find(*surface,"Amp channel 2"))->onClick();require(processor->state.getRawParameterValue("ampChannel")->load()==0.f,"Channel switch did not restore CH2");
 require(processor->state.getRawParameterValue("sag")->load()==sag,"Channel switching changed hidden Sag");
 // Representative meter levels for visual review; no audio or preset changes.
 processor->inputMeter.store(juce::Decibels::decibelsToGain(-1.f));
 processor->outputMeter.store(juce::Decibels::decibelsToGain(-5.f));
 dynamic_cast<juce::Button*>(find(*surface,"Amp channel 2"))->onClick();
 save(*editor,dir.getChildFile("monolith-meter-preview.png"));
 // Website images come directly from the working editor, including live control labels.
 save(*editor,dir.getChildFile("monolith-interface-2x.png"),{},2.f);
 save(*editor,dir.getChildFile("monolith-amp-detail-2x.png"),{63,435,773,366},2.f);
 save(*editor,dir.getChildFile("monolith-cabinet-detail-2x.png"),{63,824,773,204},2.f);
 // Exercise the same raw parameters used by preset recall and DAW automation.
 auto* artwork=dynamic_cast<AmpArtwork*>(find(*surface,"Monolith amplifier photograph"));
 require(artwork!=nullptr,"Missing tube artwork");
 auto* tick=dynamic_cast<juce::Button*>(find(*surface,"Amp channel 2"));
 const auto glowPreview=[&](float drive,float boost,const char* filename){
  processor->state.getParameter("drive")->setValueNotifyingHost(drive);
  processor->state.getParameter("boost")->setValueNotifyingHost(boost);
  for(int i=0;i<40;++i)tick->onClick();
  require(std::abs(artwork->tubeLevels()[0]-drive)<.001f && std::abs(artwork->tubeLevels()[1]-boost)<.001f,"Automated parameters did not reach tube glow");
  // This headless check does not run the normal async slider attachment dispatch.
  for(const auto& value:std::array<std::pair<const char*,float>,2>{{{"Drive",drive},{"Boost",boost}}}) {
   auto* slider=dynamic_cast<juce::Slider*>(find(*surface,value.first));
   slider->setValue(slider->getMinimum()+value.second*(slider->getMaximum()-slider->getMinimum()),juce::dontSendNotification);
  }
  save(*editor,dir.getChildFile(filename),{63,435,773,366},2.f);
 };
 glowPreview(0,0,"tubes-zero.png");
 glowPreview(1,0,"tubes-drive-full.png");
 glowPreview(0,1,"tubes-boost-full.png");
 glowPreview(1,1,"tubes-both-full.png");
 save(*editor,dir.getChildFile("monolith-darker-steel-tubes-full.png"),{},2.f);
 std::cout<<"PASS: native plugin editor, eight parameter connections, hidden Sag and fitted layout\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
