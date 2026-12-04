// Renders MIDI through the guitar source to a WAV, for listening and measuring
// (not shipped):
//   guitar_render out.wav [riff=chugs|lead|file.mid|phrase:Name] [seconds=N] [rate=48000] [id=value ...]
// Ids: tuning playstyle overlap chordMs resetMs ringOutMs humanVelocity
// humanTimingMs bendRange pattern scale scaleRoot (riff=note: key velocity keyswitch)
// slideMs vibratoRate pickAttack noise trimDb doubleTrack
// tightnessMs detuneCents panLeft panRight pickup (0 bridge, 1 both, 2 neck) pickupBlend tone
// pickNoise scoop bpm (for chugs).
// The output is stereo, 24-bit.
#include "Engine.h"
#include "Riffs.h"
#include "Phrases.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
using namespace guitar;
int main(int argc,char** argv){
 if(argc<2){std::cerr<<"usage: guitar_render out.wav [riff=chugs|lead|file.mid] [id=value ...]\n";return 2;}
 Settings s;double rate=48000,seconds=0,bpm=180;juce::String riffName="chugs";int noteKey=40,noteVelocity=100,noteSwitch=0;
 for(int a=2;a<argc;++a){
  const juce::String arg(argv[a]);const auto key=arg.upToFirstOccurrenceOf("=",false,false),value=arg.fromFirstOccurrenceOf("=",false,false);
  const float f=value.getFloatValue();
  if(key=="riff")riffName=value;else if(key=="key")noteKey=value.getIntValue();else if(key=="velocity")noteVelocity=value.getIntValue();else if(key=="keyswitch")noteSwitch=value.getIntValue();else if(key=="seconds")seconds=f;else if(key=="rate")rate=f;else if(key=="bpm")bpm=f;
  else if(key=="tuning")s.tuning=value.getIntValue();else if(key=="playstyle")s.playstyle=Playstyle(value.getIntValue());
  else if(key=="overlap")s.overlap=Overlap(value.getIntValue());else if(key=="chordMs")s.chordMs=f;else if(key=="chord")s.chord=int(f);else if(key=="fretMap")s.fretMap=f>.5f;else if(key=="strumMs")s.strumMs=f;else if(key=="resetMs")s.resetMs=f;
  else if(key=="ringOutMs")s.ringOutMs=f;else if(key=="humanVelocity")s.humanVelocity=f;else if(key=="humanTimingMs")s.humanTimingMs=f;
  else if(key=="bendRange")s.bendRange=value.getIntValue();else if(key=="slideMs")s.slideMs=f;else if(key=="vibratoRate")s.vibratoRate=f;
  else if(key=="pickAttack")s.pickAttack=f;else if(key=="noise")s.noise=f;else if(key=="trimDb")s.trimDb=f;
  else if(key=="panLeft")s.panLeft=f;else if(key=="panRight")s.panRight=f;else if(key=="pickup")s.pickup=value.getIntValue();else if(key=="pickupBlend")s.pickupBlend=f;else if(key=="tone")s.tone=f;else if(key=="pickNoise")s.pickNoise=f;else if(key=="scoop")s.scoop=f;
  else if(key=="pattern")s.pattern=value.getIntValue();else if(key=="scale")s.scale=value.getIntValue();else if(key=="scaleRoot")s.scaleRoot=value.getIntValue();
  else if(key=="doubleTrack")s.doubleTrack=value.getIntValue();else if(key=="tightnessMs")s.tightnessMs=f;else if(key=="detuneCents")s.detuneCents=f;
  else{std::cerr<<"unknown setting "<<key<<"\n";return 2;}
 }
 s.bpm=bpm;   // STRUM's sixteenths while stopped
 riffs::Riff riff;
 if(riffName=="note"){riffs::keyswitch(riff,0,noteSwitch);riffs::note(riff,.05,seconds>0?seconds-.5:2.,noteKey,noteVelocity);}
 else if(riffName=="chugs")riff=riffs::chugs(bpm,seconds>0?seconds:8);
 else if(riffName=="lead")riff=riffs::chordsAndLead();
 else if(riffName.startsWith("phrase:")){
  // A PATTERNS phrase, once through at its own tempo, as the tab previews it.
  const auto name=riffName.fromFirstOccurrenceOf(":",false,false);bool found=false;
  for(const auto& p:phrases::library())if(p.name.equalsIgnoreCase(name)){
   found=true;const double beat=60./p.bpm;
   for(const auto& n:p.notes){const int key=phrases::keyOf(n,s);if(key<0)continue;
    riffs::note(riff,.1+n.beat*beat,std::max(.005,n.length*beat),key,std::clamp(n.velocity,1,127));}
  }
  if(!found){std::cerr<<"no phrase "<<name<<"\n";return 1;}
  riffs::sort(riff);
 }
 else{
  juce::File file=juce::File::getCurrentWorkingDirectory().getChildFile(riffName);juce::FileInputStream in(file);juce::MidiFile midi;
  if(!in.openedOk()||!midi.readFrom(in)){std::cerr<<"cannot read "<<riffName<<"\n";return 1;}
  midi.convertTimestampTicksToSeconds();
  for(int t=0;t<midi.getNumTracks();++t)for(auto* e:*midi.getTrack(t))if(e->message.isNoteOnOrOff()||e->message.isController()||e->message.isPitchWheel())riff.push_back({e->message.getTimeStamp(),e->message});
  riffs::sort(riff);
 }
 if(seconds<=0)seconds=riffs::length(riff)+2;
 Engine e;e.prepare(rate,256);
 const int total=int(seconds*rate);juce::AudioBuffer<float> out(2,total);out.clear();
 juce::MidiBuffer block;
 for(int at=0;at<total;at+=256){const int n=std::min(256,total-at);riffs::block(riff,rate,at,n,block);e.process(out.getWritePointer(0,at),out.getWritePointer(1,at),n,block,s,at);}
 const juce::File target=juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);target.deleteFile();
 juce::WavAudioFormat wav;
 std::unique_ptr<juce::OutputStream> stream=std::make_unique<juce::FileOutputStream>(target);
 auto writer=wav.createWriterFor(stream,juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
 if(!writer){std::cerr<<"cannot write "<<argv[1]<<"\n";return 1;}
 writer->writeFromAudioSampleBuffer(out,0,total);
 std::cout<<"wrote "<<target.getFullPathName()<<": "<<seconds<<" s, peak "<<juce::Decibels::gainToDecibels(out.getMagnitude(0,total))<<" dBFS\n";
 return 0;
}
