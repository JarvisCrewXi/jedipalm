// Spectral transposer vs FastPitch on Monolith's own transpose tests, plus the
// delay each really adds and its CPU. Not shipped.
#include "Pitch.h"
#include "FastPitch.h"
#include <chrono>
#include <iostream>
#include <juce_audio_formats/juce_audio_formats.h>
using V=std::vector<float>;
constexpr double pi=3.141592653589793;
// Average over 85 ms Hann windows (what the ear integrates), not one 2 s DFT that a phase restart cancels.
double magnitude(const V& x,double f,double rate,size_t from){
 const size_t w=size_t(rate*.085);double sum=0;int count=0;
 for(size_t s=from;s+w<=x.size();s+=w/2){std::complex<double> z=0;double norm=0;for(size_t i=0;i<w;++i){const double h=.5-.5*std::cos(2*pi*double(i)/double(w));z+=h*double(x[s+i])*std::polar(1.,-2*pi*f*double(s+i)/rate);norm+=h;}sum+=std::abs(z)/norm*2;++count;}
 return sum/count;
}
// Purity: of all the energy in 85 ms windows, how much sits within 4 Hz of the wanted partials.
double purity(const V& x,const std::vector<double>& partials,double rate,size_t from){
 const int n=8192;juce::dsp::FFT fft(13);std::vector<float> buf(size_t(2*n));double in=0,all=0;
 for(size_t s=from;s+size_t(n)<=x.size();s+=size_t(n/2)){
  std::fill(buf.begin(),buf.end(),0.f);for(int i=0;i<n;++i)buf[size_t(i)]=x[s+size_t(i)]*float(.5-.5*std::cos(2*pi*i/n));
  fft.performFrequencyOnlyForwardTransform(buf.data());
  for(int k=1;k<n/2;++k){const double e=double(buf[size_t(k)])*buf[size_t(k)],hz=k*rate/n;all+=e;for(double f:partials)if(std::abs(hz-f)<15){in+=e;break;}}
 }
 return in/all;
}
template<class P> V run(P& p,double rate,float shift,int kind,double root,double* cpu=nullptr){
 const int frames=int(rate*3),block=64;V out(static_cast<size_t>(frames),0.f);juce::AudioBuffer<float> audio(2,block);
 const auto t0=std::chrono::steady_clock::now();
 for(int at=0;at<frames;at+=block){
  for(int i=0;i<block;++i){const double t=(at+i)/rate,ph=2*pi*root*t;float x=.1f*float(std::sin(ph));
   if(kind==1)x+=.1f*float(.6*std::sin(ph*1.5)+.4*std::sin(ph*2));          // power chord: root, fifth, octave
   if(kind==4)x=float((.1*std::sin(ph)+.06*std::sin(ph*1.5)+.04*std::sin(ph*2))*std::exp(-std::fmod(t,.25)*18)); // chugged chord
   audio.setSample(0,i,x);audio.setSample(1,i,x);}
  p.process(audio.getArrayOfWritePointers(),block,shift);
  for(int i=0;i<block;++i)out[size_t(at+i)]=audio.getSample(0,i);
 }
 if(cpu)*cpu=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count()/3*100;
 return out;
}
// Delay of the shifted chugs against the input's: where each chug's envelope crosses half its peak.
template<class P> double delayMs(P& p,double rate,float shift){
 V y=run(p,rate,shift,4,73.416);const int period=int(rate*.25);double sum=0;int count=0;
 for(int k=2;k<11;++k){const int s=k*period;double peak=0;for(int i=s;i<s+period;++i)peak=std::max(peak,double(std::abs(y[size_t(i)])));
  for(int i=s;i<s+period;++i)if(std::abs(y[size_t(i)])>.5*peak){sum+=double(i-s)/rate*1000;++count;break;}}
 return sum/count;
}
int main(int argc,char** argv){
 const double rate=48000;const float matchMs=argc>1?float(std::atof(argv[1])):8.f;
 if(argc>3){   // probe match.ms di.wav out-folder: real DI, splice stats, and renders of both transposers
  juce::AudioFormatManager formats;formats.registerBasicFormats();std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(juce::File(argv[2])));
  const int length=int(std::min<juce::int64>(reader->lengthInSamples,juce::int64(reader->sampleRate*40)));juce::AudioBuffer<float> source(2,length);reader->read(&source,0,length,juce::int64(reader->sampleRate*20),true,true);
  if(reader->numChannels==1)source.copyFrom(1,0,source,0,0,length);
  for(float shift:{-1.f,-2.f,-3.f,-5.f,-7.f,-12.f,2.f}){
   monolith::FastPitch p;p.matchMs=matchMs;p.prepare(reader->sampleRate);monolith::Pitch q;q.prepare(reader->sampleRate);q.reset(shift);
   juce::AudioBuffer<float> a(source),b(source);
   for(int at=0;at<length;at+=64){const int n=std::min(64,length-at);float* pa[2]={a.getWritePointer(0,at),a.getWritePointer(1,at)};float* pb[2]={b.getWritePointer(0,at),b.getWritePointer(1,at)};p.process(pa,n,shift);q.process(pb,n,shift);}
   std::printf("DI %+3.0f st: %.1f splices/s, poor while loud %.2f/s, restarts on picks %lld\n",shift,p.splices/(length/reader->sampleRate),p.poor/(length/reader->sampleRate),p.attacks);
   for(int w=0;w<2;++w){juce::WavAudioFormat wav;auto file=juce::File(argv[3]).getChildFile(juce::String(w?"spectral":"fast")+juce::String(int(shift))+"st.wav");file.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(file),reader->sampleRate,1,24,{},0));writer->writeFromAudioSampleBuffer(w?b:a,0,length);}
  }
  return 0;
 }
 for(int which=argc>1?1:0;which<2;++which){
  std::cout<<(which?"FastPitch":"Spectral (3.1.0)")<<"\n";
  for(float shift:{-12.f,-7.f,-5.f,-2.f,-1.f,2.f,7.f,12.f}){
   double cpu=0,worst=1;V y;
   if(which){monolith::FastPitch p;p.matchMs=matchMs;p.prepare(rate);y=run(p,rate,shift,1,73.416,&cpu);}else{monolith::Pitch p;p.prepare(rate);p.reset(shift);y=run(p,rate,shift,1,73.416,&cpu);}
   for(double partial:{1.,1.5,2.})worst=std::min(worst,magnitude(y,73.416*partial*std::exp2(shift/12.),rate,size_t(rate))/(partial==1?.1:partial==1.5?.06:.04));
   // single note
   V z;if(which){monolith::FastPitch p;p.matchMs=matchMs;p.prepare(rate);z=run(p,rate,shift,0,440);}else{monolith::Pitch p;p.prepare(rate);p.reset(shift);z=run(p,rate,shift,0,440);}
   const double note=magnitude(z,440*std::exp2(shift/12.),rate,size_t(rate))/.1;
   double ms;if(which){monolith::FastPitch p;p.matchMs=matchMs;p.prepare(rate);ms=delayMs(p,rate,shift);}else{monolith::Pitch p;p.prepare(rate);p.reset(shift);ms=delayMs(p,rate,shift);}
   std::vector<double> want;for(double partial:{1.,1.5,2.})want.push_back(73.416*partial*std::exp2(shift/12.));
   const double pure=purity(y,want,rate,size_t(rate)),pureNote=purity(z,{440*std::exp2(shift/12.)},rate,size_t(rate));
   std::printf("  %+3.0f st: chord notes %.2f, chord purity %.3f; note %.2f, note purity %.4f; delay %.1f ms; CPU %.2f%%\n",shift,worst,pure,note,pureNote,ms,cpu);
  }
 }
}
