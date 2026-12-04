#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace monolith {
// Filesystem operations run only from the editor, never from processBlock.
class UserPresets {
public:
    explicit UserPresets(juce::File directory = defaultDirectory()) : folder(std::move(directory)) {}
    static juce::File defaultDirectory();
    juce::File directory() const { return folder; }
    juce::Array<juce::File> list() const;
    static juce::Result read(const juce::File&, juce::MemoryBlock&);
    static juce::Result validate(const juce::MemoryBlock&);
    static juce::Result write(const juce::File&, const juce::MemoryBlock&);
    juce::Result remember(const juce::File& source, const juce::MemoryBlock&, juce::File& stored) const;
private:
    juce::File folder;
};
}
