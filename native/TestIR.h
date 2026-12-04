#pragma once
#include "CabinetSlot.h"
#include <juce_audio_formats/juce_audio_formats.h>
inline juce::MemoryBlock testIRBytes(float left=0.5f,float right=-0.25f,
                                     double rate=48000,int length=64,int channels=2) {
    juce::AudioBuffer<float> samples(channels,length);samples.clear();
    samples.setSample(0,0,left);if(channels==2)samples.setSample(1,0,right);
    juce::MemoryBlock bytes;juce::WavAudioFormat format;
    auto stream=std::make_unique<juce::MemoryOutputStream>(bytes,false);
    std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.get(),rate,
        static_cast<unsigned int>(channels),24,{},0));
    if(!writer)throw std::runtime_error("fixture writer unavailable");
    stream.release();
    if(!writer->writeFromAudioSampleBuffer(samples,0,length))throw std::runtime_error("fixture write failed");
    writer.reset();return bytes;
}
inline monolith::CabinetSlot::Asset testIR(float gain=0.5f,double rate=48000,int channels=1) {
    monolith::CabinetSlot::Asset asset;
    const auto result=monolith::CabinetSlot::decode(testIRBytes(gain,-0.25f,rate,64,channels),"test.wav",asset);
    if(result.failed())throw std::runtime_error(result.getErrorMessage().toStdString());
    return asset;
}
