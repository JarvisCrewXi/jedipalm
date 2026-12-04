#pragma once
#include <juce_core/juce_core.h>
namespace jedipalm {
inline juce::File userDataFolder(const juce::String& product){
 auto base=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
 base=base.getChildFile("Application Support");
#endif
 return base.getChildFile("JediPalm").getChildFile(product);
}
// The file the player named, with the extension added only when it is not
// already there. withFileExtension cuts at the last dot: Windows' save dialog
// does not append one, so "Riff v1.5" was saved as "Riff v1", over another
// preset of that name and past the overwrite question asked about this one.
inline juce::File withExtension(const juce::File& file,const juce::String& extension){
 return file.hasFileExtension(extension)?file:file.getSiblingFile(file.getFileName()+"."+extension);
}
}
