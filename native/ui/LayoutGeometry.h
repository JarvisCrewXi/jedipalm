#pragma once
#include <algorithm>
#include <cmath>
namespace jedipalm {
struct PixelSize { int x, y; };
inline PixelSize fittedSize(PixelSize wanted, PixelSize available, double aspect) {
    const double height = std::max(1.0, std::min({double(wanted.y), double(available.y),
                                               double(wanted.x) / aspect, double(available.x) / aspect}));
    return {std::max(1, int(std::floor(height * aspect))), std::max(1, int(std::floor(height)))};
}
}
