// Pictures of the Mode button and its dialog, from the real editor.
//
//   monolith_mode_shot <out dir>
//
// Writes editor-quality.png, editor-efficiency.png and mode-dialog.png. The mode is flipped
// in memory only; the saved preference is never written.
#include "Processor.h"
#include "Editor.h"
#include "EngineMode.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdio>

namespace {
template <typename T> T* find(juce::Component& root, const juce::String& name) {
    if (auto* hit = dynamic_cast<T*>(&root); hit != nullptr && root.getName() == name) return hit;
    for (auto* child : root.getChildren()) if (auto* hit = find<T>(*child, name)) return hit;
    return nullptr;
}
void save(juce::Component& c, const juce::File& file) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream stream(file);
    juce::PNGImageFormat().writeImageToStream(image, stream);
    std::printf("%s %dx%d\n", file.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
}
}

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: monolith_mode_shot <out dir>\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    out.createDirectory();
    const int saved = monolith::engineMode();
    MonolithProcessor processor;
    processor.prepareToPlay(48000, 128);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditorIfNeeded());
    auto* monolithEditor = dynamic_cast<MonolithEditor*>(editor.get());
    for (int mode : {monolith::QualityMode, monolith::EfficiencyMode}) {
        monolith::engineModeStore().store(mode);
        monolithEditor->advanceVisualsForTesting();
        save(*editor, out.getChildFile(mode == monolith::QualityMode ? "editor-quality.png" : "editor-efficiency.png"));
    }
    monolith::engineModeStore().store(monolith::QualityMode);
    monolithEditor->advanceVisualsForTesting();
    auto* button = find<juce::Button>(*editor, "Monolith mode");
    if (button == nullptr) { std::fprintf(stderr, "no Mode button\n"); return 1; }
    button->onClick();
    juce::AlertWindow* dialog = nullptr;
    for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
        if (auto* w = dynamic_cast<juce::AlertWindow*>(juce::Desktop::getInstance().getComponent(i))) dialog = w;
    if (dialog == nullptr) { std::fprintf(stderr, "no Mode dialog\n"); return 1; }
    save(*dialog, out.getChildFile("mode-dialog.png"));
    editor.reset();  // closes the dialog with it
    monolith::engineModeStore().store(saved);
    return 0;
}
