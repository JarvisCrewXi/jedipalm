#pragma once
#include "LayoutGeometry.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace jedipalm {
// Display userBounds are already logical pixels, including Windows DPI scaling.
inline juce::Point<int> fitEditorSize(juce::Point<int> wanted, juce::Point<int> available, double aspect) {
    const auto size = fittedSize({wanted.x,wanted.y}, {available.x,available.y}, aspect);
    return {size.x,size.y};
}

class ScreenFit final : private juce::Timer {
public:
    void initialise(juce::AudioProcessorEditor& component, double ratio,
                    juce::Point<int> preferred, juce::Point<int> minimum, juce::Point<int> maximum, bool embedded = false) {
        if (embedded) { component.setSize(preferred.x, preferred.y); return; }
        editor = &component; aspect = ratio; minSize = minimum; maxSize = maximum;
        editor->setResizable(true, true);
        editor->getConstrainer()->setFixedAspectRatio(aspect);
        attached = false;
        updateLimits(displayBounds(editor->getPeer() != nullptr));
        const auto size = fitEditorSize(preferred, capacity, aspect);
        editor->setSize(size.x, size.y);
        startTimer(500);
    }
private:
    juce::AudioProcessorEditor* editor = nullptr;
    double aspect = 1;
    juce::Point<int> minSize, maxSize, capacity;
    juce::Rectangle<int> lastDisplay;
    bool attached = false;

    juce::Rectangle<int> displayBounds(bool useEditor) const {
        auto& displays = juce::Desktop::getInstance().getDisplays();
        auto* display = useEditor ? displays.getDisplayForRect(editor->getScreenBounds())
                                 : displays.getDisplayForPoint(juce::Desktop::getMousePosition());
        return display != nullptr ? display->userBounds.toNearestInt() : juce::Rectangle<int>(0, 0, 1024, 768);
    }
    void updateLimits(juce::Rectangle<int> bounds) {
        // Reserve space for window decorations, standalone Options/mute banner and taskbar margins.
        capacity = {std::max(1, bounds.getWidth() - 48), std::max(1, bounds.getHeight() - 112)};
        const auto maximum = fitEditorSize(maxSize, capacity, aspect);
        const auto minimum = fitEditorSize(minSize, maximum, aspect);
        editor->setResizeLimits(minimum.x, minimum.y, maximum.x, maximum.y);
    }
    void timerCallback() override {
        if (editor->getPeer() == nullptr) return;
        const auto display = displayBounds(true);
        const bool changed = !attached || display != lastDisplay;
        attached = true; lastDisplay = display;
        if (changed) updateLimits(display);
        const auto size = fitEditorSize({editor->getWidth(), editor->getHeight()}, capacity, aspect);
        const bool oversized = editor->getWidth() > capacity.x || editor->getHeight() > capacity.y;
        if (oversized) editor->setSize(size.x, size.y);
        // A plugin must never move the host's own window. Only reposition our standalone window.
        if ((changed || oversized) && editor->getAudioProcessor()->wrapperType == juce::AudioProcessor::wrapperType_Standalone)
            if (auto* window = dynamic_cast<juce::DocumentWindow*>(editor->getTopLevelComponent())) {
                const auto bounds = window->getBounds();
                const int x = juce::jlimit(display.getX(), std::max(display.getX(), display.getRight() - bounds.getWidth()), bounds.getX());
                const int y = juce::jlimit(display.getY(), std::max(display.getY(), display.getBottom() - bounds.getHeight()), bounds.getY());
                window->setTopLeftPosition(x, y);
            }
    }
};
}
