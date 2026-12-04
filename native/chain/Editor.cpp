#include "Editor.h"
#include "Wordmark.h"
#include "../ui/Readable.h"
#include "PresetLibrary.h"
#include "FootswitchPanel.h"
#include "../ui/About.h"
#include "../ui/Project.h"
#include "../Editor.h"
#include "../revenant/Editor.h"
#include "../spectre/Editor.h"
#include "../aftermath/Editor.h"
#if JEDIPALM_CHAIN_INSTRUMENT
#include "../guitar/Editor.h"
#endif
#include <LifebloodArt.h>
#include <BinaryData.h>
namespace {
const juce::Colour lime(0xffc4f477), teal(0xff75dfda), muted(0xff96b3b0);
constexpr int stageCount=ChainProcessor::stageCount;
#if JEDIPALM_CHAIN_INSTRUMENT
const std::array<const char*,stageCount> names{"LIFEBLOOD","MONOLITH","AFTERMATH","REVENANT","SPECTRE","GUITAR"};
const std::array<float,stageCount> aspects{1000.f/1194.f,1000.f/1194.f,1040.f/1214.f,1000.f/1194.f,1000.f/1194.f,float(GuitarEditor::nativeWidth)/float(GuitarEditor::nativeHeight)};
const std::array<float,stageCount> headers{80.f/1194.f,82.f/1194.f,80.f/1214.f,80.f/1194.f,80.f/1194.f,0.f};   // GUITAR's header is its own controls
const char* const productName="JediPalm Complete Chain Instrument";
const char* const allSections="ALL SIX SECTIONS";
#else
const std::array<const char*,stageCount> names{"LIFEBLOOD","MONOLITH","AFTERMATH","REVENANT","SPECTRE"};
const std::array<float,stageCount> aspects{1000.f/1194.f,1000.f/1194.f,1040.f/1214.f,1000.f/1194.f,1000.f/1194.f};
// Each plugin's header strip (name, preset, save, meters, setup) as a share of
// its height. The Chain's toolbar does all of it, so the strip is not shown.
const std::array<float,stageCount> headers{80.f/1194.f,82.f/1194.f,80.f/1214.f,80.f/1194.f,80.f/1194.f};
const char* const productName="JediPalm Complete Chain";
const char* const allSections="ALL FIVE SECTIONS";
#endif
juce::Font font(float h) { return juce::Font(juce::FontOptions(h)); }
// Keys go to the Chain, never to a switch or a list last clicked: a list with
// the focus takes LEFT and RIGHT, and a button RETURN, from a page turner.
// Text fields and the equalizers keep theirs, for the keys they use.
void leaveKeysToChain(juce::Component& c){
    for(auto* child:c.getChildren()){
        if(dynamic_cast<juce::Button*>(child)!=nullptr||dynamic_cast<juce::ComboBox*>(child)!=nullptr)child->setWantsKeyboardFocus(false);
        leaveKeysToChain(*child);
    }
}
}
ChainEditor::ChainEditor(ChainProcessor& p):AudioProcessorEditor(p),processor(p) {
    if(jedipalm::SectionHeader::owners++==0)jedipalm::SectionHeader::heading=juce::Typeface::createSystemTypefaceFor(LifebloodArt::anton_ttf,LifebloodArt::anton_ttfSize);
    look.setDefaultSansSerifTypeface(juce::Typeface::createSystemTypefaceFor(LifebloodArt::oxaniumvariable_ttf,LifebloodArt::oxaniumvariable_ttfSize));
    look.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff12282a));
    look.setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xff345346));
    look.setColour(juce::TextButton::textColourOffId,teal);look.setColour(juce::TextButton::textColourOnId,lime);
    look.setColour(juce::ToggleButton::textColourId,muted);look.setColour(juce::ToggleButton::tickColourId,lime);
    setLookAndFeel(&look);
    for(auto* button : {static_cast<juce::Button*>(&audio), static_cast<juce::Button*>(&save), static_cast<juce::Button*>(&importPreset), static_cast<juce::Button*>(&load), static_cast<juce::Button*>(&pedalKey), static_cast<juce::Button*>(&routingKey)})
        {button->getProperties().set("physicalMonolith",true);button->getProperties().set("steel",true);}
    stage.setComponentID("chain-stage");stage.setInterceptsMouseClicks(false,true);addAndMakeVisible(stage);
    for(int i=0;i<stageCount;++i) {
        auto n=size_t(i); tabs[n].setButtonText(names[n]);tabs[n].onClick=[this,i]{select(i);};addAndMakeVisible(tabs[n]);
        enabled[n].setTitle(juce::String(names[n])+" power");enabled[n].setTooltip(juce::String(names[n])+": up = on, down = bypass");enabled[n].onClick=[this,n]{auto* b=processor.stages[n]->getBypassParameter();b->beginChangeGesture();b->setValueNotifyingHost(enabled[n].getToggleState()?0.f:1.f);b->endChangeGesture();};addAndMakeVisible(enabled[n]);
    }
    addAndMakeVisible(routingKey);routingKey.onClick=[this]{openRouting();};
    routingKey.setTooltip("Signal routing: put the amp and every Revenant and Spectre pedal in any order");
    addMouseListener(&pedalClaim,true);processor.claimFootswitch();
    addAndMakeVisible(pedalKey);pedalKey.onClick=[this]{openFootswitch();};pedalKey.setTooltip("Footswitch: tap a switch for its amp channel, hold it for its preset");
    addAndMakeVisible(audio);audio.onClick=[this]{if(processor.audioSettings)processor.audioSettings();};addAndMakeVisible(save);addAndMakeVisible(load);addAndMakeVisible(bypass);addAndMakeVisible(preset);addAndMakeVisible(statusBar);addAndMakeVisible(wordmarkKey);wordmarkKey.onClick=[this]{openAbout();};
    save.onClick=[this]{presetFile(true);};load.setButtonText(juce::String::fromUTF8("PRESETS ▾"));load.onClick=[this]{presetMenu();};
    bypass.onClick=[this]{auto* b=processor.getBypassParameter();b->beginChangeGesture();b->setValueNotifyingHost(bypass.getToggleState()?1.f:0.f);b->endChangeGesture();};
    preset.setColour(juce::Label::textColourId,lime);
    statusBar.onAudioSetup=[this]{if(processor.audioSettings)processor.audioSettings();};
    statusBar.onProject=[]{juce::URL(jedipalm::projectUrl).launchInDefaultBrowser();};
    sizing.onClick=[this]{setNativeSizing(true);};
    setNativeSizing(true);
    importPreset.onClick=[this]{presetFile(false);};
    addChildComponent(bypassShade);
    setWantsKeyboardFocus(true);
    for(auto* child:getChildren())if(dynamic_cast<juce::Button*>(child)!=nullptr)child->setWantsKeyboardFocus(false);
    select(p.selectedTab.load());
    timerCallback();startTimerHz(20);
}
ChainEditor::~ChainEditor(){stopTimer();removeMouseListener(&pedalClaim);if(auto* panel=dynamic_cast<FootswitchPanel*>(footswitchPanel.getComponent()))panel->release();for(size_t i=0;i<editors.size();++i)if(editors[i]){processor.stages[i]->editorBeingDeleted(editors[i].get());editors[i].reset();}setLookAndFeel(nullptr);if(--jedipalm::SectionHeader::owners==0)jedipalm::SectionHeader::heading=nullptr;}
void ChainEditor::select(int i){
    selected=juce::jlimit(0,stageCount-1,i);processor.selectedTab=selected;
    const auto n=size_t(selected);
    if(!editors[n]) {editors[n].reset(processor.stages[n]->createEditorIfNeeded());stage.addAndMakeVisible(*editors[n]);auto setup=[this]{if(processor.audioSettings)processor.audioSettings();else juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,"Audio setup","Your DAW manages the audio device, sample rate and buffer size.");};if(auto* mono=dynamic_cast<MonolithEditor*>(editors[n].get()))mono->chainSetup=setup;if(auto* rev=dynamic_cast<RevenantEditor*>(editors[n].get()))rev->chainSetup=setup;if(auto* life=dynamic_cast<LifebloodEditor*>(editors[n].get()))life->chainSetup=setup;if(auto* spec=dynamic_cast<SpectreEditor*>(editors[n].get()))spec->chainSetup=setup;
        // In the Chain, Aftermath's LEVEL MATCH is the chain's AUTO LEVEL.
        if(auto* after=dynamic_cast<AftermathEditor*>(editors[n].get()))after->useChainLevel([this]{return processor.autoLevel();},[this](bool on){processor.setAutoLevel(on);});
        leaveKeysToChain(*editors[n]);}
    for(size_t k=0;k<editors.size();++k){tabs[k].setToggleState(k==n,juce::dontSendNotification);if(editors[k])editors[k]->setVisible(k==n);}
    for(size_t k=0;k<editors.size();++k){tabs[k].toFront(false);enabled[k].toFront(false);}
    if(routing)routing->toFront(false);   // a recall changing the tab never lifts the tabs over ROUTING
    resized();repaint();
}
void ChainEditor::setNativeSizing(bool value){
    juce::ignoreUnused(value);sizing.setButtonText("FIT SCREEN");
    sizing.setTooltip("Fit the shared window to this screen");
    fit.initialise(*this,double(nativeWidth)/nativeHeight,{nativeWidth,nativeHeight},{600,nativeHeight*600/nativeWidth},{2*nativeWidth,2*nativeHeight});

}
void ChainEditor::resized(){
    const float s=float(getWidth())/1000.f;
    auto place=[s](juce::Component& c,float x,float y,float w,float h){c.setBounds(juce::Rectangle<float>(x*s,y*s,w*s,h*s).toNearestInt());};
    // A key for each stage, with its power switch, in signal order across the window.
    const float pitch=968.f/float(stageCount),key=pitch-34.f;
    for(size_t position=0;position<editors.size();++position){const auto i=size_t(ChainProcessor::signalOrder[position]);float x=16.f+float(position)*pitch;place(tabs[i],x,62,key,32);place(enabled[i],x+key,60,24,36);}
    place(wordmarkKey,16,8,224,44);
    // The standalone app adds AUDIO to the row, and the keys narrow to fit.
    standaloneKeys=processor.deviceManager!=nullptr;
    // The keys' lettering, lamps and corners shrink with the window, as the
    // tabs' do; fixed-size words outgrew the keys on short screens.
    for(auto* key:{static_cast<juce::Component*>(&load),static_cast<juce::Component*>(&save),static_cast<juce::Component*>(&pedalKey),static_cast<juce::Component*>(&routingKey),static_cast<juce::Component*>(&audio),static_cast<juce::Component*>(&bypass)})
        if(double(key->getProperties().getWithDefault("scale",0.0))!=double(s)){key->getProperties().set("scale",s);key->repaint();}
    if(standaloneKeys){place(load,260,19,206,32);place(save,474,19,54,32);place(pedalKey,536,19,112,32);place(routingKey,656,19,96,32);place(audio,760,19,90,32);place(bypass,858,19,126,32);}
    else{place(load,260,19,246,32);place(save,514,19,60,32);place(pedalKey,582,19,124,32);place(routingKey,714,19,108,32);place(bypass,830,19,154,32);}
    preset.setVisible(false);
    const int top=juce::roundToInt(102*s),bottom=juce::roundToInt(chain_ui::StatusBar::nativeHeight*s);
    content={0,top,getWidth(),std::max(1,getHeight()-top-bottom)};
    // Each plugin at full width, its header strip above the stage and the
    // bottom 10 px of its foot, a strip every plugin leaves empty, below it.
    stage.setBounds(content);
    const int foot=juce::roundToInt(10*s);
    for(size_t i=0;i<editors.size();++i)if(editors[i]){
        const double aspect=double(aspects[i]);int w=content.getWidth(),h=juce::roundToInt(w/aspect);
        int header=juce::roundToInt(float(h)*headers[i]);
        if(h-header>content.getHeight()+foot){h=juce::roundToInt(float(content.getHeight()+foot)/(1.f-headers[i]));w=juce::roundToInt(h*aspect);header=juce::roundToInt(float(h)*headers[i]);}
        editors[i]->setBounds((content.getWidth()-w)/2,-header,w,h);
    }
    bypassShade.setBounds(content);
    statusBar.setBounds(0,getHeight()-bottom,getWidth(),bottom);
    if(routing)routing->setBounds(getLocalBounds());
}
void ChainEditor::paint(juce::Graphics& g){
    g.fillAll(juce::Colour(0xff051013));
    const float s=float(getWidth())/1000.f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff293b3e),0,0,juce::Colour(0xff101b1e),0,102*s,false));g.fillRect(0,0,getWidth(),juce::roundToInt(102*s));
    chain_ui::wordmark(g,{16*s,8*s,224*s,44*s});
    g.setColour(muted);
    g.setFont(jedipalm::readable(font(9*s),s));g.drawText("CHAIN PRESET",juce::Rectangle<float>(260*s,3*s,228*s,14*s),juce::Justification::centredLeft);
    g.setColour(teal.withAlpha(.35f));g.drawHorizontalLine(juce::roundToInt(101*s),0,float(getWidth()));
}
void ChainEditor::openRouting(){
    if(!routing){
        routing=std::make_unique<RoutingPanel>(processor);
        routing->onClose=[safe=juce::Component::SafePointer<ChainEditor>(this)]{juce::MessageManager::callAsync([safe]{if(safe){safe->routing.reset();safe->grabKeyboardFocus();}});};
        addAndMakeVisible(*routing);
    }
    routing->setBounds(getLocalBounds());routing->toFront(true);
}
void ChainEditor::openAbout(){
    const bool asio=JEDIPALM_ASIO&&processor.wrapperType==juce::AudioProcessor::wrapperType_Standalone;
    juce::CallOutBox::launchAsynchronously(std::make_unique<jedipalm::AboutPanel>(JucePlugin_Name,JucePlugin_VersionString,asio),wordmarkKey.getBounds(),this);
}
void ChainEditor::openFootswitch(){
    processor.claimFootswitch();
    auto panel=std::make_unique<FootswitchPanel>(processor);footswitchPanel=panel.get();
    juce::CallOutBox::launchAsynchronously(std::move(panel),pedalKey.getBounds(),this);
}
bool ChainEditor::keyPressed(const juce::KeyPress& key){return keys.pressed(processor.lifeblood,key);}
bool ChainEditor::keyStateChanged(bool){keys.released();return false;}
void ChainEditor::timerCallback(){
    if(selected!=processor.selectedTab.load())select(processor.selectedTab.load());
    // The keys work from the moment the window opens, if it is the one being
    // typed into. It never takes the keyboard from another window.
    if(auto* peer=getPeer();peer==nullptr||!peer->isFocused())keys.reset();
    else if(!focused&&isShowing()){focused=true;if(!hasKeyboardFocus(true))grabKeyboardFocus();}
    for(size_t i=0;i<editors.size();++i){const bool on=processor.stages[i]->getBypassParameter()->getValue()<.5f;enabled[i].setToggleState(on,juce::dontSendNotification);tabs[i].setLit(on);tabs[i].setAlpha(processor.getBypassParameter()->getValue()>.5f?.45f:1.f);}
    bypass.setToggleState(processor.getBypassParameter()->getValue()>.5f,juce::dontSendNotification);
    bypassShade.setVisible(bypass.getToggleState());if(bypassShade.isVisible())bypassShade.toFront(false);if(routing)routing->toFront(false);
    {const bool looping=processor.footswitchLooperMode(),listening=processor.footswitchListening();
     pedalKey.setButtonText(looping?"LOOPER MODE":"FOOTSWITCH");
     pedalKey.setAlpha(listening?1.f:.5f);   // another Complete Chain window has the pedal
     pedalKey.setTooltip(!listening?"Another Complete Chain window has the footswitch. Click anywhere in this window to take it"
                        :looping?"Looper mode, bank 11 on the pedal: A rec, B play/stop, C undo, D mute the newest loop. B and C together go back to your bank"
                                :"Footswitch: bank 1 picks the amp channel, banks 2 to 10 your presets; B and C together, or bank 11, run the looper");}
    preset.setText(processor.presetName(),juce::dontSendNotification);
    save.setTooltip("Save complete chain: "+processor.presetName());
    load.setButtonText(processor.presetName());
    load.setTooltip("Complete Chain presets: "+processor.presetName());
    if(processor.wrapperType==juce::AudioProcessor::wrapperType_Standalone)
        if(auto* window=dynamic_cast<juce::DocumentWindow*>(getTopLevelComponent()))
            window->setName(juce::String(productName)+" / "+juce::String(names[size_t(selected)]));
    audio.setVisible(processor.deviceManager!=nullptr);
    if(standaloneKeys!=(processor.deviceManager!=nullptr))resized();
    statusBar.report(statusReport());
}
chain_ui::StatusReport ChainEditor::statusReport() const {
    chain_ui::StatusReport r;
    r.rate=processor.rate.load();r.buffer=processor.blockSize.load();
    for(size_t k=0;k<editors.size();++k){
        const auto i=size_t(ChainProcessor::signalOrder[k]);auto* stage=processor.stages[i];
        r.stages[k]=stage->getLatencySamples();r.stageOn[k]=stage->getBypassParameter()->getValue()<.5f;
        r.stageLoad[k]=float(processor.stageLoad[i].getLoadAsProportion());
        // The shifted voices no host is told about: LOW LAT and DOPPEL.
        if(r.stageOn[k]&&stage==&processor.monolith)r.pitchMs[k]=processor.monolith.liveTransposeMs();
        if(r.stageOn[k]&&stage==&processor.spectre)r.pitchMs[k]=processor.spectre.lagMs.load();
    }
    r.load=float(processor.load.getLoadAsProportion());r.dropouts=processor.load.getXRunCount();
    // The standalone app's device is ours to ask, so its whole round trip is known.
    if(processor.deviceManager){
        r.device=true;r.dropouts=processor.deviceManager->getXRunCount();
        if(auto* device=processor.deviceManager->getCurrentAudioDevice()){
            r.deviceName=device->getName();r.rate=device->getCurrentSampleRate();r.buffer=device->getCurrentBufferSizeSamples();
            r.input=device->getInputLatencyInSamples();r.output=device->getOutputLatencyInSamples();
        }
    }
    r.version=JucePlugin_VersionString;
    return r;
}
void ChainEditor::presetFile(bool saving){
    auto folder=chain_presets::directory();
    if(saving){juce::MemoryBlock current;processor.getStateInformation(current);const int group=chain_presets::category(current);if(group>=0)folder=folder.getChildFile(chain_presets::categories[size_t(group)]);}
    folder.createDirectory();
    chooser=std::make_unique<juce::FileChooser>(saving?"Save complete chain":"Load complete chain",folder.getChildFile(juce::File::createLegalFileName(processor.presetName())+".jpchain"),"*.jpchain");
    const auto flags=juce::FileBrowserComponent::canSelectFiles|(saving?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting:juce::FileBrowserComponent::openMode);
    chooser->launchAsync(flags,[safe=juce::Component::SafePointer<ChainEditor>(this),saving](const juce::FileChooser& c){
        if(!safe)return;auto f=c.getResult();if(f==juce::File())return;
        if(saving){safe->saveChain(jedipalm::withExtension(f,"jpchain"));return;}
        auto result=safe->processor.loadPreset(f);
        if(result.failed())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Complete Chain",result.getErrorMessage());});
}
// The chooser can only warn about the folder it was pointed at, and that folder
// follows the amp channel being saved. Saving the same name after changing
// channel therefore filed a second copy instead of replacing the first, and the
// menu showed both under one name. Ask here, across the whole library.
void ChainEditor::saveChain(const juce::File& f){
    auto clashes=chain_presets::matching(f.getFileNameWithoutExtension());clashes.removeAllInstancesOf(f);
    if(clashes.isEmpty()){writeChain(f,false);return;}
    juce::String where;for(const auto& c:clashes)where+="\n     "+c.getParentDirectory().getFileName()+"/"+c.getFileName();
    juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,"Complete Chain",
        "Your library already has a chain called \""+f.getFileNameWithoutExtension()+"\":"+where+
        "\n\nReplacing keeps one chain under that name. Cancel to go back and choose a different one.",
        "Replace","Cancel",nullptr,
        juce::ModalCallbackFunction::create([safe=juce::Component::SafePointer<ChainEditor>(this),f](int result){
            if(safe&&result==1)safe->writeChain(f,true);}));
}
void ChainEditor::writeChain(const juce::File& f,bool replaceSameName){
    auto result=processor.savePreset(f,{},replaceSameName);
    if(result.failed())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Complete Chain",result.getErrorMessage());
}

void ChainEditor::presetMenu(){
 juce::PopupMenu menu;menu.addSectionHeader(juce::String("COMPLETE CHAIN / ")+allSections);
 auto files=chain_presets::list();std::array<juce::PopupMenu,4> groups;
 for(int g=0;g<4;++g){auto& sub=groups[size_t(g)];sub.addSectionHeader("Factory presets");for(int i=chain_presets::factoryGroupStart[size_t(g)];i<chain_presets::factoryGroupStart[size_t(g)+1];++i)sub.addItem(i+1,chain_presets::factoryTones[size_t(i)].name,true,processor.presetName()==chain_presets::factoryTones[size_t(i)].name);sub.addSeparator();sub.addSectionHeader("Your presets");}
 std::array<int,4> counts{};
 for(int i=0;i<files.size();++i){const int g=chain_presets::categoryOf(files[i]);if(g<0)continue;++counts[size_t(g)];groups[size_t(g)].addItem(2000+i,files[i].getFileNameWithoutExtension(),true,processor.presetName()==files[i].getFileNameWithoutExtension());}
 for(int g=0;g<4;++g){if(!counts[size_t(g)])groups[size_t(g)].addItem(-1,"Save a chain to add your own",false);menu.addSubMenu(chain_presets::categories[size_t(g)],groups[size_t(g)]);}
 menu.addSeparator();menu.addItem(1000,"Import complete chain...");menu.addItem(1001,"Open preset library");
 menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&load),[safe=juce::Component::SafePointer<ChainEditor>(this),files](int id){
  if(!safe)return;
  if(id>=1&&id<=int(chain_presets::factoryTones.size()))safe->processor.applyFactoryPreset(id-1);
  else if(id==1000)safe->presetFile(false);
  else if(id==1001){auto dir=chain_presets::directory();dir.createDirectory();dir.revealToUser();}
  else if(id>=2000&&id-2000<files.size()){auto result=safe->processor.loadPreset(files[id-2000]);if(result.failed())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Complete Chain",result.getErrorMessage());}
 });
}
