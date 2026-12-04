#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
namespace monolith {
struct FactoryPreset {const char* id;const char* name;const char* source;const char* data;int size;};
const std::array<FactoryPreset,10>& factoryPresets();
juce::ValueTree factoryPresetState(int index);
}
