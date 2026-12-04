#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
#include <stdexcept>
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
juce::AudioProcessorParameter* parameter(juce::AudioPluginInstance& p,const juce::String& name){for(auto* x:p.getParameters())if(x->getName(100)==name)return x;throw std::runtime_error("Missing parameter: "+name.toStdString());}
std::vector<float> render(juce::AudioPluginInstance& p,float channel,double rate){
    parameter(p,"Amp channel")->setValueNotifyingHost(float(channel));
    check(parameter(p,"Amp channel")->getValue()==float(channel),"Channel automation not received");
    const int length=int(rate);std::vector<float> result(size_t(length),0);juce::AudioBuffer<float> block(2,64);juce::MidiBuffer midi;
    for(int at=0;at<length;at+=64){const int count=std::min(64,length-at);for(int i=0;i<count;++i){const double t=(at+i)/rate;const float x=float(.08*std::sin(2*juce::MathConstants<double>::pi*110*t)+.04*std::sin(2*juce::MathConstants<double>::pi*997*t));for(int c=0;c<2;++c)block.setSample(c,i,x);}
        juce::AudioBuffer<float> view(block.getArrayOfWritePointers(),p.getTotalNumOutputChannels(),count);p.processBlock(view,midi);for(int i=0;i<count;++i){const float x=block.getSample(0,i);check(std::isfinite(x),"Nonfinite bundle output");result[size_t(at+i)]=x;}}
    return result;
}
int main(int argc,char** argv){try{
    juce::ScopedJuceInitialiser_GUI initialise;check(argc==2||argc==3,"Usage: monolith_bundle_check /absolute/path/Monolith.component-or-vst3 [calibration-dump-directory]");
    juce::AudioPluginFormatManager formats;
#if JUCE_MAC
formats.addFormat(std::make_unique<juce::AudioUnitPluginFormat>());
#endif
formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
    juce::OwnedArray<juce::PluginDescription> descriptions;
    for(auto* format:formats.getFormats())if(format->fileMightContainThisPluginType(argv[1]))format->findAllTypesForFile(descriptions,argv[1]);
    check(descriptions.size()==1,"Cannot find exactly one Monolith bundle");
    std::cout<<descriptions[0]->pluginFormatName<<" version="<<descriptions[0]->version<<" file="<<descriptions[0]->fileOrIdentifier<<std::endl;
    for(double rate:{44100.,48000.,96000.})for(int channels:{1,2}){
        juce::String error;auto plugin=formats.createPluginInstance(*descriptions[0],rate,64,error);check(bool(plugin),error.toRawUTF8());
        auto buses=plugin->getBusesLayout();buses.inputBuses.set(0,channels==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());buses.outputBuses.set(0,buses.inputBuses[0]);check(plugin->setBusesLayout(buses),"Bundle layout rejected");
        plugin->setRateAndBufferSizeDetails(rate,64);plugin->prepareToPlay(rate,64);
        check(std::abs(parameter(*plugin,"Input")->getValue()-26.f/48.f)<1e-5f && std::abs(parameter(*plugin,"Blend")->getValue()-.5f)<1e-5f && parameter(*plugin,"Cabinet B off")->getValue()==1.f,"Actual bundle startup Trim/Blend/No IR defaults mismatch");
        // Strip ambience only so the same input isolates the amplifier switch.
        parameter(*plugin,"Reverb")->setValueNotifyingHost(0);parameter(*plugin,"Width")->setValueNotifyingHost(0);
        auto a=render(*plugin,0,rate),b=render(*plugin,1,rate),c=render(*plugin,0,rate);
        double aa=0,bb=0,ab=0,dd=0,recall=0;for(size_t i=a.size()/2;i<a.size();++i){aa+=a[i]*a[i];bb+=b[i]*b[i];ab+=a[i]*b[i];dd+=(a[i]-b[i])*(a[i]-b[i]);recall+=(a[i]-c[i])*(a[i]-c[i]);}
        check(aa>1e-5&&bb>1e-5,"Bundle channel silent");
        const double correlation=ab/std::sqrt(aa*bb),difference=dd/aa;
        std::cout<<"rate="<<rate<<" channels="<<channels<<" CH2_CH3_difference="<<difference<<" correlation="<<correlation<<" CH2_recall_error="<<recall/aa<<std::endl;
        check(difference>.01&&correlation<.999,"CH3 is identical to CH2 in the actual bundle (capture load/fallback failure)");
        check(recall/aa<1e-5,"Returning to CH2 changes its sound");
        if(argc==3) {
            const juce::File directory(argv[2]);check(directory.createDirectory().wasOk(),"Cannot create calibration output directory");
            const auto write=[&](const juce::String& label,const std::vector<float>& samples){check(directory.getChildFile(label+"_"+juce::String(int(rate))+"_"+juce::String(channels)+".f32").replaceWithData(samples.data(),samples.size()*sizeof(float)),"Cannot write calibration reference");};
            write("CH2",a);write("CH3",b);
            parameter(*plugin,"ampOn")->setValueNotifyingHost(0);write("AmpOff",render(*plugin,0,rate));
            plugin->releaseResources();continue;
        }
        for(float channel:{1.f/3.f,2.f/3.f}){auto added=render(*plugin,channel,rate);double energy=0,delta=0;for(size_t i=added.size()/2;i<added.size();++i){energy+=added[i]*added[i];delta+=(added[i]-b[i])*(added[i]-b[i]);}check(energy>1e-5&&delta>1e-5,"New bundle capture silent or duplicates CH3");juce::MemoryBlock state;plugin->getStateInformation(state);plugin->setStateInformation(state.getData(),int(state.getSize()));check(std::abs(parameter(*plugin,"Amp channel")->getValue()-channel)<1e-6,"Bundle lost new channel state");}
        parameter(*plugin,"Cabinet A off")->setValueNotifyingHost(1);parameter(*plugin,"Cabinet B off")->setValueNotifyingHost(1);
        auto noIR=render(*plugin,1,rate);parameter(*plugin,"cabOn")->setValueNotifyingHost(0);auto bypassIR=render(*plugin,1,rate);
        double noIRError=0,noIREnergy=0;for(size_t i=noIR.size()/2;i<noIR.size();++i){noIRError+=(noIR[i]-bypassIR[i])*(noIR[i]-bypassIR[i]);noIREnergy+=bypassIR[i]*bypassIR[i];}
        check(noIREnergy>1e-5&&noIRError/noIREnergy<1e-6,"Packaged No IR does not bypass cabinet convolution");
        parameter(*plugin,"cabOn")->setValueNotifyingHost(1);
        // Reproduce IR on A / No IR on B, and the reverse, through the real bundle.
        auto compareMix=[&](const std::vector<float>& actual,const std::vector<float>& wet,float dryAmount){double delta=0,energy=0;for(size_t i=actual.size()/2;i<actual.size();++i){const double expected=(1-dryAmount)*wet[i]+dryAmount*bypassIR[i];delta+=(actual[i]-expected)*(actual[i]-expected);energy+=expected*expected;}check(energy>1e-8&&delta/energy<1e-6,"Packaged Blend does not mix IR and No IR at requested position");};
        for(int drySlot:{0,1}) {
            parameter(*plugin,"Cabinet A off")->setValueNotifyingHost(drySlot==0?1.f:0.f);
            parameter(*plugin,"Cabinet B off")->setValueNotifyingHost(drySlot==1?1.f:0.f);
            parameter(*plugin,"Blend")->setValueNotifyingHost(drySlot==0?1.f:0.f);auto wet=render(*plugin,1,rate);
            for(float dryAmount:{0.f,.25f,.5f,.75f,1.f}){parameter(*plugin,"Blend")->setValueNotifyingHost(drySlot==0?1-dryAmount:dryAmount);compareMix(render(*plugin,1,rate),wet,dryAmount);}
        }
        parameter(*plugin,"Cabinet A off")->setValueNotifyingHost(1);parameter(*plugin,"Cabinet B off")->setValueNotifyingHost(1);

        juce::MemoryBlock saved;parameter(*plugin,"Amp channel")->setValueNotifyingHost(1);plugin->getStateInformation(saved);
        plugin->setStateInformation(saved.getData(),int(saved.getSize()));check(parameter(*plugin,"Amp channel")->getValue()==1,"Bundle loses CH3 in saved state");check(parameter(*plugin,"Cabinet A off")->getValue()==1&&parameter(*plugin,"Cabinet B off")->getValue()==1,"Bundle loses No IR state");plugin->releaseResources();
    }
    std::cout<<"PASS: actual plugin bundle CH2/CH3/CH2 switching, distinct audio, three rates, mono/stereo, IR/No IR blend endpoints and intermediate mixes, bypass and state recall\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<std::endl;return 1;}}
