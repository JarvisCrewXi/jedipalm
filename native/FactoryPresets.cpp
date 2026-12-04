#include "FactoryPresets.h"
#include <BinaryData.h>
namespace monolith {
const std::array<FactoryPreset,10>& factoryPresets() {
    static const std::array<FactoryPreset,10> presets{{
        {"sovereign","Sovereign","ChisTone2",BinaryData::sovereign_monolith,BinaryData::sovereign_monolithSize},
        {"riftbreaker","Riftbreaker","ChisTone1",BinaryData::riftbreaker_monolith,BinaryData::riftbreaker_monolithSize},
        {"iron-verdict","Iron Verdict","ChisTone3",BinaryData::ironverdict_monolith,BinaryData::ironverdict_monolithSize},
        {"grave-current","Grave Current / Drop C","chisholm4",BinaryData::gravecurrent_monolith,BinaryData::gravecurrent_monolithSize},
        {"drive-it-deep","Drive it Deep","DriveItDeep2",BinaryData::driveitdeep_monolith,BinaryData::driveitdeep_monolithSize},
        {"blacksteel","Blacksteel","CH3_DailyDriver",BinaryData::blacksteel_monolith,BinaryData::blacksteel_monolithSize},
        {"glassfang","Glassfang","CH3_ClearGain",BinaryData::glassfang_monolith,BinaryData::glassfang_monolithSize},
        {"cathedral-surge","Cathedral Surge","CH3_TrimGain",BinaryData::cathedralsurge_monolith,BinaryData::cathedralsurge_monolithSize},
        {"abyssal-crown","Abyssal Crown / Drop B","EPIC-DROP_B_TUNING",BinaryData::abyssalcrown_monolith,BinaryData::abyssalcrown_monolithSize},
        {"worldbreaker","Worldbreaker","EPIC-STANDARD_60_IR_BLEND",BinaryData::worldbreaker_monolith,BinaryData::worldbreaker_monolithSize}
    }};
    return presets;
}
juce::ValueTree factoryPresetState(int index) {
    const auto& preset=factoryPresets().at(static_cast<size_t>(index));
    if(auto xml=juce::AudioProcessor::getXmlFromBinary(preset.data,preset.size))return juce::ValueTree::fromXml(*xml);
    jassertfalse;return {};
}
}
