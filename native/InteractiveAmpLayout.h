#pragma once
#include <array>
namespace monolith {
struct AmpControlPosition { float x,y,rx,ry; };
inline constexpr std::array<AmpControlPosition,8> ampControlPositions{{
 {0.14307328f,0.71053475f,0.02269477f,0.04538953f},
 {0.24210498f,0.71053475f,0.02069762f,0.04139522f},
 {0.32669455f,0.71053475f,0.02069762f,0.04139522f},
 {0.41128412f,0.71053475f,0.02069762f,0.04139522f},
 {0.49587369f,0.71053475f,0.02069759f,0.04139522f},
 {0.58046323f,0.71053475f,0.02069765f,0.04139522f},
 {0.66505283f,0.71053475f,0.02069759f,0.04139522f},
 {0.77233714f,0.71053475f,0.02269477f,0.04538953f},
}};
inline constexpr std::array<std::array<float,2>,4> ampChannelPositions{{
 {0.840f,0.723f},
 {0.898f,0.723f},
 {0.840f,0.646f},
 {0.898f,0.646f},
}};
inline constexpr std::array<std::array<int,4>,2> ampTubeGlowRegions{{
 {79,116,542,386},
 {1179,116,542,386},
}};
}
