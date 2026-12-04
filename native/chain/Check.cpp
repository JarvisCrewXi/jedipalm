#include "Processor.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_cryptography/juce_cryptography.h>
#include "Editor.h"
#include "../Editor.h"
#include "../lifeblood/Editor.h"
#include "../aftermath/Editor.h"
#include "../revenant/Editor.h"
#include "../spectre/Editor.h"
#include "PresetLibrary.h"
#include "FootswitchPanel.h"
#include "../ui/About.h"
#include "../ui/StandaloneBuffer.h"
#include "../ui/SteelLook.h"
#include <iostream>
#include <stdexcept>
#include <map>
#include <set>
#include <memory>
#include <functional>
struct TestPlayHead final:juce::AudioPlayHead {juce::Optional<PositionInfo> getPosition()const override{PositionInfo p;p.setBpm(137.);p.setIsPlaying(true);return p;}};
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
class ChainInputDevice final : public juce::AudioIODevice {
public:
    explicit ChainInputDevice(int channel) : AudioIODevice("Test interface", "Test"), selected(channel) {}
    juce::StringArray getOutputChannelNames() override { return {"Monitor L", "Monitor R"}; }
    juce::StringArray getInputChannelNames() override { return {"Input 1", "Input 2"}; }
    juce::Array<double> getAvailableSampleRates() override { return {48000.0}; }
    juce::Array<int> getAvailableBufferSizes() override { return {128}; }
    int getDefaultBufferSize() override { return 128; }
    juce::String open(const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start(juce::AudioIODeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 128; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return juce::BigInteger(3); }
    juce::BigInteger getActiveInputChannels() const override { return juce::BigInteger(selected); }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
private:
    int selected;
};

// An interface like the Volt 2: separate input and output, every buffer size
// from 16 to 4096 samples, and 66 samples of its own each way.
class SetupTestDevice final : public juce::AudioIODevice {
public:
    SetupTestDevice(const juce::String& name="Volt 2",const juce::String& type="CoreAudio") : AudioIODevice(name, type) {}
    juce::StringArray getOutputChannelNames() override { return {"Monitor L", "Monitor R"}; }
    juce::StringArray getInputChannelNames() override { return {"Input 1", "Input 2"}; }
    juce::Array<double> getAvailableSampleRates() override { return {44100.0, 48000.0, 96000.0}; }
    juce::Array<int> getAvailableBufferSizes() override { return {16, 32, 64, 128, 256, 512, 1024, 2048, 4096}; }
    int getDefaultBufferSize() override { return 512; }
    juce::String open(const juce::BigInteger& in, const juce::BigInteger& out, double r, int b) override { inputs=in; outputs=out; rate=r>0?r:48000.0; buffer=b>0?b:512; opened=true; return {}; }
    void close() override { opened=false; }
    bool isOpen() override { return opened; }
    void start(juce::AudioIODeviceCallback* c) override { callback=c; if(c) c->audioDeviceAboutToStart(this); }
    void stop() override { if(callback) callback->audioDeviceStopped(); callback=nullptr; }
    bool isPlaying() override { return callback!=nullptr; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return buffer; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return outputs; }
    juce::BigInteger getActiveInputChannels() const override { return inputs; }
    int getOutputLatencyInSamples() override { return buffer+extra; }
    int getInputLatencyInSamples() override { return buffer+extra; }
    static inline int extra=66;   // the interface's own share each way
    int getXRunCount() const noexcept override { return xruns; }
    static inline int xruns=0;    // the dropouts it has counted
private:
    juce::BigInteger inputs, outputs; double rate=48000.0; int buffer=512; bool opened=false; juce::AudioIODeviceCallback* callback=nullptr;
};
class SetupTestType final : public juce::AudioIODeviceType {
public:
    SetupTestType(const juce::String& type="CoreAudio",const juce::String& device="Volt 2") : AudioIODeviceType(type), name(device) {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames(bool) const override { return {name}; }
    int getDefaultDeviceIndex(bool) const override { return 0; }
    int getIndexOfDevice(juce::AudioIODevice* d, bool) const override { return d!=nullptr?0:-1; }
    bool hasSeparateInputsAndOutputs() const override { return getTypeName()!="ASIO"; }   // one ASIO driver is both
    juce::AudioIODevice* createDevice(const juce::String&, const juce::String&) override { return new SetupTestDevice(name,getTypeName()); }
private:
    juce::String name;
};
// The standalone Audio Setup window as the wrapper builds it: no MIDI, the
// steel look, and buffer sizes labelled with the whole round trip.
static void checkAudioSetup(const char* folder){
 juce::AudioDeviceManager manager;manager.addAudioDeviceType(std::make_unique<SetupTestType>());
 check(manager.initialise(1,2,nullptr,true).isEmpty(),"Test interface did not open");
 auto setup=manager.getAudioDeviceSetup();setup.sampleRate=48000;setup.bufferSize=512;
 check(manager.setAudioDeviceSetup(setup,true).isEmpty()&&manager.getCurrentAudioDevice()->getCurrentBufferSizeSamples()==512,"Test interface did not take 48 kHz / 512");
 auto chain=std::make_unique<ChainProcessor>();chain->setRateAndBufferSizeDetails(48000,512);chain->prepareToPlay(48000,512);
 struct Window final : juce::Component {
  jedipalm::SteelLook look;juce::AudioDeviceSelectorComponent selector;juce::Label muteLabel{{},"Feedback Loop:"};juce::ToggleButton mute{"Mute audio input"};
  std::unique_ptr<jedipalm::RoundTripLabels> labels;jedipalm::AsioNotice notice;bool asio=false;
  Window(juce::AudioDeviceManager& m,juce::AudioProcessor* p,bool withAsio=false):selector(m,0,2,0,2,false,false,false,false),asio(withAsio){
   if(asio)addAndMakeVisible(notice);
   setLookAndFeel(&look);addAndMakeVisible(selector);addAndMakeVisible(mute);addAndMakeVisible(muteLabel);muteLabel.attachToComponent(&mute,true);
   labels=std::make_unique<jedipalm::RoundTripLabels>(selector,m,p);setSize(500,430);
  }
  ~Window() override {labels.reset();setLookAndFeel(nullptr);}
  void paint(juce::Graphics& g) override {jedipalm::SteelLook::paintPanel(g,getLocalBounds());}
  void resized() override {auto r=getLocalBounds();const int item=selector.getItemHeight();auto extra=r.removeFromTop(item);mute.setBounds(juce::Rectangle<int>(extra.proportionOfWidth(.35f),item/2,extra.proportionOfWidth(.6f),item));r.removeFromTop(item/2);if(asio)notice.setBounds(r.removeFromBottom(jedipalm::AsioNotice::height));selector.setBounds(r);}
 } window(manager,chain.get());
 juce::ComboBox* buffers=nullptr;bool midi=false;
 std::function<void(juce::Component&)> scan=[&](juce::Component& c){for(auto* child:c.getChildren()){
  if(auto* box=dynamic_cast<juce::ComboBox*>(child);box&&box->getNumItems()>0&&box->getItemId(0)==16)buffers=box;
  if(auto* button=dynamic_cast<juce::Button*>(child);button&&button->isVisible()&&button->getButtonText().containsIgnoreCase("bluetooth"))midi=true;
  if(auto* label=dynamic_cast<juce::Label*>(child);label&&label->isVisible()&&label->getText().containsIgnoreCase("midi"))midi=true;
  scan(*child);}};
 scan(window);
 check(!midi,"Audio Setup still offers MIDI");
 check(buffers!=nullptr,"Audio Setup has no buffer sizes");
 // 512 samples in and out, 66 + 66 of the interface's own and the chain's 169: 1325 samples, 27.6 ms.
 const int fixed=132+chain->getLatencySamples();
 check(buffers->getItemText(buffers->indexOfItemId(512))==jedipalm::RoundTripLabels::text(512,48000,fixed)&&jedipalm::RoundTripLabels::text(512,48000,fixed).contains("27.6 ms"),"Buffer sizes not labelled with the round trip");
 check(buffers->getText()==buffers->getItemText(buffers->indexOfItemId(512))&&buffers->getSelectedId()==512,"Relabelled buffer size lost its selection");
 if(folder!=nullptr){
  // The website's picture: 128 samples on an interface with 82 of its own
  // each way, a realistic 12.3 ms round trip, in a fresh window.
  SetupTestDevice::extra=82;setup.bufferSize=128;manager.setAudioDeviceSetup(setup,true);
  Window pictured(manager,chain.get());
  auto shot=pictured.createComponentSnapshot(pictured.getLocalBounds(),true,2.f);
  SetupTestDevice::extra=66;
  auto stream=juce::File(folder).getChildFile("audio-setup.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);
  // The buffer-size menu open, as the look draws it.
  const int w=300,row=24,count=buffers->getNumItems(),h=count*row+8;juce::Image menu(juce::Image::ARGB,w*2,h*2,true);
  {juce::Graphics g(menu);g.addTransform(juce::AffineTransform::scale(2.f));window.look.drawPopupMenuBackground(g,w,h);
   for(int i=0;i<count;++i)window.look.drawPopupMenuItem(g,{0,4+i*row,w,row},false,true,i==3,buffers->getItemId(i)==512,false,buffers->getItemText(i),{},nullptr,nullptr);}
  auto out=juce::File(folder).getChildFile("audio-setup-menu.png").createOutputStream();out->setPosition(0);out->truncate();juce::PNGImageFormat().writeImageToStream(menu,*out);
  // Windows: the same window on an interface's ASIO driver, with Steinberg's
  // ASIO compatible logo and attribution along its foot (About.h).
  juce::AudioDeviceManager asioManager;asioManager.addAudioDeviceType(std::make_unique<SetupTestType>("ASIO","Universal Audio Thunderbolt"));
  check(asioManager.initialise(1,2,nullptr,true).isEmpty(),"Test ASIO driver did not open");
  auto asioSetup=asioManager.getAudioDeviceSetup();asioSetup.sampleRate=48000;asioSetup.bufferSize=64;asioManager.setAudioDeviceSetup(asioSetup,true);
  Window asioWindow(asioManager,chain.get(),true);asioWindow.setSize(500,430+jedipalm::AsioNotice::height);
  check(asioWindow.notice.hasLogo(),"The ASIO compatible logo did not parse");
  auto asioShot=asioWindow.createComponentSnapshot(asioWindow.getLocalBounds(),true,2.f);
  auto asioOut=juce::File(folder).getChildFile("audio-setup-asio.png").createOutputStream();asioOut->setPosition(0);asioOut->truncate();juce::PNGImageFormat().writeImageToStream(asioShot,*asioOut);
 }
 // The strip under each single plugin's standalone window: device, rate,
 // buffer and round trip, and a click opens Audio Setup.
 {SetupTestDevice::extra=82;setup.bufferSize=128;manager.setAudioDeviceSetup(setup,true);
  jedipalm::AudioFooter footer;int opened=0;footer.attach(manager,chain.get(),[&]{++opened;});footer.setSize(720,jedipalm::AudioFooter::height);
  check(footer.text().startsWith("VOLT 2")&&footer.text().contains("48 kHz")&&footer.text().contains("128 SAMPLES")&&footer.text().contains("12.3 ms ROUND TRIP"),("Audio footer reads "+footer.text()).toRawUTF8());
  const juce::MouseEvent up(juce::Desktop::getInstance().getMainMouseSource(),{10,10},{},0.f,0.f,0.f,0.f,0.f,&footer,&footer,juce::Time::getCurrentTime(),{10,10},juce::Time::getCurrentTime(),1,false);
  footer.mouseUp(up);check(opened==1,"Clicking the audio footer did not open Audio Setup");
  if(folder!=nullptr){auto shot=footer.createComponentSnapshot(footer.getLocalBounds(),true,2.f);auto stream=juce::File(folder).getChildFile("audio-footer.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}
  SetupTestDevice::extra=66;setup.bufferSize=512;manager.setAudioDeviceSetup(setup,true);}
 // 64 samples on a new install and on each new version's first launch; the
 // player's own size otherwise.
 {juce::PropertySet settings;auto size=[&]{return manager.getCurrentAudioDevice()->getCurrentBufferSizeSamples();};
  juce::Value mute(true);   // JUCE's own default: silence, until the box is unticked
  check(jedipalm::defaultBufferOnNewVersion(manager,&settings,"3.3.0",&mute)&&size()==64&&!(bool)mute.getValue(),"A new install did not start at 64 samples with the input on");
  auto mine=manager.getAudioDeviceSetup();mine.bufferSize=256;manager.setAudioDeviceSetup(mine,true);
  check(!jedipalm::defaultBufferOnNewVersion(manager,&settings,"3.3.0")&&size()==256,"The player's buffer size was not kept");
  check(jedipalm::defaultBufferOnNewVersion(manager,&settings,"3.3.1")&&size()==64,"A new version did not start at 64 samples");}
 // Four dropouts within a minute double the buffer, once, to 128 at most.
 {const auto size=[&]{return manager.getCurrentAudioDevice()->getCurrentBufferSizeSamples();};
  const auto setSize=[&](int n){auto s=manager.getAudioDeviceSetup();s.bufferSize=n;manager.setAudioDeviceSetup(s,true);};
  setSize(64);SetupTestDevice::xruns=0;int changes=0;jedipalm::BufferGuard guard(manager,[&]{++changes;});
  guard.poll(0);
  SetupTestDevice::xruns=3;check(guard.poll(1000)==0&&size()==64,"Three dropouts raised the buffer");
  SetupTestDevice::xruns=4;check(guard.poll(70000)==0&&size()==64,"Dropouts more than a minute apart raised the buffer");
  SetupTestDevice::xruns=7;check(guard.poll(80000)==128&&size()==128&&changes==1,"Four dropouts in a minute did not take 64 to 128");
  SetupTestDevice::xruns=20;check(guard.poll(90000)==0&&size()==128,"The buffer went past 128");
  setSize(32);SetupTestDevice::xruns=0;guard.poll(100000);
  SetupTestDevice::xruns=4;check(guard.poll(101000)==64&&size()==64,"From 32 the buffer did not step one level, to 64");
  setSize(256);SetupTestDevice::xruns=0;guard.poll(110000);SetupTestDevice::xruns=9;check(guard.poll(111000)==0&&size()==256,"The guard touched a size the player chose above 128");}
 SetupTestDevice::xruns=0;
 manager.closeAudioDevice();
 std::cout<<"PASS: Audio Setup without MIDI, in brushed steel, with round-trip buffer sizes, 64 samples and the input on for a new version, dropouts step the buffer to 128 at most\n";
}
static void checkHardwareInputs(){
 for(int mask : {1,2,3}){
  ChainInputDevice device(mask);auto processor=std::make_unique<ChainProcessor>();
  auto reference=std::make_unique<ChainProcessor>();
  juce::AudioProcessorPlayer player;player.setProcessor(processor.get());player.audioDeviceAboutToStart(&device);
  const int count=mask==3?2:1;
  check(processor->getTotalNumInputChannels()==count,"Hardware input count did not negotiate");
  reference->setPlayConfigDetails(count,2,48000,128);reference->prepareToPlay(48000,128);
  juce::AudioBuffer<float> input(count,128),output(2,128),expected(2,128);juce::MidiBuffer midi;
  double energy=0;
  for(int block=0;block<120;++block){
   expected.clear();for(int c=0;c<count;++c)for(int n=0;n<128;++n){float x=.04f*std::sin(float(block*128+n)*(c==0?.037f:.061f));input.setSample(c,n,x);expected.setSample(c,n,x);}
   player.audioDeviceIOCallbackWithContext(input.getArrayOfReadPointers(),count,output.getArrayOfWritePointers(),2,128,{});
   reference->processBlock(expected,midi);
   for(int c=0;c<2;++c)for(int n=0;n<128;++n){float x=output.getSample(c,n);check(std::isfinite(x)&&std::abs(x-expected.getSample(c,n))<1e-5f,"Standalone stereo input differs from processor route");energy+=x*x;}
  }
  check(energy>1e-6,"Hardware route silent");
  player.audioDeviceStopped();player.setProcessor(nullptr);reference->releaseResources();
 }
 std::cout<<"PASS: physical input 1, input 2 and both inputs through standalone player\n";
}
// The footswitch: TAP a switch for its amp channel, HOLD it for its preset,
// learn a switch by pressing it, and keep the setup for next time.
static void checkFootswitch(){
 using chain_footswitch::Trigger;
 const auto cc=[](int n,int v){return juce::MidiMessage::controllerEvent(1,n,v);};
 check(chain_footswitch::isKnownPedal("FootCtrl")&&chain_footswitch::isKnownPedal("FootCtrl Bluetooth")&&chain_footswitch::isKnownPedal("SINCO")&&!chain_footswitch::isKnownPedal("IAC Driver Bus 1"),"M-Vave pedal not recognised by name");
 {chain_footswitch::Settings wired;wired.device="SINCO";
  check(wired.wants("FootCtrlPlus Bluetooth",false)&&!wired.wants("FootCtrlPlus Bluetooth",true)&&wired.wants("SINCO",true)&&!wired.wants("IAC Driver Bus 1",false),"A pedal picked over USB is not followed to Bluetooth");
  chain_footswitch::Settings other;other.device="IAC Driver Bus 1";
  check(!other.wants("FootCtrlPlus Bluetooth",false)&&other.wants("IAC Driver Bus 1",true),"A picked non-M-Vave device is not matched exactly");}
 check(Trigger{Trigger::cc,20}.edge(cc(20,127))==1&&Trigger{Trigger::cc,20}.edge(cc(20,0))==-1&&Trigger{Trigger::cc,20}.edge(cc(21,127))==0,"Switch press and release misread");
 juce::TemporaryFile scratch;const auto root=scratch.getFile();check(root.createDirectory().wasOk(),"No scratch folder");
 const auto file=root.getChildFile("Footswitch.xml");
 auto chain=std::make_unique<ChainProcessor>();chain->presetLibraryRoot=root;chain->useFootswitchFile(file);
 chain->setRateAndBufferSizeDetails(48000,128);chain->prepareToPlay(48000,128);
 const auto name=[&](int i){return juce::String(chain_presets::factoryTones[size_t(i)].name);};
 check(chain->footswitchSettings().switches[0]==Trigger{Trigger::program,0}&&chain->footswitchSettings().switches[3]==Trigger{Trigger::program,3},"Default switches are not the Chocolate Plus's PC 0 to 3");
 // Taps, out of the box: each switch's channel at once, the rest of the chain untouched.
 chain->recallPreset(name(0));
 juce::MemoryBlock before;chain->lifeblood.getStateInformation(before);
 double t=1000;
 for(int i=0;i<4;++i){chain->footswitchMessage(juce::MidiMessage::programChange(1,i),t);chain->footswitchHolds(t+2000);t+=3000;
  check(chain->ampChannelGroup()==i,"Tap did not pick the switch's channel");}
 juce::MemoryBlock after;chain->lifeblood.getStateInformation(after);
 check(before==after&&chain->presetName()==name(0),"A tap changed more than the amp channel");
 // The pedal's expression input is Spectre's treadle (CC 11 by default), and EXP learns another.
 chain->footswitchMessage(cc(11,0),t);check(chain->spectre.state.getRawParameterValue("treadle")->load()<.5f,"The footswitch's expression CC did not move Spectre's treadle");
 chain->spectre.learning=true;chain->footswitchMessage(cc(7,127),t);
 check(chain->spectre.expressionCC.load()==7&&!chain->spectre.learning.load()&&chain->spectre.state.getRawParameterValue("treadle")->load()>99.5f,"Spectre's EXP did not learn the footswitch's CC");
 // A preset change, from a switch or the menu, keeps the pedal learned on this rig.
 chain->recallPreset(name(9));check(chain->spectre.expressionCC.load()==7,"A preset change forgot the expression pedal's learned CC");
 check(chain->applyFactoryPreset(0)&&chain->spectre.expressionCC.load()==7,"A factory chain forgot the expression pedal's learned CC");
 chain->recallPreset(name(0));chain->spectre.expressionCC=11;
 // A program change has no release, so a switch sending one never holds.
 auto setup=chain->footswitchSettings();setup.hold={name(1),name(7),"",name(17)};chain->setFootswitchSettings(setup);
 chain->footswitchMessage(juce::MidiMessage::programChange(1,1),t);chain->footswitchHolds(t+5000);t+=6000;
 check(chain->presetName()==name(0)&&chain->ampChannelGroup()==1,"A program change switch held");
 // Banks 2 and up (PC 4 and up): each switch's own preset, or where it has
 // none the PRESETS menu's in order, bank 2 its first four, bank 3 the next.
 {const auto order=chain->presetMenuOrder();check(order.size()>6,"Too few presets to bank");
  setup.setPresetFor(9,name(3));chain->setFootswitchSettings(setup);
  const auto bank=[&](int program){t+=1000;chain->footswitchMessage(juce::MidiMessage::programChange(1,program),t);};
  bank(4);check(chain->presetName()==name(1),"Bank 2 did not load switch A's preset");
  // B and C wait out the combo window (it could be B+C), then load.
  bank(6);check(chain->presetName()!=order[2].name,"Bank 2's C loaded inside the combo window");
  chain->footswitchHolds(t+200);check(chain->presetName()==order[2].name,"Bank 2's switch with no preset did not load the menu's third");
  bank(9);chain->footswitchHolds(t+200);check(chain->presetName()==name(3),"Bank 3 did not load switch B's preset");
  bank(10);chain->footswitchHolds(t+200);check(chain->presetName()==order[6].name,"Bank 3's switch with no preset did not load the menu's seventh");
  // A switch whose chain has since been deleted or renamed loads nothing,
  // never the menu's chain that happens to sit at that place.
  setup.setPresetFor(11,"A Chain Since Deleted");chain->setFootswitchSettings(setup);
  bank(11);chain->footswitchHolds(t+200);check(chain->presetName()==order[6].name,"A switch whose chain is gone loaded another");
  setup.setPresetFor(11,{});chain->setFootswitchSettings(setup);
  t+=1000;
  chain->footswitchMessage(juce::MidiMessage::programChange(1,127),t);check(chain->presetName()==order[6].name,"A bank past the last preset changed something");
  chain->footswitchMessage(juce::MidiMessage::programChange(1,44),t);check(chain->presetName()==order[6].name&&!chain->footswitchLooperMode(),"A switch past bank 11 (044) changed something");
  // A chain saved under a factory chain's name, louder or quieter: the switch
  // loads the player's copy, not the factory one beside it in the menu.
  {const juce::String factoryName=order[0].name;check(order[0].factory>=0,"The menu does not open on a factory chain");
   chain->applyFactoryPreset(order[0].factory);auto* level=chain->monolith.state.getParameter("output");
   const float factoryLevel=level->getValue(),own=factoryLevel>.5f?factoryLevel-.2f:factoryLevel+.2f;level->setValueNotifyingHost(own);
   const auto copy=chain_presets::directory(root).getChildFile(factoryName+".jpchain");
   check(chain->savePreset(copy,root).wasOk(),"Could not save over a factory chain's name");
   setup.setPresetFor(10,factoryName);chain->setFootswitchSettings(setup);chain->applyFactoryPreset(order[0].factory);
   bank(10);chain->footswitchHolds(t+200);
   check(std::abs(level->getValue()-own)<.001f,"A switch loaded the factory chain, not the player's chain saved under its name");
   juce::File saved;for(const auto& f:chain_presets::list(root))if(f.getFileNameWithoutExtension()==factoryName)saved=f;
   saved.deleteFile();setup.setPresetFor(10,{});chain->setFootswitchSettings(setup);t+=1000;}
  chain->recallPreset(name(0));}
 // Holds, with the switches set to momentary CC 20 to 23 in M-Vave's app: the
 // switch's preset once it has been held long enough, never early.
 setup.switches={{{Trigger::cc,20},{Trigger::cc,21},{Trigger::cc,22},{Trigger::cc,23}}};chain->setFootswitchSettings(setup);
 chain->footswitchMessage(cc(21,127),t);chain->footswitchHolds(t+setup.holdMs-50);
 check(chain->presetName()==name(0)&&chain->ampChannelGroup()==1,"Hold loaded its preset too soon, or the press did not switch channel");
 chain->footswitchHolds(t+setup.holdMs+10);check(chain->presetName()==name(7),"Hold did not load the switch's preset");
 chain->footswitchMessage(cc(21,0),t+setup.holdMs+100);t+=5000;
 chain->footswitchMessage(cc(20,127),t);chain->footswitchMessage(cc(20,0),t+100);chain->footswitchHolds(t+5000);
 check(chain->presetName()==name(7),"A tap loaded the hold preset");
 chain->footswitchMessage(cc(22,127),t+6000);chain->footswitchHolds(t+9000);
 check(chain->presetName()==name(7)&&chain->ampChannelGroup()==2,"A switch with no preset did more than tap");
 // Learning: the next switch pressed becomes that switch, taken from any other.
 chain->learnFootswitch(2);chain->footswitchMessage(cc(85,0),t);check(chain->footswitchLearning()==2,"A release was learnt");
 chain->footswitchMessage(cc(85,127),t);check(chain->footswitchLearning()==-1&&chain->footswitchSettings().switches[2]==Trigger{Trigger::cc,85},"Switch not learnt");
 chain->learnFootswitch(0);chain->footswitchMessage(cc(85,127),t);
 check(chain->footswitchSettings().switches[0]==Trigger{Trigger::cc,85}&&chain->footswitchSettings().switches[2].kind==Trigger::none,"One message drove two switches");
 // The setup is kept for the next session.
 auto reopened=std::make_unique<ChainProcessor>();reopened->useFootswitchFile(file);
 check(reopened->footswitchSettings().switches[0]==Trigger{Trigger::cc,85}&&reopened->footswitchSettings().hold[3]==name(17)&&reopened->footswitchSettings().presetFor(9)==name(3),"Footswitch setup not kept");
 // A player's own chain can be held too.
 chain->recallPreset(name(7));check(chain->savePreset(chain_presets::directory(root).getChildFile("My Blues.jpchain"),root).wasOk(),"Could not save a test chain");
 chain->recallPreset(name(0));check(chain->recallPreset("My Blues")&&chain->presetName()=="My Blues","Own chain not recalled by name");
 check(!chain->recallPreset("No Such Chain")&&chain->presetName()=="My Blues","A missing preset changed something");
 // LOOPER MODE: B and C together on any bank, or bank 11 (PC 40 to 43,
 // display 040-043). The switches run Lifeblood's looper: A rec, B play/stop,
 // C undo, D the newest loop's pad, with the amp channel untouched. B+C again
 // goes back to the bank before; the pedal keeps its own bank, so its
 // switches play the bank B+C chose until it moves.
 {auto loopSetup=chain->footswitchSettings();loopSetup.switches={{{Trigger::program,0},{Trigger::program,1},{Trigger::program,2},{Trigger::program,3}}};
  loopSetup.setPresetFor(5,name(5));chain->setFootswitchSettings(loopSetup);
  const auto pc=[&](int n,double at){chain->footswitchMessage(juce::MidiMessage::programChange(1,n),at);};
  const auto both=[&](int b,double at){pc(b,at);pc(b+1,at+10);chain->footswitchHolds(at+500);};   // B+C, 10 ms apart as the pedal sends them
  juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;
  const auto run=[&](int blocks){for(int b=0;b<blocks;++b){audio.clear();chain->processBlock(audio,midi);}};
  const auto& view=chain->lifeblood.looper();
  const auto busy=[&]{return view.loop[0].state.load()!=0;};
  const auto idle=[&]{return view.loop[0].state.load()==0;};
  t+=10000;pc(3,t);chain->selectedTab=1;const auto before=chain->presetName();
  // Bank 1: B+C in, channel kept, Lifeblood shown.
  both(1,t+1000);
  check(chain->footswitchLooperMode()&&chain->ampChannelGroup()==3&&chain->selectedTab.load()==0&&chain->presetName()==before,"Bank 1's B+C did not enter looper mode (channel and preset kept, Lifeblood shown)");
  pc(0,t+2000);run(4);check(busy()&&chain->ampChannelGroup()==3,"A in looper mode did not record, or changed the channel");
  pc(2,t+3000);chain->footswitchHolds(t+3050);run(4);check(busy(),"UNDO acted inside the combo window");
  chain->footswitchHolds(t+3200);run(8);check(idle(),"C in looper mode did not undo");
  pc(0,t+4000);run(4);check(busy(),"A in looper mode did not record again");
  pc(3,t+4500);run(8);check(idle(),"D in looper mode did not reach the newest loop");
  pc(0,t+5000);run(4);
  both(1,t+6000);run(8);check(!chain->footswitchLooperMode()&&busy()&&chain->ampChannelGroup()==3,"B+C did not leave looper mode cleanly");
  pc(1,t+7000);check(chain->ampChannelGroup()==1,"After the looper, bank 1's B is not CH1.5");
  // Bank 2 (PC 5 and 6): B+C loads neither chain and goes to the looper;
  // B+C again comes back, and bank 2's B loads its chain.
  chain->recallPreset(name(0));both(5,t+8000);
  check(chain->footswitchLooperMode()&&chain->presetName()==name(0),"Bank 2's B+C did not enter looper mode, or loaded a chain");
  both(5,t+9000);check(!chain->footswitchLooperMode()&&chain->presetName()==name(0),"Bank 2's B+C did not leave looper mode cleanly");
  pc(5,t+10000);chain->footswitchHolds(t+10500);check(chain->presetName()==name(5),"After the looper, bank 2's B did not load its chain");
  // Bank 11 by the pedal is the looper; B+C there hands its switches the bank
  // before (bank 2) until the pedal moves.
  pc(43,t+11000);check(chain->footswitchLooperMode(),"Bank 11 is not the looper");
  both(41,t+12000);check(!chain->footswitchLooperMode(),"B+C on bank 11 did not leave the looper");
  chain->recallPreset(name(0));pc(41,t+13000);chain->footswitchHolds(t+13500);check(chain->presetName()==name(5),"After B+C, bank 11's B did not play bank 2's B");
  pc(37,t+14000);check(!chain->footswitchLooperMode(),"Bank 10 is the looper");pc(43,t+15000);check(chain->footswitchLooperMode(),"Bank 11 after the pedal moved is not the looper");
  chain->lifeblood.loop(lifeblood::Looper::Cmd::Clear);run(4);}
 reopened.reset();chain.reset();root.deleteRecursively();
 std::cout<<"footswitch ok\n";
}
#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
// End to end over CoreMIDI: a virtual pedal named like the Chocolate is found,
// a tap switches the amp and a hold loads the switch's preset.
static void checkFootswitchOverMidi(){
 using chain_footswitch::Trigger;
 auto pedal=juce::MidiOutput::createNewDevice("FootCtrl (virtual test)");
 if(!pedal){std::cout<<"footswitch over MIDI skipped: no CoreMIDI here\n";return;}
 const auto pump=[](double seconds,const std::function<bool()>& done){
  const auto end=juce::Time::getMillisecondCounterHiRes()+seconds*1000;
  while(juce::Time::getMillisecondCounterHiRes()<end&&!done())CFRunLoopRunInMode(kCFRunLoopDefaultMode,0.01,false);
  return done();};
 juce::TemporaryFile scratch;const auto file=scratch.getFile();
 auto chain=std::make_unique<ChainProcessor>();chain->useFootswitchFile(file);
 auto setup=chain->footswitchSettings();setup.hold[3]=chain_presets::factoryTones[size_t(chain_presets::factoryGroupStart[3])].name;
 // Named, so a real pedal plugged into this Mac is never picked instead.
 setup.device="FootCtrl (virtual test)";chain->setFootswitchSettings(setup);
 check(pump(5,[&]{return chain->footswitchConnected()&&chain->footswitchDevice()==setup.device;}),"Complete Chain did not find the FootCtrl pedal");
 // CoreMIDI can drop what is sent the instant a port connects: let it settle.
 pump(.5,[]{return false;});
 // Out of the box: the Chocolate Plus's program changes tap. Even settled, the
 // first message on a new virtual port is now and then lost (about one run in
 // five), so an unanswered tap is pressed again, as a player would.
 const auto tapped=[&]{return chain->ampChannelGroup()==1;};
 for(int press=0;press<3&&!tapped();++press){pedal->sendMessageNow(juce::MidiMessage::programChange(1,1));pump(1,tapped);}
 check(tapped(),"Program change over MIDI did not switch to CH1.5");
 // B then C closer than comboMs is B+C, the looper: tap the next one later, as a foot does.
 pump(.3,[]{return false;});
 // Switches set to momentary CC: taps and holds.
 setup.switches={{{Trigger::cc,20},{Trigger::cc,21},{Trigger::cc,22},{Trigger::cc,23}}};chain->setFootswitchSettings(setup);
 pedal->sendMessageNow(juce::MidiMessage::controllerEvent(1,22,127));pedal->sendMessageNow(juce::MidiMessage::controllerEvent(1,22,0));
 check(pump(2,[&]{return chain->ampChannelGroup()==2;}),"Tap over MIDI did not switch to CH2");
 pedal->sendMessageNow(juce::MidiMessage::controllerEvent(1,23,127));
 check(pump(3,[&]{return chain->presetName()==setup.hold[3];}),"Hold over MIDI did not load the switch's preset");
 pedal->sendMessageNow(juce::MidiMessage::controllerEvent(1,23,0));
 chain.reset();file.deleteFile();
 std::cout<<"footswitch over MIDI ok\n";
}
#endif
// The route: the amp and every Revenant and Spectre pedal in the player's order.
static void checkRouting(){
 using namespace chain_routing;
 check(parse(text(standard))==std::optional<Route>(standard)&&parse(text(before35))==std::optional<Route>(before35),"Route text does not round trip");
 check(!parse("amp,velvet")&&!parse("amp,amp,chorus,flanger,delay,tremolo,wraith,doppel,phantom,banshee")&&!parse("amp,chorus,flanger,delay,velvet,tremolo,wraith,doppel,phantom,fuzz"),"A broken route was accepted");
 check(unpack(pack(before35))==before35&&unpack(0)==standard,"Route packing");
 auto chainOwner=std::make_unique<ChainProcessor>();auto& chain=*chainOwner;
 check(chain.route()==standard,"A new chain is not in the standard order");
 // Saved and recalled with the chain; a chain from before routing, or with a
 // list this build cannot read, opens in the standard order.
 {const Route moved{amp,banshee,doppel,velvet,chorus,phantom,flanger,delay,tremolo,wraith};
  chain.setRoute(moved);juce::MemoryBlock state;chain.getStateInformation(state);
  auto otherOwner=std::make_unique<ChainProcessor>();auto& other=*otherOwner;other.setStateInformation(state.getData(),int(state.getSize()));
  check(other.route()==moved,"The route is not saved with the chain");
  auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));xml->removeAttribute("route");
  juce::MemoryBlock old;juce::AudioProcessor::copyXmlToBinary(*xml,old);other.setStateInformation(old.getData(),int(old.getSize()));
  check(other.route()==standard,"A chain without a route does not open in the standard order");
  xml->setAttribute("route","amp,velvet,nonsense");juce::MemoryBlock bad;juce::AudioProcessor::copyXmlToBinary(*xml,bad);
  other.setRoute(before35);other.setStateInformation(bad.getData(),int(bad.getSize()));
  check(other.route()==standard,"A broken route was recalled");}
 // Spectre's ears wait for whatever is in front of its first pedal.
 chain.setRateAndBufferSizeDetails(48000,128);chain.prepareToPlay(48000,128);
 {juce::AudioBuffer<float> a(2,128);juce::MidiBuffer m;a.clear();
  // A new route is taken up as the chain plays.
  chain.setRoute({doppel,amp,chorus,flanger,delay,velvet,tremolo,wraith,phantom,banshee});chain.processBlock(a,m);
  check(chain.spectreKeyDelay()==chain.lifeblood.getLatencySamples(),"Spectre in front of the amp waits for the amp");
  chain.prepareToPlay(48000,128);chain.setRoute(standard);chain.processBlock(a,m);
  check(chain.spectreKeyDelay()==chain.lifeblood.getLatencySamples()+chain.monolith.getLatencySamples(),"Spectre after the amp does not wait for it");}
 // The standard order, sample for sample, against a serial reference:
 // Lifeblood, a Revenant with only Velvet on, the amp, a second Revenant with
 // Velvet off, Spectre, Aftermath.
 const auto to=[](juce::AudioProcessorValueTreeState& state,const char* id,float v){auto* q=state.getParameter(id);check(q!=nullptr,"No such parameter");q->setValueNotifyingHost(q->convertTo0to1(v));};
 chain.lifeblood.getBypassParameter()->setValueNotifyingHost(0);
 to(chain.monolith.state,"ampChannel",1);
 chain.revenant.getBypassParameter()->setValueNotifyingHost(0);
 for(auto* id:{"velvetOn","chorusOn","delayOn","tremOn","wraithOn"})to(chain.revenant.state,id,1);
 to(chain.revenant.state,"velvetDrive",80);
 chain.spectre.getBypassParameter()->setValueNotifyingHost(0);
 for(auto* id:{"swellOn","shiftOn","filterOn"})to(chain.spectre.state,id,1);to(chain.spectre.state,"swellMode",3);
 chain.setRoute(standard);chain.setAutoLevel(false);chain.prepareToPlay(48000,128);   // the reference has no AUTO LEVEL
 auto lifeOwner=std::make_unique<LifebloodProcessor>(true);auto& life=*lifeOwner;
 auto monoOwner=std::make_unique<MonolithProcessor>(true);auto& mono=*monoOwner;
 auto afterOwner=std::make_unique<AftermathProcessor>(true);auto& after=*afterOwner;
 auto frontOwner=std::make_unique<RevenantProcessor>(true);auto& front=*frontOwner;
 auto backOwner=std::make_unique<RevenantProcessor>(true);auto& back=*backOwner;
 auto specOwner=std::make_unique<SpectreProcessor>(true);auto& spec=*specOwner;
 const std::array<std::pair<juce::AudioProcessor*,int>,6> reference{{{&life,0},{&mono,1},{&after,2},{&front,3},{&back,3},{&spec,4}}};
 for(auto [p,i]:reference){juce::MemoryBlock b;chain.stages[size_t(i)]->getStateInformation(b);p->setStateInformation(b.getData(),int(b.getSize()));}
 for(auto* id:{"chorusOn","flangerOn","delayOn","tremOn","wraithOn"})to(front.state,id,0);
 to(back.state,"velvetOn",0);
 for(auto [p,i]:reference){p->setBusesLayout(chain.stages[size_t(i)]->getBusesLayout());p->setRateAndBufferSizeDetails(48000,128);p->prepareToPlay(48000,128);}
 const int keyDelay=life.getLatencySamples()+mono.getLatencySamples();
 juce::AudioBuffer<float> a(2,128),b(2,128),key(2,128);juce::MidiBuffer m;std::vector<float> heard;double energy=0,difference=0;
 const int inputs=chain.getTotalNumInputChannels();
 for(int block=0;block<250;++block){
  a.clear();for(int j=0;j<128;++j)a.setSample(0,j,.08f*std::sin(float(block*128+j)*.045f)*(std::fmod(float(block*128+j),9000.f)<4000?1.f:.2f));
  b.makeCopyOf(a);
  for(int j=0;j<128;++j)heard.push_back(a.getSample(0,j));
  for(int c=0;c<2;++c)for(int j=0;j<128;++j){const long at=long(heard.size())-128+j-keyDelay;key.setSample(c,j,at>=0?heard[size_t(at)]:0.f);}
  if(inputs>1)for(int j=0;j<128;++j)key.setSample(1,j,0.f);   // a stereo DI's second side is silent here
  chain.processBlock(a,m);
  if(block==0)check(chain.spectreKeyDelay()==keyDelay,"Spectre's ears are not lined up with the amp in front of it");
  life.processBlock(b,m);front.processBlock(b,m);mono.processBlock(b,m);back.processBlock(b,m);spec.processInChain(b,m,&key,false);after.processBlock(b,m);
  for(int c=0;c<2;++c)for(int j=0;j<128;++j){check(std::isfinite(a.getSample(c,j)),"Non-finite audio");difference=std::max(difference,double(std::abs(a.getSample(c,j)-b.getSample(c,j))));energy+=a.getSample(c,j)*a.getSample(c,j);}
 }
 std::cout<<"standard route against its serial reference: largest difference "<<difference<<"\n";
 check(difference<1e-5,"The standard route differs from Velvet, the amp, then the rest");
 check(energy>.001,"Silent routed chain");
 // Moving a pedal while playing dips the sound out and back over 8 ms each
 // way: the new route takes over in the silence, so nothing steps.
 {double settled=0,moving=0;float previous=0;
  const auto play=[&](int blocks,double& largest){for(int k=0;k<blocks;++k){
   a.clear();for(int j=0;j<128;++j)a.setSample(0,j,.08f*std::sin(float(k*128+j)*.031f));
   chain.processBlock(a,m);for(int j=0;j<128;++j){const float y=a.getSample(0,j);largest=std::max(largest,double(std::abs(y-previous)));previous=y;}}};
  play(40,settled);
  chain.setRoute(before35);play(1,moving);check(chain.routePlaying()==standard,"The route changed without dipping out first");
  play(12,moving);
  check(chain.routePlaying()==before35,"The new route never took over");
  play(40,settled);
  std::cout<<"route change: largest step "<<moving<<" (settled "<<settled<<")\n";
  check(moving<=settled*1.05+1e-4,"Changing the route clicks");}
 // Pieces: a block longer than the boards hold is taken in pieces, every
 // stage in step.
 {juce::AudioBuffer<float> big(2,10000);big.clear();for(int j=0;j<10000;++j)big.setSample(0,j,.08f*std::sin(float(j)*.045f));
  chain.processBlock(big,m);bool finite=true;for(int c=0;c<2;++c)for(int j=0;j<10000;++j)finite&=std::isfinite(big.getSample(c,j));
  check(finite,"A long block through the route is not finite");
  // Longer than the key line's second of memory too: Spectre's key is silent
  // for the block, never read past its end.
  const int huge=96000;juce::AudioBuffer<float> longer(2,huge);longer.clear();for(int j=0;j<huge;++j)longer.setSample(0,j,.08f*std::sin(float(j)*.045f));
  chain.processBlock(longer,m);for(int c=0;c<2;++c)for(int j=0;j<huge;++j)finite&=std::isfinite(longer.getSample(c,j));
  check(finite,"A block longer than a second through the route is not finite");}
 std::cout<<"PASS: routing saved, recalled, lined up, serial-exact in the standard order, click-free to change, and long blocks in pieces\n";
}

// AUTO LEVEL: saved with each chain (on for every chain saved before it, and
// every factory chain), learned once from the playing for each set of
// settings and held, so a preset or an amp channel heard before comes in at
// its level with the switch, never riding the notes.
static void checkAutoLevel(){
 const auto factory=[](const char* name){for(int i=0;i<int(chain_presets::factoryTones.size());++i)if(juce::String(chain_presets::factoryTones[size_t(i)].name)==name)return i;throw std::runtime_error("No such factory chain");};
 // What is learned outlives the plugin, in a file of its own.
 {juce::TemporaryFile file(".txt");
  {chain_level::Store a(file.getFile());a.keep(42,-20.5f);a.keep(7,-31.25f);a.save();}
  chain_level::Store b(file.getFile());
  check(b.find(42)==std::optional<float>(-20.5f)&&b.find(7)==std::optional<float>(-31.25f)&&!b.find(8),"Learned levels do not survive the file");}
 auto chainOwner=std::make_unique<ChainProcessor>();auto& chain=*chainOwner;auto& held=chain.aftermath.autoLevel();
 check(chain.autoLevel()&&held.active.load(),"A new chain does not have AUTO LEVEL on");
 for(int i=0;i<int(chain_presets::factoryTones.size());++i)check(chain.applyFactoryPreset(i)&&chain.autoLevel(),"A factory chain opens with AUTO LEVEL off");
 {chain.setAutoLevel(false);juce::MemoryBlock state;chain.getStateInformation(state);
  auto otherOwner=std::make_unique<ChainProcessor>();auto& other=*otherOwner;other.setStateInformation(state.getData(),int(state.getSize()));
  check(!other.autoLevel()&&!other.aftermath.autoLevel().on.load(),"AUTO LEVEL off is not saved with the chain");
  auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));xml->removeAttribute("autoLevel");
  juce::MemoryBlock old;juce::AudioProcessor::copyXmlToBinary(*xml,old);other.setStateInformation(old.getData(),int(old.getSize()));
  check(other.autoLevel(),"A chain saved before AUTO LEVEL does not open with it on");
  chain.setAutoLevel(true);}
 // A recall is one change of settings, not one per parameter it sets; the
 // treadle and the tuner are played, not set; a knob is new settings.
 const auto to=[](juce::AudioProcessorValueTreeState& state,const char* id,float v){auto* q=state.getParameter(id);check(q!=nullptr,"No such parameter");q->setValueNotifyingHost(q->convertTo0to1(v));};
 const int clean=factory("Silver Chorus"),heavy=factory("World Breaker");
 chain.applyFactoryPreset(clean);const int first=held.epoch.load();
 chain.applyFactoryPreset(heavy);check(held.epoch.load()==first+1,"A recall looked its settings up more than once");
 to(chain.spectre.state,"treadle",20);to(chain.revenant.state,"tunerOn",1);chain.updateLevel(false);
 check(held.epoch.load()==first+1,"The treadle or the tuner counted as new settings");
 to(chain.revenant.state,"tunerOn",0);
 // A plucked guitar: a note every half second, low E to high E and round again.
 chain.setRateAndBufferSizeDetails(48000,128);chain.prepareToPlay(48000,128);
 const std::array<double,6> notes{82.41,110.,146.83,196.,246.94,329.63};long long t=0;
 juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;
 const auto play=[&](double seconds){
  double energy=0;const int blocks=int(seconds*48000/128);
  for(int b=0;b<blocks;++b){
   for(int i=0;i<128;++i,++t){
    const double at=double(t%24000)/48000,f=notes[size_t((t/24000)%6)];double x=0;
    for(int h=1;h<=6;++h)x+=std::sin(juce::MathConstants<double>::twoPi*f*h*at)/h;
    const float v=float(.1*x*std::exp(-at/.35));audio.setSample(0,i,v);audio.setSample(1,i,v);   // peaks near -12 dBFS, as a DI
   }
   chain.processBlock(audio,midi);
   for(int c=0;c<2;++c)for(int i=0;i<128;++i)energy+=double(audio.getSample(c,i))*audio.getSample(c,i);
   if(b%32==31)chain.updateLevel(false);   // the plugin's timer
  }
  return 10*std::log10(energy/(blocks*256.)+1e-20);
 };
 // Unknown settings are learned once, in ten seconds of playing.
 chain.applyFactoryPreset(clean);check(!chain.autoLevelKnown(),"A chain nobody has played is already known");
 play(10);chain.updateLevel(false);check(chain.autoLevelKnown(),"AUTO LEVEL did not learn a clean chain in ten seconds");
 const float cleanGain=chain.autoLevelGain();
 chain.applyFactoryPreset(heavy);play(.1);check(std::abs(chain.autoLevelGain())<.5f,"A new chain after a switch did not start at its own level");
 play(10);chain.updateLevel(false);check(chain.autoLevelKnown(),"AUTO LEVEL did not learn a heavy chain in ten seconds");
 const float heavyGain=chain.autoLevelGain();
 std::cout<<"auto level learned: clean "<<cleanGain<<" dB (heard "<<held.loudness.load()<<"), heavy "<<heavyGain<<" dB\n";
 check(cleanGain>heavyGain+6,"AUTO LEVEL did not lift the clean chain against the heavy one");
 // Heard before: at its level with the switch, both ways, and no louder or
 // softer than the other once there.
 chain.applyFactoryPreset(clean);play(.1);check(chain.autoLevelKnown()&&std::abs(chain.autoLevelGain()-cleanGain)<.5f,"A clean chain heard before did not come in at its level");
 const double cleanLoud=play(3);
 chain.applyFactoryPreset(heavy);play(.1);check(chain.autoLevelKnown()&&std::abs(chain.autoLevelGain()-heavyGain)<.5f,"A heavy chain heard before did not come in at its level");
 const double heavyLoud=play(3);
 chain.setAutoLevel(false);play(1);check(std::abs(chain.autoLevelGain())<.2f,"AUTO LEVEL off still moves the level");
 const double heavyOff=play(3);chain.applyFactoryPreset(clean);chain.setAutoLevel(false);play(1);const double cleanOff=play(3);
 std::cout<<"auto level: clean "<<cleanGain<<" dB, heavy "<<heavyGain<<" dB; clean against heavy "<<cleanLoud-heavyLoud<<" dB on, "<<cleanOff-heavyOff<<" dB off\n";
 check(std::abs(cleanLoud-heavyLoud)<3&&std::abs(cleanOff-heavyOff)>std::abs(cleanLoud-heavyLoud)+6,"AUTO LEVEL does not bring a clean and a heavy chain together");
 // The amp's own channel switch: each channel learned once, then back at its level at once.
 chain.applyFactoryPreset(clean);chain.setAutoLevel(true);play(.5);
 chain.setAmpChannel(3);play(.1);check(!chain.autoLevelKnown()&&std::abs(chain.autoLevelGain())<.5f,"A new amp channel did not start at its own level");
 play(10);chain.updateLevel(false);check(chain.autoLevelKnown(),"AUTO LEVEL did not learn an amp channel");const float ch3=chain.autoLevelGain();
 chain.setAmpChannel(0);play(.1);check(chain.autoLevelKnown()&&std::abs(chain.autoLevelGain()-cleanGain)<.5f,"Switching back to a channel heard before did not bring its level");
 chain.setAmpChannel(3);play(.1);check(chain.autoLevelKnown()&&std::abs(chain.autoLevelGain()-ch3)<.5f,"Switching to a channel heard before did not bring its level");
 // A knob turned is new settings, but the level it had is kept until heard.
 chain.setAmpChannel(0);play(.1);to(chain.monolith.state,"drive",chain.monolith.state.getParameter("drive")->convertFrom0to1(chain.monolith.state.getParameter("drive")->getValue())+1);
 chain.updateLevel(false);play(.2);check(!chain.autoLevelKnown()&&std::abs(chain.autoLevelGain()-cleanGain)<.5f,"A knob turned dropped the level it had");
 // A custom IR, or a MODE away from Quality, changes the loudness with no knob
 // moved: each is part of what AUTO LEVEL knows the settings by.
 {auto plainOwner=std::make_unique<ChainProcessor>();auto& plain=*plainOwner;const auto before=plain.settingsPrint();
  check(plain.settingsPrint()==before,"AUTO LEVEL's print is not steady");
  juce::TemporaryFile irFile(".wav");
  {juce::WavAudioFormat wav;std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(irFile.getFile()),48000,1,24,{},0));
   juce::AudioBuffer<float> ir(1,2048);ir.clear();ir.setSample(0,0,1.f);ir.setSample(0,40,.4f);check(writer!=nullptr&&writer->writeFromAudioSampleBuffer(ir,0,2048),"Could not write a test IR");}
  check(plain.monolith.loadIR(0,irFile.getFile()).wasOk(),"The test IR did not load");
  const auto withIr=plain.settingsPrint();check(withIr!=before,"A custom IR left AUTO LEVEL's print as it was");
  const int mode=monolith::engineMode();monolith::engineModeStore().store(monolith::BalancedMode);
  check(plain.settingsPrint()!=withIr,"MODE left AUTO LEVEL's print as it was");
  monolith::engineModeStore().store(mode);check(plain.settingsPrint()==withIr,"Putting MODE back did not put the print back");}
 std::cout<<"PASS: AUTO LEVEL saved with each chain and on for every older one, learned once per preset and amp channel, at its level with the switch, held through the notes\n";
}
int main(int argc,char** argv){juce::ScopedJuceInitialiser_GUI gui;try{
 // Maintenance, not a check: write every factory chain back out as the
 // current version loads it (old ECHO and SPACE moved onto Revenant, Wraith's
 // test-build MIX and LEVEL folded into its one MIX).
 if(argc>2&&juce::String(argv[1])=="--rewrite-factory-presets"){
  const juce::File folder(argv[2]);
  for(int i=0;i<int(chain_presets::factoryTones.size());++i){
   auto chain=std::make_unique<ChainProcessor>();check(chain->applyFactoryPreset(i),"Factory preset failed to load");
   juce::MemoryBlock b;chain->getStateInformation(b);
   check(folder.getChildFile(chain_presets::factoryTones[size_t(i)].file).replaceWithData(b.getData(),b.getSize()),"Could not write factory preset");
   std::cout<<"rewrote "<<chain_presets::factoryTones[size_t(i)].file<<"\n";
  }
  return 0;
 }
 checkAudioSetup(argc>1?argv[1]:nullptr);
 checkHardwareInputs();
 checkFootswitch();
 checkRouting();
 checkAutoLevel();
 #if JUCE_MAC
 checkFootswitchOverMidi();
 #endif
 // Match the host: processors contain large DSP buffers and live on the heap.
 // Stacking every test instance overflowed the default Windows thread stack.
 {
  auto tones=std::make_unique<ChainProcessor>();tones->setRateAndBufferSizeDetails(48000,128);tones->prepareToPlay(48000,128);
  std::set<juce::String> unique;
  const auto groupOf=[](int i){int g=0;while(i>=chain_presets::factoryGroupStart[size_t(g)+1])++g;return g;};
  // Every factory chain is a real four-plugin state, so its channel comes out
  // of the data itself: the table only says which menu group it belongs to.
  for(int i=0;i<int(chain_presets::factoryTones.size());++i){const int g=groupOf(i);auto b=tones->factoryPresetData(i);
   check(b.getSize()>1024,"Factory preset is missing its embedded chain");
   check(chain_presets::category(b)==g,"Factory preset in wrong channel category");
   {auto root=juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));
    check(root!=nullptr&&root->getStringAttribute("name")==chain_presets::factoryTones[size_t(i)].name,"Factory preset kept the name it was saved under");
    // Chains saved before Spectre carry four plugins (schema 2); the ones saved since, five (schema 3).
    const int schema=root->getIntAttribute("schema");check(schema==2||schema==3,"Factory chain is not an effect chain of schema 2 or 3");
    int stages=0;for(auto* e=root->getFirstChildElement();e;e=e->getNextElement())++stages;check(stages==schema+2,"Factory preset does not carry all its plugins");
    for(auto* e=root->getFirstChildElement();e;e=e->getNextElement())if(e->getIntAttribute("id")==0){juce::MemoryBlock stage;stage.fromBase64Encoding(e->getAllSubText());auto xml=juce::AudioProcessor::getXmlFromBinary(stage.getData(),int(stage.getSize()));
     check(xml&&xml->getIntAttribute("schema")>=4,"Factory chain predates the looper; rewrite it with --rewrite-factory-presets");}}
   check(unique.insert(juce::SHA256(b).toHexString()).second,"Duplicate factory preset");check(tones->applyFactoryPreset(i),"Factory preset failed to load");
   check(int(tones->monolith.state.getRawParameterValue("ampChannel")->load())==chain_presets::channelChoices[size_t(g)],"Factory channel did not restore");
   juce::MemoryBlock recalled;tones->getStateInformation(recalled);check(chain_presets::category(recalled)==g,"Recall changed channel category");
   // A shipped chain is only worth shipping if it arrives as it was saved. The
   // synthesised tones could not drift, because there was nothing to drift from;
   // a real embedded state can lose a stage, a plugin or a single knob in silence.
   {const auto values=[](const juce::MemoryBlock& blob){std::map<juce::String,double> out;
     auto root=juce::AudioProcessor::getXmlFromBinary(blob.getData(),int(blob.getSize()));
     if(root)for(auto* e=root->getFirstChildElement();e;e=e->getNextElement()){
      juce::MemoryBlock state;if(!state.fromBase64Encoding(e->getAllSubText()))continue;
      auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));if(!xml)continue;
      const auto prefix=e->getStringAttribute("id")+"/";
      for(auto* c=xml->getFirstChildElement();c;c=c->getNextElement())if(c->hasAttribute("id")&&c->hasAttribute("value"))out[prefix+c->getStringAttribute("id")]=c->getDoubleAttribute("value");
     }return out;};
    const auto saved=values(b),live=values(recalled);int compared=0;
    check(saved.size()>200,"Factory chain carries too few parameters to be a real chain");
    for(const auto& [id,value]:saved){auto found=live.find(id);check(found!=live.end(),"Factory preset dropped a parameter on recall");
     if(found!=live.end()){check(std::abs(found->second-value)<=1e-4*std::max(1.0,std::abs(value)),"Factory preset recalled a different value");++compared;}}
    check(compared==int(saved.size()),"Factory preset did not recall every parameter");}
   {juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;double energy=0;
    for(int block=0;block<200;++block){for(int c=0;c<2;++c)for(int n=0;n<128;++n)audio.setSample(c,n,.08f*std::sin(float(block*128+n)*.0576f));tones->processBlock(audio,midi);for(int c=0;c<2;++c)for(int n=0;n<128;++n){const auto v=audio.getSample(c,n);check(std::isfinite(v)&&std::abs(v)<2,"Factory preset produced unsafe output");energy+=v*v;}}
    check(energy>1e-7,"Factory preset silent");
   }
  }
  check(!tones->applyFactoryPreset(int(chain_presets::factoryTones.size()))&&!tones->applyFactoryPreset(-1),"Out of range factory index accepted");
  std::cout<<"PASS: "<<chain_presets::factoryTones.size()<<" distinct full-chain factory presets, channel categories, recall and bounded audio\n";
 }
 // Chains saved before the looper: Lifeblood's ECHO and SPACE move onto
 // Revenant's DELAY and WRAITH at matching levels, but never over a Revenant
 // pedal in use and never into a Revenant set up and then switched off.
 {
  const auto set=[](juce::AudioProcessorValueTreeState& s,const char* id,float v){auto* p=s.getParameter(id);p->setValueNotifyingHost(p->convertTo0to1(v));};
  const auto old=[](const std::function<void(ChainProcessor&)>& setup,int schema){
   auto source=std::make_unique<ChainProcessor>();setup(*source);juce::MemoryBlock bytes;source->getStateInformation(bytes);
   auto root=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
   for(auto* e=root->getFirstChildElement();e;e=e->getNextElement())if(e->getIntAttribute("id")==0){
    juce::MemoryBlock stage;stage.fromBase64Encoding(e->getAllSubText());auto xml=juce::AudioProcessor::getXmlFromBinary(stage.getData(),int(stage.getSize()));
    xml->setAttribute("schema",schema);juce::MemoryBlock rewritten;juce::AudioProcessor::copyXmlToBinary(*xml,rewritten);
    e->deleteAllTextElements();e->addTextElement(rewritten.toBase64Encoding());}
   juce::MemoryBlock out;juce::AudioProcessor::copyXmlToBinary(*root,out);
   auto loaded=std::make_unique<ChainProcessor>();loaded->setStateInformation(out.getData(),int(out.getSize()));return loaded;};
  const auto near=[](ChainProcessor& c,const char* id,float expected){return std::abs(c.revenant.state.getRawParameterValue(id)->load()-expected)<.06f;};
  // Both into a Revenant that was never used: it wakes with them.
  auto moved=old([&](ChainProcessor& c){auto& l=c.lifeblood.state;set(l,"delayOn",1);set(l,"delayMix",5);set(l,"time",250);set(l,"feedback",40);set(l,"tone",3000);set(l,"echoType",1);
   set(l,"spaceOn",1);set(l,"space",10);set(l,"reverbType",2);set(l,"duck",60);},3);
  check(near(*moved,"delayOn",1)&&near(*moved,"delayTime",250)&&near(*moved,"delayFeedback",40)&&near(*moved,"delayTone",3000)&&near(*moved,"delayMode",2)&&near(*moved,"delaySync",0),"Old ECHO did not become Revenant's DELAY");
  check(near(*moved,"delayMix",14.8f),"Old ECHO level not kept");
  check(near(*moved,"wraithOn",1)&&near(*moved,"wraithMode",2)&&near(*moved,"wraithDecay",3.22f)&&near(*moved,"wraithTone",42)&&near(*moved,"wraithBloom",0)&&near(*moved,"wraithShimmer",0)&&near(*moved,"wraithDuck",1),"Old SPACE did not become WRAITH");
  check(near(*moved,"wraithLevel",23.66f),"Old SPACE level not kept");
  check(near(*moved,"bypass",0),"Revenant stayed asleep under moved ambience");
  // A switched-off Revenant with a pedal set up is the player's choice.
  auto asleep=old([&](ChainProcessor& c){set(c.lifeblood.state,"spaceOn",1);set(c.lifeblood.state,"space",6);set(c.revenant.state,"delayOn",1);},3);
  check(near(*asleep,"bypass",1)&&near(*asleep,"wraithOn",0),"Ambience moved into a switched-off Revenant");
  // A DELAY in use keeps its own settings; SPACE still finds WRAITH free.
  auto busy=old([&](ChainProcessor& c){auto& l=c.lifeblood.state;set(l,"delayOn",1);set(l,"delayMix",5);set(l,"spaceOn",1);set(l,"space",3);
   set(c.revenant.state,"bypass",0);set(c.revenant.state,"delayOn",1);set(c.revenant.state,"delayTime",600);},3);
  check(near(*busy,"delayTime",600)&&near(*busy,"wraithOn",1)&&near(*busy,"wraithMode",0)&&near(*busy,"wraithDecay",.75f)&&near(*busy,"wraithLevel",10.58f),"Busy DELAY overwritten or SPACE lost");
  // A chain saved by this version is never migrated, whatever the retired values say.
  auto current=old([&](ChainProcessor& c){set(c.lifeblood.state,"spaceOn",1);set(c.lifeblood.state,"space",8);},4);
  check(near(*current,"wraithOn",0)&&near(*current,"bypass",1),"Current chain migrated");
  std::cout<<"PASS: old ECHO and SPACE move onto Revenant at matching levels, never over a pedal in use\n";
 }
 // The looper lands every loop on the grid on both sides of the amp. A
 // bypassed Chain is a pure delay, so what a note 1000 samples into the bar
 // sounds like must come back at exactly that point of every later pass:
 // 100 BPM, the default eight-beat count-in (230400 samples) and one bar
 // (115200). The loop point is latched while loops exist, and Revenant
 // keeps its own tempo under them: the boards' tempos are independent.
 for(const float point:{1.f,0.f}){
  auto loopOwner=std::make_unique<ChainProcessor>();auto& lc=*loopOwner;lc.setRateAndBufferSizeDetails(48000,128);lc.prepareToPlay(48000,128);
  const auto choose=[&](const char* id,float v){auto* p=lc.lifeblood.state.getParameter(id);p->setValueNotifyingHost(p->convertTo0to1(v));};
  choose("loopBars",0);choose("loopCount",1);choose("loopTempo",100);choose("loopClick",0);choose("loopPoint",point);
  juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;std::vector<float> out(48000*10,0);
  lc.revenant.setTempo(90);
  audio.clear();lc.processBlockBypassed(audio,midi);check(std::abs(lc.revenant.liveBpm.load()-90.f)<.01f,"Revenant lost its own tempo");
  // Pressed before the second block: the count-in starts at its first sample.
  lc.lifeblood.loop(lifeblood::Looper::Cmd::RecPlay);const size_t note=128+230400+1000;
  for(size_t at=128;at<out.size();at+=128){audio.clear();if(at<=note&&note<at+128)audio.setSample(0,int(note-at),1);
   lc.processBlockBypassed(audio,midi);for(int i=0;i<128;++i)out[at+size_t(i)]=audio.getSample(0,i);
   if(at==128)check(lc.lifeblood.looperAfterAmp()==(point>.5f),"Loop point not taken");
   if(at==256)check(lc.lifeblood.holdingLoops()&&std::abs(lc.revenant.liveBpm.load()-90.f)<.01f,"Revenant followed the loops' tempo instead of its own");
   if(at==128*1600)choose("loopPoint",1-point);}
  const size_t heard=note+size_t(lc.getLatencySamples());double peak=0;
  for(size_t i=heard-900;i<heard+900;++i)peak=std::max(peak,double(std::abs(out[i])));check(peak>.1,"Bypassed Chain did not pass the note");
  for(size_t pass:{note+115200,note+230400}){double error=0;
   for(size_t d=0;d<1800;++d)error=std::max(error,double(std::abs(out[pass-900+d]-out[heard-900+d])));check(error<1e-4*peak,"Loop did not land on the grid");}
  check(lc.lifeblood.looperAfterAmp()==(point>.5f),"Loop point moved under held loops");
  check(lc.getTailLengthSeconds()==3600.,"Chain tail ended under held loops");
  lc.lifeblood.loop(lifeblood::Looper::Cmd::Clear);for(int b=0;b<2;++b){audio.clear();lc.processBlockBypassed(audio,midi);}
  check(!lc.lifeblood.holdingLoops()&&std::abs(lc.revenant.liveBpm.load()-90.f)<.01f,"CLEAR changed Revenant's tempo");
 }
 std::cout<<"PASS: looper on the grid before and after the amp, latched loop point, Revenant on its own tempo under the loops\n";
 TestPlayHead head;
 auto chainOwner=std::make_unique<ChainProcessor>();auto& chain=*chainOwner;chain.setPlayHead(&head);
 std::set<juce::String> ids;
 for(auto* p:chain.getParameters()){auto* named=dynamic_cast<juce::AudioProcessorParameterWithID*>(p);check(named&&ids.insert(named->paramID).second,"Duplicate or missing automation identity");}
 check(ids.count("monolith.drive")==1&&ids.count("lifeblood.bypass")==1&&ids.count("aftermath.bypass")==1,"Missing stage automation");
 for(auto* p:chain.getParameters())if(dynamic_cast<juce::AudioProcessorParameterWithID*>(p)->paramID=="monolith.drive")p->setValueNotifyingHost(.35f);
 check(std::abs(chain.monolith.state.getParameter("drive")->getValue()-.35f)<1e-6,"Host automation did not reach real processor");
 chain.lifeblood.getBypassParameter()->setValueNotifyingHost(1);chain.selectedTab=2;
 juce::MemoryBlock saved;chain.getStateInformation(saved);auto recalledOwner=std::make_unique<ChainProcessor>();auto& recalled=*recalledOwner;recalled.setStateInformation(saved.getData(),int(saved.getSize()));
 check(recalled.lifeblood.getBypassParameter()->getValue()==1&&recalled.selectedTab==2,"Whole chain state lost bypass or tab");
 check(std::abs(recalled.monolith.state.getParameter("drive")->getValue()-.35f)<1e-6,"Whole chain state lost amp settings");

 // Portable chain saves must also be usable in each independent plugin.
 const auto temp=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("jedipalm-chain-check-"+juce::Uuid().toString());
 struct Cleanup {juce::File folder;~Cleanup(){folder.deleteRecursively();}} cleanup{temp};
 {
  auto catalogTest=std::make_unique<ChainProcessor>();
  for(int group=0;group<4;++group){catalogTest->applyFactoryPreset(chain_presets::factoryGroupStart[size_t(group)]);auto external=temp.getChildFile("export-"+juce::String(group)+".jpchain");auto isolated=temp.getChildFile("catalog-test");check(catalogTest->savePreset(external,isolated).wasOk(),"Categorized save failed");auto stored=chain_presets::directory(isolated).getChildFile(chain_presets::categories[size_t(group)]).getChildFile(external.getFileName());check(stored.existsAsFile(),"Saved chain missing from channel category");juce::MemoryBlock data;stored.loadFileAsData(data);check(chain_presets::category(data)==group,"Saved chain categorized incorrectly");}
 }
 auto library=temp.getChildFile("library"),master=temp.getChildFile("Glass Cathedral.jpchain");
 chain.lifeblood.state.getParameter("warmth")->setValueNotifyingHost(.63f);
 chain.aftermath.state.getParameter("makeup")->setValueNotifyingHost(.25f);
 check(chain.savePreset(master,library).wasOk(),"Could not save chain and plugin libraries");
 check(chain.presetName()=="Glass Cathedral"&&chain.lifeblood.getUserPresetName()=="Glass Cathedral"&&chain.monolith.currentPresetName()=="Glass Cathedral"&&chain.aftermath.getUserPresetName()=="Glass Cathedral","Save did not select same name in all plugins");
 const auto folders=chain_presets::folders(library);const std::array<const char*,3> extensions{"lifeblood","monolith","aftermath"};
 auto importedLifeOwner=std::make_unique<LifebloodProcessor>();auto& importedLife=*importedLifeOwner;
 auto importedMonoOwner=std::make_unique<MonolithProcessor>();auto& importedMono=*importedMonoOwner;
 auto importedAfterOwner=std::make_unique<AftermathProcessor>();auto& importedAfter=*importedAfterOwner;
 std::array<juce::AudioProcessor*,3> imported{&importedLife,&importedMono,&importedAfter};
 for(size_t i=0;i<3;++i){juce::MemoryBlock data;check(folders[i].getChildFile("Glass Cathedral."+juce::String(extensions[i])).loadFileAsData(data),"Missing individual preset file");imported[i]->setStateInformation(data.getData(),int(data.getSize()));}
 check(importedLife.getUserPresetName()=="Glass Cathedral"&&importedMono.currentPresetName()=="Glass Cathedral"&&importedAfter.getUserPresetName()=="Glass Cathedral","Independent plugins lost chain preset name");
 check(std::abs(importedLife.state.getParameter("warmth")->getValue()-.63f)<.001&&std::abs(importedMono.state.getParameter("drive")->getValue()-.35f)<.001&&std::abs(importedAfter.state.getParameter("makeup")->getValue()-.25f)<.001,"Individual preset settings differ from chain");
 check(library.deleteRecursively(),"Could not reset test library");
 chain.lifeblood.state.getParameter("warmth")->setValueNotifyingHost(.1f);chain.monolith.state.getParameter("drive")->setValueNotifyingHost(.9f);chain.aftermath.state.getParameter("makeup")->setValueNotifyingHost(.9f);
 check(chain.loadPreset(master,library).wasOk(),"Portable chain import failed");
 for(size_t i=0;i<3;++i)check(folders[i].getChildFile("Glass Cathedral."+juce::String(extensions[i])).existsAsFile(),"Import did not recreate individual preset");
 // Loading it again from the library leaves a plugin preset of the same name
 // that the player has since saved as it is, and puts back one since lost.
 {const auto own=folders[0].getChildFile("Glass Cathedral."+juce::String(extensions[0])),lost=folders[2].getChildFile("Glass Cathedral."+juce::String(extensions[2]));
  juce::MemoryBlock kept;check(own.loadFileAsData(kept),"No individual preset to keep");own.replaceWithText("the player's own preset");check(lost.deleteFile(),"Could not lose a preset");
  const auto shelved=chain_presets::matching("Glass Cathedral",library);check(shelved.size()==1,"The import was not filed in the library");
  check(chain.loadPreset(shelved[0],library).wasOk(),"A chain from the library did not load");
  check(own.loadFileAsString()=="the player's own preset","Loading a chain from the library overwrote a plugin preset of the same name");
  check(lost.existsAsFile(),"Loading a chain from the library did not put back a lost plugin preset");
  check(own.replaceWithData(kept.getData(),kept.getSize()),"Could not restore the preset");}
 check(std::abs(chain.lifeblood.state.getParameter("warmth")->getValue()-.63f)<.001&&std::abs(chain.monolith.state.getParameter("drive")->getValue()-.35f)<.001&&std::abs(chain.aftermath.state.getParameter("makeup")->getValue()-.25f)<.001,"Chain import failed to restore all settings");
 auto blocked=temp.getChildFile("blocked");blocked.replaceWithText("Not a directory");auto failedMaster=temp.getChildFile("Must Not Save.jpchain");
 check(chain.savePreset(failedMaster,blocked).failed()&&!failedMaster.exists()&&chain.presetName()=="Glass Cathedral","Failed save changed preset or left master file");
 juce::MemoryBlock before,afterSave;master.loadFileAsData(before);check(chain.savePreset(master,blocked).failed(),"Blocked library unexpectedly saved");master.loadFileAsData(afterSave);check(before==afterSave,"Failed save damaged existing master");
 auto bad=temp.getChildFile("Invalid.jpchain");bad.replaceWithText("broken");check(chain.loadPreset(bad,library).failed()&&chain.presetName()=="Glass Cathedral","Invalid import changed active preset");
 {
  // One name is one chain. Saving on one channel and then again on another used
  // to file a second copy under the new channel and leave the first behind, so
  // the menu listed the same name twice and ticked both.
  auto twice=std::make_unique<ChainProcessor>();auto isolated=temp.getChildFile("same-name");
  twice->applyFactoryPreset(0);
  check(twice->savePreset(temp.getChildFile("Same Name.jpchain"),isolated).wasOk(),"First categorized save failed");
  const auto first=chain_presets::matching("Same Name",isolated);
  check(first.size()==1&&first[0].getParentDirectory().getFileName()==chain_presets::categories[0],"First save not filed under its channel");
  twice->applyFactoryPreset(chain_presets::factoryGroupStart[2]);
  check(twice->savePreset(temp.getChildFile("Same Name.jpchain"),isolated,true).wasOk(),"Second categorized save failed");
  const auto after=chain_presets::matching("Same Name",isolated);
  check(after.size()==1,"Saving the same name on another channel left a duplicate");
  check(after[0].getParentDirectory().getFileName()==chain_presets::categories[2],"Replaced chain not filed under its new channel");
  juce::MemoryBlock kept;after[0].loadFileAsData(kept);check(chain_presets::category(kept)==2,"Replaced chain kept the old channel");
  // The library reads each chain's channel once per version of its file.
  {const auto probe=temp.getChildFile("Channel Probe.jpchain");
   const auto clean=twice->factoryPresetData(chain_presets::factoryGroupStart[0]),heavy=twice->factoryPresetData(chain_presets::factoryGroupStart[2]);
   check(probe.replaceWithData(clean.getData(),clean.getSize())&&chain_presets::categoryOf(probe)==0&&chain_presets::categoryOf(probe)==0,"A saved chain's channel was misread");
   check(probe.replaceWithData(heavy.getData(),heavy.getSize())&&probe.setLastModificationTime(juce::Time::getCurrentTime()+juce::RelativeTime::seconds(5))&&chain_presets::categoryOf(probe)==2,"A chain saved over in another channel kept the old one");
   probe.deleteFile();check(chain_presets::categoryOf(probe)<0,"A deleted chain kept its channel");}
  // Without the caller confirming, nothing existing is removed.
  twice->applyFactoryPreset(0);
  check(twice->savePreset(temp.getChildFile("Same Name.jpchain"),isolated).wasOk(),"Unconfirmed save failed");
  check(chain_presets::matching("Same Name",isolated).size()==2,"Unconfirmed save removed an existing chain");
 }
 std::cout<<"PASS: same-named individual presets, portable import, independent plugin recall, failed-save protection and one chain per name\n";
 {
  juce::MemoryBlock modern;chain.getStateInformation(modern);auto xml=juce::AudioProcessor::getXmlFromBinary(modern.getData(),int(modern.getSize()));
  // A 3.1 chain (schema 2, four stages) loads with Spectre switched off.
  {auto four=juce::AudioProcessor::getXmlFromBinary(modern.getData(),int(modern.getSize()));four->setAttribute("schema",2);
   for(auto* e=four->getFirstChildElement();e;){auto* next=e->getNextElement();if(e->getIntAttribute("id")==4)four->removeChildElement(e,true);e=next;}
   juce::MemoryBlock older;juce::AudioProcessor::copyXmlToBinary(*four,older);
   chain.spectre.getBypassParameter()->setValueNotifyingHost(0);chain.setStateInformation(older.getData(),int(older.getSize()));
   check(chain.spectre.getBypassParameter()->getValue()==1,"A four-stage chain did not leave Spectre off");}
  xml->setAttribute("schema",1);for(auto* e=xml->getFirstChildElement();e;){auto* next=e->getNextElement();if(e->getIntAttribute("id")>=3)xml->removeChildElement(e,true);e=next;}
  juce::MemoryBlock legacy;juce::AudioProcessor::copyXmlToBinary(*xml,legacy);
  chain.revenant.getBypassParameter()->setValueNotifyingHost(0);chain.setStateInformation(legacy.getData(),int(legacy.getSize()));
  check(chain.revenant.getBypassParameter()->getValue()==1,"Old three-stage preset did not bypass Revenant");
  auto oldPreset=temp.getChildFile("Legacy Chain.jpchain");oldPreset.replaceWithData(legacy.getData(),legacy.getSize());check(chain.loadPreset(oldPreset,library).wasOk(),"Old preset import rejected");
  chain.revenant.state.getParameter("delaySync")->setValueNotifyingHost(1);chain.selectedTab=3;
  chain.spectre.state.getParameter("swellMode")->setValueNotifyingHost(chain.spectre.state.getParameter("swellMode")->convertTo0to1(4));
  juce::MemoryBlock four;chain.getStateInformation(four);recalled.setStateInformation(four.getData(),int(four.getSize()));
  check(recalled.selectedTab==3&&recalled.revenant.state.getRawParameterValue("delaySync")->load()==1,"Fourth tab or Revenant state lost");
  check(juce::roundToInt(recalled.spectre.state.getRawParameterValue("swellMode")->load())==4,"Spectre's state lost in the chain");
  check(chain.savePreset(master,library).wasOk()&&chain_presets::folders(library)[3].getChildFile("Glass Cathedral.revenant").existsAsFile(),"Revenant preset not exported");
  check(chain_presets::folders(library)[4].getChildFile("Glass Cathedral.jpspc").existsAsFile(),"Spectre preset not exported");
 }
 {
  // A chain the instrument made (schema 4) passes through the effect with
  // its GUITAR untouched, and the effect's own chains stay schema 3.
  auto carrier=std::make_unique<ChainProcessor>();
  juce::MemoryBlock base;carrier->getStateInformation(base);
  auto xml=juce::AudioProcessor::getXmlFromBinary(base.getData(),int(base.getSize()));
  check(xml&&xml->getIntAttribute("schema")==3,"The effect's own chain is not schema 3");
  juce::XmlElement guitar("GUITAR");guitar.setAttribute("schema",1);guitar.setAttribute("zones","10,30,40,60,90,120");
  juce::MemoryBlock guitarState;juce::AudioProcessor::copyXmlToBinary(guitar,guitarState);
  xml->setAttribute("schema",4);
  auto* sixth=xml->createNewChildElement("STAGE");sixth->setAttribute("id",5);sixth->addTextElement(guitarState.toBase64Encoding());
  juce::MemoryBlock six;juce::AudioProcessor::copyXmlToBinary(*xml,six);
  const auto written=[&]{juce::MemoryBlock b;carrier->getStateInformation(b);return juce::AudioProcessor::getXmlFromBinary(b.getData(),int(b.getSize()));};
  const auto carries=[&]{auto again=written();juce::String kept;
   for(auto* e=again?again->getFirstChildElement():nullptr;e;e=e->getNextElement())if(e->getIntAttribute("id")==5)kept=e->getAllSubText();
   return again&&again->getIntAttribute("schema")==4&&kept==guitarState.toBase64Encoding();};
  carrier->setStateInformation(six.getData(),int(six.getSize()));
  check(carries(),"The effect dropped an instrument chain's GUITAR");
  auto file=temp.getChildFile("Instrument Chain.jpchain");file.replaceWithData(six.getData(),six.getSize());
  check(carrier->loadPreset(file,library).wasOk(),"The effect's library rejected an instrument chain");
  carrier->setStateInformation(base.getData(),int(base.getSize()));
  check(written()->getIntAttribute("schema")==3,"An effect chain kept a GUITAR it never had");
  // A schema 4 chain missing its GUITAR is refused, leaving what was loaded.
  carrier->setStateInformation(six.getData(),int(six.getSize()));
  xml->removeChildElement(sixth,true);juce::MemoryBlock broken;juce::AudioProcessor::copyXmlToBinary(*xml,broken);
  carrier->setStateInformation(broken.getData(),int(broken.getSize()));
  check(carries(),"A schema 4 chain without its GUITAR replaced the loaded chain");
 }
 std::cout<<"PASS: an instrument chain passes through the effect with its GUITAR\n";
 chain.lifeblood.getBypassParameter()->setValueNotifyingHost(0);
 chain.setRateAndBufferSizeDetails(48000,128);chain.prepareToPlay(48000,128);
 check(chain.getLatencySamples()==chain.lifeblood.getLatencySamples()+chain.monolith.getLatencySamples()+chain.aftermath.getLatencySamples()+chain.revenant.getLatencySamples()+chain.spectre.getLatencySamples(),"Wrong total latency");
 for(int channel=1;channel<4;++channel)check(chain.monolith.captureReady(channel),"Captured amp model not linked");
 for(int value:{1,2,3}){auto* channel=chain.monolith.state.getParameter("ampChannel");channel->setValueNotifyingHost(channel->convertTo0to1(float(value)));juce::MemoryBlock state;chain.getStateInformation(state);recalled.setStateInformation(state.getData(),int(state.getSize()));check(recalled.monolith.state.getRawParameterValue("ampChannel")->load()==float(value),"Chain lost new channel selection");}
 // Exercise the clean capture through the complete chain against the serial reference.
 chain.monolith.state.getParameter("ampChannel")->setValueNotifyingHost(1.f/3.f);
 // Enable real Revenant processing before checking the complete serial route.
 chain.revenant.getBypassParameter()->setValueNotifyingHost(0);
 chain.revenant.state.getParameter("delayOn")->setValueNotifyingHost(1);
 chain.revenant.state.getParameter("tremOn")->setValueNotifyingHost(1);
 chain.revenant.state.getParameter("velvetOn")->setValueNotifyingHost(1);
 // And Spectre after it, with its ears on the DI: DOPPEL, PHANTOM's wah on AUTO PICK, BANSHEE's HALO.
 {auto& sp=chain.spectre.state;const auto to=[&](const char* id,float v){auto* q=sp.getParameter(id);q->setValueNotifyingHost(q->convertTo0to1(v));};
  chain.spectre.getBypassParameter()->setValueNotifyingHost(0);to("swellOn",1);to("shiftOn",1);to("filterOn",1);to("filterWah",1);to("autoSource",2);to("autoShape",3);to("swellMode",3);to("treadle",60);}
 // A separate serial chain is the reference: exact same engines, states, layouts.
 // The reference stages are built the way the chain builds its own: hosted in the Chain.
 auto lifeOwner=std::make_unique<LifebloodProcessor>(true);auto& life=*lifeOwner;
 auto monoOwner=std::make_unique<MonolithProcessor>(true);auto& mono=*monoOwner;
 auto afterOwner=std::make_unique<AftermathProcessor>(true);auto& after=*afterOwner;
 auto revOwner=std::make_unique<RevenantProcessor>(true);auto& rev=*revOwner;
 auto specOwner=std::make_unique<SpectreProcessor>(true);auto& spec=*specOwner;
 std::array<juce::AudioProcessor*,ChainProcessor::stageCount> reference{&life,&mono,&after,&rev,&spec};
 for(size_t i=0;i<reference.size();++i){juce::MemoryBlock b;chain.stages[i]->getStateInformation(b);reference[i]->setStateInformation(b.getData(),int(b.getSize()));reference[i]->setBusesLayout(chain.stages[i]->getBusesLayout());reference[i]->setRateAndBufferSizeDetails(48000,128);reference[i]->prepareToPlay(48000,128);reference[i]->setPlayHead(&head);}
 // The reference runs each board whole, in its own order, after the amp: the
 // chain is routed the same way for it.
 chain.setRoute({chain_routing::amp,chain_routing::velvet,chain_routing::chorus,chain_routing::flanger,chain_routing::delay,chain_routing::tremolo,chain_routing::wraith,chain_routing::doppel,chain_routing::phantom,chain_routing::banshee});
 chain.setAutoLevel(false);   // the stages on their own have no AUTO LEVEL
 chain.prepareToPlay(48000,128);
 juce::AudioBuffer<float> a(2,128),b(2,128),key(2,128);juce::MidiBuffer m;double energy=0;
 // The reference's Spectre hears the DI as late as the stages before it delay the sound, as the chain's must.
 const int keyDelay=life.getLatencySamples()+mono.getLatencySamples()+rev.getLatencySamples();check(keyDelay==chain.spectreKeyDelay(),"Spectre's ears are not lined up with the stages before it");
 std::vector<float> heard;const int inputs=chain.getTotalNumInputChannels();
 for(int block=0;block<250;++block){a.clear();for(int j=0;j<128;++j)a.setSample(0,j,.05f*std::sin(float(block*128+j)*.045f)*(std::fmod(float(block*128+j),9000.f)<4000?1.f:.2f));b.makeCopyOf(a);
 for(int j=0;j<128;++j)heard.push_back(a.getSample(0,j));
 for(int c=0;c<2;++c)for(int j=0;j<128;++j){const long at=long(heard.size())-128+j-keyDelay;key.setSample(c,j,at>=0?heard[size_t(at)]:0.f);}
 if(inputs>1)for(int j=0;j<128;++j)key.setSample(1,j,0.f);   // a stereo DI's second side is silent here
 chain.processBlock(a,m);for(int index:ChainProcessor::signalOrder){if(reference[size_t(index)]==&spec)spec.processInChain(b,m,&key,false);else reference[size_t(index)]->processBlock(b,m);}
 for(int c=0;c<2;++c)for(int j=0;j<128;++j){check(std::isfinite(a.getSample(c,j)),"Non-finite audio");check(std::abs(a.getSample(c,j)-b.getSample(c,j))<1e-5f,"Combined sound differs from serial reference");energy+=a.getSample(c,j)*a.getSample(c,j);}}
 {check(energy>.001,"Silent chain");check(chain.revenant.tempoFromHost.load()&&std::abs(chain.revenant.liveBpm.load()-137.f)<.01f,"Revenant did not receive Chain host tempo");chain.setPlayHead(nullptr);auto* bpm=chain.revenant.state.getParameter("tapBpm");bpm->setValueNotifyingHost(bpm->convertTo0to1(150));chain.processBlock(a,m);check(!chain.revenant.tempoFromHost.load()&&std::abs(chain.revenant.liveBpm.load()-150.f)<.01f,"Standalone tempo fallback failed");}
 // All bypassed stages retain their combined delay and pass the DI unchanged.
 auto dryOwner=std::make_unique<ChainProcessor>();auto& dry=*dryOwner;for(auto* p:dry.stages)p->getBypassParameter()->setValueNotifyingHost(1);dry.setRateAndBufferSizeDetails(48000,128);dry.prepareToPlay(48000,128);int peakAt=-1;float peak=0;
 for(int warm=0;warm<40;++warm){a.clear();dry.processBlockBypassed(a,m);}
 for(int k=0;k<80;++k){a.clear();if(k==0)a.setSample(0,0,.1f);dry.processBlockBypassed(a,m);for(int j=0;j<128;++j)if(std::abs(a.getSample(0,j))>peak){peak=std::abs(a.getSample(0,j));peakAt=k*128+j;}}
 std::cout<<"Bypass peak="<<peak<<" at "<<peakAt<<" expected "<<dry.getLatencySamples()<<"\n";
 check(std::abs(peak-.1f)<.001f&&peakAt==dry.getLatencySamples(),"Bypass amplitude or delay mismatch");
 {ChainEditor editor(chain);editor.setNativeSizing(false);editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);for(int tab=0;tab<ChainProcessor::stageCount;++tab){editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);editor.select(tab);
  juce::Component* stage=nullptr;for(auto* child:editor.getChildren())if(child->getComponentID()=="chain-stage")stage=child;
  check(stage!=nullptr,"Missing plugin stage");
  juce::AudioProcessorEditor* active=nullptr;for(auto* child:stage->getChildren())if(auto* e=dynamic_cast<juce::AudioProcessorEditor*>(child);e&&e->isVisible())active=e;
  check(active&&editor.getWidth()==ChainEditor::nativeWidth&&editor.getHeight()==ChainEditor::nativeHeight,"Tab switch changed fixed window size");
  const double aspect=tab==2?1040./1214.:1000./1194.;
  check(std::abs(active->getWidth()/aspect-active->getHeight())<3,"Plugin artwork stretched by housing");
  check(active->getWidth()==stage->getWidth()&&stage->getY()==102&&active->getY()<0&&active->getY()>-90,"Plugin not at full width with its header strip above the stage");
  // Since 3.6 the Chain shows no plugin header strips: the toolbar has the
  // preset, SAVE and AUDIO. Every control the plugin shows is in view.
  for(auto* surface:active->getChildren())for(auto* c:surface->getChildren())if(c->isVisible()&&c->getWidth()>0&&c->getHeight()>0){
   check(!c->getComponentID().startsWith("section-"),"A header control still shows in the Chain");
   if(auto* button=dynamic_cast<juce::Button*>(c))check(button->getButtonText()!="LOAD"&&button->getButtonText()!="BYPASS","Redundant header control still visible");
   if(dynamic_cast<juce::Slider*>(c)||dynamic_cast<juce::Button*>(c)||dynamic_cast<juce::ComboBox*>(c)){
    const auto at=stage->getLocalArea(c,c->getLocalBounds());
    if(!stage->getLocalBounds().contains(at)){std::cerr<<"Hidden control: "<<c->getName()<<" "<<c->getComponentID()<<" "<<at.toString()<<"\n";check(false,"A plugin control is hidden under the toolbar or the status bar");}
   }
  }
  if(tab==2){
   // In the Chain, Aftermath's LEVEL MATCH is the chain's AUTO LEVEL, both ways,
   // and leaves Aftermath's own level match setting alone.
   juce::Button* match=nullptr;for(auto* surface:active->getChildren())for(auto* c:surface->getChildren())if(auto* b=dynamic_cast<juce::Button*>(c);b&&b->getButtonText()=="LEVEL MATCH")match=b;
   auto* after=dynamic_cast<AftermathEditor*>(active);check(after!=nullptr&&match!=nullptr&&match->isVisible(),"Aftermath's LEVEL MATCH is missing in the Chain");
   const bool was=chain.autoLevel();const float own=chain.aftermath.value("levelMatch");
   check(match->getToggleState()==was,"LEVEL MATCH does not show the chain's AUTO LEVEL");
   match->setToggleState(!was,juce::sendNotificationSync);
   check(chain.autoLevel()!=was&&juce::exactlyEqual(chain.aftermath.value("levelMatch"),own),"LEVEL MATCH does not switch the chain's AUTO LEVEL");
   chain.setAutoLevel(was);after->advanceForTesting();
   check(match->getToggleState()==was,"LEVEL MATCH does not follow a chain's AUTO LEVEL");
  }
  if(tab==0||tab==3){
   int controls=0,foots=0;std::array<int,2> rows{};
   for(auto* surface:active->getChildren())for(auto* c:surface->getChildren()){
    if(!c->isVisible()||c->getWidth()==0||c->getHeight()==0)continue;
    if(!dynamic_cast<juce::Slider*>(c)&&!dynamic_cast<juce::Button*>(c)&&!dynamic_cast<juce::ComboBox*>(c))continue;
    auto centre=active->getLocalPoint(c,c->getLocalBounds().getCentre());
    check(active->getLocalBounds().contains(centre),"Reflowed control outside editor");
    auto* hit=active->getComponentAt(centre);
    if(hit!=c&&!c->isParentOf(hit)){std::cerr<<"Covered control: "<<c->getName()<<" "<<c->getComponentID()<<"\n";check(false,"Reflowed control cannot receive clicks");}
    ++controls;
    if(bool(c->getProperties().getWithDefault("foot",false))){++foots;++rows[size_t(centre.y>600)];}
   }
   check(controls>20&&foots==6,"Missing pedal controls");
   check(rows[0]==3&&rows[1]==3,"Pedals are in wrong rows");
  }
  if(tab==0&&argc>1){
   juce::File(argv[1]).createDirectory();
   auto* life=dynamic_cast<LifebloodEditor*>(active);
   const char* ids[]={"tunerOn","preOn","compOn","eqOn","bypass"};std::array<float,5> saved{};
   for(int i=0;i<5;++i)saved[size_t(i)]=chain.lifeblood.state.getParameter(ids[i])->getValue();
   for(int mode=0;mode<3;++mode){
    for(int i=0;i<5;++i)chain.lifeblood.state.getParameter(ids[i])->setValueNotifyingHost(i==4?(mode==2?1.f:0.f):mode==0?0.f:mode==1?float(i%2):1.f);
    life->advanceVisualsForTesting();auto img=editor.createComponentSnapshot(editor.getLocalBounds());
    auto stream=juce::File(argv[1]).getChildFile("lifeblood-power-"+juce::String(mode)+".png").createOutputStream();if(stream){stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(img,*stream);}
   }
   for(int i=0;i<5;++i)chain.lifeblood.state.getParameter(ids[i])->setValueNotifyingHost(saved[size_t(i)]);
   life->advanceVisualsForTesting();
   life->expandEqForTesting(true);
   auto overlay=editor.createComponentSnapshot(editor.getLocalBounds());
   auto overlayStream=juce::File(argv[1]).getChildFile("lifeblood-expanded-eq.png").createOutputStream();
   overlayStream->setPosition(0);overlayStream->truncate();juce::PNGImageFormat().writeImageToStream(overlay,*overlayStream);
   life->expandEqForTesting(false);
  }
  if(argc>1){
   // Website captures come from the working editor, so warm the displays first.
   // Tab 0 has just been through the power-mode sweep, which clears Lifeblood's
   // traces; without this its LCDs photograph blank. Lifeblood's tuner also
   // defaults off, and a dark tuner screen reads as a fault rather than a
   // bypassed pedal, so engage it for the shot and put it back afterwards.
   const auto advance=[&]{
    if(auto* e=dynamic_cast<LifebloodEditor*>(active))e->advanceVisualsForTesting();
    if(auto* e=dynamic_cast<MonolithEditor*>(active))e->advanceVisualsForTesting();
    if(auto* e=dynamic_cast<AftermathEditor*>(active))e->advanceForTesting();
    if(auto* e=dynamic_cast<RevenantEditor*>(active))e->advanceVisualsForTesting();
    if(auto* e=dynamic_cast<SpectreEditor*>(active))e->advanceVisualsForTesting();
   };
   // Show a preset a customer can actually load. Left alone the capture inherits
   // "Glass Cathedral", the throwaway name the save/load checks above invent.
   // Monolith is shown on its heavy channel, CH2, with the factory chain Tool;
   // the other tabs with Russell's Chain.
   const auto factory=[](const char* name){for(int i=0;i<int(chain_presets::factoryTones.size());++i)if(juce::String(chain_presets::factoryTones[size_t(i)].name)==name)return i;return -1;};
   const auto warmUp=[&]{
    juce::AudioBuffer<float> warm(2,128);juce::MidiBuffer noMidi;
    for(int block=0;block<450;++block){
     for(int i=0;i<128;++i){const float s=.15f*std::sin(float(block*128+i)*juce::MathConstants<float>::twoPi*110.f/48000.f);warm.setSample(0,i,s);warm.setSample(1,i,s*.9f);}
     chain.processBlock(warm,noMidi);if(block%12==0)advance();
    }
    advance();
   };
   // The whole window too, toolbar and status bar included, for the Complete
   // Chain page. A factory chain also restores the tab it was saved on, so
   // pin the tab being photographed before the toolbar catches up.
   const auto shootWindow=[&]{
    chain.selectedTab=tab;editor.advanceVisualsForTesting();
    auto picture=editor.createComponentSnapshot(editor.getLocalBounds(),true,2.f);
    auto stream=juce::File(argv[1]).getChildFile("window-"+juce::String(tab)+".png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(picture,*stream);
   };
   const auto shoot=[&](const juce::String& name){
    auto picture=active->createComponentSnapshot(active->getLocalArea(stage,stage->getLocalBounds()).getIntersection(active->getLocalBounds()),true,2.f);   // as the Chain shows it
    auto stream=juce::File(argv[1]).getChildFile(name+".png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(picture,*stream);
   };
   // Monolith's other three channels, each with a factory chain from that
   // channel's category, for the website's channel showcase.
   if(tab==1)for(const auto& [name,file]:{std::pair{"Velvet Clean","monolith-ch1"},std::pair{"Blue Ember","monolith-ch15"},std::pair{"Meaty","monolith-ch3"}}){
    check(chain.applyFactoryPreset(factory(name)),"Channel capture preset missing");warmUp();shoot(file);
   }
   check(chain.applyFactoryPreset(factory(tab==1?"Tool":"Russell's Chain")),"Capture preset missing");
   if(tab==1)check(juce::roundToInt(chain.monolith.state.getRawParameterValue("ampChannel")->load())==chain_presets::channelChoices[2],"Monolith capture is not on CH2");
   // Monolith's MODE menu as it opens, BALANCED under the pointer. A menu is
   // its own window, out of a snapshot's reach, so it is drawn here in the
   // box's own look: mode-menu.png.
   if(tab==1){
    juce::ComboBox* mode=nullptr;
    std::function<void(juce::Component&)> find=[&](juce::Component& c){if(auto* b=dynamic_cast<juce::ComboBox*>(&c);b!=nullptr&&c.getName()=="Monolith mode")mode=b;for(auto* k:c.getChildren())find(*k);};
    find(*active);check(mode!=nullptr,"Monolith's MODE menu is missing");
    auto& look=mode->getLookAndFeel();const juce::PopupMenu::Options none;
    const int border=look.getPopupMenuBorderSizeWithOptions(none),w=mode->getWidth();int h=2*border;
    std::vector<std::pair<juce::PopupMenu::Item,int>> rows;
    for(juce::PopupMenu::MenuItemIterator it(*mode->getRootMenu());it.next();){
     auto item=it.getItem();item.isTicked=item.itemID==mode->getSelectedId();int iw=0,ih=0;
     look.getIdealPopupMenuItemSizeWithOptions(item.text,item.isSeparator,24,iw,ih,none);rows.emplace_back(item,ih);h+=ih;
    }
    juce::Image picture(juce::Image::ARGB,2*w,2*h,true);
    {juce::Graphics g(picture);g.addTransform(juce::AffineTransform::scale(2.f));look.drawPopupMenuBackgroundWithOptions(g,w,h,none);
     int y=border;for(auto& [item,ih]:rows){look.drawPopupMenuItemWithOptions(g,{border,y,w-2*border,ih},item.text=="BALANCED",item,none);y+=ih;}}
    auto stream=juce::File(argv[1]).getChildFile("mode-menu.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(picture,*stream);
   }
   auto* tuner=tab==0?chain.lifeblood.state.getParameter("tunerOn"):nullptr;
   auto* thru=tab==0?chain.lifeblood.state.getParameter("tunerMute"):nullptr;
   const float tunerWas=tuner!=nullptr?tuner->getValue():0.f,thruWas=thru!=nullptr?thru->getValue():0.f;
   // THRU, not MUTE: the tuner defaults to muting, which would leave the
   // meters and the equalizer's spectrum with nothing to show.
   if(tuner!=nullptr)tuner->setValueNotifyingHost(1.f);
   if(thru!=nullptr)thru->setValueNotifyingHost(0.f);
   // Russell's Chain uses only Chorus and Velvet, which would leave the Delay
   // and Wraith screens dark in Revenant's picture. All six pedals are engaged
   // for the shot and put back afterwards.
   std::vector<std::pair<juce::RangedAudioParameter*,float>> pedals;
   if(tab==3)for(const char* id:{"chorusOn","flangerOn","delayOn","velvetOn","tremOn","wraithOn"}){auto* p=chain.revenant.state.getParameter(id);check(p!=nullptr,"Revenant pedal missing");pedals.emplace_back(p,p->getValue());p->setValueNotifyingHost(1.f);}
   // Every factory chain leaves Spectre bypassed, which would photograph its board
   // dark and its tab switched off in every picture. For all five it plays Halo Wash
   // with DOPPEL a fifth up and PHANTOM on, as its own board proof does, and is put
   // back afterwards.
   juce::MemoryBlock spectreWas;
   {chain.spectre.getStateInformation(spectreWas);chain.spectre.setCurrentProgram(14);
    for(auto [id,v]:{std::pair{"shiftOn",1.f},std::pair{"interval",7.f},std::pair{"filterOn",1.f},std::pair{"swellSteady",1.f}}){auto* p=chain.spectre.state.getParameter(id);check(p!=nullptr,"Spectre control missing");p->setValueNotifyingHost(p->convertTo0to1(v));}
    chain.spectre.getBypassParameter()->setValueNotifyingHost(0.f);}
   warmUp();
   shoot("section-"+juce::String(tab));
   // The expanded equalizers at the same scale, for their own pictures.
   if(auto* e=dynamic_cast<LifebloodEditor*>(active)){e->expandEqForTesting(true);advance();shoot("lifeblood-eq");e->expandEqForTesting(false);advance();}
   if(auto* e=dynamic_cast<AftermathEditor*>(active)){e->expandForTesting(true);advance();shoot("aftermath-eq");e->expandForTesting(false);advance();}
   if(tab!=0)shootWindow();
   // Lifeblood's looper with two loops down, for its own picture: plucks on
   // the beat through the count-in and four bars, then a second part over
   // them. Cleared afterwards, so nothing later inherits the loops.
   if(tab==0){
    const auto play=[&](double seconds,float pitch,int every){
     juce::AudioBuffer<float> b(2,128);juce::MidiBuffer m;
     for(int block=0;block<int(seconds*48000/128);++block){
      for(int i=0;i<128;++i){const int n=block*128+i;const float s=.2f*std::exp(-float(n%every)/5000.f)*std::sin(float(n)*juce::MathConstants<float>::twoPi*pitch/48000.f);b.setSample(0,i,s);b.setSample(1,i,s);}
      chain.processBlock(b,m);if(block%12==0)advance();
     }
    };
    chain.lifeblood.loop(lifeblood::Looper::Cmd::RecPlay);play(13.,82.4f,12000);
    chain.lifeblood.loop(lifeblood::Looper::Cmd::RecPlay);play(17.,164.8f,24000);
    advance();shoot("lifeblood-looper");shootWindow();
    chain.lifeblood.loop(lifeblood::Looper::Cmd::Clear);play(.1,82.4f,12000);
   }
   if(tuner!=nullptr)tuner->setValueNotifyingHost(tunerWas);
   if(thru!=nullptr)thru->setValueNotifyingHost(thruWas);
   for(auto [p,was]:pedals)p->setValueNotifyingHost(was);
   if(spectreWas.getSize()>0)chain.spectre.setStateInformation(spectreWas.getData(),int(spectreWas.getSize()));
  }
  editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);
  auto shot=editor.createComponentSnapshot(editor.getLocalBounds());check(shot.isValid(),"Editor failed to render");if(argc>1){auto f=juce::File(argv[1]).getChildFile("chain-"+juce::String(tab)+".png");f.getParentDirectory().createDirectory();auto stream=f.createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}}}
 {ChainEditor editor(chain);int revX=-1,specX=-1,afterX=-1;for(auto* child:editor.getChildren())if(auto* b=dynamic_cast<chain_ui::HardwareTab*>(child)){if(b->getButtonText()=="REVENANT")revX=b->getX();if(b->getButtonText()=="SPECTRE")specX=b->getX();if(b->getButtonText()=="AFTERMATH")afterX=b->getX();}check(revX>=0&&specX>revX&&afterX>specX,"Tabs differ from signal order");editor.select(1);juce::AudioProcessorEditor* active=nullptr;for(auto* child:editor.findChildWithID("chain-stage")->getChildren())if(auto* e=dynamic_cast<juce::AudioProcessorEditor*>(child);e&&e->isVisible())active=e;check(active&&std::abs(active->getWidth()-editor.getWidth())<3,"Native sizing no longer fills width");}
 // In a DAW the space bar is the transport's, on every tab: pressing play must never start the loops too.
 {ChainEditor editor(chain);for(int tab=0;tab<ChainProcessor::stageCount;++tab){editor.select(tab);check(!editor.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)),"The Complete Chain took SPACE from the DAW");}editor.keyStateChanged(false);}
 // The wordmark opens About, with the version; the ASIO notice appears only in
 // the Windows standalone (a test build is neither, so it is pictured forced on).
 {ChainEditor editor(chain);editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);
  auto* key=editor.findChildWithID("chain-about");check(key!=nullptr&&key->isVisible()&&key->getWidth()>100,"The wordmark opens no About");
  const juce::MouseEvent up(juce::Desktop::getInstance().getMainMouseSource(),{20,20},{},0.f,0.f,0.f,0.f,0.f,key,key,juce::Time::getCurrentTime(),{20,20},juce::Time::getCurrentTime(),1,false);
  key->mouseUp(up);juce::CallOutBox* box=nullptr;for(auto* child:editor.getChildren())if(auto* b=dynamic_cast<juce::CallOutBox*>(child))box=b;
  check(box!=nullptr,"Clicking the wordmark opened no About");
  auto* about=box!=nullptr?dynamic_cast<jedipalm::AboutPanel*>(box->getChildComponent(0)):nullptr;
  check(about!=nullptr&&!about->showsAsio(),"About is missing, or shows the ASIO notice outside the Windows standalone");
  if(box!=nullptr)box->dismiss();
  if(argc>1)for(const bool asio:{false,true}){jedipalm::AboutPanel panel(JucePlugin_Name,JucePlugin_VersionString,asio);check(panel.showsAsio()==asio,"About's ASIO notice does not follow the build");
   auto shot=panel.createComponentSnapshot(panel.getLocalBounds(),true,2.f);auto stream=juce::File(argv[1]).getChildFile(asio?"about-windows.png":"about.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}}
 // FOOTSWITCH's panel outlives the editor by a message-loop pass (JUCE's
 // callout deletes it), and the host may delete the plugin in between: the
 // editor releases it, so it never reads the processor again.
 {juce::Component::SafePointer<juce::Component> panel;
  {ChainEditor editor(chain);editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);editor.openFootswitch();panel=editor.footswitchPanelForTesting();check(panel!=nullptr,"FOOTSWITCH opened no panel");}
  auto* left=dynamic_cast<FootswitchPanel*>(panel.getComponent());check(left==nullptr||left->isReleased(),"FOOTSWITCH's panel still reads the processor after the editor went");}
 // Several Complete Chains in one host: the pedal plays the window opened or
 // clicked last (opening FOOTSWITCH is a click), the others let it go, ALWAYS
 // keeps one playing from it too, and it goes back when the holder closes.
 {auto a=std::make_unique<ChainProcessor>(),b=std::make_unique<ChainProcessor>();
  {ChainEditor ea(*a);check(a->footswitchListening()&&!b->footswitchListening()&&!chain.footswitchListening(),"Opening a window did not give its chain the pedal, alone");
   {ChainEditor eb(*b);check(b->footswitchListening()&&!a->footswitchListening(),"The window opened last does not have the pedal");
    ea.openFootswitch();check(a->footswitchListening()&&!b->footswitchListening(),"Opening FOOTSWITCH did not take the pedal");
    b->setFootswitchFollowsAlways(true);check(b->footswitchListening()&&a->footswitchListening(),"ALWAYS did not keep a chain on the pedal");
    b->setFootswitchFollowsAlways(false);eb.openFootswitch();check(b->footswitchListening()&&!a->footswitchListening(),"The pedal did not move back");}
   b.reset();check(a->footswitchListening(),"Closing the chain that had the pedal did not hand it back");}
  // ALWAYS is the session's: a session brings it back, a preset or factory chain never moves it.
  a->setFootswitchFollowsAlways(true);juce::MemoryBlock session;a->getStateInformation(session);
  auto c=std::make_unique<ChainProcessor>();c->setStateInformation(session.getData(),int(session.getSize()));
  check(c->footswitchFollowsAlways(),"A session did not bring back ALWAYS");
  check(c->applyFactoryPreset(0)&&c->footswitchFollowsAlways(),"A factory chain moved ALWAYS");
  juce::TemporaryFile library;const auto lib=library.getFile();a->presetLibraryRoot=lib;
  const auto saved=chain_presets::directory(lib).getChildFile("Pedal Follows.jpchain");
  check(a->savePreset(saved,lib).wasOk(),"A chain with ALWAYS did not save");
  auto d=std::make_unique<ChainProcessor>();d->presetLibraryRoot=lib;
  check(d->loadPreset(saved,lib).wasOk()&&!d->footswitchFollowsAlways(),"A preset turned ALWAYS on");
  d.reset();c.reset();a.reset();lib.deleteRecursively();}
 // ROUTING: the key opens the panel over the whole window; moving a key
 // moves its pedal; its keys, the arrows and ESCAPE work; routing.png and
 // routing-moved.png show it in the window's steel.
 {ChainEditor editor(chain);editor.setNativeSizing(false);editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);editor.select(3);editor.advanceVisualsForTesting();
  const auto was=chain.route();
  editor.openRouting();auto* panel=editor.routingPanel();
  check(panel!=nullptr&&panel->isVisible()&&panel->getBounds()==editor.getLocalBounds(),"ROUTING does not open over the window");
  bool closed=false;panel->onClose=[&]{closed=true;};
  const auto shoot=[&](const char* name){if(argc>1){panel->settleForTesting();auto shot=editor.createComponentSnapshot(editor.getLocalBounds(),true,2.f);auto stream=juce::File(argv[1]).getChildFile(name).createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}};
  panel->pressForTesting(0);check(chain.route()==chain_routing::standard,"STANDARD ORDER does not set the standard order");
  shoot("routing.png");
  panel->moveForTesting(chain_routing::doppel,0);check(chain.route()[0]==chain_routing::doppel,"Moving a key does not move its pedal");
  check(panel->keyPressed(juce::KeyPress(juce::KeyPress::rightKey))&&chain.route()[1]==chain_routing::doppel,"RIGHT does not move the picked pedal");
  panel->moveForTesting(chain_routing::chorus,1);shoot("routing-moved.png");
  // ROUTING keeps the looper's keys, and leaves SPACE and shortcuts to the DAW.
  for(int c:{(int)'1',(int)'4'})check(panel->keyPressed(juce::KeyPress(c)),"ROUTING passed a looper key on to the looper");
  check(panel->keyPressed(juce::KeyPress(juce::KeyPress::backspaceKey))&&panel->keyPressed(juce::KeyPress(juce::KeyPress::pageDownKey)),"ROUTING passed UNDO or STOP on to the looper");
  check(!panel->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey))&&!panel->keyPressed(juce::KeyPress('s',juce::ModifierKeys::commandModifier,0)),"ROUTING took SPACE or a shortcut from the DAW");
  // A recall that changes the tab does not lift the tabs over the panel.
  editor.select(0);
  {int panelAt=editor.getIndexOfChildComponent(panel),highestTab=-1;for(auto* child:editor.getChildren())if(dynamic_cast<chain_ui::HardwareTab*>(child))highestTab=std::max(highestTab,editor.getIndexOfChildComponent(child));
   check(panelAt>highestTab,"Changing the tab lifted the tabs over ROUTING");}
  editor.select(3);
  panel->pressForTesting(1);check(chain.route()==chain_routing::before35,"ORDER BEFORE 3.5 does not set the old order");
  check(panel->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey))&&closed,"ESCAPE does not close ROUTING");
  closed=false;panel->pressForTesting(2);check(closed,"DONE does not close ROUTING");
  chain.setRoute(was);
  // The standalone's toolbar, where ROUTING shares the row with AUDIO.
  panel->setVisible(false);juce::AudioDeviceManager devices;chain.attachAudioDevice(&devices,[]{});editor.advanceVisualsForTesting();
  if(argc>1){auto shot=editor.createComponentSnapshot(editor.getLocalBounds().withHeight(110),true,2.f);auto stream=juce::File(argv[1]).getChildFile("toolbar-standalone.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}
  // A short screen fits the window by height: 3840x1080 gives it 744 px of
  // width, 3200x900 602 and 2560x720 460. Every key's words shrink with it
  // and still fit whole, never cut to "FOOTSW...".
  for(int width:{1000,744,602,460}){
   editor.setSize(width,juce::roundToInt(width*float(ChainEditor::nativeHeight)/1000.f));editor.advanceVisualsForTesting();
   const float s=float(width)/1000.f;int keys=0;
   for(auto* child:editor.getChildren()){
    if(!child->isVisible()||child->getY()>juce::roundToInt(60*s))continue;
    juce::Font font;juce::Rectangle<int> area;juce::String text;
    if(auto* key=dynamic_cast<jedipalm::PresetActionButton*>(child)){font=key->legendFont();area=key->legendArea();text=key->getButtonText();}
    else if(auto* by=dynamic_cast<chain_ui::BypassButton*>(child)){font=by->legendFont();area=by->legendArea();text=by->legendText();}
    else continue;
    ++keys;
    check(std::abs(jedipalm::steel::scaleOf(*child)-s)<1e-4f,("A toolbar key is not drawn at the window's scale at width "+juce::String(width)).toRawUTF8());
    check(juce::GlyphArrangement::getStringWidth(font,text)<=float(area.getWidth()),("Toolbar key "+text+" does not fit its words at width "+juce::String(width)).toRawUTF8());
   }
   check(keys==5,("Expected SAVE, FOOTSWITCH, ROUTING, AUDIO and BYPASS ALL on the standalone toolbar at width "+juce::String(width)).toRawUTF8());
   if(argc>1){auto shot=editor.createComponentSnapshot(editor.getLocalBounds().withHeight(juce::roundToInt(110*s)),true,2.f);auto stream=juce::File(argv[1]).getChildFile("toolbar-"+juce::String(width)+".png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}
  }
  editor.setSize(1000,ChainEditor::nativeHeight);
  chain.attachAudioDevice(nullptr,{});editor.advanceVisualsForTesting();}
 {ChainEditor editor(chain);
  for(auto* stage:chain.stages)stage->getBypassParameter()->setValueNotifyingHost(0);
  chain.lifeblood.getBypassParameter()->setValueNotifyingHost(1);
  editor.select(3);editor.advanceVisualsForTesting();
  juce::Component* shade=nullptr;
  for(auto* c:editor.getChildren()){
   if(auto* tab=dynamic_cast<chain_ui::HardwareTab*>(c)){
    check(tab->isLit()==(tab->getButtonText()!="LIFEBLOOD"),"Tab lamp follows selection instead of stage power");
    check(tab->getToggleState()==(tab->getButtonText()=="REVENANT"),"Selected tab state incorrect");
   }
   if(c->getComponentID()=="chain-bypass-shade")shade=c;
  }
  check(shade!=nullptr,"Missing bypass shade");
  chain.getBypassParameter()->setValueNotifyingHost(1);editor.advanceVisualsForTesting();
  check(shade->isVisible(),"Global bypass not visually indicated");
  if(argc>1){auto shot=editor.createComponentSnapshot(editor.getLocalBounds());auto stream=juce::File(argv[1]).getChildFile("chain-bypassed.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}
  chain.getBypassParameter()->setValueNotifyingHost(0);editor.advanceVisualsForTesting();
  check(!shade->isVisible(),"Bypass shade did not clear");
 }
 // The status bar reports the chain's own latency stage by stage, follows a
 // stage's delay the moment it changes, and graphs the measured load.
 {ChainEditor editor(chain);editor.setNativeSizing(false);editor.setSize(ChainEditor::nativeWidth,ChainEditor::nativeHeight);editor.select(1);editor.advanceVisualsForTesting();
  chain_ui::StatusBar* bar=nullptr;for(auto* c:editor.getChildren())if(c->getComponentID()=="chain-status-bar")bar=dynamic_cast<chain_ui::StatusBar*>(c);
  check(bar!=nullptr&&bar->isVisible(),"Missing status bar");
  check(bar->getBottom()==editor.getHeight()&&bar->getWidth()==editor.getWidth()&&bar->getHeight()==juce::roundToInt(chain_ui::StatusBar::nativeHeight),"Status bar is not along the window's foot");
  // Since 3.6 the plugin sits in a stage from the toolbar to the bar, which
  // clips its header strip and its empty foot strip, 10 px of it at most.
  {juce::Component* stage=nullptr;for(auto* c:editor.getChildren())if(c->getComponentID()=="chain-stage")stage=c;
   check(stage!=nullptr&&stage->getBottom()==bar->getY(),"The plugin stage does not end at the status bar");
   for(auto* c:stage->getChildren())if(auto* e=dynamic_cast<juce::AudioProcessorEditor*>(c);e&&e->isVisible())check(e->getBottom()<=stage->getHeight()+10,"Plugin reaches past its foot under the status bar");}
  const auto stagesShown=[&]{int sum=0;for(int v:bar->current().stages)sum+=v;return sum;};
  check(stagesShown()==chain.getLatencySamples(),"Status bar latency is not the chain's");
  check(bar->current().stages[1]==chain.monolith.getLatencySamples()&&bar->current().stages[3]==chain.spectre.getLatencySamples()&&bar->current().stages[4]==chain.aftermath.getLatencySamples(),"Status bar stages out of signal order");
  auto* pitch=chain.monolith.state.getParameter("pitchOn");const float pitchWas=pitch->getValue();
  const auto settle=[&]{for(int i=0;i<3;++i){juce::Thread::sleep(40);juce::Timer::callPendingTimersSynchronously();}chain.updateLatency();editor.advanceVisualsForTesting();};
  const int withoutPitch=stagesShown();pitch->setValueNotifyingHost(1);settle();
  // LOW LATENCY transpose (the default) reports no delay, as hardware does; HI-RES reports its 53 ms.
  check(stagesShown()==chain.getLatencySamples()&&stagesShown()==withoutPitch,"LOW LATENCY transpose changed the chain's latency");
  auto* pitchMode=chain.monolith.state.getParameter("pitchMode");pitchMode->setValueNotifyingHost(1);settle();
  check(stagesShown()==chain.getLatencySamples()&&stagesShown()>withoutPitch+1000,"Status bar missed Monolith's HI-RES pitch delay");
  pitchMode->setValueNotifyingHost(0);settle();
  pitch->setValueNotifyingHost(0);settle();check(stagesShown()==withoutPitch,"Status bar kept Monolith's pitch delay after it was switched off");
  pitch->setValueNotifyingHost(pitchWas);settle();
  // ...but the readout adds what LOW LAT and DOPPEL really delay their voice
  // by, the five-second mean, refreshed every five seconds and at once when a
  // shifter switches on or off.
  {
   chain_ui::StatusBar probe;chain_ui::StatusReport r;r.rate=48000;r.stages={0,128,0,0,0};r.stageOn.fill(true);
   probe.report(r);check(probe.shownTotal()==128,"Readout without shifters");
   r.pitchMs[1]=15;probe.report(r);check(probe.shownTotal()==128+720,"LOW LAT's delay did not show at once when it switched on");
   for(int i=0;i<chain_ui::StatusBar::readoutReports;++i){r.pitchMs[1]=i%2?10.f:20.f;r.pitchMs[3]=0;probe.report(r);
    if(i==40)check(probe.shownTotal()==128+720,"The pitch delay moved before its five seconds were up");}
   check(std::abs(probe.shownPitch()[1]-15.f)<.6f,"The pitch delay is not the five-second mean");
   r.pitchMs[3]=12;probe.report(r);check(std::abs(probe.shownPitch()[3]-12.f)<1e-4f,"DOPPEL's delay did not show at once when it switched on");
   r.pitchMs={};probe.report(r);check(probe.shownTotal()==128,"A shifter switched off left its delay in the readout");
  }
  {
   // In the chain: Monolith's LOW LAT shifting down, and Spectre's DOPPEL, as they play.
   auto* transpose=chain.monolith.state.getParameter("transpose");const float transposeWas=transpose->getValue();
   transpose->setValueNotifyingHost(transpose->convertTo0to1(-5));pitch->setValueNotifyingHost(1);
   auto* doppel=chain.spectre.state.getParameter("shiftOn");const float doppelWas=doppel->getValue();doppel->setValueNotifyingHost(1);
   auto* spectreOn=chain.spectre.getBypassParameter();const float spectreWas=spectreOn->getValue();spectreOn->setValueNotifyingHost(0);
   juce::AudioBuffer<float> audio(2,chain.blockSize.load()>0?chain.blockSize.load():128);juce::MidiBuffer noMidi;
   for(int block=0;block<400;++block){for(int c=0;c<2;++c)for(int n=0;n<audio.getNumSamples();++n)audio.setSample(c,n,.1f*std::sin(float(block*audio.getNumSamples()+n)*.0172f));chain.processBlock(audio,noMidi);}
   editor.advanceVisualsForTesting();
   check(bar->current().pitchMs[1]>3&&bar->current().pitchMs[3]>3,("The readout is missing LOW LAT's or DOPPEL's delay ("+juce::String(bar->current().pitchMs[1])+", "+juce::String(bar->current().pitchMs[3])+" ms)").toRawUTF8());
   check(bar->shownTotal()>stagesShown(),"The latency readout left out the pitch shifters");
   pitch->setValueNotifyingHost(0);doppel->setValueNotifyingHost(0);
   for(int block=0;block<200;++block){audio.clear();chain.processBlock(audio,noMidi);}
   editor.advanceVisualsForTesting();
   check(bar->current().pitchMs[1]<=0&&bar->current().pitchMs[3]<=0&&bar->shownTotal()==stagesShown(),"Switched off, a shifter still counts in the readout");
   transpose->setValueNotifyingHost(transposeWas);pitch->setValueNotifyingHost(pitchWas);doppel->setValueNotifyingHost(doppelWas);spectreOn->setValueNotifyingHost(spectreWas);settle();
  }
  check(std::abs(bar->current().load-float(chain.load.getLoadAsProportion()))<1e-6f,"Status bar load is not the measured load");
  check(bar->editionLine()=="FREE EDITION"&&bar->projectButtonText()=="SOURCE & UPDATES"&&bar->current().version==JucePlugin_VersionString,"The edition window does not say what this is");
  const auto show=[&](const char* name,chain_ui::StatusReport r){
   for(int i=0;i<160;++i){r.load=.15f+.03f*std::sin(float(i)*.33f)+(i%41==7?.05f:0.f);bar->report(r);}
   check(bar->loadHistory().size()==160,"Load graph lost samples");
   if(argc>1){auto shot=editor.createComponentSnapshot(bar->getBounds(),true,2.f);auto stream=juce::File(argv[1]).getChildFile(juce::String("statusbar-")+name+".png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}
  };
  auto r=bar->current();
  show("no-device",r);
  r.device=true;r.deviceName="Volt 2";r.rate=48000;r.buffer=128;r.input=210;r.output=210;
  show("free",r);
  // The DSP load readout holds still for five seconds at a time, then shows
  // the mean and the highest moment of those five seconds.
  {
   chain_ui::StatusBar ticker;auto q=r;std::vector<float> fed;float held=-1;bool still=true;
   for(int i=1;i<=chain_ui::StatusBar::readoutReports*2;++i){
    q.load=.12f+.05f*std::sin(float(i)*.9f)+(i%37==0?.06f:0.f);fed.push_back(q.load);ticker.report(q);
    if(i==chain_ui::StatusBar::readoutReports)held=ticker.shownLoad();
    else if(i>chain_ui::StatusBar::readoutReports&&i<chain_ui::StatusBar::readoutReports*2)still=still&&juce::exactlyEqual(ticker.shownLoad(),held);
   }
   double mean=0;float high=0;for(size_t k=size_t(chain_ui::StatusBar::readoutReports);k<fed.size();++k){mean+=fed[k];high=std::max(high,fed[k]);}
   mean/=double(chain_ui::StatusBar::readoutReports);
   check(still&&std::abs(ticker.shownLoad()-float(mean))<1e-5f&&juce::exactlyEqual(ticker.shownPeak(),high),"DSP load readout is not a steady five-second average");
  }
  // Dropouts show only while five or more fell within five minutes (6000
  // reports at 20 Hz), counted in that window; one, or four, draw nothing.
  {
   chain_ui::StatusBar drops;auto q=r;q.dropouts=40;drops.report(q);
   check(drops.recentDropouts()==0,"Dropouts counted before the window opened show");
   const auto wait=[&](int reports){for(int k=0;k<reports;++k)drops.report(q);};
   ++q.dropouts;drops.report(q);check(drops.recentDropouts()==1&&!drops.dropoutsShown(),"A single dropout shows");
   for(int i=0;i<3;++i){wait(1000);++q.dropouts;drops.report(q);}
   check(drops.recentDropouts()==4&&!drops.dropoutsShown(),"Four dropouts in five minutes show");
   wait(1000);++q.dropouts;drops.report(q);
   check(drops.recentDropouts()==5&&drops.dropoutsShown(),"Five dropouts in five minutes do not show");
   wait(2000);   // the first is now over 6000 reports old and falls out; the second has about 1000 to go
   check(drops.recentDropouts()==4&&!drops.dropoutsShown(),"An old dropout does not age out");
   q.dropouts+=6;drops.report(q);check(drops.recentDropouts()==10&&drops.dropoutsShown(),"A burst of dropouts does not show");
   drops.clearDropouts();check(drops.recentDropouts()==0&&!drops.dropoutsShown(),"A click does not clear the dropouts");
   q.dropouts=2;drops.report(q);check(drops.recentDropouts()==0,"A restarted device's count reads as dropouts");
  }
  r.device=false;r.deviceName={};r.buffer=128;show("daw",r);
  r.device=true;r.deviceName="Volt 2";r.buffer=128;r.input=194;r.output=194;r.stages[1]+=2560;r.load=.62f;show("pitch",r);
  // Six dropouts in the last eight seconds: the count and the marks show.
  // Cleared first: the editor's own reports carry the machine's real
  // dropouts, which an earlier check run late on a busy machine adds to.
  {auto q=r;bar->clearDropouts();
   for(int i=0;i<160;++i){q.load=.15f+.03f*std::sin(float(i)*.33f);if(i%25==10)++q.dropouts;bar->report(q);}
   check(bar->dropoutsShown()&&bar->recentDropouts()==6,"Six dropouts in eight seconds do not show");
   if(argc>1){auto shot=editor.createComponentSnapshot(bar->getBounds(),true,2.f);auto stream=juce::File(argv[1]).getChildFile("statusbar-dropouts.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}
   bar->clearDropouts();r.dropouts=q.dropouts;}
  r=bar->current();r.device=true;r.deviceName="Volt 2";r.rate=48000;r.buffer=128;r.input=210;r.output=210;r.stages[1]-=2560;show("free",r);
  if(argc>1){auto shot=editor.createComponentSnapshot(editor.getLocalBounds());auto stream=juce::File(argv[1]).getChildFile("chain-statusbar.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}
  // The toolbar and section header at a Retina display's scale, where the
  // steel's grain and coat are drawn per device pixel.
  if(argc>1){auto shot=editor.createComponentSnapshot(editor.getLocalBounds().withHeight(juce::roundToInt(editor.getHeight()*185.f/ChainEditor::nativeHeight)),true,2.f);auto stream=juce::File(argv[1]).getChildFile("chain-toolbar.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);}
  // The footswitch panel, at a Retina display's scale.
  if(argc>1){auto* chainProcessor=dynamic_cast<ChainProcessor*>(editor.getAudioProcessor());check(chainProcessor!=nullptr,"Editor lost its chain");
   // Factory chains on bank 2, from a scratch file: never the player's own setup.
   juce::TemporaryFile pedalScratch(".xml");chainProcessor->useFootswitchFile(pedalScratch.getFile());
   chain_footswitch::Settings shown;shown.hold={"Crystal Glass","Slow Burn","Tool","World Breaker"};chainProcessor->setFootswitchSettings(shown);
   FootswitchPanel panel(*chainProcessor);check(panel.getWidth()==FootswitchPanel::panelWidth,"Footswitch panel has no size");
   auto shot=panel.createComponentSnapshot(panel.getLocalBounds(),true,2.f);auto stream=juce::File(argv[1]).getChildFile("chain-footswitch.png").createOutputStream();stream->setPosition(0);stream->truncate();juce::PNGImageFormat().writeImageToStream(shot,*stream);
   chainProcessor->useFootswitchFile(chain_footswitch::Settings::defaultFile());}
 }
 std::cout<<"PASS: serial audio parity, mono/stereo routing, total latency, compensated bypass, automation, session recall, five rendered tabs and the status bar\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
