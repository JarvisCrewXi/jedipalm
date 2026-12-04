#pragma once
// Which captures the amp channels run. It is a machine-wide preference shared by
// every Monolith in the process, not part of a tone, so presets, A/B and sessions leave it
// alone. Read once on the message thread (the processor constructor) before any audio.
//   Quality         the 8-channel captures (LeakyReLU), the default
//   Balanced        8-channel captures trained with Tanh: smooth through zero, so
//                   soft playing stays clean, and they level off when pushed hard
//   CPU Efficiency  the 3-channel captures
#include "ui/UserDataPaths.h"
#include <atomic>

namespace monolith {
enum EngineMode { QualityMode = 0, EfficiencyMode = 1, BalancedMode = 2 };
inline juce::File engineModeFile() {return jedipalm::userDataFolder("Monolith").getChildFile("engine-mode.txt");}
inline std::atomic<int>& engineModeStore() {
    static std::atomic<int> mode{[]{const auto saved=engineModeFile().loadFileAsString().trim();
        return saved=="efficiency"?EfficiencyMode:saved=="balanced"?BalancedMode:QualityMode;}()};
    return mode;
}
inline int engineMode() noexcept {return engineModeStore().load(std::memory_order_relaxed);}
inline void setEngineMode(int mode) {
    mode=mode==EfficiencyMode||mode==BalancedMode?mode:QualityMode;
    engineModeStore().store(mode);
    const auto file=engineModeFile();file.getParentDirectory().createDirectory();
    file.replaceWithText(mode==EfficiencyMode?"efficiency":mode==BalancedMode?"balanced":"quality");
}
}
