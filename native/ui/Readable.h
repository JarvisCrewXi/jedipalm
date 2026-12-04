#pragma once
#include <juce_graphics/juce_graphics.h>

namespace jedipalm {
// 3.6 readability. Ranked by size, the smallest fifth of the plugins'
// lettering is drawn 3 px larger and the next fifth 2 px larger; anything
// bigger is unchanged. Sizes are em sizes (a CSS pixel size, or a JUCE point
// height) at the editor's native scale. ui/v3/parts.js applies the same rule
// to the lettering printed on the V3 hardware; change both together.
constexpr float readableSize(float em){return em<=7.65f?em+3.f:em<=8.65f?em+2.f:em;}

// The same rule for a font built at `scale` times its native size, whatever
// way its height was given: the em size is read back from the typeface.
inline juce::Font readable(const juce::Font& font,float scale=1.f){
    const float em=font.getHeightInPoints()/scale;
    return em>8.65f?font:font.withPointHeight(readableSize(em)*scale);
}
}
