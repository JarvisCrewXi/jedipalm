#pragma once
inline void impactAudition(const juce::File& input,const juce::File& directory){
 juce::AudioFormatManager formats;formats.registerBasicFormats();std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(input));check(bool(reader),"Cannot read audition input");
 const int length=int(std::min(reader->lengthInSamples,juce::int64(reader->sampleRate*20)));juce::AudioBuffer<float> source(2,length);check(reader->read(&source,0,length,0,true,true),"Cannot decode audition input");directory.createDirectory();
 for(int mode=0;mode<3;++mode){Settings s;s.on.fill(false);s.on[5]=true;s.v[ImpactPunch]=mode?45.f:0.f;s.v[ImpactSustain]=mode==1?-50.f:mode==2?50.f:0.f;s.v[ImpactFocus]=30;s.v[ImpactMix]=70;
  Engine engine;engine.prepare(reader->sampleRate,128);juce::AudioBuffer<float> result(2,length),block(2,128);
  for(int at=0;at<length;at+=128){int n=std::min(128,length-at);for(int c=0;c<2;++c)block.copyFrom(c,0,source,c,at,n);juce::AudioBuffer<float> view(block.getArrayOfWritePointers(),2,n);engine.process(view,2,s);for(int c=0;c<2;++c)result.copyFrom(c,at,block,c,0,n);}
  // Common headroom for honest A/B playback, never independent peak normalization.
  result.applyGain(.35f);auto file=directory.getChildFile(std::array<const char*,3>{"01-original.wav","02-tight-impact.wav","03-bloom-impact.wav"}[size_t(mode)]);auto stream=file.createOutputStream();check(bool(stream),"Cannot open audition output");stream->setPosition(0);stream->truncate();juce::WavAudioFormat wav;std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.get(),reader->sampleRate,2,24,{},0));check(bool(writer),"Cannot create audition WAV");stream.release();check(writer->writeFromAudioSampleBuffer(result,0,length),"Cannot write audition WAV");std::cout<<file.getFullPathName()<<"\n";
 }
}
