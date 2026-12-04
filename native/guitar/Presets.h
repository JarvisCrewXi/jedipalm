#pragma once
#include "Processor.h"
#include "../ui/UserDataPaths.h"
#include <map>

// GUITAR's presets: the factory ones and the player's own (.jpguitar files).
// A preset is the sound and the playing: every control, the velocity zones and
// the latched articulation and overlap. It never moves the player's key setup
// (keyswitch mode and octave, the note map) or the tab's power switch.
namespace guitar::presets {
inline constexpr const char* tag="JEDIPALM_GUITAR_PRESET";
inline constexpr const char* extension=".jpguitar";
inline constexpr int version=1;
inline constexpr const char* sessionName="Current session";   // shown when the session names no preset

// The A4 reference (and its old fine tune) match the band and the room, so a
// preset leaves them where the player tuned them, like the key map.
inline bool playerSetup(const juce::String& id){return id=="bypass"||id=="keyswitchMode"||id=="keyswitchOctave"||id=="noteMap"||id=="a4"||id=="fineTune";}

struct Preset {
    juce::String name;
    std::map<juce::String,float> values;   // by parameter ID: a menu's item index, a knob's reading
    Zones zones;
    int articulation=keys::velocityMode,overlap=0;
};

// The factory list. A menu is set by its item's name, a knob by its reading;
// anything not named stays at its default, so a preset always sounds the same.
struct Set { const char* id; const char* value; };
struct Factory { const char* group; const char* name; int articulation; std::array<Set,12> set; };
inline constexpr std::array<const char*,4> groups{"Rhythm","Metal","Lead","Fingerstyle"};
inline constexpr std::array<Factory,20> factory{{
    {"","Init",keys::velocityMode,{}},
    // Rhythm: chords strummed in time with the host.
    {"Rhythm","Clean Strummer",keys::open,{{{"tuning","6-string E standard"},{"playstyle","Rhythm"},{"chord","Major"},{"pattern","Pop sixteenths"},{"overlap","Re-pick"},
        {"strum","24"},{"humanVelocity","25"},{"humanTiming","4"},{"ringOut","120"},{"pickAttack","45"},{"noise","35"},{"pickup","Both"}}}},
    {"Rhythm","Folk Campfire",keys::velocityMode,{{{"tuning","6-string E standard"},{"playstyle","Rhythm"},{"chord","Major"},{"pattern","Folk"},
        {"strum","30"},{"humanVelocity","30"},{"humanTiming","5"},{"ringOut","200"},{"pickAttack","40"},{"pickup","Neck"}}}},
    {"Rhythm","Funk Chucks",keys::open,{{{"tuning","6-string E standard"},{"playstyle","Rhythm"},{"chord","Minor"},{"pattern","Funk chucks"},
        {"strum","12"},{"ringOut","0"},{"humanVelocity","20"},{"humanTiming","3"},{"pickAttack","65"},{"pickup","Both"},{"pickupBlend","45"}}}},
    {"Rhythm","Offbeat Skank",keys::velocityMode,{{{"tuning","6-string E standard"},{"playstyle","Rhythm"},{"chord","Major"},{"pattern","Offbeat skank"},
        {"strum","10"},{"ringOut","0"},{"pickAttack","60"}}}},
    {"Rhythm","Rock Eighths",keys::open,{{{"tuning","6-string drop D"},{"playstyle","Rhythm"},{"chord","Power chord + octave"},{"pattern","Eighth downs"},
        {"strum","14"},{"doubleTrack","On"}}}},
    // Metal: palm-muted chugs, double-tracked.
    {"Metal","Djent 8",keys::velocityMode,{{{"tuning","8-string F# standard"},{"playstyle","Chug"},{"chord","Power chord"},{"pattern","Off"},
        {"strum","9"},{"tightness","3"},{"doubleTrack","On"},{"pickAttack","70"},{"humanTiming","1"}}}},
    {"Metal","Gallop Machine",keys::muteTight,{{{"tuning","7-string B standard"},{"playstyle","Chug"},{"chord","Power chord"},{"pattern","Gallop"},
        {"strum","10"},{"doubleTrack","On"},{"detune","5"}}}},
    {"Metal","Drop C Chugs",keys::velocityMode,{{{"tuning","6-string drop C"},{"playstyle","Chug"},{"chord","Power chord"},{"pattern","Chug and hit"},
        {"strum","12"},{"doubleTrack","On"}}}},
    {"Metal","Thrash Sixteenths",keys::muteTight,{{{"tuning","6-string E standard"},{"playstyle","Chug"},{"chord","Power chord"},{"pattern","Chug sixteenths"},
        {"strum","9"},{"doubleTrack","On"},{"panLeft","-40"},{"panRight","40"}}}},
    {"Metal","Djent Polymeter",keys::muteTight,{{{"tuning","8-string F# standard"},{"playstyle","Chug"},{"chord","Power chord"},{"pattern","Djent polymeter"},
        {"strum","8"},{"tightness","3"},{"doubleTrack","On"},{"pickAttack","72"}}}},
    {"Metal","Djent Chaos",keys::muteMedium,{{{"tuning","7-string drop A"},{"playstyle","Chug"},{"chord","Power chord"},{"pattern","Djent chaos"},
        {"strum","8"},{"doubleTrack","On"},{"detune","5"},{"pickAttack","68"}}}},
    // Lead: single notes, joined as the overlap says.
    {"Lead","Legato Lead",keys::open,{{{"tuning","7-string B standard"},{"playstyle","Lead"},{"chord","Single notes"},{"overlap","Legato"},
        {"scale","Natural minor"},{"scaleRoot","E"},{"vibratoRate","5.8"},{"bendTime","140"},{"slideTime","70"},{"pickAttack","55"},{"scoop","25"}}}},
    {"Lead","Blues Slide",keys::velocityMode,{{{"tuning","6-string E standard"},{"playstyle","Lead"},{"overlap","Slide"},{"slideTime","160"},
        {"scale","Blues"},{"scaleRoot","A"},{"vibratoRate","5.0"},{"bendRange","2"},{"scoop","35"},{"pickup","Neck"},{"tone","8"}}}},
    {"Lead","Fretless Glide",keys::open,{{{"tuning","6-string E standard"},{"playstyle","Lead"},{"overlap","Fretless"},{"slideTime","140"},
        {"vibratoRate","4.8"},{"humanVelocity","10"},{"pickup","Neck"},{"tone","7.5"}}}},
    {"Lead","Pinch Squealer",keys::pinch,{{{"tuning","7-string B standard"},{"playstyle","Lead"},{"overlap","Legato"},{"vibratoRate","6.5"},{"doubleTrack","Off"},{"scoop","20"}}}},
    {"Lead","Neoclassical",keys::open,{{{"tuning","6-string E standard"},{"playstyle","Lead"},{"overlap","Legato"},{"scale","Harmonic minor"},{"scaleRoot","A"},
        {"pickReset","100"},{"scoop","10"}}}},
    // Fingerstyle: chords picked string by string, left to ring.
    {"Fingerstyle","Ballad Arpeggio",keys::open,{{{"tuning","6-string E standard"},{"playstyle","Rhythm"},{"chord","Major"},{"pattern","Arpeggio"},
        {"strum","22"},{"ringOut","400"},{"humanVelocity","25"},{"humanTiming","6"},{"pickAttack","30"},{"noise","30"},{"pickup","Neck"},{"tone","8.5"}}}},
    {"Fingerstyle","Sixteenth Arpeggio",keys::open,{{{"tuning","6-string E standard"},{"playstyle","Rhythm"},{"chord","Minor"},{"pattern","Arpeggio sixteenths"},
        {"strum","18"},{"ringOut","300"},{"pickAttack","35"}}}},
    {"Fingerstyle","Harmonic Bells",keys::natural,{{{"tuning","6-string E standard"},{"playstyle","Lead"},{"chord","Single notes"},{"ringOut","500"},{"overlap","Re-pick"}}}},
}};
inline int factoryIndex(const juce::String& name){for(size_t i=0;i<factory.size();++i)if(name==factory[i].name)return int(i);return -1;}

// The controls a preset holds: every one but the player's setup.
inline juce::Array<juce::RangedAudioParameter*> controls(const juce::AudioProcessorValueTreeState& state){
    juce::Array<juce::RangedAudioParameter*> out;
    for(auto* p:state.processor.getParameters())if(auto* r=dynamic_cast<juce::RangedAudioParameter*>(p);r&&!playerSetup(r->paramID))out.add(r);
    return out;
}
inline Preset defaults(const juce::AudioProcessorValueTreeState& state){
    Preset p;p.name=factory[0].name;
    for(auto* r:controls(state))p.values[r->paramID]=r->convertFrom0to1(r->getDefaultValue());
    return p;
}
// A value as the factory list writes it: a menu item by name, a knob by number.
inline bool valueOf(const juce::RangedAudioParameter& r,const juce::String& text,float& out){
    if(auto* c=dynamic_cast<const juce::AudioParameterChoice*>(&r)){const int i=c->choices.indexOf(text);out=float(i);return i>=0;}
    if(!text.containsOnly("-0123456789."))return false;
    out=text.getFloatValue();const auto& range=r.getNormalisableRange();return out>=range.start&&out<=range.end;
}
inline juce::Result factoryPreset(const juce::AudioProcessorValueTreeState& state,int index,Preset& out){
    if(index<0||index>=int(factory.size()))return juce::Result::fail("No such preset");
    const auto& f=factory[size_t(index)];
    out=defaults(state);out.name=f.name;out.articulation=f.articulation;
    for(const auto& s:f.set){
        if(s.id==nullptr)break;
        auto* r=state.getParameter(s.id);float v=0;
        if(r==nullptr||playerSetup(s.id)||!valueOf(*r,s.value,v))return juce::Result::fail(juce::String(f.name)+": "+s.id+" cannot be "+s.value);
        out.values[s.id]=v;
    }
    out.overlap=juce::roundToInt(out.values["overlap"]);
    return juce::Result::ok();
}

// What the tab plays now: its controls, its zones, and the articulation and
// overlap keys lit on it.
inline Preset capture(const GuitarProcessor& g,const juce::String& name){
    Preset p;p.name=name;
    for(auto* r:controls(g.state))p.values[r->paramID]=g.state.getRawParameterValue(r->paramID)->load();
    p.zones=g.zones();
    p.articulation=std::clamp(g.engine.articulationKey.load(),0,keys::legato-1);
    p.overlap=std::clamp(g.engine.overlapMode.load(),0,3);p.values["overlap"]=float(p.overlap);
    return p;
}
// Every control set as a host move (so automation and the host's undo see it),
// then the zones, then the articulation and overlap keys pressed and let go.
// Message thread only.
inline void apply(GuitarProcessor& g,const Preset& p){
    for(const auto& [id,value]:p.values)if(auto* r=g.state.getParameter(id);r&&!playerSetup(id)){
        r->beginChangeGesture();r->setValueNotifyingHost(r->convertTo0to1(value));r->endChangeGesture();}
    g.setZones(p.zones);
    g.latch(p.articulation,p.overlap);
    g.setUserPresetName(p.name);
}

// The player's presets, in their own folder.
inline juce::File directory(const juce::File& testRoot={}){
    return testRoot!=juce::File{}?testRoot.getChildFile("Guitar/Presets"):jedipalm::userDataFolder("Guitar").getChildFile("Presets");
}
inline juce::String legalName(const juce::String& name){return juce::File::createLegalFileName(name.trim()).substring(0,100).trim();}
inline juce::File fileFor(const juce::String& name,const juce::File& testRoot={}){return directory(testRoot).getChildFile(legalName(name)+extension);}
inline juce::Array<juce::File> list(const juce::File& testRoot={}){
    auto files=directory(testRoot).findChildFiles(juce::File::findFiles,false,juce::String("*")+extension);
    struct Sort{int compareElements(const juce::File& a,const juce::File& b)const{return a.getFileName().compareNatural(b.getFileName());}} sort;
    files.sort(sort);return files;
}

inline std::unique_ptr<juce::XmlElement> toXml(const Preset& p){
    auto xml=std::make_unique<juce::XmlElement>(tag);
    xml->setAttribute("name",p.name);xml->setAttribute("version",version);
    juce::StringArray tops;for(int t:p.zones.top)tops.add(juce::String(t));
    xml->setAttribute("zones",tops.joinIntoString(","));
    xml->setAttribute("articulation",p.articulation);xml->setAttribute("overlap",p.overlap);
    for(const auto& [id,value]:p.values){auto* e=xml->createNewChildElement("PARAM");e->setAttribute("id",id);e->setAttribute("value",double(value));}
    return xml;
}
// A file the player chose: anything it does not name stays at its default,
// anything this version does not know is left out.
inline juce::Result fromXml(const juce::XmlElement& xml,const juce::AudioProcessorValueTreeState& state,Preset& out){
    if(!xml.hasTagName(tag))return juce::Result::fail("This is not a GUITAR preset.");
    auto p=defaults(state);p.name=xml.getStringAttribute("name").substring(0,100);
    for(auto* e:xml.getChildWithTagNameIterator("PARAM")){
        const auto id=e->getStringAttribute("id");const double v=e->getDoubleAttribute("value",std::nan(""));
        if(!std::isfinite(v))return juce::Result::fail("The preset has a broken value for "+id+".");
        if(auto* r=state.getParameter(id);r&&!playerSetup(id))p.values[id]=r->convertFrom0to1(r->convertTo0to1(float(v)));
    }
    juce::StringArray tops;tops.addTokens(xml.getStringAttribute("zones"),",",{});
    if(tops.size()==int(p.zones.top.size()))for(size_t i=0;i<p.zones.top.size();++i)p.zones.top[i]=tops[int(i)].getIntValue();
    p.zones.tidy();
    p.articulation=std::clamp(xml.getIntAttribute("articulation",keys::velocityMode),0,keys::legato-1);
    p.overlap=std::clamp(xml.getIntAttribute("overlap",juce::roundToInt(p.values["overlap"])),0,3);p.values["overlap"]=float(p.overlap);
    out=std::move(p);return juce::Result::ok();
}
// Written beside the old file, then swapped in, so a full disk never leaves half a preset.
inline juce::Result save(const Preset& p,const juce::File& file){
    if(auto dir=file.getParentDirectory().createDirectory();dir.failed())return juce::Result::fail("Cannot open the preset folder: "+dir.getErrorMessage());
    juce::TemporaryFile temp(file);
    if(!toXml(p)->writeTo(temp.getFile())||!temp.overwriteTargetFileWithTemporary())return juce::Result::fail("Could not save "+file.getFileName()+".");
    return juce::Result::ok();
}
inline juce::Result load(const juce::File& file,const juce::AudioProcessorValueTreeState& state,Preset& out){
    if(!file.existsAsFile()||file.getSize()>1024*1024)return juce::Result::fail("Could not read "+file.getFileName()+".");
    const auto xml=juce::XmlDocument::parse(file);
    if(!xml)return juce::Result::fail(file.getFileName()+" is not a GUITAR preset.");
    // The menu lists a preset by its file's name, so that is the name it shows once loaded.
    auto result=fromXml(*xml,state,out);
    if(result.wasOk())out.name=file.getFileNameWithoutExtension();
    return result;
}
}
