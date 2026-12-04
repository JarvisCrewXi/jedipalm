#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
#include "LiveControlCheck.h"
int main(int argc,char** argv){try{juce::ScopedJuceInitialiser_GUI init;check(argc==2||argc==3,"Expected bundle path");juce::AudioPluginFormatManager formats;
#if JUCE_MAC
formats.addFormat(std::make_unique<juce::AudioUnitPluginFormat>());
#endif
formats.addFormat(std::make_unique<juce::VST3PluginFormat>());juce::OwnedArray<juce::PluginDescription> found;for(auto* f:formats.getFormats())if(f->fileMightContainThisPluginType(argv[1]))f->findAllTypesForFile(found,argv[1]);check(found.size()==1,"Bundle missing");if(argc==3){checkLiveControls(formats,*found[0]);return 0;}for(double rate:{44100.,48000.,96000.}){juce::String error;auto p=formats.createPluginInstance(*found[0],rate,128,error);check(bool(p),error.toRawUTF8());check(p->getNumPrograms()==6,"Factory presets missing");auto param=[&](const char* name){for(auto* v:p->getParameters())if(v->getName(100)==name)return v;throw std::runtime_error("Missing parameter");};p->setCurrentProgram(0);param("Limit drive")->setValueNotifyingHost(1);juce::MemoryBlock state;p->getStateInformation(state);param("Limit drive")->setValueNotifyingHost(0);p->setStateInformation(state.getData(),int(state.getSize()));check(param("Limit drive")->getValue()>.99,"State restore failed");p->prepareToPlay(rate,128);juce::AudioBuffer<float> b(2,128);juce::MidiBuffer midi;
// Allow normal startup to finish before measuring offline audio.
bool audioReady=false;
for(int attempt=0;attempt<200&&!audioReady;++attempt){for(int c=0;c<2;++c)for(int i=0;i<128;++i)b.setSample(c,i,.2f*std::sin(float(attempt*128+i)*.113f));p->processBlock(b,midi);audioReady=b.getMagnitude(0,128)>1.e-5f;if(!audioReady)juce::Thread::sleep(10);}
check(audioReady,"The bundle produced no audio after startup");p->releaseResources();p->prepareToPlay(rate,128);float peak=0;for(int block=0;block<400;++block){for(int i=0;i<128;++i){float x=.6f*std::sin(float(block*128+i)*.113f);b.setSample(0,i,x);b.setSample(1,i,x*.5f);}p->processBlock(b,midi);for(int i=0;i<128;++i){float x=b.getSample(0,i);check(std::isfinite(x),"Nonfinite bundle output");peak=std::max(peak,std::abs(x));}}check(peak>.1&&peak<.9,"Packaged limiter not functioning");check(p->getLatencySamples()>0,"Missing latency reporting");auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditorIfNeeded());check(bool(editor),"Packaged editor missing");
const auto editorSize=editor->getBounds();
std::cout<<"Packaged editor: "<<editorSize.getWidth()<<" x "<<editorSize.getHeight()<<"\n";
check(editorSize.getWidth()>0&&editorSize.getHeight()>0,"Packaged editor has empty bounds");
check(std::abs(editorSize.getWidth()*1214.0/1040.0-editorSize.getHeight())<3.0,"Packaged editor artwork aspect ratio changed");
auto* display=juce::Desktop::getInstance().getDisplays().getDisplayForPoint(juce::Desktop::getMousePosition());
const auto available=display?display->userBounds.toNearestInt():juce::Rectangle<int>(0,0,1024,768);
check(editorSize.getWidth()<=available.getWidth()&&editorSize.getHeight()<=available.getHeight(),"Packaged editor does not fit display");
check(editor->createComponentSnapshot(editor->getLocalBounds()).isValid(),"Packaged editor failed to render");std::cout<<found[0]->pluginFormatName<<" "<<rate<<" Hz; peak "<<peak<<"; latency "<<p->getLatencySamples()<<"\n";editor.reset();p->releaseResources();}std::cout<<"PASS: independently hosted bundle, state, factory presets, audio, limiter, editor\n";}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
