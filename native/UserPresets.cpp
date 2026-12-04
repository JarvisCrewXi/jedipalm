#include "UserPresets.h"
#include "CabinetSlot.h"
#include <cmath>

namespace monolith {
juce::File UserPresets::defaultDirectory() {
    auto base=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base=base.getChildFile("Application Support");
   #endif
    return base.getChildFile("JediPalm/Monolith/User Presets");
}
juce::Array<juce::File> UserPresets::list() const {
    auto files=folder.findChildFiles(juce::File::findFiles,false,"*.monolith");
    struct Sort { int compareElements(const juce::File& a,const juce::File& b) const {
        return a.getFileName().compareNatural(b.getFileName());
    }} sort;
    files.sort(sort);return files;
}
juce::Result UserPresets::validate(const juce::MemoryBlock& data) {
    if(data.getSize()==0 || data.getSize()>24*1024*1024)return juce::Result::fail("Preset must be between 1 byte and 24 MB.");
    auto xml=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
    if(!xml || !xml->hasTagName("MONOLITH"))return juce::Result::fail("This is not a valid Monolith preset.");
    const auto tree=juce::ValueTree::fromXml(*xml);
    if(!tree.getChildWithProperty("id","drive").isValid())return juce::Result::fail("Preset is missing amplifier settings.");
    std::array<bool,2> seen{};
    for(const auto& child:tree) {
        if(child.hasType("PARAM") && (!child.hasProperty("value") || !std::isfinite(double(child.getProperty("value")))))
            return juce::Result::fail("Preset contains an invalid parameter value.");
        if(!child.hasType("IR"))continue;
        const int slot=child.getProperty("slot",-1);
        if(slot<0 || slot>1 || seen[size_t(juce::jlimit(0,1,slot))])return juce::Result::fail("Invalid embedded IR slot.");
        seen[size_t(slot)]=true;
        const auto encoded=child.getProperty("data").toString();
        if(encoded.isNotEmpty()) {
            juce::MemoryBlock bytes;CabinetSlot::Asset asset;
            if(encoded.length()>12*1024*1024 || !bytes.fromBase64Encoding(encoded))return juce::Result::fail("Invalid embedded IR data.");
            auto result=CabinetSlot::decode(bytes,child.getProperty("name").toString(),asset);
            if(result.failed())return result;
        }
    }
    return juce::Result::ok();
}
juce::Result UserPresets::read(const juce::File& file,juce::MemoryBlock& data) {
    data.reset();
    if(file.getSize()<=0 || file.getSize()>24*1024*1024 || !file.loadFileAsData(data))
        return juce::Result::fail("Cannot read this preset (missing, empty, or larger than 24 MB).");
    return validate(data);
}
juce::Result UserPresets::write(const juce::File& target,const juce::MemoryBlock& data) {
    auto valid=validate(data);if(valid.failed())return valid;
    auto result=target.getParentDirectory().createDirectory();if(result.failed())return result;
    juce::TemporaryFile temporary(target);
    if(!temporary.getFile().replaceWithData(data.getData(),data.getSize()) || !temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not save the preset. Choose a writable folder.");
    return juce::Result::ok();
}
juce::Result UserPresets::remember(const juce::File& source,const juce::MemoryBlock& data,juce::File& stored) const {
    auto valid=validate(data);if(valid.failed())return valid;
    juce::InterProcessLock lock("JediPalmMonolithUserPresets");
    if(!lock.enter(1000))return juce::Result::fail("Another Monolith window is saving a preset. Please try again.");
    struct Unlock {juce::InterProcessLock& lock;~Unlock(){lock.exit();}} unlock{lock};
    if(source.getParentDirectory()==folder && source.existsAsFile()){stored=source;return juce::Result::ok();}
    const auto name=juce::File::createLegalFileName(source.getFileNameWithoutExtension()).trim();
    const auto stem=name.isEmpty()?juce::String("User Tone"):name;
    // Re-importing the same file is idempotent; a different tone with the same
    // filename gets a new filename instead of replacing somebody's saved tone.
    for(const auto& candidate:list())if(candidate.getFileNameWithoutExtension()==stem || candidate.getFileNameWithoutExtension().startsWith(stem+" (")) {
        juce::MemoryBlock existing;
        if(candidate.loadFileAsData(existing) && existing==data){stored=candidate;return juce::Result::ok();}
    }
    stored=folder.getNonexistentChildFile(stem,".monolith",true);
    return write(stored,data);
}
}
