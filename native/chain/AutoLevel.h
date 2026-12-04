#pragma once
// AUTO LEVEL's memory. Every set of settings the chain has been played
// through (a preset, an amp channel, a knob where it was left) has a
// fingerprint, and the first time it is played Aftermath learns how loud it
// is. That is kept here and on this Mac, so a preset or channel heard before
// comes in at its level with the switch, never learning it again.
#include "../ui/UserDataPaths.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdint>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace chain_level {
// Controls that are played rather than set, or that only show something:
// moving them is not new settings.
inline bool performance(const juce::String& id){
    static const std::unordered_set<std::string> ids{
        "tunerOn","tunerMute","tunerRef","tunerDisplay",                       // tuners
        "loopBars","loopClick","loopCount","loopPoint","loopTempo",            // Lifeblood's looper
        "tapBpm","delayTime","wraithFreeze",                                   // Revenant's TAP, its time, FREEZE
        "treadle","tempo",                                                     // Spectre's treadle, its clock
        "leveler","levelMatch","monoCheck",                                    // Aftermath's own meters and leveler
        "keyswitchOctave","noteMap","keyswitchMode","a4","scaleRoot","scale"}; // GUITAR's key setup
    return ids.count(id.toStdString())>0||id.startsWith("loopLevel");
}
inline std::uint64_t mix(std::uint64_t h,std::uint64_t v){h^=v+0x9e3779b97f4a7c15ull+(h<<6)+(h>>2);return h;}
// The parameters that make up the settings, each with its stage and name
// hashed once.
struct Watched {juce::AudioProcessorParameter* parameter;std::uint64_t id;};
inline std::vector<Watched> watch(const std::vector<juce::AudioProcessor*>& stages){
    std::vector<Watched> out;
    for(size_t s=0;s<stages.size();++s)for(auto* p:stages[s]->getParameters())
        if(auto* named=dynamic_cast<juce::AudioProcessorParameterWithID*>(p);named&&!performance(named->paramID))
            out.push_back({p,mix(std::uint64_t(s)+1,std::uint64_t(std::hash<std::string>{}(named->paramID.toStdString())))});
    return out;
}
// Knobs count in 0.25% steps, so a knob put back where it was is the same
// settings, and a nudge too small to hear is not new ones.
inline std::uint64_t fingerprint(const std::vector<Watched>& watched,std::uint64_t route){
    std::uint64_t h=mix(1469598103934665603ull,route);
    for(const auto& w:watched)h=mix(h,mix(w.id,std::uint64_t(juce::roundToInt(w.parameter->getValue()*400.f))));
    return h;
}

// Learned levels on disk: one line per set of settings, its fingerprint and
// its loudness. Read once; written when something new is learned.
class Store {
public:
    // The player's file; checks and tools keep theirs in memory (no file) or their own.
    static juce::File defaultFile(){return jedipalm::userDataFolder("Complete Chain").getChildFile("Auto Level.txt");}
    explicit Store(juce::File f={}):file(std::move(f)){load();}
    void use(juce::File f){std::lock_guard<std::mutex> g(lock);file=std::move(f);heard.clear();dirty=false;loadLocked();}
    std::optional<float> find(std::uint64_t print){
        std::lock_guard<std::mutex> g(lock);
        const auto at=heard.find(print);if(at==heard.end())return std::nullopt;return at->second;
    }
    void keep(std::uint64_t print,float loudness){std::lock_guard<std::mutex> g(lock);heard[print]=loudness;dirty=true;}
    // On the message thread: the file is rewritten only when something changed.
    void save(){
        std::lock_guard<std::mutex> g(lock);if(!dirty||file==juce::File())return;dirty=false;
        juce::String text;for(const auto& [print,loud]:heard)text<<juce::String::toHexString(juce::int64(print))<<" "<<juce::String(loud,2)<<"\n";
        file.getParentDirectory().createDirectory();file.replaceWithText(text);
    }
    size_t size(){std::lock_guard<std::mutex> g(lock);return heard.size();}
private:
    juce::File file;std::mutex lock;std::unordered_map<std::uint64_t,float> heard;bool dirty=false;
    void load(){std::lock_guard<std::mutex> g(lock);loadLocked();}
    void loadLocked(){
        if(file==juce::File())return;
        juce::StringArray lines;lines.addLines(file.loadFileAsString());
        for(const auto& line:lines){
            const auto print=line.upToFirstOccurrenceOf(" ",false,false).trim(),loud=line.fromFirstOccurrenceOf(" ",false,false).trim();
            if(print.isEmpty()||loud.isEmpty())continue;
            const float value=loud.getFloatValue();if(!std::isfinite(value)||value<-80||value>20)continue;
            heard[std::uint64_t(print.getHexValue64())]=value;
        }
    }
};
}
