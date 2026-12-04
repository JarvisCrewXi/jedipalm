#pragma once
#include <cmath>
#include <map>
#include <mutex>
#include "FactoryPresets.h"
#include "../UserPresets.h"
#include "../ui/UserDataPaths.h"
namespace chain_presets {
inline juce::File directory(const juce::File& testRoot={}) {
 return testRoot!=juce::File{}?testRoot.getChildFile("Complete Chain"):juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("JediPalm/Complete Chain");
}
inline int category(const juce::MemoryBlock& data){
 auto root=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));if(!root||!root->hasTagName("JEDIPALM_CHAIN"))return -1;
 for(auto* stage=root->getFirstChildElement();stage;stage=stage->getNextElement())if(stage->getIntAttribute("id",-1)==1){
  juce::MemoryBlock b;if(!b.fromBase64Encoding(stage->getAllSubText()))return -1;
  auto xml=juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));if(!xml||!xml->hasTagName("MONOLITH"))return -1;
  auto tree=juce::ValueTree::fromXml(*xml);int choice=int(tree.getChildWithProperty("id","ampChannel").getProperty("value",0));
  if(int(tree.getProperty("schema",0))<8&&choice==1)choice=3;
  for(int i=0;i<4;++i)if(choice==channelChoices[size_t(i)])return i;
 }return -1;
}
// A saved chain's channel, read once for each version of its file. Every
// footswitch press looks the library up by name, and a chain carrying IRs is
// megabytes to read and parse: reading them all again put that between the
// stomp and the sound. A file saved since is read again (its size or time moved).
inline int categoryOf(const juce::File& file){
 struct Seen{juce::int64 size;juce::Time modified;int group;};
 static std::mutex lock;static std::map<juce::String,Seen> seen;
 const auto size=file.getSize();const auto modified=file.getLastModificationTime();const auto path=file.getFullPathName();
 {std::lock_guard<std::mutex> guard(lock);if(auto it=seen.find(path);it!=seen.end()&&it->second.size==size&&it->second.modified==modified)return it->second.group;}
 juce::MemoryBlock data;const int group=size<=0||size>48*1024*1024||!file.loadFileAsData(data)?-1:category(data);
 std::lock_guard<std::mutex> guard(lock);seen[path]={size,modified,group};return group;
}
inline juce::Array<juce::File> list(const juce::File& testRoot={}){auto files=directory(testRoot).findChildFiles(juce::File::findFiles,true,"*.jpchain");struct Sort{int compareElements(const juce::File& a,const juce::File& b)const{return a.getFileName().compareNatural(b.getFileName());}} sort;files.sort(sort);return files;}
// The menu shows a chain by name alone, so one name is one chain however many
// channel folders it is filed under. Saving files by channel, and the chooser
// only warning about the folder it was pointed at, is what let the same name
// exist twice once the channel changed.
inline juce::Array<juce::File> matching(const juce::String& name,const juce::File& testRoot={}){
 juce::Array<juce::File> hits;
 for(const auto& f:list(testRoot))if(f.getFileNameWithoutExtension().equalsIgnoreCase(name))hits.add(f);
 return hits;
}
inline juce::File catalogFile(const juce::File& source,const juce::MemoryBlock& data,const juce::File& testRoot={}){
 const int group=category(data);if(group<0)return {};
 auto dir=directory(testRoot).getChildFile(categories[size_t(group)]);if(source.isAChildOf(directory(testRoot)))return source;
 // Collisions are resolved by asking before the save, not by quietly inventing
 // a "name (2)" the player never chose.
 return dir.getChildFile(source.getFileName());
}
// A factory chain is shipped exactly as it was saved and played, so the only
// edit it needs is its shipped name in place of the name it was saved under.
inline bool renamed(juce::MemoryBlock& chain,const juce::String& name){
 auto root=juce::AudioProcessor::getXmlFromBinary(chain.getData(),int(chain.getSize()));
 if(!root||!root->hasTagName("JEDIPALM_CHAIN"))return false;
 root->setAttribute("name",name);
 for(auto* e=root->getFirstChildElement();e;e=e->getNextElement()){
  juce::MemoryBlock state;if(!e->hasTagName("STAGE")||!state.fromBase64Encoding(e->getAllSubText()))return false;
  auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));if(!xml)return false;
  xml->setAttribute("userPresetName",name);if(e->getIntAttribute("id",-1)==1)xml->setAttribute("factoryPreset","");
  juce::AudioProcessor::copyXmlToBinary(*xml,state);
  e->deleteAllChildElements();e->addTextElement(state.toBase64Encoding());
 }
 juce::AudioProcessor::copyXmlToBinary(*root,chain);return true;
}
struct Entry { juce::File file;juce::MemoryBlock data; };
inline std::array<juce::File,5> folders(const juce::File& testRoot={}) {
 if(testRoot!=juce::File{})return {testRoot.getChildFile("Lifeblood/Presets"),testRoot.getChildFile("Monolith/User Presets"),testRoot.getChildFile("Aftermath/Presets"),testRoot.getChildFile("Revenant/Presets"),testRoot.getChildFile("Spectre/Presets")};
 return {jedipalm::userDataFolder("Lifeblood").getChildFile("Presets"),monolith::UserPresets::defaultDirectory(),jedipalm::userDataFolder("Aftermath").getChildFile("Presets"),jedipalm::userDataFolder("Revenant").getChildFile("Presets"),jedipalm::userDataFolder("Spectre").getChildFile("Presets")};
}
// Stage every file before replacing any existing preset. Retain recovery copies
// if a disk error prevents rollback; never silently leave a partially saved chain.
inline juce::Result write(const std::vector<Entry>& entries) {
 std::vector<std::unique_ptr<juce::TemporaryFile>> staged;
 std::vector<juce::File> backups;std::vector<bool> existed;
 for(const auto& e:entries){
  if(e.file.getParentDirectory().createDirectory().failed())return juce::Result::fail("Cannot open preset folder: "+e.file.getParentDirectory().getFullPathName());
  auto temp=std::make_unique<juce::TemporaryFile>(e.file);
  if(!temp->getFile().replaceWithData(e.data.getData(),e.data.getSize()))return juce::Result::fail("Cannot stage preset: "+e.file.getFileName());
  staged.push_back(std::move(temp));
 }
 for(const auto& e:entries){
  bool old=e.file.existsAsFile();auto backup=e.file.getSiblingFile(e.file.getFileName()+".chain-backup-"+juce::Uuid().toString());
  if(old&&!e.file.copyFileTo(backup)){backup.deleteFile();for(const auto& b:backups)b.deleteFile();return juce::Result::fail("Cannot protect existing preset: "+e.file.getFileName());}
  existed.push_back(old);backups.push_back(backup);
 }
 for(size_t i=0;i<entries.size();++i)if(!staged[i]->overwriteTargetFileWithTemporary()){
  juce::String recovery;
  for(size_t j=0;j<=i;++j){bool ok=existed[j]?backups[j].copyFileTo(entries[j].file):entries[j].file.deleteFile();if(!ok&&existed[j])recovery+="\n"+backups[j].getFullPathName();}
  for(size_t j=0;j<backups.size();++j)if(!recovery.contains(backups[j].getFullPathName()))backups[j].deleteFile();
  return juce::Result::fail("Chain was not saved. Could not write "+entries[i].file.getFileName()+(recovery.isEmpty()?juce::String():". Recovery copies:"+recovery));
 }
 for(const auto& b:backups)b.deleteFile();return juce::Result::ok();
}
inline juce::Result named(juce::MemoryBlock& chain,juce::String name,std::vector<Entry>& files,const juce::File& testRoot={}){
 auto root=juce::AudioProcessor::getXmlFromBinary(chain.getData(),int(chain.getSize()));
 // Schema 1: three plugins; 2: Revenant added; 3: Spectre added; 4: GUITAR added.
 const int schema=root?root->getIntAttribute("schema"):0;
 if(!root||!root->hasTagName("JEDIPALM_CHAIN")||schema<1||schema>4)return juce::Result::fail("Choose a Complete Chain preset.");
 const int count=schema==4?6:schema+2;
 name=juce::File::createLegalFileName(name).substring(0,100).trim();if(name.isEmpty())return juce::Result::fail("Choose a preset name.");
 root->setAttribute("name",name);const auto dirs=folders(testRoot);const std::array<const char*,6> tags{"LIFEBLOOD","MONOLITH","AFTERMATH","REVENANT","SPECTRE","GUITAR"},ext{"lifeblood","monolith","aftermath","revenant","jpspc",""};std::array<bool,6> seen{};
 for(auto* e=root->getFirstChildElement();e;e=e->getNextElement()){
  int id=e->getIntAttribute("id",-1);if(!e->hasTagName("STAGE")||id<0||id>=count||seen[size_t(id)])return juce::Result::fail("Invalid chain stages.");seen[size_t(id)]=true;
  juce::MemoryBlock state;if(!state.fromBase64Encoding(e->getAllSubText())||state.getSize()>size_t(id==1?24:1)*1024*1024)return juce::Result::fail("Invalid plugin preset size.");
  auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));if(!xml||!xml->hasTagName(tags[size_t(id)]))return juce::Result::fail("Invalid plugin preset.");
  for(auto* c=xml->getFirstChildElement();c;c=c->getNextElement())if(c->hasTagName("PARAM")&&(!c->hasAttribute("value")||!std::isfinite(c->getDoubleAttribute("value"))))return juce::Result::fail("Invalid parameter in chain.");
  xml->setAttribute("userPresetName",name);if(id==1)xml->setAttribute("factoryPreset","");
  juce::AudioProcessor::copyXmlToBinary(*xml,state);
  if(id==1){auto valid=monolith::UserPresets::validate(state);if(valid.failed())return valid;}
  // Each plugin's settings are also filed as that plugin's own preset;
  // GUITAR is no plugin of its own, so it lives only in the chain.
  if(id<int(dirs.size()))files.push_back({dirs[size_t(id)].getChildFile(name+"."+ext[size_t(id)]),state});
  e->deleteAllChildElements();e->addTextElement(state.toBase64Encoding());
 }
 if(!std::all_of(seen.begin(),seen.begin()+count,[](bool v){return v;}))return juce::Result::fail("Chain must contain all its plugins.");
 juce::AudioProcessor::copyXmlToBinary(*root,chain);return juce::Result::ok();
}
}
