#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>

// The built instrument bundle, hosted the way a DAW hosts it: an instrument
// with no input and a stereo output that plays from MIDI, keeps its state,
// and opens its editor.
namespace {
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
}

int main(int argc,char** argv){
    try{
        juce::ScopedJuceInitialiser_GUI init;
        check(argc==2,"Expected bundle path");
        juce::AudioPluginFormatManager formats;
#if JUCE_MAC
        formats.addFormat(std::make_unique<juce::AudioUnitPluginFormat>());
#endif
        formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
        juce::OwnedArray<juce::PluginDescription> found;
        for(auto* f:formats.getFormats())if(f->fileMightContainThisPluginType(argv[1]))f->findAllTypesForFile(found,argv[1]);
        check(found.size()==1,"Bundle missing");
        const auto& d=*found[0];
        check(d.isInstrument,"Not registered as an instrument");
        std::cout<<d.pluginFormatName<<" "<<d.name<<": "<<d.category<<", "<<d.numInputChannels<<" in, "<<d.numOutputChannels<<" out\n";
        for(double rate:{44100.,48000.,96000.}){
            juce::String error;auto p=formats.createPluginInstance(d,rate,128,error);
            check(bool(p),error.toRawUTF8());
            check(p->acceptsMidi(),"Does not take MIDI");
            check(p->getTotalNumInputChannels()==0&&p->getTotalNumOutputChannels()==2,"Wrong bus layout");
            const auto param=[&](const char* name){for(auto* v:p->getParameters())if(v->getName(100)==name)return v;throw std::runtime_error(std::string("Missing parameter ")+name);};
            // VST3 carries controllers and pitch bend as parameters: JUCE adds
            // them after the plugin's own, so CC64, CC1, CC2, CC11 and bends arrive.
            {int guitar=-1,cc=0;const auto& all=p->getParameters();
             for(int i=0;i<all.size();++i){const auto n=all[i]->getName(100);if(n.startsWith("Guitar / "))guitar=i;if(n.startsWith("MIDI CC "))++cc;}
             check(d.pluginFormatName!="VST3"||cc==16*130,"VST3 controller parameters missing");
             check(guitar==all.size()-1-cc,"GUITAR's controls are not last");}
            auto* strum=param("Guitar / Strum");
            strum->setValueNotifyingHost(.75f);
            juce::MemoryBlock state;p->getStateInformation(state);
            strum->setValueNotifyingHost(.1f);
            p->setStateInformation(state.getData(),int(state.getSize()));
            check(std::abs(strum->getValue()-.75f)<.01f,"State restore failed");
            p->prepareToPlay(rate,128);
            juce::AudioBuffer<float> b(2,128);juce::MidiBuffer midi;
            {
            float quiet=0;
            for(int block=0;block<40;++block){b.clear();p->processBlock(b,midi);quiet=std::max(quiet,b.getMagnitude(0,128));}
            check(quiet<1.e-3f,"Plays with no notes");
            // Allow normal startup to finish.
            float peak=0;bool sounded=false;
            for(int attempt=0;attempt<200&&!sounded;++attempt){
                for(int block=0;block<int(rate*.5)/128;++block){
                    b.clear();midi.clear();
                    if(block==0){midi.addEvent(juce::MidiMessage::noteOn(1,40,juce::uint8(100)),0);midi.addEvent(juce::MidiMessage::noteOn(1,47,juce::uint8(100)),0);}
                    if(block==int(rate*.4)/128){midi.addEvent(juce::MidiMessage::noteOff(1,40),0);midi.addEvent(juce::MidiMessage::noteOff(1,47),0);}
                    p->processBlock(b,midi);
                    for(int c=0;c<2;++c)for(int i=0;i<128;++i){const float x=b.getSample(c,i);check(std::isfinite(x),"Nonfinite bundle output");peak=std::max(peak,std::abs(x));}
                }
                sounded=peak>1.e-3f;
                if(!sounded)juce::Thread::sleep(10);
            }
            check(sounded,"The bundle played nothing after startup");
            check(peak<1.f,"Clipped");
            // The sustain pedal holds a released note, through the host's controller path.
            const auto after=[&](bool pedal){
                const int blocks=int(rate*.45)/128,release=int(rate*.1)/128,from=int(rate*.35)/128;float level=0;
                for(int block=0;block<blocks;++block){
                    b.clear();midi.clear();
                    if(block==0){midi.addEvent(juce::MidiMessage::controllerEvent(1,64,pedal?127:0),0);midi.addEvent(juce::MidiMessage::noteOn(1,52,juce::uint8(100)),1);}
                    if(block==release)midi.addEvent(juce::MidiMessage::noteOff(1,52),0);
                    p->processBlock(b,midi);
                    if(block>=from)level=std::max(level,b.getMagnitude(0,128));
                }
                for(int block=0;block<int(rate)/128;++block){b.clear();midi.clear();if(block==0){midi.addEvent(juce::MidiMessage::controllerEvent(1,64,0),0);midi.addEvent(juce::MidiMessage::allSoundOff(1),0);}p->processBlock(b,midi);}
                return level;};
            const float released=after(false),held=after(true);
            std::cout<<"after the note-off: "<<juce::Decibels::gainToDecibels(released)<<" dBFS released, "<<juce::Decibels::gainToDecibels(held)<<" dBFS held by CC64\n";
            check(held>4.f*released,"The sustain pedal did not reach the instrument");
            std::cout<<"peak "<<peak<<"; ";
            }
            auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditorIfNeeded());
            check(bool(editor),"Packaged editor missing");
            const auto size=editor->getBounds();
            check(size.getWidth()>0&&size.getHeight()>0,"Packaged editor has empty bounds");
            check(editor->createComponentSnapshot(editor->getLocalBounds()).isValid(),"Packaged editor failed to render");
            std::cout<<d.pluginFormatName<<" "<<rate<<" Hz; "<<p->getParameters().size()<<" parameters; latency "<<p->getLatencySamples()
                     <<"; editor "<<size.getWidth()<<" x "<<size.getHeight()<<"\n";
            editor.reset();p->releaseResources();
        }
        std::cout<<"PASS: independently hosted instrument bundle, MIDI in, stereo out, state, audio, editor\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
