#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
#if JUCE_MAC
#include <AudioToolbox/AudioToolbox.h>
#include <dlfcn.h>
#endif
int main(int argc,char** argv){juce::ScopedJuceInitialiser_GUI init;if(argc!=2)return 2;juce::AudioPluginFormatManager formats;
#if JUCE_MAC
// Register this test bundle only inside the independent host process.
// No copying to the user's Components folder or changing system registration.
if(juce::String(argv[1]).endsWith(".component")){auto binary=juce::File(argv[1]).getChildFile("Contents/MacOS/Revenant");void* handle=dlopen(binary.getFullPathName().toRawUTF8(),RTLD_NOW|RTLD_LOCAL);if(!handle){std::cerr<<dlerror()<<"\n";return 1;}auto factory=reinterpret_cast<AudioComponentFactoryFunction>(dlsym(handle,"RevenantAUFactory"));if(!factory)return 1;AudioComponentDescription desc{};desc.componentType=juce::ByteOrder::bigEndianInt("aufx");desc.componentSubType=juce::ByteOrder::bigEndianInt("Rvnt");desc.componentManufacturer=juce::ByteOrder::bigEndianInt("JdPm");if(!AudioComponentRegister(&desc,CFSTR("JediPalm: Revenant"),256,factory))return 1;}
formats.addFormat(std::make_unique<juce::AudioUnitPluginFormat>());
#endif
formats.addFormat(std::make_unique<juce::VST3PluginFormat>());juce::OwnedArray<juce::PluginDescription> found;for(auto* f:formats.getFormats())if(f->fileMightContainThisPluginType(argv[1]))f->findAllTypesForFile(found,argv[1]);if(found.size()!=1){std::cerr<<"Cannot discover bundle\n";return 1;}
for(double rate:{44100.,48000.,96000.}){juce::String error;auto p=formats.createPluginInstance(*found[0],rate,128,error);if(!p){std::cerr<<error<<"\n";return 1;}for(int channels:{1,2}){auto bus=p->getBusesLayout();bus.inputBuses.set(0,channels==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());bus.outputBuses.set(0,bus.inputBuses[0]);if(!p->setBusesLayout(bus))return 1;p->setCurrentProgram(0);p->prepareToPlay(rate,128);juce::AudioBuffer<float> b(channels,128);juce::MidiBuffer midi;b.clear();b.setSample(0,0,.25f);p->processBlock(b,midi);for(int c=0;c<channels;++c)for(int i=0;i<128;++i)if(!std::isfinite(b.getSample(c,i)))return 1;p->releaseResources();}juce::MemoryBlock state;p->getStateInformation(state);if(state.getSize()==0||!p->hasEditor()||p->getNumPrograms()!=11||p->getProgramName(5)!="Velvet Current"||p->getProgramName(7)!="Wraith Plate"||p->getLatencySamples()!=0)return 1;std::cout<<found[0]->pluginFormatName<<" "<<rate<<" mono/stereo and state PASS\n";}return 0;}
