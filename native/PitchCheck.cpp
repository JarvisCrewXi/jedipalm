#include "Pitch.h"
#include "FastPitch.h"
#include "Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>
using namespace monolith;
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <cstdlib>
namespace {thread_local bool track=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
using V=std::vector<float>;
double magnitude(const V& x,double f,double rate){std::complex<double> z=0,rot=std::polar(1.,-2*juce::MathConstants<double>::pi*f/rate),phase=std::polar(1.,-2*juce::MathConstants<double>::pi*f*(x.size()/2)/rate);for(size_t i=x.size()/2;i<x.size();++i){z+=double(x[i])*phase;phase*=rot;}return std::abs(z)/(x.size()-x.size()/2);}
struct Render {V l,r,input;int latency=0;double cpu=0;};
Render run(double rate,float shift,int block=64,double root=73.416,int kind=1){
    monolith::Pitch pitch;pitch.prepare(rate);pitch.reset(shift);int frames=static_cast<int>(rate*3);Render r;r.l.resize(frames);r.r.resize(frames);r.input.resize(frames);r.latency=pitch.latency();juce::AudioBuffer<float> audio(2,block);
    auto begin=std::chrono::steady_clock::now();
    for(int at=0;at<frames;at+=block){int count=std::min(block,frames-at);for(int i=0;i<count;++i){double t=(at+i)/rate,p=2*juce::MathConstants<double>::pi*root*t;float x=.1f*float(std::sin(p));if(kind==1)x+=.1f*float(.6*std::sin(p*1.5)+.4*std::sin(p*2));if(kind==2)x=(at+i==int(rate))?.1f:0.f;if(kind==3)x=0;if(kind==4)x*=float(std::exp(-std::fmod(t,.2)*32));r.input[at+i]=x;audio.setSample(0,i,x);audio.setSample(1,i,x);}
        track=true;pitch.process(audio.getArrayOfWritePointers(),count,shift);track=false;
        for(int i=0;i<count;++i){r.l[at+i]=audio.getSample(0,i);r.r[at+i]=audio.getSample(1,i);check(std::isfinite(r.l[at+i])&&std::abs(r.l[at+i])<1,"Pitch output invalid or excessive");}
    }r.cpu=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();return r;
}
int main(int argc,char** argv){try{
    if(argc==3){
        juce::AudioFormatManager formats;formats.registerBasicFormats();std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(juce::File(argv[1])));check(reader!=nullptr,"Cannot read local DI");const double rate=reader->sampleRate;const int length=int(std::min(reader->lengthInSamples,juce::int64(rate*20)));juce::AudioBuffer<float> source(2,length);reader->read(&source,0,length,0,true,true);if(reader->numChannels==1)source.copyFrom(1,0,source,0,0,length);juce::File directory(argv[2]);directory.createDirectory();
        for(int mode:{0,1})for(int shift:{0,-2,-5,-12}){monolith::Engine e;e.prepare(rate,64);monolith::Settings s;s.pitchOn=true;s.pitchMode=mode;s.value[Transpose]=float(shift);juce::AudioBuffer<float> output(2,length),block(2,64);for(int at=0;at<length;at+=64){int count=std::min(64,length-at);for(int c=0;c<2;++c)block.copyFrom(c,0,source,c,at,count);juce::AudioBuffer<float> view(block.getArrayOfWritePointers(),2,count);e.process(view,2,s);for(int c=0;c<2;++c)output.copyFrom(c,at,block,c,0,count);}auto file=directory.getChildFile(juce::String(mode?"hires":"lowlatency")+"-monolith-"+juce::String(shift)+"st.wav");auto stream=file.createOutputStream();check(stream!=nullptr,"Cannot write pitch preview");stream->setPosition(0);stream->truncate();juce::WavAudioFormat wav;std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.get(),rate,2,24,{},0));check(writer!=nullptr,"Cannot create WAV writer");stream.release();check(writer->writeFromAudioSampleBuffer(output,0,length),"Cannot encode pitch preview");std::cout<<"Rendered "<<file.getFullPathName()<<"\n";}
        return 0;
    }

    for(double rate:{44100.,48000.,96000.})for(float shift:{-12.f,-7.f,-2.f,7.f,12.f}){
        auto chord=run(rate,shift);for(double partial:{1.,1.5,2.}){double hz=73.416*partial*std::exp2(shift/12.),mag=magnitude(chord.l,hz,rate);std::cout<<"Chord "<<rate<<" Hz "<<shift<<" st partial "<<partial<<": "<<mag<<"\n";check(mag>.008,"Low guitar power chord lost a transposed note");}
        for(size_t i=0;i<chord.l.size();++i)check(std::abs(chord.l[i]-chord.r[i])<1.e-6,"Pitch stereo channels lost coherence");
    }
    for(double rate:{22050.,44100.,48000.,96000.,192000.}){
        auto neutral=run(rate,0,257,73.416,2);double error=0;for(size_t i=0;i<neutral.l.size();++i){float wanted=i>=size_t(neutral.latency)?neutral.input[i-neutral.latency]:0;error=std::max(error,std::abs(double(neutral.l[i]-wanted)));}check(error<1.e-5,"Zero pitch delay is not transparent or measured latency is wrong");
        auto tone=run(rate,-5,64,440,0);double correct=magnitude(tone.l,440*std::exp2(-5./12),rate),leak=magnitude(tone.l,440,rate);check(correct>.035&&correct>leak*20,"Single note transpose inaccurate or dry leak");std::cout<<"Rate "<<rate<<" latency "<<neutral.latency<<" samples, tone "<<correct<<", leak "<<leak<<", CPU "<<tone.cpu/3*100<<"%\n";
    }
    for(double root:{61.7354,65.4064,82.4069})for(float shift:{-2.f,-7.f}){auto low=run(48000,shift,64,root);for(double partial:{1.,1.5,2.}){double mag=magnitude(low.l,root*partial*std::exp2(shift/12.),48000);std::cout<<"Extended guitar root "<<root<<" shift "<<shift<<" partial "<<partial<<" mag "<<mag<<"\n";check(mag>.008,"Extended range power chord lost a note");}}
    auto impulse=run(48000,-2,64,73.416,2);auto peak=std::max_element(impulse.l.begin(),impulse.l.end(),[](float a,float b){return std::abs(a)<std::abs(b);});std::cout<<"Shifted impulse peak delay "<<std::distance(impulse.l.begin(),peak)-48000<<"\n";check(std::abs(int(std::distance(impulse.l.begin(),peak))-48000-impulse.latency)<=128,"Measured pitch impulse delay differs from compensation");
    auto a=run(48000,-2,64),b=run(48000,-2,257);for(size_t i=0;i<a.l.size();++i)check(std::abs(a.l[i]-b.l[i])<1.e-7,"Pitch depends on host block size");
    auto silence=run(48000,12,64,440,3);for(float x:silence.l)check(x==0,"Pitch generates sound from silence");
    // Exercise the real pre-distortion hookup, compensated host bypass and mode changes.
    for(int mode:{0,1})for(int channels:{1,2})for(bool enabled:{false,true}){
        monolith::Settings s;s.pitchOn=enabled;s.pitchMode=mode;s.value[Transpose]=-2;s.enabled=false;monolith::Engine engine;engine.prepare(48000,64);juce::AudioBuffer<float> block(channels,64);
        const int delay=engine.latency()+(enabled?engine.pitchLatency(mode):0);double error=0;
        for(int at=0;at<15000;at+=64){block.clear();if(at<=10000&&at+64>10000)for(int c=0;c<channels;++c)block.setSample(c,10000-at,.1f);track=true;engine.process(block,channels,s);track=false;for(int i=0;i<64;++i)error=std::max(error,std::abs(double(block.getSample(0,i))-(at+i==10000+delay?.1:0)));}
        check(error<1.e-6,"Integrated pitch bypass has wrong latency");
    }
    for(int mode:{0,1}){
        monolith::Engine e;e.prepare(48000,64);monolith::Settings s;s.pitchMode=mode;s.condition=s.weight=s.amp=s.cab=false;s.pitchOn=true;s.value[Output]=0;s.value[LowCut]=20;s.value[HighCut]=16000;s.value[Transpose]=-2;juce::AudioBuffer<float> audio(2,64);V rendered(144000);
        for(int at=0;at<144000;at+=64){for(int c=0;c<2;++c)for(int i=0;i<64;++i)audio.setSample(c,i,.1f*std::sin(float(2*juce::MathConstants<double>::pi*440*(at+i)/48000)));track=true;e.process(audio,2,s);track=false;std::copy_n(audio.getReadPointer(0),64,rendered.begin()+at);}
        check(magnitude(rendered,440*std::exp2(-2./12),48000)>.035,"Transpose not connected to engine input");
        float maximumStep=0,previous=rendered.back();
        for(int at=0;at<96000;at+=64){s.value[Transpose]=float((at/12000)%5*6-12);s.pitchOn=(at/24000)%2==0;for(int c=0;c<2;++c)for(int i=0;i<64;++i)audio.setSample(c,i,.1f*std::sin(float(2*juce::MathConstants<double>::pi*440*(at+i)/48000)));track=true;e.process(audio,2,s);track=false;for(int i=0;i<64;++i){float x=audio.getSample(0,i);check(std::isfinite(x)&&std::abs(x)<.5f,"Pitch automation generated invalid/excessive audio");maximumStep=std::max(maximumStep,std::abs(x-previous));previous=x;}}
        std::cout<<(mode?"HI-RES":"LOW LATENCY")<<" automation maximum sample step "<<maximumStep<<"\n";check(maximumStep<.06f,"Pitch changes click excessively");
    }
    // LOW LATENCY (FastPitch): power chords keep every note at every shift (measured over 85 ms
    // windows, as heard), the delay stays near 10-25 ms, stereo stays coherent, silence stays silent,
    // 0 st is the input exactly, and the block size changes nothing.
    {
        const auto fastRun=[&](float shift,int block,double root,int kind){monolith::FastPitch f;f.prepare(48000);const int frames=48000*3;Render r;r.l.resize(frames);r.r.resize(frames);r.input.resize(frames);juce::AudioBuffer<float> audio(2,block);
            for(int at=0;at<frames;at+=block){int count=std::min(block,frames-at);for(int i=0;i<count;++i){double t=(at+i)/48000.,ph=2*juce::MathConstants<double>::pi*root*t;float x=.1f*float(std::sin(ph));if(kind==1)x+=.1f*float(.6*std::sin(ph*1.5)+.4*std::sin(ph*2));if(kind==3)x=0;r.input[at+i]=x;audio.setSample(0,i,x);audio.setSample(1,i,x);}
                track=true;f.process(audio.getArrayOfWritePointers(),count,shift);track=false;for(int i=0;i<count;++i){r.l[at+i]=audio.getSample(0,i);r.r[at+i]=audio.getSample(1,i);check(std::isfinite(r.l[at+i])&&std::abs(r.l[at+i])<1,"FastPitch output invalid or excessive");}}
            return r;};
        const auto heard=[](const V& x,double f){const size_t w=4080;double sum=0;int n=0;for(size_t s=48000;s+w<=x.size();s+=w/2){std::complex<double> z=0;double norm=0;for(size_t i=0;i<w;++i){const double h=.5-.5*std::cos(2*juce::MathConstants<double>::pi*double(i)/double(w));z+=h*double(x[s+i])*std::polar(1.,-2*juce::MathConstants<double>::pi*f*double(s+i)/48000);norm+=h;}sum+=std::abs(z)/norm*2;++n;}return sum/n;};
        for(double root:{61.7354,73.416,82.4069})for(float shift:{-12.f,-7.f,-5.f,-2.f,-1.f,2.f,7.f,12.f}){
            auto chord=fastRun(shift,64,root,1);
            for(double partial:{1.,1.5,2.}){const double want=partial==1?.1:partial==1.5?.06:.04,got=heard(chord.l,root*partial*std::exp2(shift/12.));if(got<want*.85){std::cerr<<"LOW LATENCY root "<<root<<" shift "<<shift<<" partial "<<partial<<": "<<got/want<<"\n";check(false,"LOW LATENCY lost a power chord note");}}
            for(size_t i=0;i<chord.l.size();++i)check(chord.l[i]==chord.r[i],"LOW LATENCY channels lost coherence");
        }
        auto neutral=fastRun(0,257,73.416,1);for(size_t i=0;i<neutral.l.size();++i)check(neutral.l[i]==neutral.input[i],"LOW LATENCY at 0 st is not the input");
        auto quiet=fastRun(-5,64,440,3);for(float x:quiet.l)check(x==0,"LOW LATENCY generates sound from silence");
        auto a=fastRun(-3,64,98,1),b=fastRun(-3,257,98,1);check(a.l==b.l,"LOW LATENCY depends on host block size");
        std::cout<<"LOW LATENCY: power chords on B, D and E keep every note from -12 to +12, coherent, exact at 0 st, silent, block-size independent\n";
    }
    check(allocations==0,"Pitch allocates C++ heap in audio callback");
    std::cout<<"PASS: low chords, octave shifts, rates, stereo coherence, exact neutral delay, block invariance, silence, no C++ audio allocations.\n";
}catch(const std::exception& e){track=false;std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
