#include "CaptureRuntime.h"
#include "NAM/get_dsp.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <chrono>
#include <cstdlib>
#include <stdexcept>
#include <cmath>

namespace {thread_local bool track=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}

int main(int argc,char** argv) {
    try {
        check(argc==1 || argc==4 || argc==5,"Usage: monolith_capture_check [model.nam input.wav output.wav [block-size]]");
        const auto fixture=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("monolith-capture-test",".nam",false);
        struct Cleanup{juce::File f;~Cleanup(){f.deleteFile();}} cleanup{fixture};
        const auto config=R"({"version":"0.7.0","architecture":"Linear","sample_rate":48000,"config":{"receptive_field":1,"bias":false},"weights":[2.0]})";
        check(fixture.replaceWithText(config),"Cannot create diagnostic model");
        monolith::CaptureRuntime runtime;std::string error;
        check(runtime.prepare(fixture.getFullPathName().toStdString(),48000,128,error),error.c_str());
        check(!runtime.prepare(fixture.getFullPathName().toStdString(),44100,128,error),"Wrong-rate model accepted");
        check(runtime.modelSampleRate()==48000,"Failed load replaced working model");
        float in[2][129]{},out[2][129]{};float* input[]={in[0],in[1]};float* output[]={out[0],out[1]};
        in[0][0]=.2f;in[1][15]=-.1f;
        track=true;bool processed=runtime.process(input,output,128);track=false;
        check(processed && allocations==0,"Model processing allocated or failed");
        for(int c=0;c<2;++c)for(int n=0;n<128;++n)check(std::abs(out[c][n]-in[c][n]*2)<1e-6,"Incorrect gain or stereo leakage");
        check(!runtime.process(input,output,129),"Oversized block accepted");
        check(fixture.replaceWithText("not a model"),"Cannot update test fixture");
        check(!runtime.prepare(fixture.getFullPathName().toStdString(),48000,128,error),"Invalid model accepted");
        check(runtime.process(input,output,1) && std::abs(out[0][0]-.4f)<1e-6,"Invalid load broke existing model");
        std::cout<<"PASS: mono model, independent stereo states, sample-rate guard, transactional load, bounded blocks, allocation-free processing\n";
        if(argc>=4) {
            const int blockSize=argc==5?std::stoi(argv[4]):128;
            check(blockSize>=1 && blockSize<=8192,"Block size must be between 1 and 8192 samples");
            juce::AudioFormatManager formats;formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(juce::File(argv[2])));
            check(reader && reader->lengthInSamples>0 && reader->lengthInSamples<=int64_t(reader->sampleRate*600),"Input WAV missing or longer than ten minutes");
            check(runtime.prepare(argv[1],reader->sampleRate,blockSize,error),error.c_str());
            const auto target=juce::File(argv[3]);check(!target.exists(),"Refusing to overwrite existing audio");
            auto stream=target.createOutputStream();check(stream!=nullptr,"Cannot open output WAV");
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.get(),reader->sampleRate,2,24,{},0));
            check(writer!=nullptr,"Cannot create output WAV");stream.release();
            juce::AudioBuffer<float> dry(2,blockSize),wet(2,blockSize);
            double seconds=0,worst=0,energy=0;size_t blocks=0;allocations=0;
            for(juce::int64 pos=0;pos<reader->lengthInSamples;pos+=blockSize) {
                const int n=int(std::min<juce::int64>(blockSize,reader->lengthInSamples-pos));
                reader->read(&dry,0,n,pos,true,reader->numChannels>1);
                if(reader->numChannels==1)dry.copyFrom(1,0,dry,0,0,n);
                auto start=std::chrono::steady_clock::now();track=true;
                processed=runtime.process(dry.getArrayOfWritePointers(),wet.getArrayOfWritePointers(),n);track=false;
                const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();seconds+=elapsed;worst=std::max(worst,elapsed);++blocks;
                check(processed,"Capture processing failed");
                for(int c=0;c<2;++c)for(int i=0;i<n;++i){const auto v=wet.getSample(c,i);check(std::isfinite(v) && std::abs(v)<1,"Model output non-finite or clips 24-bit WAV");energy+=double(v)*v;}
                check(writer->writeFromAudioSampleBuffer(wet,0,n),"WAV write failed");
            }
            check(allocations==0,"WaveNet playback allocated C++ memory");
            const double duration=reader->lengthInSamples/reader->sampleRate;
            std::cout<<"capture_seconds="<<duration<<" block_size="<<blockSize<<" CPU_seconds="<<seconds<<" mean_block_ms="<<seconds*1000/blocks<<" worst_block_ms="<<worst*1000<<" block_budget_ms="<<blockSize*1000./reader->sampleRate<<" stereo_rms="<<std::sqrt(energy/(reader->lengthInSamples*2))<<" C++_allocations="<<allocations<<"\n";
        }
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
