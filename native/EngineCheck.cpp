#include "Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <chrono>
#include <stdexcept>
#include <cstdlib>

namespace {thread_local bool trackAllocations=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n) {if(trackAllocations)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {std::free(p);}
void* operator new[](std::size_t n) {return ::operator new(n);}
void operator delete[](void* p) noexcept {::operator delete(p);}
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}

std::vector<float> render(int block,double rate,monolith::Settings settings,int seconds=1) {
    monolith::Engine engine;engine.prepare(rate,block);juce::AudioBuffer<float> b(2,block);
    std::vector<float> result;result.reserve(static_cast<size_t>(rate*seconds));
    for(int at=0;at<static_cast<int>(rate*seconds);at+=block) {
        const int n=juce::jmin(block,static_cast<int>(rate*seconds)-at);
        for(int i=0;i<n;++i) {float t=static_cast<float>((at+i)/rate);b.setSample(0,i,0.15f*std::sin(2*juce::MathConstants<float>::pi*73.416f*t));b.setSample(1,i,0);}
        juce::AudioBuffer<float> view(b.getArrayOfWritePointers(),2,n);
        trackAllocations=true;engine.process(view,2,settings);trackAllocations=false;
        for(int i=0;i<n;++i) {require(std::isfinite(b.getSample(0,i)) && std::abs(b.getSample(0,i))<10,"non-finite or explosive output");require(std::abs(b.getSample(1,i))<1e-7,"stereo channel leakage");result.push_back(b.getSample(0,i));}
    }
    return result;
}
int main(int argc,char** argv) {
    try {
        monolith::Settings settings;
        for(double rate:{44100.,48000.,88200.,96000.})for(int block:{32,64,257,1024}) {
            auto out=render(block,rate,settings);double energy=0;for(float v:out)energy+=v*v;
            require(energy>0.01,"engine produced no signal");
        }
        auto a=render(64,48000,settings),b=render(257,48000,settings);float difference=0;
        for(size_t i=0;i<a.size();++i)difference=juce::jmax(difference,std::abs(a[i]-b[i]));
        require(difference<2e-4,"block-size dependent static processing");
        settings.value[monolith::Drive]=1;auto low=render(64,48000,settings);double differenceEnergy=0;for(size_t i=10000;i<a.size();++i)differenceEnergy+=(a[i]-low[i])*(a[i]-low[i]);require(differenceEnergy>0.01,"drive has no effect");
        monolith::Engine silence;silence.prepare(48000,64);juce::AudioBuffer<float> silent(2,64);silent.clear();silence.process(silent,2,settings);require(silent.getMagnitude(0,64)<1e-8,"silence not silent");
        require(allocations==0,"C++ heap allocation during audio processing");
        std::cout<<"PASS: four sample rates, four block sizes, finite output, stereo isolation, block invariance, Drive response, silence, and C++ allocation check. Max block difference "<<difference<<"\n";
        if(argc==3) {
            juce::AudioFormatManager formats;formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(juce::File(argv[1])));require(reader!=nullptr,"cannot read input WAV");
            const int frames=static_cast<int>(juce::jmin<juce::int64>(reader->lengthInSamples,static_cast<juce::int64>(reader->sampleRate*30)));
            juce::AudioBuffer<float> audio(2,frames);reader->read(&audio,0,frames,0,true,true);
            monolith::Engine engine;engine.prepare(reader->sampleRate,64);settings=monolith::Settings{};
            const auto start=std::chrono::steady_clock::now();
            engine.process(audio,1,settings);
            const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
            juce::WavAudioFormat format;auto stream=juce::File(argv[2]).createOutputStream();require(stream!=nullptr,"cannot open output");stream->setPosition(0);stream->truncate();
            std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.get(),reader->sampleRate,2,24,{},0));require(writer!=nullptr,"cannot create WAV writer");stream.release();require(writer->writeFromAudioSampleBuffer(audio,0,frames),"WAV write failed");
            std::cout<<"Rendered "<<frames/reader->sampleRate<<" seconds in "<<elapsed<<" seconds; latency "<<engine.latency()<<" samples\n";
        }
    }catch(const std::exception& e){trackAllocations=false;std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
