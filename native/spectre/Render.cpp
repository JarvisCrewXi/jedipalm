// Renders a WAV through the engine, for listening and measuring (not shipped):
//   spectre_render in.wav out.wav [id=value ...]
// Ids are the parameter ids (treadle, interval, filterPeak, autoSpeed ...) and
// on0 on1 on2, mode, filterMode, filterDown, filterWah, auto, shape, sync,
// hostBpm, preset, attack (0: no restart on a pick), seconds=from,to, steady=1 (STEADY latched), tail=seconds of silence after it (for BANSHEE's ambience),
// key=side.wav (a sidechain for the ears, read from the same seconds). The output is stereo.
#include "Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
using namespace spectre;
int main(int argc,char** argv){
 if(argc<3){std::cerr<<"usage: spectre_render in.wav out.wav [id=value ...]\n";return 2;}
 juce::AudioFormatManager formats;formats.registerBasicFormats();
 std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1])));
 if(!reader){std::cerr<<"cannot read "<<argv[1]<<"\n";return 1;}
 const double rate=reader->sampleRate;
 Settings s;double from=0,to=double(reader->lengthInSamples)/rate,tail=0;bool attack=true;juce::String keyFile;
 for(int a=3;a<argc;++a){
  const juce::String arg(argv[a]);const auto key=arg.upToFirstOccurrenceOf("=",false,false),value=arg.fromFirstOccurrenceOf("=",false,false);
  const float f=value.getFloatValue();bool known=true;
  if(key=="preset")s=preset(value.getIntValue());
  else if(key=="on0")s.on[0]=f>0;else if(key=="on1")s.on[1]=f>0;else if(key=="on2")s.on[2]=f>0;
  else if(key=="mode")s.swellMode=value.getIntValue();else if(key=="filterMode")s.filterMode=value.getIntValue();
  else if(key=="filterDown")s.filterDown=f>0;else if(key=="filterWah")s.filterWah=f>0;
  else if(key=="auto")s.autoSource=value.getIntValue();else if(key=="shape")s.autoShape=value.getIntValue();else if(key=="sync")s.autoSync=f>0;
  else if(key=="hostBpm")s.hostBpm=f;else if(key=="tail")tail=f;else if(key=="key")keyFile=value;
  else if(key=="steady")s.steady=f>0;else if(key=="attack")attack=f>0;
  else if(key=="seconds"){from=value.upToFirstOccurrenceOf(",",false,false).getDoubleValue();to=value.fromFirstOccurrenceOf(",",false,false).getDoubleValue();}
  else{known=false;for(int p=0;p<Count;++p)if(key==parameters[size_t(p)].id){s.value[size_t(p)]=f;known=true;}}
  if(!known){std::cerr<<"unknown setting "<<key<<"\n";return 2;}
 }
 const auto start=juce::int64(from*rate);auto length=juce::int64((to-from)*rate);
 const auto read=length;length+=juce::int64(tail*rate);
 juce::AudioBuffer<float> audio(2,int(length));audio.clear();reader->read(&audio,0,int(read),start,true,true);
 if(reader->numChannels==1)audio.copyFrom(1,0,audio,0,0,int(read));
 juce::AudioBuffer<float> side;
 if(keyFile.isNotEmpty()){std::unique_ptr<juce::AudioFormatReader> k(formats.createReaderFor(juce::File::getCurrentWorkingDirectory().getChildFile(keyFile)));
  if(!k){std::cerr<<"cannot read "<<keyFile<<"\n";return 1;}
  side.setSize(1,int(length));side.clear();k->read(&side,0,int(std::min<juce::int64>(read,k->lengthInSamples-start)),start,true,false);}
 Engine e;e.attackSplice=attack;e.prepare(rate,256);
 for(int pos=0;pos<length;pos+=256){
  const int n=int(std::min<juce::int64>(256,length-pos));
  juce::AudioBuffer<float> view(audio.getArrayOfWritePointers(),2,pos,n);
  const unsigned before=e.picks;
  juce::AudioBuffer<float> keyView;if(side.getNumChannels()>0)keyView=juce::AudioBuffer<float>(side.getArrayOfWritePointers(),1,pos,n);
  e.process(view,2,s,side.getNumChannels()>0?&keyView:nullptr);
  if(e.picks!=before&&std::getenv("SPECTRE_PICKS"))std::cout<<"pick "<<from+double(pos)/rate<<"\n";
 }
 juce::WavAudioFormat wav;
 const auto out=juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);out.deleteFile();
 std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(out),rate,2,24,{},0));
 if(!writer){std::cerr<<"cannot write "<<argv[2]<<"\n";return 1;}
 writer->writeFromAudioSampleBuffer(audio,0,int(length));
 const double seconds=double(length)/rate;
 {const auto& sh=e.shifter();
  if(sh.splices+sh.attacks>0)std::cout<<"DOPPEL: "<<double(sh.splices)/seconds<<" splices/s, poor loud "<<double(sh.poor)/seconds<<"/s ("<<sh.poorNearPick<<" of "<<sh.poor<<" within 40 ms of a pick), restarts on picks "<<sh.attacks<<"\n";}
 std::cout<<"picks heard "<<e.picks<<" ("<<double(e.picks)/seconds<<"/s), peak "<<juce::Decibels::gainToDecibels(audio.getMagnitude(0,0,int(length)))<<" dBFS, rms "<<juce::Decibels::gainToDecibels(audio.getRMSLevel(0,0,int(length)))<<" dBFS\n";
 return 0;
}
