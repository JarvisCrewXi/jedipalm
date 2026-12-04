#include "Engine.h"
#include "TestIR.h"
#include <iostream>
#include <iomanip>
#include <thread>
#include <cstdlib>
namespace {thread_local bool tracking=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p) noexcept {::operator delete(p);}
void expect(bool b,const char* message){if(!b)throw std::runtime_error(message);}
namespace factory {
using namespace monolith;
const char* const names[]={"Obelisk","Basalt","Hollow","Granite","Cedar"};
// Power spectrum of an impulse response in fine bins (under 0.5 Hz).
struct Spectrum {
    std::vector<double> power;double hzPerBin=1;
    double energy(double lo,double hi) const {double sum=0;for(size_t k=size_t(std::ceil(lo/hzPerBin));k<power.size()&&double(k)*hzPerBin<hi;++k)sum+=power[k];return sum;}
    double mean(double lo,double hi) const {int count=0;for(size_t k=size_t(std::ceil(lo/hzPerBin));k<power.size()&&double(k)*hzPerBin<hi;++k)++count;return count?energy(lo,hi)/count:0;}
};
Spectrum spectrum(const juce::AudioBuffer<float>& ir,double rate){
    const int order=int(std::ceil(std::log2(rate*2.5))),n=1<<order;juce::dsp::FFT fft(order);
    std::vector<float> data(static_cast<size_t>(2*n),0.f);for(int i=0;i<std::min(n,ir.getNumSamples());++i)data[size_t(i)]=ir.getSample(0,i);
    fft.performFrequencyOnlyForwardTransform(data.data());
    Spectrum s;s.hzPerBin=rate/n;for(int k=0;k<=n/2;++k)s.power.push_back(double(data[size_t(k)])*data[size_t(k)]);return s;
}
// Third-octave levels in dB, 25 Hz (index 0) to 16 kHz (index 28); 1 kHz is index 16.
std::vector<double> thirds(const Spectrum& s){std::vector<double> out;for(int b=-16;b<=12;++b){const double c=1000*std::exp2(b/3.);out.push_back(10*std::log10(s.mean(c*std::exp2(-1/6.),c*std::exp2(1/6.))+1e-30));}return out;}
double band(const std::vector<double>& t,double hz){return t[size_t(std::lround(3*std::log2(hz/1000))+16)];}
// RMS difference in shape, 63 Hz to 12.5 kHz, with the level offset removed.
double distance(const std::vector<double>& x,const std::vector<double>& y){
    double mean=0;for(size_t b=4;b<=27;++b)mean+=(x[b]-y[b])/24;
    double sum=0;for(size_t b=4;b<=27;++b)sum+=(x[b]-y[b]-mean)*(x[b]-y[b]-mean)/24;return std::sqrt(sum);
}
// Plucked strings (Karplus-Strong) from a fixed seed: riffs to measure level on.
struct Pluck {double start,hz,seconds,decay,level;};
std::vector<float> strings(double rate,const std::vector<Pluck>& plucks,double seconds){
    std::vector<float> out(static_cast<size_t>(rate*seconds),0.f);std::uint32_t seed=0x2545f491u;
    for(const auto& p:plucks){
        const int period=std::max(2,int(std::lround(rate/p.hz)));std::vector<float> line(static_cast<size_t>(period));
        for(auto& x:line){seed=seed*1664525u+1013904223u;x=float(p.level*(seed/2147483648.0-1));}
        const int start=int(p.start*rate),end=std::min(int(out.size()),start+int(p.seconds*rate));
        for(int i=start,at=0;i<end;++i){const int next=(at+1)%period;const float x=line[size_t(at)];line[size_t(at)]=float(p.decay*.5*(x+line[size_t(next)]));at=next;
            out[size_t(i)]+=x*std::min(1.f,float(end-i)/float(rate*.004));}
    }
    // Pickup and cable: about -7 dB/oct from 300 Hz, steeper past 2.5 kHz, at a
    // DI's usual level, so the amp sees a guitar rather than bright noise.
    Biquad cable;cable.set(Biquad::LP,rate,2500,.707);const float pickup=float(std::exp(-2*juce::MathConstants<double>::pi*300/rate));float y=0;
    for(auto& x:out){y=(1-pickup)*x+pickup*y;x=4.5f*cable.tick(y);}
    return out;
}
// Palm-muted E power-chord eighths, then the chord left to ring.
std::vector<Pluck> chugs(){std::vector<Pluck> p;for(int i=0;i<16;++i)for(double hz:{82.41,123.47,164.81})p.push_back({i*.1875,hz,.16,.85,.35});
    for(double hz:{82.41,123.47,164.81})p.push_back({3.,hz,1.4,.996,.35});return p;}
// Strummed open E and A major chords, a single-note line, then E again: the
// shape of the chords-and-lead riff the trims were set on.
std::vector<Pluck> chordsAndLead(){std::vector<Pluck> p;const std::vector<double> e{82.41,123.47,164.81,207.65,246.94,329.63},a{110,164.81,220,277.18,329.63};
    for(int bar=0;bar<2;++bar){const auto& chord=bar==0?e:a;for(size_t s=0;s<chord.size();++s)p.push_back({bar*1.1+s*.012,chord[s],1.05,.998,.22});}
    const double line[]={329.63,392,440,493.88,587.33,659.26,587.33,493.88};for(int n=0;n<8;++n)p.push_back({2.2+n*.25,line[n],.26,.995,.4});
    for(size_t s=0;s<e.size();++s)p.push_back({4.2+s*.012,e[s],1.2,.998,.22});return p;}
// Mono input through the engine, a block at a time; change() may edit the settings per block.
template<class Change> std::vector<float> render(Engine& engine,const std::vector<float>& input,Settings s,int block,Change change){
    juce::AudioBuffer<float> buffer(2,block);std::vector<float> out(input.size());
    for(size_t at=0;at<input.size();at+=size_t(block)){const int n=int(std::min(size_t(block),input.size()-at));change(s,int(at));
        for(int i=0;i<n;++i)for(int c=0;c<2;++c)buffer.setSample(c,i,input[at+size_t(i)]);
        juce::AudioBuffer<float> view(buffer.getArrayOfWritePointers(),2,n);tracking=true;engine.process(view,1,s);tracking=false;
        for(int i=0;i<n;++i){expect(std::isfinite(buffer.getSample(0,i)),"factory cabinet output nonfinite");out[at+size_t(i)]=buffer.getSample(0,i);}}
    return out;
}
std::vector<float> render(const std::vector<float>& input,const Settings& s,double rate,bool customIR=false){
    Engine engine;if(customIR)engine.customCabinet(0).install(testIR());engine.prepare(rate,128);
    if(s.ampChannel!=0)expect(engine.captureReady(s.ampChannel),"captured amp channel unavailable for the cabinet level check");
    return render(engine,input,s,128,[](Settings&,int){});
}
// BS.1770 K-weighted level (shelf, then high-pass), ungated, after the first 0.1 s.
double loudness(const std::vector<float>& x,double rate){
    const double pi=juce::MathConstants<double>::pi;
    double K=std::tan(pi*1681.974450955533/rate);const double Vh=std::pow(10.,3.999843853973347/20),Vb=std::pow(Vh,.4996667741545416),Q=.7071752369554196,a0=1+K/Q+K*K;
    const double shelf[5]={(Vh+Vb*K/Q+K*K)/a0,2*(K*K-Vh)/a0,(Vh-Vb*K/Q+K*K)/a0,2*(K*K-1)/a0,(1-K/Q+K*K)/a0};
    K=std::tan(pi*38.13547087602444/rate);const double Q2=.5003270373238773,a2=1+K/Q2+K*K;
    const double high[5]={1,-2,1,2*(K*K-1)/a2,(1-K/Q2+K*K)/a2};
    double z[4]{},sum=0;const size_t from=size_t(rate*.1);
    for(size_t i=0;i<x.size();++i){
        double y=shelf[0]*x[i]+z[0];z[0]=shelf[1]*x[i]-shelf[3]*y+z[1];z[1]=shelf[2]*x[i]-shelf[4]*y;
        const double v=y;y=high[0]*v+z[2];z[2]=high[1]*v-high[3]*y+z[3];z[3]=high[2]*v-high[4]*y;
        if(i>=from)sum+=y*y;
    }
    return 10*std::log10(sum/double(x.size()-from)+1e-30);
}
double rms(const std::vector<float>& x,double rate){double sum=0;const size_t from=size_t(rate*.1);for(size_t i=from;i<x.size();++i)sum+=double(x[i])*x[i];return 10*std::log10(sum/double(x.size()-from)+1e-30);}
int dump(const juce::File& folder,double rate){
    folder.createDirectory();juce::WavAudioFormat wav;
    for(int k=0;k<factoryCabs;++k){
        const auto ir=Engine::syntheticCab(k,rate);const auto file=folder.getChildFile(juce::String(k+1)+" "+names[k]+".wav");file.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(file),rate,1,32,{},0));
        if(!writer||!writer->writeFromAudioSampleBuffer(ir,0,ir.getNumSamples())){std::cerr<<"cannot write "<<file.getFullPathName()<<"\n";return 1;}
        std::cout<<file.getFullPathName()<<"\n";
    }
    return 0;
}
void check(){
    std::cout<<std::fixed<<std::setprecision(2);
    // Every rate builds the same five cabinets, the same way every time.
    std::array<std::vector<double>,factoryCabs> reference;std::array<Spectrum,factoryCabs> spectra;
    for(int k=0;k<factoryCabs;++k){spectra[size_t(k)]=spectrum(Engine::syntheticCab(k,48000),48000);reference[size_t(k)]=thirds(spectra[size_t(k)]);}
    for(double rate:{44100.,48000.,88200.,96000.})for(int k=0;k<factoryCabs;++k){
        const auto ir=Engine::syntheticCab(k,rate),again=Engine::syntheticCab(k,rate);
        expect(ir.getNumChannels()==1&&ir.getNumSamples()>=int(rate*.039)&&ir.getNumSamples()<=int(rate*.09)+1,"factory cabinet length out of range");
        for(int i=0;i<ir.getNumSamples();++i){expect(std::isfinite(ir.getSample(0,i)),"factory cabinet nonfinite");expect(ir.getSample(0,i)==again.getSample(0,i),"factory cabinet differs between builds");}
        if(k<3)continue;
        // The designed cabinets are defined in Hz, so they sound alike at every rate.
        const auto t=thirds(spectrum(ir,rate));double worst=0;for(size_t b=1;b<t.size();++b)worst=std::max(worst,std::abs(t[b]-reference[size_t(k)][b]));
        expect(worst<.25,"designed cabinet response depends on the sample rate");
    }
    // Each new cabinet is its own sound, not a level change of another.
    std::cout<<"Third-octave shape distance (dB RMS, 63 Hz-12.5 kHz):\n";
    for(int k=0;k<factoryCabs;++k){std::cout<<"  "<<std::setw(8)<<names[k];for(int j=0;j<factoryCabs;++j)std::cout<<std::setw(7)<<distance(reference[size_t(k)],reference[size_t(j)]);std::cout<<"\n";}
    for(int k=3;k<factoryCabs;++k)for(int j=0;j<factoryCabs;++j)if(j!=k)expect(distance(reference[size_t(k)],reference[size_t(j)])>2.5,"new cabinet too close in shape to another factory cabinet");
    // Granite's top: steep past 6 kHz, and far less fizz band than the old three.
    const auto fizz=[&](int k){return 10*std::log10(spectra[size_t(k)].energy(8000,20000)/spectra[size_t(k)].energy(1000,3000));};
    for(int k=0;k<factoryCabs;++k)std::cout<<"  "<<names[k]<<": energy above 8 kHz vs 1-3 kHz "<<fizz(k)<<" dB, 10 kHz third-octave vs 1 kHz "<<band(reference[size_t(k)],10000)-band(reference[size_t(k)],1000)<<" dB\n";
    const auto& granite=reference[3];const auto& cedar=reference[4];
    for(int k=0;k<3;++k)expect(fizz(3)<fizz(k)-10,"Granite keeps too much of the fizz band");
    expect(band(granite,6300)-band(granite,10000)>16,"Granite's top falls slower than 24 dB/oct");
    expect(band(granite,10000)-band(granite,1000)<-30,"Granite is not 30 dB down at 10 kHz");
    expect(band(granite,2500)-band(granite,1250)>6&&band(granite,100)-band(granite,40)>9,"Granite lost its presence peak or tight low end");
    // Cedar: less low thump than Obelisk, a gentler top than Granite, and more room.
    expect(band(cedar,100)-band(cedar,250)<band(reference[0],100)-band(reference[0],250)-3,"Cedar's low end is not lighter than Obelisk's");
    expect(band(cedar,10000)-band(cedar,4000)>band(granite,10000)-band(granite,4000)+15,"Cedar's top is not gentler than Granite's");
    // Room is late energy above the lows (whose ringing is the cabinet's own): 4-30 ms past a 500 Hz high-pass.
    const auto room=[](int k){const auto ir=Engine::syntheticCab(k,48000);Biquad hp;hp.set(Biquad::HP,48000,500,.707);double all=0,late=0;
        for(int i=0;i<ir.getNumSamples();++i){const double x=hp.tick(ir.getSample(0,i));all+=x*x;if(i>=192&&i<1440)late+=x*x;}return 10*std::log10(late/all);};
    for(int k=0;k<factoryCabs-1;++k)expect(room(4)>room(k)+12,"Cedar has no more room than the other cabinets");
    // On riffs through the real amp channels, the new cabinets play as loud as
    // Obelisk on the music each is made for: both on high gain, Cedar on clean.
    // Granite's presence peak reads quieter on clean chords, so it only has to
    // stay within 3 dB there.
    Settings base;base.value[Blend]=0;base.value[Width]=0;base.value[ReverbAmount]=0;base.value[LowCut]=40;base.value[HighCut]=12000;base.cabOffB=true;
    auto high=base;high.ampChannel=1;high.value[Drive]=10;auto clean=base;clean.ampChannel=2;clean.value[Drive]=9;
    const auto riff=strings(48000,chugs(),4.5),strum=strings(48000,chordsAndLead(),5.5);bool matched=true;
    for(const auto& [label,s,input,graniteLimit]:{std::tuple{"CH3 high gain, chugs",high,&riff,1.5},std::tuple{"CH1 clean, chords and lead",clean,&strum,3.}}){
        std::array<double,factoryCabs> level{},plain{};
        for(int k=0;k<factoryCabs;++k){auto c=s;c.cabA=cabChoice(k);const auto out=render(*input,c,48000);level[size_t(k)]=loudness(out,48000);plain[size_t(k)]=rms(out,48000);}
        std::cout<<"  "<<label<<", level against Obelisk (K-weighted / plain RMS):";
        for(int k=1;k<factoryCabs;++k)std::cout<<" "<<names[k]<<" "<<std::showpos<<level[size_t(k)]-level[0]<<" / "<<plain[size_t(k)]-plain[0]<<std::noshowpos;
        std::cout<<"\n";
        matched=matched&&std::abs(level[3]-level[0])<graniteLimit&&std::abs(level[4]-level[0])<1.5;
    }
    expect(matched,"new cabinet is not level-matched to Obelisk");
    // Custom IR is still choice 3 (empty: Obelisk), and No IR still passes the amp.
    const auto sine=[]{std::vector<float> x(19200);for(size_t i=0;i<x.size();++i)x[i]=float(.1*std::sin(2*juce::MathConstants<double>::pi*110*double(i)/48000));return x;}();
    auto s=base;auto noCab=s;noCab.cab=false;const auto dry=render(sine,noCab,48000);
    s.cabA=customCab;const auto loaded=render(sine,s,48000,true),empty=render(sine,s,48000);
    auto obelisk=s;obelisk.cabA=0;const auto first=render(sine,obelisk,48000);
    auto off=s;off.cabA=cabChoice(3);off.cabOffA=true;const auto passed=render(sine,off,48000);
    float peak=0;for(float x:dry)peak=std::max(peak,std::abs(x));
    for(size_t i=4800;i<sine.size();++i){   // past the start-up selection's 40 ms fade
        expect(std::abs(loaded[i]-.5f*dry[i])<1e-4f*peak,"Custom IR is no longer choice 3");
        expect(std::abs(empty[i]-first[i])<1e-6f*peak,"empty Custom IR no longer falls back to Obelisk");
        expect(std::abs(passed[i]-dry[i])<1e-6f*peak,"No IR on a new cabinet does not pass the amp");
    }
    // Switching to and from the new cabinets crossfades: no step larger than the
    // steadiest single cabinet makes, and identical on every run.
    float steady=0;for(int choice=0;choice<cabChoices;++choice){auto one=base;one.cabA=one.cabB=choice;one.cabOffB=false;const auto out=render(sine,one,48000);for(size_t i=4800;i<out.size();++i)steady=std::max(steady,std::abs(out[i]-out[i-1]));}
    const auto switching=[&]{Engine engine;engine.prepare(48000,32);auto both=base;both.cabOffB=false;both.value[Blend]=50;
        return render(engine,sine,both,32,[](Settings& x,int at){const int a[]={0,4,5,3,4,1,5,2},b[]={1,5,4,0,3,5,2,4};x.cabA=a[(at/3840)%8];x.cabB=b[(at/5280)%8];});};
    const auto run=switching(),rerun=switching();float jump=0;
    for(size_t i=4800;i<run.size();++i){jump=std::max(jump,std::abs(run[i]-run[i-1]));expect(run[i]==rerun[i],"cabinet switching is nondeterministic");}
    std::cout<<"  Switching step "<<std::setprecision(5)<<jump<<", steady "<<steady<<"\n";
    expect(jump<1.25f*steady+1e-4f,"switching to or from a new cabinet clicks");
    expect(allocations==0,"factory cabinet processing or switching allocated on the audio thread");
}
}
int main(int argc,char** argv) {
    if(argc>=3&&juce::String(argv[1])=="dump")return factory::dump(juce::File(argv[2]),argc>3?juce::String(argv[3]).getDoubleValue():48000.);
    try {
        using monolith::CabinetSlot;
        juce::AudioBuffer<float> input(2,64),output(2,64);
        for(int c=0;c<2;++c)for(int i=0;i<64;++i)input.setSample(c,i,0.1f);
        const auto run=[&](CabinetSlot& slot,int blocks){
            for(int n=0;n<blocks;++n){tracking=true;slot.process(juce::dsp::AudioBlock<float>(input),juce::dsp::AudioBlock<float>(input),juce::dsp::AudioBlock<float>(output));tracking=false;}
        };
        juce::AudioBuffer<float> tailFixture(1,1920);tailFixture.clear();tailFixture.setSample(0,0,1);tailFixture.setSample(0,1919,-.5f);
        const auto tailWave=monolith::IRWaveform::from(tailFixture,48000);
        expect(tailWave.high[0]==1 && tailWave.low[255]==-.5f,"IR plot omits first or last source sample");
        CabinetSlot stereo;stereo.install(testIR(0.5f,48000,2));
        const auto sourceWave=stereo.waveform();expect(sourceWave.channels==2 && std::abs(sourceWave.durationMs-64.f/48)<.001f,"IR preview lost source duration/channels");
        expect(sourceWave.high[0]>.999f && sourceWave.low[0]<-.499f,"IR preview lost stereo peaks/polarity");
        for(double rate:{44100.,48000.,96000.,192000.}) {
            stereo.prepare(rate,64);run(stereo,300);expect(stereo.waveform()==sourceWave,"IR preview moves with audio or host rate");
            std::cout<<"rate "<<rate<<" L "<<output.getSample(0,63)<<" R "<<output.getSample(1,63)<<"\n";
            expect(std::abs(output.getSample(0,63)-0.05f)<0.0003f,"IR resampling altered DC gain");
            expect(std::abs(output.getSample(1,63)+0.025f)<0.0003f,"stereo IR channel/polarity lost");
        }
        CabinetSlot slot;slot.install(testIR());slot.prepare(48000,64);run(slot,100);
        slot.install(testIR(-0.25f));
        float previous=output.getSample(0,63),largestJump=0;
        for(int block=0;block<100;++block){run(slot,1);for(int i=0;i<64;++i){const float x=output.getSample(0,i);largestJump=juce::jmax(largestJump,std::abs(x-previous));previous=x;}}
        expect(std::abs(previous+0.025f)<1e-5f,"replacement IR did not activate");
        expect(largestJump<0.001f,"IR swap is not smoothly crossfaded");
        slot.install({});expect(slot.waveform().channels==0,"Cleared IR retains old preview");run(slot,100);expect(std::abs(output.getSample(0,63)-0.1f)<1e-5f,"clear did not restore fallback");
        std::atomic<bool> done{false};std::exception_ptr failure;
        std::thread producer([&]{try{for(int i=0;i<50;++i)slot.install(testIR(i%2?0.5f:-0.25f));}catch(...){failure=std::current_exception();}done=true;});
        while(!done.load()){run(slot,1);std::this_thread::yield();}
        producer.join();if(failure)std::rethrow_exception(failure);
        run(slot,100);expect(slot.retainedEngines()<=4,"retired convolution engines accumulate");
        expect(allocations==0,"audio thread allocated during custom IR processing/swaps");
        CabinetSlot::Asset rejected;
        expect(CabinetSlot::decode(testIRBytes(0,0),"silent.wav",rejected).failed(),"silent IR accepted");
        expect(CabinetSlot::decode(testIRBytes(0.5f,0,48000,24001),"long.wav",rejected).failed(),"overlong IR accepted");
        expect(CabinetSlot::decode(juce::MemoryBlock("broken",6),"broken.wav",rejected).failed(),"invalid data accepted");
        std::cout<<"PASS: IR sample-rate conversion, gain preservation, stereo polarity, crossfade, clear, concurrent reload/reclamation, invalid-file rejection, and no audio-thread C++ allocation. Largest swap step "<<largestJump<<"\n";
        factory::check();
        std::cout<<"PASS: five factory cabinets at four rates, deterministic, distinct shapes, Granite's tamed top, Cedar's room, level match on CH3 and CH1 riffs, Custom IR still choice 3, No IR, click-free switching, no audio-thread C++ allocation\n";
    }catch(const std::exception& e){tracking=false;std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
