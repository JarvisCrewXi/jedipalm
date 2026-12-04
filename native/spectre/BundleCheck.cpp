#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
// Loads a built Spectre bundle (VST3 or an installed AU) in a host, as Logic or
// a VST3 host would, and runs audio through it: mono and stereo, three rates.
int main(int argc,char** argv){juce::ScopedJuceInitialiser_GUI init;if(argc!=2)return 2;juce::AudioPluginFormatManager formats;
#if JUCE_MAC
 formats.addFormat(std::make_unique<juce::AudioUnitPluginFormat>());
#endif
 formats.addFormat(std::make_unique<juce::VST3PluginFormat>());juce::OwnedArray<juce::PluginDescription> found;
 for(auto* f:formats.getFormats())if(f->fileMightContainThisPluginType(argv[1]))f->findAllTypesForFile(found,argv[1]);
 if(found.size()!=1){std::cerr<<"Cannot discover bundle\n";return 1;}
 for(double rate:{44100.,48000.,96000.}){juce::String error;auto p=formats.createPluginInstance(*found[0],rate,128,error);if(!p){std::cerr<<error<<"\n";return 1;}
  // Mono and stereo, each with the sidechain off and on (stereo), as Logic's Side Chain menu does.
  for(int run=0;run<4;++run){const int channels=1+run%2;const bool keyed=run>=2;
   auto bus=p->getBusesLayout();bus.inputBuses.set(0,channels==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());bus.outputBuses.set(0,bus.inputBuses[0]);
   if(bus.inputBuses.size()!=2){std::cerr<<"No sidechain bus\n";return 1;}
   // An AU's sidechain bus is always there (Logic sends silence until a source is
   // chosen), so "off" there is the bus fed zeros; a VST3's can be disabled.
   bus.inputBuses.set(1,keyed?juce::AudioChannelSet::stereo():juce::AudioChannelSet::disabled());
   if(!p->setBusesLayout(bus)){bus.inputBuses.set(1,juce::AudioChannelSet::stereo());
    if(keyed||!p->setBusesLayout(bus)){std::cerr<<"Layout refused: "<<channels<<" channels, sidechain "<<(keyed?"on":"off")<<"\n";return 1;}}
   p->setCurrentProgram(1);p->prepareToPlay(rate,128);
   const int width=std::max(p->getTotalNumInputChannels(),p->getTotalNumOutputChannels());
   for(int block=0;block<200;++block){juce::AudioBuffer<float> b(width,128);b.clear();juce::MidiBuffer midi;if(block==0)midi.addEvent(juce::MidiMessage::controllerEvent(1,11,127),0);
    const int fed=keyed?p->getTotalNumInputChannels():channels;
    for(int c=0;c<fed;++c)for(int i=0;i<128;++i)b.setSample(c,i,.3f*std::sin(float(block*128+i)*.0144f));
    p->processBlock(b,midi);for(int c=0;c<channels;++c)for(int i=0;i<128;++i)if(!std::isfinite(b.getSample(c,i)))return 1;}
   p->releaseResources();}
  juce::MemoryBlock state;p->getStateInformation(state);
  if(state.getSize()==0||!p->hasEditor()||p->getNumPrograms()!=18||p->getProgramName(1)!="Volume Pedal"||!p->acceptsMidi()){std::cerr<<"Wrong plugin surface\n";return 1;}
  // Every parameter survives a save and a restore, as a host's session does (auval checks this).
  // AU only: JUCE's VST3 host reads parameters back a message-loop turn later.
  if(found[0]->pluginFormatName=="AudioUnit"){auto& params=p->getParameters();bool bad=false;std::vector<float> want;juce::StringArray text;
   for(int i=0;i<params.size();++i){const float v=float((i*37+11)%97)/96.f;params[i]->setValue(v);want.push_back(params[i]->getValue());text.add(params[i]->getCurrentValueAsText());}
   juce::MemoryBlock saved;p->getStateInformation(saved);
   for(int i=0;i<params.size();++i)params[i]->setValue(1.f-want[size_t(i)]);
   p->setStateInformation(saved.getData(),int(saved.getSize()));
   for(int i=0;i<params.size();++i)if(params[i]->getCurrentValueAsText()!=text[i]){std::cerr<<"Parameter "<<params[i]->getName(40)<<" did not restore: "<<params[i]->getCurrentValueAsText()<<" not "<<text[i]<<"\n";bad=true;}if(bad)return 1;}
  std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditorIfNeeded());if(!editor){std::cerr<<"No editor\n";return 1;}
  std::cout<<found[0]->pluginFormatName<<" "<<rate<<" mono/stereo, sidechain off/on, MIDI, state and editor PASS\n";}
 return 0;}
