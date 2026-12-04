#include "CaptureRuntime.h"
#include "NAM/get_dsp.h"
#include <cmath>
#include <fstream>
#include <filesystem>
#include <stdexcept>

namespace monolith {
CaptureRuntime::CaptureRuntime()=default;
CaptureRuntime::~CaptureRuntime()=default;
bool CaptureRuntime::prepare(const std::string& file,double sampleRate,int maximumBlock,std::string& error) {
    // Transactional: a failed candidate never replaces an already prepared one.
    try {
        if(maximumBlock<1 || maximumBlock>8192 || !std::isfinite(sampleRate))
            throw std::runtime_error("Invalid capture playback configuration.");
        if(std::filesystem::file_size(file)>16*1024*1024)
            throw std::runtime_error("Capture exceeds 16 MB.");
        auto config=nlohmann::json::parse(std::ifstream(file));
        const auto expected=config.at("sample_rate").get<double>();
        if(!std::isfinite(expected) || expected<8000 || expected>192000 || std::abs(expected-sampleRate)>.01)
            throw std::runtime_error("Use the capture's original sample rate; rate conversion is not yet enabled.");
        const auto architecture=config.at("architecture").get<std::string>();
        if(architecture!="WaveNet" && architecture!="Linear")
            throw std::runtime_error("Capture lab currently accepts WaveNet and diagnostic Linear models.");
        const auto& weights=config.at("weights");
        if(!weights.is_array() || weights.empty() || weights.size()>1000000)
            throw std::runtime_error("Invalid model weights.");
        for(const auto& weight:weights) {
            const double value=weight.get<double>();
            if(!std::isfinite(value) || std::abs(value)>10000)
                throw std::runtime_error("Non-finite or excessive model weight.");
        }
        std::array<std::unique_ptr<nam::DSP>,2> candidate;
        for(auto& model:candidate) {
            model=nam::get_dsp(config,nam::DspLoadOptions{false});
            if(model->NumInputChannels()!=1 || model->NumOutputChannels()!=1)
                throw std::runtime_error("The amp capture must be mono; stereo uses two independent instances.");
            model->SetPrewarmOnReset(true);
            model->Reset(expected,maximumBlock);
            // Exercise the full-size process path here. Some NAM architectures
            // lazily size their scratch on the first call, even after Reset.
            std::vector<float> silence(size_t(maximumBlock),0.f),discard(size_t(maximumBlock),0.f);
            auto* input=silence.data();auto* output=discard.data();
            model->process(&input,&output,maximumBlock);
        }
        models=std::move(candidate);rate=expected;maximum=maximumBlock;error.clear();return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool CaptureRuntime::process(float* const input[2],float* const output[2],int frames) noexcept {
    if(!models[0] || frames<0 || frames>maximum)return false;
    if(frames==0)return true;
    for(int c=0;c<2;++c)if(!input[c] || !output[c])return false;
    for(int c=0;c<2;++c) {
        float* source=input[c];float* destination=output[c];
        models[size_t(c)]->process(&source,&destination,frames);
    }
    return true;
}
}
