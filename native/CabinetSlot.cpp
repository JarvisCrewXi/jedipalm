#include "CabinetSlot.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace monolith {
juce::Result CabinetSlot::decode(const juce::MemoryBlock& bytes, const juce::String& label, Asset& result) {
    constexpr size_t maxBytes = 8 * 1024 * 1024;
    if (bytes.getSize() == 0 || bytes.getSize() > maxBytes)
        return juce::Result::fail("Choose an IR file smaller than 8 MB.");
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto stream = std::make_unique<juce::MemoryInputStream>(bytes, false);
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(std::move(stream)));
    if (!reader) return juce::Result::fail("This file is not a readable audio IR.");
    if (reader->numChannels < 1 || reader->numChannels > 2
        || reader->sampleRate < 8000 || reader->sampleRate > 192000
        || reader->lengthInSamples < 1 || reader->lengthInSamples > reader->sampleRate * 0.5)
        return juce::Result::fail("Use a mono or stereo cabinet IR up to 500 ms, at 8-192 kHz.");
    Asset decoded;
    decoded.samples.setSize(static_cast<int>(reader->numChannels), static_cast<int>(reader->lengthInSamples));
    if (!reader->read(&decoded.samples, 0, decoded.samples.getNumSamples(), 0, true, true))
        return juce::Result::fail("The IR could not be read completely.");
    double energy = 0;
    for (int c=0;c<decoded.samples.getNumChannels();++c)
        for (int i=0;i<decoded.samples.getNumSamples();++i) {
            const float x = decoded.samples.getSample(c,i);
            if (!std::isfinite(x) || std::abs(x) > 16.f)
                return juce::Result::fail("The IR contains invalid or excessive sample values.");
            energy += static_cast<double>(x)*x;
        }
    if (energy < 1.0e-16) return juce::Result::fail("The IR is silent.");
    decoded.rate = reader->sampleRate;
    decoded.name = label.substring(0,160);
    decoded.wav = bytes;
    result = std::move(decoded);
    return juce::Result::ok();
}
juce::Result CabinetSlot::readFile(const juce::File& file, Asset& result) {
    if (!file.existsAsFile() || file.getSize() > 8*1024*1024)
        return juce::Result::fail("Choose an existing IR file smaller than 8 MB.");
    juce::MemoryBlock data;
    if (!file.loadFileAsData(data)) return juce::Result::fail("The IR file could not be opened.");
    return decode(data,file.getFileName(),result);
}
std::unique_ptr<CabinetSlot::Node> CabinetSlot::makeNode() const {
    auto node = std::make_unique<Node>();
    node->scratch.setSize(2,maximum);
    if (asset.samples.getNumSamples() > 0) {
        node->convolution = std::make_unique<juce::dsp::Convolution>();
        juce::AudioBuffer<float> copy(asset.samples);
        if (asset.rate != sampleRate) {
            // Resample off the audio thread. Normalize each source sample's finite
            // sinc kernel so boundary truncation cannot change an IR's DC gain.
            // JUCE's streaming resampler otherwise changes gain for leading impulses.
            const double ratio = sampleRate / asset.rate;
            const double cutoff = juce::jmin(1.0, ratio);
            const double radius = 24.0 / cutoff;
            const int length = juce::jmax(1, juce::roundToInt(copy.getNumSamples() * ratio));
            juce::AudioBuffer<float> converted(copy.getNumChannels(), length);
            converted.clear();
            const auto kernel = [cutoff, radius](double distance) {
                const double z = distance * cutoff;
                const double sinc = std::abs(z) < 1.e-12 ? 1.0 : std::sin(juce::MathConstants<double>::pi * z) / (juce::MathConstants<double>::pi * z);
                return sinc * (0.5 + 0.5 * std::cos(juce::MathConstants<double>::pi * distance / radius));
            };
            for (int source = 0; source < copy.getNumSamples(); ++source) {
                const int first = juce::jmax(0, static_cast<int>(std::ceil((source - radius) * ratio)));
                const int last = juce::jmin(length - 1, static_cast<int>(std::floor((source + radius) * ratio)));
                double sum = 0;
                for (int dest = first; dest <= last; ++dest) sum += kernel(dest / ratio - source);
                if (std::abs(sum) < 1.e-12) continue;
                for (int dest = first; dest <= last; ++dest) {
                    const float weight = static_cast<float>(kernel(dest / ratio - source) / sum);
                    for (int channel = 0; channel < copy.getNumChannels(); ++channel)
                        converted.addSample(channel, dest, copy.getSample(channel, source) * weight);
                }
            }
            copy = std::move(converted);
        }
        node->convolution->loadImpulseResponse(std::move(copy),sampleRate,
            juce::dsp::Convolution::Stereo::yes,juce::dsp::Convolution::Trim::no,
            juce::dsp::Convolution::Normalise::no);
        // prepare synchronously finishes the pending load before publication.
        node->convolution->prepare({sampleRate,static_cast<juce::uint32>(maximum),2});
    }
    return node;
}
void CabinetSlot::collect() {
    std::erase_if(nodes,[](const auto& node){return node->retired.load(std::memory_order_acquire);});
}
void CabinetSlot::prepare(double rate,int block) {
    std::lock_guard lock(producerMutex);
    sampleRate=rate;maximum=block;prepared=true;
    pending.store(nullptr,std::memory_order_release);
    current=previous=nullptr;transitioning=false;nodes.clear();
    fade.reset(rate,0.04);fade.setCurrentAndTargetValue(1.f);
    auto node=makeNode();current=node.get();nodes.push_back(std::move(node));
}
void CabinetSlot::install(Asset replacement) {
    std::lock_guard lock(producerMutex);
    preview=IRWaveform::from(replacement.samples,replacement.rate);
    asset=std::move(replacement);
    collect();
    if (!prepared) return;
    auto node=makeNode();auto* raw=node.get();nodes.push_back(std::move(node));
    if (auto* superseded=pending.exchange(raw,std::memory_order_acq_rel))
        superseded->retired.store(true,std::memory_order_release);
    collect();
}
void CabinetSlot::reset() {
    if(current && current->convolution)current->convolution->reset();
    if(previous && previous->convolution)previous->convolution->reset();
}
void CabinetSlot::process(juce::dsp::AudioBlock<float> input,
                          juce::dsp::AudioBlock<float> fallback,
                          juce::dsp::AudioBlock<float> output) noexcept {
    if(!transitioning) if(auto* next=pending.exchange(nullptr,std::memory_order_acq_rel)) {
        previous=current;current=next;transitioning=true;
        fade.setCurrentAndTargetValue(0);fade.setTargetValue(1);
    }
    const auto render=[&](Node* node) {
        if(!node || !node->convolution)return fallback;
        auto block=juce::dsp::AudioBlock<float>(node->scratch).getSubBlock(0,input.getNumSamples());
        block.copyFrom(input);
        juce::dsp::ProcessContextReplacing<float> context(block);
        node->convolution->process(context);
        return block;
    };
    auto now=render(current);
    if(!transitioning) {output.copyFrom(now);return;}
    auto before=render(previous);
    for(size_t i=0;i<input.getNumSamples();++i) {
        const float mix=fade.getNextValue();
        for(size_t c=0;c<output.getNumChannels();++c)
            output.setSample(static_cast<int>(c),static_cast<int>(i),
                before.getSample(static_cast<int>(c),static_cast<int>(i))*(1-mix)
                +now.getSample(static_cast<int>(c),static_cast<int>(i))*mix);
    }
    if(!fade.isSmoothing()) {
        if(previous)previous->retired.store(true,std::memory_order_release);
        previous=nullptr;transitioning=false;
    }
}
IRWaveform CabinetSlot::waveform() const {std::lock_guard lock(producerMutex);return preview;}
CabinetSlot::Snapshot CabinetSlot::save() const {
    std::lock_guard lock(producerMutex);
    return {asset.name,asset.wav};
}
juce::String CabinetSlot::name() const {std::lock_guard lock(producerMutex);return asset.name;}
size_t CabinetSlot::retainedEngines() const {std::lock_guard lock(producerMutex);return nodes.size();}
}
