#pragma once
#include <array>
namespace monolith {
// Internal post-amplifier level calibration, in dB. Not a Drive control or a
// preset parameter: adjust here when refining the relative channel loudness.
// Order: CH2, CH3, CH1, CH1.5 (stable internal DSP IDs).
inline constexpr std::array<float,4> channelOutputTrimDb{-7.0f,2.0f,10.0f,8.0f};
}
