#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
namespace chain_ui {
inline void wordmark(juce::Graphics& g,juce::Rectangle<float> bounds){
    auto p=juce::Drawable::parseSVGPath("M 2 31 C 4 41 11 43 21 43 H 48 C 65 43 70 35 70 22 V 3 M 89 3 H 153 M 153 23 H 102 C 82 23 82 43 102 43 H 153 M 172 3 H 214 C 244 3 244 43 214 43 H 172 M 258 3 V 43 M 279 3 H 327 C 345 3 345 23 327 23 H 281 V 43 M 349 43 L 372 6 Q 377 -2 382 6 L 405 43 M 426 3 V 27 Q 426 43 442 43 H 474 M 493 43 V 8 Q 493 -1 499 5 L 521 34 Q 525 40 529 34 L 551 5 Q 557 -1 557 8 V 43");
    
    const float scale=bounds.getWidth()/562.f;
    p.applyTransform(juce::AffineTransform::scale(scale).translated(bounds.getX(),bounds.getCentreY()-23.f*scale));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffc4f477),bounds.getX(),0,juce::Colour(0xffa5e9e9),bounds.getRight(),0,false));
    g.strokePath(p,juce::PathStrokeType(2.75f*scale,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
}
}
