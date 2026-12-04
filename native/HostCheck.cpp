#include "Processor.h"
#include "Editor.h"
#include "TestIR.h"
#include "AmpArtwork.h"
#include "UserPresets.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <iostream>
#include <stdexcept>
void check(bool b,const char* message) {if(!b)throw std::runtime_error(message);}
int main(int argc,char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    try {
        // Factory tones are complete saved user sessions, not partial knob macros.
        {
            MonolithProcessor fresh;
            check(fresh.currentFactoryPreset()==0,"Main factory preset not selected at startup");
            check(std::abs(fresh.state.getRawParameterValue("drive")->load()-8.02f)<.001f,"Startup tone is not ChisTone2");
            check(fresh.state.getRawParameterValue("voice")->load()==1 && fresh.state.getRawParameterValue("cabB")->load()==0,"Startup voicing/cabinet mismatch");
            check(std::abs(fresh.state.getRawParameterValue("boost")->load()-7.f)<.001f && std::abs(fresh.state.getRawParameterValue("reverb")->load()-3.49f)<.001f,"Startup effects mismatch");
            check(monolith::factoryPresets().size()==10,"Factory collection must contain ten tones");
            for(int index=int(monolith::factoryPresets().size())-1;index>=0;--index) {
                const auto& preset=monolith::factoryPresets()[static_cast<size_t>(index)];
                MonolithProcessor imported;imported.setStateInformation(preset.data,preset.size);
                fresh.state.getParameter("input")->setValueNotifyingHost(1);fresh.state.getParameter("output")->setValueNotifyingHost(0);
                fresh.applyFactoryPreset(index);
                check(fresh.currentPresetName()==preset.name,"Factory selection retained its personal preset name");
                check(fresh.state.getRawParameterValue("ampChannel")->load()==(index<5?0.f:3.f),"Factory preset loaded the wrong amplifier channel");
                if(index<5)check(std::abs(fresh.state.getRawParameterValue("input")->load()-2.f)<.001f && fresh.state.getRawParameterValue("blend")->load()==50.f && fresh.state.getRawParameterValue("cabOffB")->load()==1.f,"Factory Trim/Blend/No IR defaults mismatch");
                for(auto* parameter:fresh.getParameters()) {
                    auto* identified=dynamic_cast<juce::AudioProcessorParameterWithID*>(parameter);check(identified!=nullptr,"Unnamed parameter");
                    check(std::abs(parameter->getValue()-imported.state.getParameter(identified->paramID)->getValue())<1.e-6f,"Factory preset differs from bundled preset state");
                }
                juce::MemoryBlock saved;fresh.getStateInformation(saved);MonolithProcessor recalled;recalled.setStateInformation(saved.getData(),int(saved.getSize()));
                check(recalled.currentFactoryPreset()==index,"Factory name lost on session recall");
                check(recalled.currentPresetName()==preset.name,"Recalled factory preset displayed its original personal name");
                // Compare fresh renders; switching a live preset intentionally carries
                // existing reverb tails and crossfades for a short transition.
                MonolithProcessor bundled;bundled.applyFactoryPreset(index);
                for(auto* processor:{&bundled,&imported})processor->prepareToPlay(48000,64);
                for(int block=0;block<100;++block){juce::AudioBuffer<float> a(2,64),b(2,64);juce::MidiBuffer midi;for(int c=0;c<2;++c)for(int i=0;i<64;++i)a.setSample(c,i,.1f*std::sin(float((block*64+i)*.021)));b.makeCopyOf(a);bundled.processBlock(a,midi);imported.processBlock(b,midi);for(int c=0;c<2;++c)for(int i=0;i<64;++i)check(std::abs(a.getSample(c,i)-b.getSample(c,i))<1.e-6f,"Factory preset audio differs from bundled import");}
            }
            fresh.prepareToPlay(48000,64);fresh.applyFactoryPreset(3);check(fresh.state.getRawParameterValue("transpose")->load()==-2 && fresh.state.getRawParameterValue("pitchOn")->load()==1 && fresh.getLatencySamples()==6,"Drop C preset did not restore tuning at low latency");
            fresh.applyFactoryPreset(1);check(fresh.state.getRawParameterValue("boost")->load()==0 && fresh.state.getRawParameterValue("reverb")->load()==0 && fresh.state.getRawParameterValue("pitchOn")->load()==0 && fresh.getLatencySamples()==6,"Old ChisTone1 inherited effects or tuning");
            juce::TemporaryFile cabinet(".wav");auto bytes=testIRBytes();cabinet.getFile().replaceWithData(bytes.getData(),bytes.getSize());check(fresh.loadIR(0,cabinet.getFile()).wasOk(),"Factory test IR failed");fresh.applyFactoryPreset(0);check(fresh.irName(0).isEmpty() && fresh.state.getRawParameterValue("cabA")->load()==0,"Factory preset retained another tone's IR");
            for(auto* parameter:fresh.getParameters())check(std::abs(parameter->getValue()-parameter->getDefaultValue())<1.e-5f,"Host default differs from main preset");
        }
        // User preset library survives restarts and removal of the source file.
        {
            juce::TemporaryFile temporary(".preset-tests");auto root=temporary.getFile();
            check(root.createDirectory().wasOk(),"Cannot create preset test directory");
            struct Cleanup {juce::File root;~Cleanup(){root.deleteRecursively();}} cleanup{root};
            monolith::UserPresets library(root.getChildFile("library"));
            auto source=root.getChildFile("outside/My heavy tone.monolith");
            MonolithProcessor tone;tone.prepareToPlay(48000,64);
            auto ir=root.getChildFile("test.wav");auto wav=testIRBytes();ir.replaceWithData(wav.getData(),wav.getSize());
            check(tone.loadIR(0,ir).wasOk(),"Cannot attach user preset IR");
            tone.state.getParameter("drive")->setValueNotifyingHost(.72f);
            tone.state.getParameter("input")->setValueNotifyingHost(.5f);tone.state.getParameter("blend")->setValueNotifyingHost(.23f);tone.state.getParameter("cabOffB")->setValueNotifyingHost(0);
            juce::MemoryBlock saved;tone.getStateInformation(saved);
            {const auto written=monolith::UserPresets::write(source,saved);if(written.failed())std::cerr<<written.getErrorMessage()<<" ("<<source.getFullPathName()<<")\n";check(written.wasOk(),"User preset export failed");}
            juce::File stored;
            check(library.remember(source,saved,stored).wasOk(),"Import did not create library copy");
            check(library.list().size()==1 && stored!=source,"Imported preset missing from library");
            juce::File repeated;
            check(library.remember(source,saved,repeated).wasOk() && repeated==stored && library.list().size()==1,"Reimport duplicated the same tone");
            tone.state.getParameter("drive")->setValueNotifyingHost(.31f);
            juce::MemoryBlock different;tone.getStateInformation(different);juce::File collision;
            check(library.remember(source,different,collision).wasOk() && collision!=stored && library.list().size()==2,"Same-name import overwrote a different tone");
            source.deleteFile();ir.deleteFile();
            monolith::UserPresets reopened(library.directory());juce::MemoryBlock recalledData;
            check(reopened.list().size()==2 && monolith::UserPresets::read(stored,recalledData).wasOk(),"Presets lost after reopening or source deletion");
            MonolithProcessor recalled;recalled.setStateInformation(recalledData.getData(),int(recalledData.getSize()));
            recalled.setUserPresetName(stored.getFileNameWithoutExtension());
            check(recalled.irName(0).isNotEmpty(),"Imported preset lost its embedded IR");
            check(std::abs(recalled.state.getRawParameterValue("input")->load())<.001f && std::abs(recalled.state.getRawParameterValue("blend")->load()-23.f)<.001f && recalled.state.getRawParameterValue("cabOffB")->load()==0,"Factory revision overwrote saved user Trim/Blend/IR settings");
            check(std::abs(recalled.state.getParameter("drive")->getValue()-.72f)<.001f,"Imported preset lost its tone");
            check(recalled.currentFactoryPreset()==-1 && recalled.currentPresetName()=="My heavy tone","Factory name overwrote imported user name");
            juce::MemoryBlock session;recalled.getStateInformation(session);
            MonolithProcessor sessionRestore;sessionRestore.setStateInformation(session.getData(),int(session.getSize()));
            check(sessionRestore.currentPresetName()=="My heavy tone" && sessionRestore.currentFactoryPreset()==-1,"User name lost on project recall");
            {
                std::unique_ptr<juce::AudioProcessorEditor> editor(sessionRestore.createEditor());
                juce::Timer::callPendingTimersSynchronously();
                const auto find=[](auto&& self,juce::Component& c)->juce::TextButton* {
                    if(c.getName()=="Tone preset")return dynamic_cast<juce::TextButton*>(&c);
                    for(auto* child:c.getChildren())if(auto* found=self(self,*child))return found;
                    return nullptr;
                };
                auto* button=find(find,*editor);
                check(button && button->getButtonText()=="My heavy tone","Reopened editor showed the wrong preset name");
            }
            sessionRestore.applyFactoryPreset(1);
            check(sessionRestore.currentPresetName()==monolith::factoryPresets()[1].name,"Factory selection retained a user name");
            juce::MemoryBlock invalid("not a preset",12);juce::File rejected;
            check(library.remember(source,invalid,rejected).failed() && library.list().size()==2,"Invalid file entered user library");
            auto xml=juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize()));
            auto tree=juce::ValueTree::fromXml(*xml);tree.getChildWithName("IR").setProperty("data","bad IR",nullptr);
            juce::MemoryBlock broken;juce::AudioProcessor::copyXmlToBinary(*tree.createXml(),broken);
            check(library.remember(source,broken,rejected).failed() && library.list().size()==2,"Invalid IR entered user library");
            juce::MemoryBlock after;stored.loadFileAsData(after);check(after==saved,"Rejected or duplicate import changed the original file");
            check(monolith::UserPresets::write(stored,different).wasOk(),"Explicit save could not update a preset");
            check(monolith::UserPresets::read(stored,after).wasOk(),"Cannot reread saved preset into an existing buffer");check(after==different && library.list().size()==2,"Explicit save created a duplicate or lost data");
        }
        MonolithProcessor p;
        for(const auto channels:{std::pair{1,1},std::pair{1,2},std::pair{2,2}}) {
            auto layout=p.getBusesLayout();layout.inputBuses.set(0,juce::AudioChannelSet::canonicalChannelSet(channels.first));layout.outputBuses.set(0,juce::AudioChannelSet::canonicalChannelSet(channels.second));
            check(p.setBusesLayout(layout),"supported layout rejected");p.prepareToPlay(48000,64);
            juce::AudioBuffer<float> audio(channels.second,64);audio.clear();audio.setSample(0,0,0.1f);juce::MidiBuffer midi;
            p.processBlock(audio,midi);check(std::isfinite(audio.getMagnitude(0,64)),"invalid output");p.releaseResources();
        }
        auto* drive=p.state.getParameter("drive");drive->setValueNotifyingHost(drive->convertTo0to1(8.25f));
        auto* cab=p.state.getParameter("cabB");cab->setValueNotifyingHost(cab->convertTo0to1(2));
        juce::MemoryBlock state;p.getStateInformation(state);
        MonolithProcessor restored;restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
        check(std::abs(restored.state.getRawParameterValue("drive")->load()-8.25f)<0.01f,"drive state lost");
        check(restored.state.getRawParameterValue("cabB")->load()==2,"cab state lost");
        // New factory cabinets are appended: Custom IR stays choice 3 and saved
        // choices keep their meaning; Granite and Cedar recall as 4 and 5.
        {auto* choice=dynamic_cast<juce::AudioParameterChoice*>(p.state.getParameter("cabA"));
         check(choice&&choice->choices==juce::StringArray{"Obelisk / synthetic","Basalt / synthetic","Hollow / synthetic","Custom IR","Granite / 4x12 closed","Cedar / 2x12 open"},"cabinet choices reordered or renamed");
         check(p.state.getParameter("cabB")->getParameterIndex()==choice->getParameterIndex()+1,"cabinet parameters reordered automation");
         MonolithProcessor fresh;fresh.state.getParameter("cabA")->setValueNotifyingHost(choice->convertTo0to1(4));fresh.state.getParameter("cabB")->setValueNotifyingHost(choice->convertTo0to1(5));
         juce::MemoryBlock saved;fresh.getStateInformation(saved);MonolithProcessor recalled;recalled.setStateInformation(saved.getData(),int(saved.getSize()));
         check(recalled.state.getRawParameterValue("cabA")->load()==4&&recalled.state.getRawParameterValue("cabB")->load()==5,"Granite/Cedar state lost");
         // Old sessions stored raw choice values; 3 is still Custom IR.
         auto old=juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize())));
         old.getChildWithProperty("id","cabA").setProperty("value",3,nullptr);old.getChildWithProperty("id","cabB").setProperty("value",2,nullptr);
         juce::MemoryBlock oldBytes;juce::AudioProcessor::copyXmlToBinary(*old.createXml(),oldBytes);recalled.setStateInformation(oldBytes.getData(),int(oldBytes.getSize()));
         check(recalled.state.getRawParameterValue("cabA")->load()==3&&recalled.state.getRawParameterValue("cabB")->load()==2,"saved cabinet choice changed meaning");
         check(dynamic_cast<juce::AudioParameterChoice*>(recalled.state.getParameter("cabA"))->getCurrentChoiceName()=="Custom IR","choice 3 is no longer Custom IR");
         recalled.prepareToPlay(48000,64);juce::AudioBuffer<float> audio(2,64);juce::MidiBuffer midi;
         for(int cab:{4,5})for(int block=0;block<40;++block){recalled.state.getParameter("cabA")->setValueNotifyingHost(choice->convertTo0to1(float(cab)));audio.clear();audio.setSample(0,0,.1f);recalled.processBlock(audio,midi);check(std::isfinite(audio.getMagnitude(0,64)),"new cabinet output invalid");}}
        restored.prepareToPlay(48000,64);check(restored.getLatencySamples()>0,"oversampling latency not reported");
        // Old projects reset absent new controls to neutral instead of retaining a
        // previously loaded boosted or pitch-shifted state on the same instance.
        auto legacy=juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize())));
        for(const char* id:{"boost","bite","width","airCut","reverb","reverbType","transpose","pitchOn","cabOffA","cabOffB"}){auto child=legacy.getChildWithProperty("id",id);if(child.isValid())legacy.removeChild(child,nullptr);}
        juce::MemoryBlock oldState;juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(),oldState);
        restored.state.getParameter("boost")->setValueNotifyingHost(1);
        restored.state.getParameter("transpose")->setValueNotifyingHost(1);restored.state.getParameter("pitchOn")->setValueNotifyingHost(1);
        restored.state.getParameter("reverb")->setValueNotifyingHost(1);restored.state.getParameter("reverbType")->setValueNotifyingHost(1);
        restored.setStateInformation(oldState.getData(),int(oldState.getSize()));
        check(restored.state.getRawParameterValue("boost")->load()==0,"legacy state retained new effect settings");
        check(restored.state.getRawParameterValue("airCut")->load()==16000,"legacy Air Cut is not neutral");
        check(restored.state.getRawParameterValue("reverb")->load()==0 && restored.state.getRawParameterValue("reverbType")->load()==0,"legacy reverb not neutral");
        check(restored.state.getRawParameterValue("transpose")->load()==0 && restored.state.getRawParameterValue("pitchOn")->load()==0,"Legacy session retained transpose");
        check(restored.state.getRawParameterValue("cabOffA")->load()==0 && restored.state.getRawParameterValue("cabOffB")->load()==0,"Legacy session inherited factory No IR default");
        restored.setStateInformation(state.getData(),int(state.getSize()));

        // Session portability: state must render identically after the source disappears.
        juce::TemporaryFile irFile(".wav");const auto ir=testIRBytes();
        check(irFile.getFile().replaceWithData(ir.getData(),ir.getSize()),"cannot create IR fixture");
        check(p.loadIR(0,irFile.getFile()).wasOk(),"IR import failed");
        check(p.state.getRawParameterValue("cabA")->load()==3,"import did not select Custom IR");
        p.getStateInformation(state);irFile.getFile().deleteFile();
        restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
        check(restored.irName(0).isNotEmpty(),"embedded IR name lost");
        check(restored.irWaveform(0)==p.irWaveform(0),"Restored IR waveform does not match source");
        for(auto* instance:{&p,&restored})instance->prepareToPlay(48000,64);
        for(int block=0;block<120;++block) {
            juce::AudioBuffer<float> first(2,64),second(2,64);juce::MidiBuffer midi;
            for(int c=0;c<2;++c)for(int i=0;i<64;++i)first.setSample(c,i,0.1f*std::sin((block*64+i)*0.04f));
            second.makeCopyOf(first);p.processBlock(first,midi);restored.processBlock(second,midi);
            for(int c=0;c<2;++c)for(int i=0;i<64;++i)check(std::abs(first.getSample(c,i)-second.getSample(c,i))<1e-6,"embedded IR audio state mismatch");
        }
        const auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),static_cast<int>(state.getSize()));
        auto bad=juce::ValueTree::fromXml(*xml);bad.getChildWithName("IR").setProperty("data","invalid-base64",nullptr);
        juce::MemoryBlock corrupt;juce::AudioProcessor::copyXmlToBinary(*bad.createXml(),corrupt);
        auto oldName=restored.irName(0);restored.setStateInformation(corrupt.getData(),static_cast<int>(corrupt.getSize()));
        check(restored.assetError().isNotEmpty() && restored.irName(0)==oldName,"invalid state replaced the existing IR");
        restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
        // The new editor must preserve a dialled-in tone and attach real controls.
        {
            std::unique_ptr<juce::AudioProcessorEditor> editor(restored.createEditor());
            const auto find=[&](auto&& self,juce::Component& component,const juce::String& name)->juce::Component* {
                if(component.getName()==name)return &component;
                for(auto* child:component.getChildren())if(auto* found=self(self,*child,name))return found;
                return nullptr;
            };
            // No IR is an independent off flag: old four-choice automation stays stable.
            const float oldCabA=restored.state.getRawParameterValue("cabA")->load(),oldCabB=restored.state.getRawParameterValue("cabB")->load();
            const auto storedIR=restored.irWaveform(0);
            for(int slot=0;slot<2;++slot){auto* menu=dynamic_cast<juce::ComboBox*>(find(find,*editor,slot==0?"Cabinet A":"Cabinet B"));check(menu&&menu->getNumItems()==7&&menu->getItemText(6)=="No IR","No IR missing from cabinet menu");menu->setSelectedItemIndex(6,juce::sendNotificationSync);check(restored.state.getRawParameterValue(slot==0?"cabOffA":"cabOffB")->load()==1,"No IR menu not wired");}
            check(restored.state.getRawParameterValue("cabA")->load()==oldCabA&&restored.state.getRawParameterValue("cabB")->load()==oldCabB,"No IR overwrote cabinet selection");
            check(restored.irWaveform(0)==storedIR,"No IR discarded custom IR");
            auto* blendKnob=dynamic_cast<juce::Slider*>(find(find,*editor,"Blend"));check(blendKnob&&blendKnob->isEnabled(),"No IR disabled Blend");
            juce::MemoryBlock noIRState;restored.getStateInformation(noIRState);MonolithProcessor noIRRecall;noIRRecall.setStateInformation(noIRState.getData(),int(noIRState.getSize()));
            check(noIRRecall.state.getRawParameterValue("cabOffA")->load()==1&&noIRRecall.state.getRawParameterValue("cabOffB")->load()==1,"No IR state lost");
            check(noIRRecall.irWaveform(0)==storedIR,"Disabled custom IR lost in saved state");
            noIRRecall.applyFactoryPreset(0);check(noIRRecall.state.getRawParameterValue("cabOffA")->load()==0&&noIRRecall.state.getRawParameterValue("cabOffB")->load()==1,"Factory preset did not restore its cabinet routing");
            for(int slot=0;slot<2;++slot){auto* menu=dynamic_cast<juce::ComboBox*>(find(find,*editor,slot==0?"Cabinet A":"Cabinet B"));menu->setSelectedId(int(slot==0?oldCabA:oldCabB)+1,juce::sendNotificationSync);check(restored.state.getRawParameterValue(slot==0?"cabOffA":"cabOffB")->load()==0,"Cabinet menu did not reenable slot");}
            // The menus list the factory cabinets together, then Custom IR and
            // No IR; both directions map to the appended choice values.
            {auto* menu=dynamic_cast<juce::ComboBox*>(find(find,*editor,"Cabinet A"));auto* monolithEditor=dynamic_cast<MonolithEditor*>(editor.get());check(monolithEditor!=nullptr,"Monolith editor missing");
             const char* const order[]={"Obelisk / synthetic","Basalt / synthetic","Hollow / synthetic","Granite / 4x12 closed","Cedar / 2x12 open","Custom IR","No IR"};const float value[]={0,1,2,4,5,3};
             const auto label=[&](const juce::String& text){bool found=false;const auto look=[&](auto&& self,juce::Component& c)->void{if(auto* l=dynamic_cast<juce::Label*>(&c))found=found||l->getText()==text;for(auto* child:c.getChildren())self(self,*child);};look(look,*editor);return found;};
             for(int item=0;item<7;++item)check(menu->getItemText(item)==order[item],"cabinet menu order changed");
             for(int item=0;item<6;++item){menu->setSelectedItemIndex(item,juce::sendNotificationSync);check(restored.state.getRawParameterValue("cabA")->load()==value[item]&&restored.state.getRawParameterValue("cabOffA")->load()==0,"cabinet menu sets the wrong choice");}
             for(int item=0;item<6;++item){auto* cab=restored.state.getParameter("cabA");cab->setValueNotifyingHost(cab->convertTo0to1(value[item]));menu->setSelectedItemIndex(0,juce::dontSendNotification);monolithEditor->advanceVisualsForTesting();check(menu->getSelectedItemIndex()==item,"cabinet menu shows the wrong choice");}
             for(int cab:{4,5}){restored.state.getParameter("cabA")->setValueNotifyingHost(restored.state.getParameter("cabA")->convertTo0to1(float(cab)));monolithEditor->advanceVisualsForTesting();check(label(cab==4?"IR WAVEFORM / 4X12 CLOSED":"IR WAVEFORM / 2X12 OPEN"),"new cabinet preview label missing");}
             restored.state.getParameter("cabOffA")->setValueNotifyingHost(1);monolithEditor->advanceVisualsForTesting();check(menu->getSelectedItemIndex()==6,"cabinet menu does not show No IR");
             restored.state.getParameter("cabOffA")->setValueNotifyingHost(0);menu->setSelectedId(int(oldCabA)+1,juce::sendNotificationSync);check(restored.state.getRawParameterValue("cabA")->load()==oldCabA,"cabinet menu did not restore the selection");}
            auto* driveKnob=dynamic_cast<juce::Slider*>(find(find,*editor,"Drive"));
            check(driveKnob!=nullptr,"Drive control is inaccessible");
            check(std::abs(driveKnob->getValue()-8.25)<0.01,"opening editor changed session tone");
            driveKnob->setValue(4.2,juce::sendNotificationSync);
            check(std::abs(restored.state.getRawParameterValue("drive")->load()-4.2f)<.01f,"native knob did not update processor");
            const auto button=[&](const juce::String& name){auto* b=dynamic_cast<juce::TextButton*>(find(find,*editor,name));check(b!=nullptr,"editor button missing");b->onClick();};
            button("B");check(std::abs(restored.state.getRawParameterValue("drive")->load()-8.25f)<.01f,"B comparison did not restore tone");
            button("A");check(std::abs(restored.state.getRawParameterValue("drive")->load()-4.2f)<.01f,"A comparison did not restore edited tone");
            const auto oldVoice=restored.state.getRawParameterValue("voice")->load();
            button("Amp channel 3");check(restored.state.getRawParameterValue("ampChannel")->load()==3,"CH3 button not connected");
            check(restored.state.getRawParameterValue("voice")->load()==oldVoice,"Channel selection changed legacy voicing");
            auto* readiness=dynamic_cast<juce::Label*>(find(find,*editor,"Channel readiness"));
            check(readiness && readiness->getText().contains("CAPTURED HIGH GAIN"),"Missing CH3 capture-ready status");
            juce::MemoryBlock channelState;restored.getStateInformation(channelState);
            MonolithProcessor channelRecall;channelRecall.setStateInformation(channelState.getData(),int(channelState.getSize()));
            check(channelRecall.state.getRawParameterValue("ampChannel")->load()==3,"CH3 state lost");
            // A fresh instance must reproduce saved CH3 audio without any external model file.
            MonolithProcessor channelReference;channelReference.setStateInformation(channelState.getData(),int(channelState.getSize()));
            channelReference.prepareToPlay(48000,64);channelRecall.prepareToPlay(48000,64);
            check(channelReference.captureReady()&&channelRecall.captureReady(),"Recalled CH3 model unavailable");
            for(int block=0;block<120;++block){juce::AudioBuffer<float> a(2,64),b(2,64);juce::MidiBuffer midi;for(int c=0;c<2;++c)for(int i=0;i<64;++i)a.setSample(c,i,.1f*std::sin(float((block*64+i)*.021)));b.makeCopyOf(a);channelReference.processBlock(a,midi);channelRecall.processBlock(b,midi);for(int c=0;c<2;++c)for(int i=0;i<64;++i)check(std::abs(a.getSample(c,i)-b.getSample(c,i))<1.e-6f,"CH3 saved audio changed on recall");}

            check(restored.state.getParameter("ampChannel")->getParameterIndex()>restored.state.getParameter("pitchOn")->getParameterIndex(),"Channel parameter reordered automation");
            for(int preset=0;preset<int(monolith::factoryPresets().size());++preset){channelRecall.applyFactoryPreset(preset);check(channelRecall.state.getRawParameterValue("ampChannel")->load()==(preset<5?0.f:3.f),"Factory preset restored the wrong channel");}
            for(const auto& entry:std::array<std::pair<const char*,float>,2>{{{"Amp channel 1",1.f},{"Amp channel 1.5",2.f}}}){
                button(entry.first);check(restored.state.getRawParameterValue("ampChannel")->load()==entry.second,"New channel button not connected");
                juce::MemoryBlock saved;restored.getStateInformation(saved);MonolithProcessor recalled;recalled.setStateInformation(saved.getData(),int(saved.getSize()));
                check(recalled.state.getRawParameterValue("ampChannel")->load()==entry.second,"New channel recall failed");
            }
            button("Amp channel 2");check(restored.state.getRawParameterValue("ampChannel")->load()==0,"CH2 button not connected");
            auto* verb=dynamic_cast<juce::Slider*>(find(find,*editor,"Reverb"));check(verb!=nullptr,"Reverb control inaccessible");verb->setValue(4.5,juce::sendNotificationSync);button("CHURCH");
            check(std::abs(restored.state.getRawParameterValue("reverb")->load()-4.5f)<.01f && restored.state.getRawParameterValue("reverbType")->load()==2,"Reverb controls not connected");
            juce::MemoryBlock verbState;restored.getStateInformation(verbState);MonolithProcessor recalled;recalled.setStateInformation(verbState.getData(),int(verbState.getSize()));check(recalled.state.getRawParameterValue("reverb")->load()==4.5f && recalled.state.getRawParameterValue("reverbType")->load()==2,"Reverb state lost");
            auto* transpose=dynamic_cast<juce::Slider*>(find(find,*editor,"Transpose"));check(transpose&&transpose->isEnabled(),"Transpose knob disabled");
            {juce::Slider::ScopedDragNotification gesture(*transpose);transpose->setValue(-2,juce::sendNotificationSync);}
            check(restored.state.getRawParameterValue("transpose")->load()==-2 && restored.state.getRawParameterValue("pitchOn")->load()==1,"Transpose gesture did not arm and update pitch");
            check(restored.state.getParameter("transpose")->getParameterIndex()>restored.state.getParameter("reverbType")->getParameterIndex(),"Transpose reordered old host automation");
            juce::MemoryBlock pitchState;restored.getStateInformation(pitchState);recalled.setStateInformation(pitchState.getData(),int(pitchState.getSize()));recalled.prepareToPlay(48000,64);
            check(recalled.state.getRawParameterValue("transpose")->load()==-2 && recalled.state.getRawParameterValue("pitchOn")->load()==1,"Transpose recall failed");
            check(recalled.getLatencySamples()==6,"LOW LATENCY transpose reported latency on recall");
            recalled.state.getParameter("pitchOn")->setValueNotifyingHost(0);juce::Thread::sleep(45);juce::Timer::callPendingTimersSynchronously();check(recalled.getLatencySamples()==6,"Pitch off did not restore low latency");
            recalled.state.getParameter("pitchOn")->setValueNotifyingHost(1);juce::Thread::sleep(45);juce::Timer::callPendingTimersSynchronously();check(recalled.getLatencySamples()==6,"LOW LATENCY pitch enable changed host latency");
            recalled.state.getParameter("pitchMode")->setValueNotifyingHost(1);juce::Thread::sleep(45);juce::Timer::callPendingTimersSynchronously();check(recalled.getLatencySamples()==2566,"HI-RES pitch did not report its latency");
            recalled.state.getParameter("pitchMode")->setValueNotifyingHost(0);juce::Thread::sleep(45);juce::Timer::callPendingTimersSynchronously();check(recalled.getLatencySamples()==6,"Back to LOW LATENCY did not drop host latency");
            editor->setSize(590,704);check(editor->getWidth()==590,"editor minimum resize failed");
        }
        if(argc==2) {
            MonolithProcessor preview;preview.prepareToPlay(48000,64);
            std::unique_ptr<juce::AudioProcessorEditor> editor(preview.createEditor());
            juce::PNGImageFormat png;
            const auto snapshot=[&](const juce::File& file){auto image=editor->createComponentSnapshot(editor->getLocalBounds());auto stream=file.createOutputStream();check(stream!=nullptr,"cannot open snapshot");stream->setPosition(0);stream->truncate();check(png.writeImageToStream(image,*stream),"cannot write snapshot");};
            snapshot(juce::File(argv[1]));
            for(int channel:{1,2}){auto* p=preview.state.getParameter("ampChannel");p->setValueNotifyingHost(p->convertTo0to1(float(channel)));juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();snapshot(juce::File(argv[1]).getSiblingFile(channel==1?"monolith-clean-preview.png":"monolith-breakup-preview.png"));}
            preview.state.getParameter("ampChannel")->setValueNotifyingHost(1);
            juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();
            snapshot(juce::File(argv[1]).getSiblingFile("monolith-channel3-preview.png"));
            preview.state.getParameter("cabOffA")->setValueNotifyingHost(1);preview.state.getParameter("cabOffB")->setValueNotifyingHost(1);
            juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();snapshot(juce::File(argv[1]).getSiblingFile("monolith-no-ir-preview.png"));
            preview.state.getParameter("cabOffA")->setValueNotifyingHost(0);preview.state.getParameter("cabOffB")->setValueNotifyingHost(0);
            for(const auto* id:{"cabA","cabB"}){auto* cab=preview.state.getParameter(id);cab->setValueNotifyingHost(cab->convertTo0to1(juce::String(id)=="cabA"?4.f:5.f));}
            juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();snapshot(juce::File(argv[1]).getSiblingFile("monolith-granite-cedar-preview.png"));
            for(const auto* id:{"cabA","cabB"}){auto* cab=preview.state.getParameter(id);cab->setValueNotifyingHost(cab->convertTo0to1(0));}
            preview.state.getParameter("ampChannel")->setValueNotifyingHost(0);
            juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();
            AmpArtwork artwork;artwork.setSize(660,480);
            auto still=artwork.createComponentSnapshot(artwork.getLocalBounds());
            auto stillOutput=juce::File(argv[1]).getSiblingFile("amp-still-v067.png").createOutputStream();
            check(stillOutput!=nullptr,"cannot write still preview");
            stillOutput->setPosition(0);stillOutput->truncate();png.writeImageToStream(still,*stillOutput);
            for(int frame=0;frame<2;++frame){juce::AudioBuffer<float> signal(2,4800);for(int c=0;c<2;++c)for(int n=0;n<4800;++n)signal.setSample(c,n,.15f*std::sin((n+frame*4800)*.015f)*(frame==0?1.f:.25f));juce::MidiBuffer midi;preview.processBlock(signal,midi);juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();snapshot(juce::File(argv[1]).getSiblingFile("monolith-active-"+juce::String(frame)+".png"));}
            editor->setSize(590,704);snapshot(juce::File(argv[1]).getSiblingFile("monolith-ui-small.png"));
        }
        std::cout<<"PASS: mono, mono-to-stereo, stereo, state recall, embedded IR audio recall after source deletion, invalid-state rejection, latency reporting, editor parameter wiring, A/B recall, voice switching, and resizing\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
