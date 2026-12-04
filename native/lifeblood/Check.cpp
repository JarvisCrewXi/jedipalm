#include "Processor.h"
#include "Editor.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <cstdlib>
namespace {thread_local bool tracking=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}void operator delete(void* p)noexcept{std::free(p);}void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p)noexcept{::operator delete(p);}
using namespace lifeblood;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
std::vector<float> render(Settings s,double rate,int block,int kind=0,float duration=5){Engine e;e.prepare(rate,block);std::vector<float> result(size_t(rate*duration),0);juce::AudioBuffer<float>b(2,block);double elapsed=0;for(size_t at=0;at<result.size();){int n=std::min(int(result.size()-at),block);for(int i=0;i<n;++i){double t=(at+size_t(i))/rate;float x=kind==0?float(.32*std::exp(-1.5*t)*std::sin(2*juce::MathConstants<double>::pi*220*t)):kind==1?(at+size_t(i)==0?.5f:0):kind==2?float(1e-5*std::sin(t*3200)):float(.4*std::sin(t*2400));b.setSample(0,i,x);b.setSample(1,i,x*.4f);}juce::AudioBuffer<float> view(b.getArrayOfWritePointers(),2,n);auto start=std::chrono::steady_clock::now();tracking=true;e.process(view,2,s);tracking=false;elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();for(int i=0;i<n;++i){float x=b.getSample(0,i);check(std::isfinite(x)&&std::abs(x)<=16,"Nonfinite/unbounded audio");result[at+size_t(i)]=x;}at+=size_t(n);}std::cout<<"rate="<<rate<<" block="<<block<<" audio_seconds="<<duration<<" compute_seconds="<<elapsed<<" latency="<<e.latency()<<"\n";return result;}
double power(const std::vector<float>& v,size_t a,size_t b){double e=0;for(size_t i=a;i<std::min(b,v.size());++i)e+=v[i]*v[i];return e/std::max(size_t(1),b-a);}
// Keep processors and their large analyzer buffers off the smaller Windows stack.
int main(int argc,char** argv){try{juce::ScopedJuceInitialiser_GUI init;Settings neutral;neutral.value[Warmth]=neutral.value[Compress]=neutral.value[Sustain]=0;neutral.value[CompMix]=100;neutral.on[4]=false;
 for(double rate:{44100.,48000.,96000.,192000.}){auto a=render(neutral,rate,64,0,.5f),b=render(neutral,rate,257,0,.5f);float error=0;for(size_t i=0;i<a.size();++i)error=std::max(error,std::abs(a[i]-b[i]));check(error<1e-5,"Block size changes audio");Engine e;e.prepare(rate,64);juce::AudioBuffer<float> impulse(2,512);impulse.clear();impulse.setSample(0,0,1);auto off=neutral;off.bypass=true;e.process(impulse,2,off);for(int i=0;i<512;++i)check(std::abs(impulse.getSample(0,i)-(i==e.latency()?1.f:0.f))<1e-6,"Bypass not latency aligned");}
 // Exercise the actual EQ audio path with a sustained 382 Hz tone.
 auto eqDry=render(neutral,48000,128,3,1);
 for(int band=Bass;band<=Treble;++band){auto boost=neutral;boost.value[size_t(band)]=12;auto cut=neutral;cut.value[size_t(band)]=-12;
  auto upTone=render(boost,48000,128,3,1),downTone=render(cut,48000,128,3,1);
  const double upDb=10*std::log10(power(upTone,24000,48000)/power(eqDry,24000,48000));
  const double downDb=10*std::log10(power(downTone,24000,48000)/power(eqDry,24000,48000));
  EqBand expected;expected.set(band-Bass,48000,12);const double expectedDb=20*std::log10(expected.magnitude(2400/(2*juce::MathConstants<double>::pi),48000));
  check(std::abs(upDb-expectedDb)<.03&&std::abs(downDb+expectedDb)<.03,"EQ audio response incorrect");
  boost.eqEnabled=false;auto offTone=render(boost,48000,128,3,1);check(std::abs(power(offTone,24000,48000)/power(eqDry,24000,48000)-1)<1e-6,"EQ bypass leaves EQ active");
  auto a=render(cut,48000,64,0,.3f),b=render(cut,48000,257,0,.3f);for(size_t i=0;i<a.size();++i)check(std::abs(a[i]-b[i])<1e-5,"EQ block size mismatch");
 }
 // New bands: peak at a moved frequency; shelves retain their legacy defaults.
 for(int band=0;band<5;++band){auto changed=neutral;changed.value[size_t(eqGains[size_t(band)])]=-9;changed.value[size_t(Freq1+band)]=2400/(2*juce::MathConstants<float>::pi);changed.value[size_t(Q1+band)]=band==0||band==4?.7f:3.f;
 auto actual=render(changed,48000,128,3,1);const double measured=10*std::log10(power(actual,24000,48000)/power(eqDry,24000,48000));EqBand expected;expected.setParametric(band==0?0:band==4?2:1,48000,changed.value[size_t(Freq1+band)],-9,changed.value[size_t(Q1+band)]);check(std::abs(measured-20*std::log10(expected.magnitude(changed.value[size_t(Freq1+band)],48000)))<.04,"Movable five-band response incorrect");}
 {Engine e;auto analysisOwner=std::make_unique<Analysis>();auto& analysis=*analysisOwner;e.analysis=&analysis;analysis.active=true;e.prepare(48000,64);auto cfg=neutral;cfg.value[Compress]=8;cfg.value[CompMix]=0;cfg.value[LowMidGain]=-9;juce::AudioBuffer<float> b(2,64);
 for(int block=0;block<500;++block){for(int j=0;j<64;++j){float x=.5f*std::sin(float(block*64+j)*.04987f);b.setSample(0,j,x);b.setSample(1,j,-x);}tracking=true;e.process(b,2,cfg);tracking=false;}
 check(e.reduction>6,"GR must show wet compressor reduction even with dry parallel blend");check(e.inputPeak>.45f&&e.dynamicsPeak>.45f,"Dynamics meters have wrong signal taps");AnalysisFrame frame;LifebloodSpectrum spectrum;while(analysis.pop(frame))spectrum.push(frame);spectrum.update();check(spectrum.ready&&spectrum.dbAt(381,false)>-18,"Stereo spectrum cancels opposite-polarity audio");check(spectrum.dbAt(381,true)<spectrum.dbAt(381,false)-5,"Spectrum does not show EQ cuts");check(analysis.fifo.getNumReady()==0,"Visual FIFO does not drain");}
 auto dry=render(neutral,48000,128);auto sustain=neutral;sustain.value[Sustain]=10;sustain.value[Floor]=-80;auto held=render(sustain,48000,128);const double tailDb=10*std::log10(power(held,96000,144000)/power(dry,96000,144000));std::cout<<"Tail lift at 2-3 seconds="<<tailDb<<" dB\n";check(tailDb>8&&tailDb<18.1,"Sustain does not lift note decay");auto noise=render(sustain,48000,128,2);auto noiseDry=render(neutral,48000,128,2);check(std::abs(10*std::log10(power(noise,48000,96000)/power(noiseDry,48000,96000)))<.1,"Sustain lifts sub-floor noise");
 auto compressed=neutral;compressed.value[Compress]=8;auto loud=render(neutral,48000,128,3,1),tamed=render(compressed,48000,128,3,1);check(power(tamed,12000,24000)<power(loud,12000,24000)*.3,"Compression does not tame loud strokes");
 auto extreme=preset(3);for(int i=0;i<Count;++i)extreme.value[size_t(i)]=parameters[size_t(i)].hi;auto bounded=render(extreme,48000,32,3,1);for(float x:bounded)check(std::abs(x)<.981,"Peak guard failed");
 // Chromatic tuner. It reads the raw DI ahead of input gain, so an exact sine
 // must resolve to the right note, and a quarter-tone sharp note must lean
 // sharp rather than flip to its neighbour. Driven at engine level because a
 // licensed build clears the buffer before the processor reaches the engine.
 {Engine e;e.prepare(48000,256);auto cfg=neutral;cfg.on[size_t(TunerSwitch)]=true;cfg.tunerMute=false;
  juce::AudioBuffer<float> tb(2,256);double phase=0;
  const auto feed=[&](double hz,int blocks){const double step=2*juce::MathConstants<double>::pi*hz/48000;
   for(int b=0;b<blocks;++b){for(int i=0;i<256;++i){const float x=float(.3*std::sin(phase));phase+=step;tb.setSample(0,i,x);tb.setSample(1,i,x);}e.process(tb,2,cfg);}};
  feed(110.0,200);
  check(e.tuner.note.load()==9&&e.tuner.octave.load()==2,"Tuner did not resolve A2");
  check(std::abs(e.tuner.cents.load())<3,"Tuner mistuned an exact A2");
  feed(82.40689,200);
  check(e.tuner.note.load()==4&&e.tuner.octave.load()==2,"Tuner octave-shifted a wound low E");
  feed(110.0*std::pow(2.0,30.0/1200.0),200);
  check(e.tuner.note.load()==9&&e.tuner.cents.load()>20,"Tuner did not report a sharp A2");
  cfg.tunerMute=true;feed(110.0,8);
  check(tb.getMagnitude(0,256)<1e-6f,"Mute while tuning did not silence the board");
  check(e.tuner.note.load()==9,"Muting stopped pitch detection");
  cfg.on[size_t(TunerSwitch)]=false;feed(110.0,8);
  check(tb.getMagnitude(0,256)>1e-4f,"Disengaged tuner left the board muted");}
 // The looper through the real processor. Bypassed, Lifeblood is a pure
 // delay, so a recorded impulse must come back exactly one loop later on the
 // grid: 120 BPM, the default eight-beat count-in (four seconds) and a
 // one-bar loop (two seconds). A licensed build's checks run without a
 // licence, and an unlicensed processor is silent, so they run only where
 // licensing is off; the looper itself is checked in LooperCheck either way.
 {auto lpOwner=std::make_unique<LifebloodProcessor>();auto& lp=*lpOwner;lp.prepareToPlay(48000,256);
  check(std::abs(lp.getTailLengthSeconds()-.5)<1e-9,"Tail changed with no loops");
  const auto choose=[&](const char* id,float value){auto* q=lp.state.getParameter(id);q->setValueNotifyingHost(q->convertTo0to1(value));};
  choose("loopBars",0);choose("loopCount",1);choose("loopTempo",120);choose("loopClick",0);choose("bypass",1);
  lp.loop(Looper::Cmd::RecPlay);
  std::vector<float> out(48000*9,0);juce::AudioBuffer<float> lb(2,256);juce::MidiBuffer lm;
  for(size_t at=0;at<out.size();at+=256){lb.clear();if(at<=192100&&192100<at+256)for(int c=0;c<2;++c)lb.setSample(c,int(192100-at),1);
   tracking=true;lp.processBlock(lb,lm);tracking=false;for(int i=0;i<256&&at+size_t(i)<out.size();++i)out[at+size_t(i)]=lb.getSample(0,i);}
  const auto own=size_t(lp.getLatencySamples());
  check(std::abs(out[192100+own]-1)<1e-5,"Bypassed Lifeblood did not pass the note");
  for(size_t again:{size_t(288100),size_t(384100)})check(std::abs(out[again]-1)<1e-4,"Loop did not come back on the grid");
  double stray=0;for(size_t i=288300;i<384000;++i)stray=std::max(stray,double(std::abs(out[i])));check(stray<1e-4,"Loop played something it was not given");
  check(lp.holdingLoops()&&lp.getTailLengthSeconds()==3600.,"Held loops did not hold the tail");
  // The click is Lifeblood's own on its own: heard during the count-in (four
  // beats here, two seconds), and never recorded.
  auto clickOwner=std::make_unique<LifebloodProcessor>();auto& cl=*clickOwner;cl.prepareToPlay(48000,256);
  for(auto [id,value]:{std::pair{"loopBars",0.f},std::pair{"loopCount",0.f},std::pair{"loopTempo",120.f},std::pair{"loopClick",60.f},std::pair{"bypass",1.f}}){auto* q=cl.state.getParameter(id);q->setValueNotifyingHost(q->convertTo0to1(value));}
  cl.loop(Looper::Cmd::RecPlay);double click=0,heard=0;
  for(size_t at=0;at<48000*6;at+=256){lb.clear();cl.processBlock(lb,lm);for(int i=0;i<256;++i){const double x=std::abs(lb.getSample(0,i));if(at<96000)click=std::max(click,x);else if(at>=192000+256)heard=std::max(heard,x);}}
  check(click>.05,"No count-in click");check(heard<1e-4,"The click was recorded into the loop");
  lp.loop(Looper::Cmd::Clear);lb.clear();lp.processBlock(lb,lm);
  check(!lp.holdingLoops()&&std::abs(lp.getTailLengthSeconds()-.5)<1e-9,"CLEAR did not release the loops");
  // CUSTOM, EXPORT and the click's switch through the processor. A three-bar
  // CUSTOM loop, exported while another thread plays the audio as a host
  // would, is a 24-bit stereo WAV of exactly three bars, tagged 120 BPM and
  // twelve beats, holding the note where it was played. The switch is no part
  // of a preset, and goes back to AUTO when the last loop goes.
  {auto exOwner=std::make_unique<LifebloodProcessor>();auto& ex=*exOwner;ex.prepareToPlay(48000,256);
   const auto set=[&](const char* id,float value){auto* q=ex.state.getParameter(id);q->setValueNotifyingHost(q->convertTo0to1(value));};
   const auto raw=[&](const char* id){return ex.state.getRawParameterValue(id)->load();};
   for(auto [id,value]:{std::pair{"loopBars",float(LoopBarsCustom)},std::pair{"loopBarsCustom",3.f},std::pair{"loopCount",0.f},std::pair{"loopTempo",120.f},std::pair{"loopClick",0.f},std::pair{"bypass",1.f}})set(id,value);
   check(ex.loopBars()==3,"CUSTOM did not set the loop length");
   check(ex.exportLoops(juce::File::createTempFile(".wav")).failed(),"EXPORT with no loops did not refuse");
   ex.loop(Looper::Cmd::RecPlay);
   const int64_t note=96000+5000;
   for(int64_t at=0;at<96000+288000+4800;at+=256){lb.clear();if(at<=note&&note<at+256)for(int c=0;c<2;++c)lb.setSample(c,int(note-at),1);ex.processBlock(lb,lm);}
   ex.collectLoops();
   check(ex.looper().loop[0].state.load()==Looper::Playing&&ex.looper().loop[0].bars.load()==3,"The CUSTOM loop is not three bars, playing");
   const auto wav=juce::File::createTempFile(".wav");
   std::atomic<bool> stop{false};
   std::thread host([&]{juce::AudioBuffer<float> hb(2,256);juce::MidiBuffer hm;while(!stop.load()){hb.clear();ex.processBlock(hb,hm);std::this_thread::sleep_for(std::chrono::milliseconds(2));}});
   const auto result=ex.exportLoops(wav);stop=true;host.join();
   check(result.wasOk(),"EXPORT failed");
   {juce::WavAudioFormat format;std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(wav.createInputStream().release(),true));
    check(reader!=nullptr&&reader->lengthInSamples==288000&&reader->numChannels==2&&reader->bitsPerSample==24&&reader->sampleRate==48000,"EXPORT is not three bars of 24-bit stereo");
    check(std::abs(reader->metadataValues.getValue(juce::WavAudioFormat::acidTempo,"0").getDoubleValue()-120)<1e-3&&reader->metadataValues.getValue(juce::WavAudioFormat::acidBeats,"0").getIntValue()==12,"EXPORT is not tagged 120 BPM, twelve beats");
    juce::AudioBuffer<float> got(2,288000);reader->read(&got,0,288000,0,true,true);
    int where=-1;float peak=0,rest=0;
    for(int i=0;i<288000;++i){const float x=std::abs(got.getSample(1,i));if(x>peak){rest=std::max(rest,peak);peak=x;where=i;}else rest=std::max(rest,x);}
    std::cout<<"Export: note at "<<where<<" peak "<<peak<<" rest "<<rest<<"\n";
    check(where==5000&&peak>.99f&&peak<1.f&&rest<1e-4f,"EXPORT does not hold the note where it was played");}
   wav.deleteFile();
   // ON overrides AUTO while loops play; a preset leaves it alone; CLEAR puts it back.
   set("loopClickOn",1);lb.clear();ex.processBlock(lb,lm);check(ex.looper().clickOn.load(),"ON did not turn the click on over loops");
   juce::MemoryBlock saved;ex.getStateInformation(saved);set("loopClickOn",2);ex.setStateInformation(saved.getData(),int(saved.getSize()));
   check(juce::roundToInt(raw("loopClickOn"))==2,"A preset changed the click's switch");
   lb.clear();ex.processBlock(lb,lm);check(!ex.looper().clickOn.load(),"OFF did not turn the click off");
   ex.loop(Looper::Cmd::Clear);for(int i=0;i<8;++i){lb.clear();ex.processBlock(lb,lm);}ex.collectLoops();
   check(juce::roundToInt(raw("loopClickOn"))==0,"CLEAR did not put the click's switch back to AUTO");
   lb.clear();ex.processBlock(lb,lm);check(ex.looper().clickOn.load(),"AUTO with no loops is not on");}
  // Inside the Chain the click is the Chain's to add, after every stage.
  auto inChainOwner=std::make_unique<LifebloodProcessor>(true);auto& ic=*inChainOwner;ic.prepareToPlay(48000,256);
  for(auto [id,value]:{std::pair{"loopCount",0.f},std::pair{"loopClick",100.f},std::pair{"bypass",1.f}}){auto* q=ic.state.getParameter(id);q->setValueNotifyingHost(q->convertTo0to1(value));}
  ic.loop(Looper::Cmd::RecPlay);double chained=0;
  for(int block=0;block<100;++block){lb.clear();ic.processBlockBypassed(lb,lm);ic.processLooperAtEnd(lb);chained=std::max(chained,double(lb.getMagnitude(0,256)));}
  check(chained<1e-6,"Lifeblood clicked inside the Chain");check(ic.holdingLoops()&&ic.looperAfterAmp(),"Chain looper not after the amp by default");}
 // State and program recall through the actual processor, including mono to stereo.
 auto pOwner=std::make_unique<LifebloodProcessor>();auto& p=*pOwner;for(int i=0;i<p.getNumPrograms();++i){p.setCurrentProgram(i);juce::MemoryBlock b;p.getStateInformation(b);auto qOwner=std::make_unique<LifebloodProcessor>();auto& q=*qOwner;q.setStateInformation(b.getData(),int(b.getSize()));check(q.getCurrentProgram()==i,"Preset name recall failed");for(auto* param:p.getParameters()){auto* id=dynamic_cast<juce::AudioProcessorParameterWithID*>(param);check(id&&std::abs(param->getValue()-q.state.getParameter(id->paramID)->getValue())<1e-6,"Parameter state lost");}}
 // Old sessions have no EQ fields: reopen flat, preserving the legacy host order.
 {auto qOwner=std::make_unique<LifebloodProcessor>();auto& q=*qOwner;auto old=q.state.copyState();for(int i=Bass;i<Count;++i){old.removeChild(old.getChildWithProperty("id",parameters[size_t(i)].id),nullptr);auto* parameter=q.state.getParameter(parameters[size_t(i)].id);parameter->setValueNotifyingHost(parameter->convertTo0to1(9));}
 juce::MemoryBlock oldBytes;juce::AudioProcessor::copyXmlToBinary(*old.createXml(),oldBytes);q.setStateInformation(oldBytes.getData(),int(oldBytes.getSize()));
 for(int i=Bass;i<Count;++i){std::cout<<"Migrated "<<parameters[size_t(i)].id<<"="<<q.state.getRawParameterValue(parameters[size_t(i)].id)->load()<<"\n";check(std::abs(q.state.getRawParameterValue(parameters[size_t(i)].id)->load()-parameters[size_t(i)].initial)<1e-4,"Old preset inherits EQ");}
 for(int i=0;i<Bass;++i)check(dynamic_cast<juce::AudioProcessorParameterWithID*>(q.getParameters()[i])->paramID==parameters[size_t(i)].id,"Legacy host parameter moved");
 check(dynamic_cast<juce::AudioProcessorParameterWithID*>(q.getParameters()[25])->paramID=="bypass","Legacy bypass moved");
 check(dynamic_cast<juce::AudioProcessorParameterWithID*>(q.getParameters()[26])->paramID=="eqBass","New EQ not appended");}
 {auto qOwner=std::make_unique<LifebloodProcessor>();auto& q=*qOwner;auto old=q.state.copyState();old.setProperty("schema",2,nullptr);for(int i=LowMidGain;i<Count;++i)old.removeChild(old.getChildWithProperty("id",parameters[size_t(i)].id),nullptr);old.removeChild(old.getChildWithProperty("id","eqOn"),nullptr);old.getChildWithProperty("id","preOn").setProperty("value",0,nullptr);old.getChildWithProperty("id","eqBass").setProperty("value",6,nullptr);juce::MemoryBlock bytes;juce::AudioProcessor::copyXmlToBinary(*old.createXml(),bytes);q.setStateInformation(bytes.getData(),int(bytes.getSize()));check(q.state.getRawParameterValue("eqOn")->load()<.5f,"Legacy bypass migration changed sound");check(std::abs(q.state.getRawParameterValue("eqBass")->load()-6)<1e-4,"Legacy EQ tone not retained");}
 for(auto pair:{std::pair{1,1},std::pair{1,2},std::pair{2,2}}){auto l=p.getBusesLayout();l.inputBuses.set(0,juce::AudioChannelSet::canonicalChannelSet(pair.first));l.outputBuses.set(0,juce::AudioChannelSet::canonicalChannelSet(pair.second));check(p.setBusesLayout(l),"Layout unsupported");p.prepareToPlay(48000,64);juce::AudioBuffer<float>b(pair.second,64);b.clear();b.setSample(0,0,.1f);juce::MidiBuffer m;tracking=true;p.processBlock(b,m);tracking=false;}
 check(allocations==0,"Audio callback allocated C++ memory");
 if(argc>1){p.setCurrentProgram(0);std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());auto* ui=dynamic_cast<LifebloodEditor*>(editor.get());check(ui,"Wrong editor");auto& graph=ui->equalizerForTesting();graph.select(3);const float before=p.state.getRawParameterValue("eqHighMid")->load();graph.keyPressed(juce::KeyPress(juce::KeyPress::upKey));check(p.state.getRawParameterValue("eqHighMid")->load()>before,"EQ keyboard fails to change DSP parameter");graph.keyPressed(juce::KeyPress(juce::KeyPress::downKey));
 // Verify actual parent/child hit testing through the board's transform and
 // window scaling, rather than only sending already-local mouse events.
 editor->setVisible(true);
 for(int width:{600,1000,1500}){editor->setSize(width,width*1194/1000);auto local=graph.node(3);auto projected=editor->getLocalPoint(&graph,local);check(editor->getComponentAt(projected.roundToInt())==&graph,"Projected EQ node misses its hit target");check(graph.getLocalPoint(editor.get(),projected).getDistanceFrom(local)<.01f,"Projected EQ coordinate round trip fails");}
 editor->setSize(1000,1194);
 auto origin=graph.node(3);const auto now=juce::Time::getCurrentTime();auto event=[&](juce::Point<float> position,bool dragged){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),position,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,&graph,&graph,now,origin,now,1,dragged);};
 auto down=event(origin,false);graph.mouseDown(down);auto drag=event(origin+juce::Point<float>(14,-17),true);graph.mouseDrag(drag);graph.mouseUp(drag);check(p.state.getRawParameterValue("eqFreq4")->load()>2400&&p.state.getRawParameterValue("eqHighMid")->load()>2,"Dragging EQ does not move frequency and gain");graph.mouseDoubleClick(down);check(std::abs(p.state.getRawParameterValue("eqFreq4")->load()-2400)<.1f,"EQ double-click reset failed");
 // Every control the board names is a control: each knob and switch sits on
 // its printed part and is the component found there.
 for(const auto& k:layout::knobs){auto* c=editor->getComponentAt(juce::Point<float>(k.x,k.y+k.r*.5f).roundToInt());check(c!=nullptr&&dynamic_cast<juce::Slider*>(c)!=nullptr,"A knob is not where the board prints it");}
 for(const auto& s:layout::stomps){auto* c=editor->getComponentAt(juce::Point<float>(s.x,s.y).roundToInt());check(c!=nullptr&&dynamic_cast<juce::Button*>(c)!=nullptr,"A footswitch is not where the board prints it");}
 for(const auto& d:layout::pads){auto* c=editor->getComponentAt(juce::Point<float>(d.x,d.y).roundToInt());check(c!=nullptr&&c->getComponentID()=="loopPad."+juce::String(d.loop),"A loop pad is not where the board prints it");}
 // Keys: RIGHT is REC / PLAY, 1 to 4 the pads, and a key held down acts once,
 // never again on the keyboard's repeat. SPACE is never the looper's, in a
 // DAW or the standalone app. Bypassed, so a license plays no part.
 {juce::AudioBuffer<float> b(2,256);juce::MidiBuffer m;p.prepareToPlay(48000,256);const auto blocks=[&](int n){for(int i=0;i<n;++i){b.clear();p.processBlockBypassed(b,m);}};const auto& view=p.looper();
  check(!ui->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)),"SPACE was taken from the DAW");blocks(4);
  check(view.loop[0].state.load()==Looper::Empty,"SPACE in a DAW touched the looper");
  check(ui->keyPressed(juce::KeyPress(juce::KeyPress::rightKey)),"RIGHT is not the looper's");ui->keyPressed(juce::KeyPress(juce::KeyPress::rightKey));blocks(4);
  check(view.loop[0].state.load()!=Looper::Empty&&view.loop[1].state.load()==Looper::Empty,"A held key acted more than once");
  ui->keyStateChanged(false);check(ui->keyPressed(juce::KeyPress('2')),"2 is not loop 2's pad");blocks(4);
  check(view.loop[1].state.load()!=Looper::Empty,"A key let go does not act again");
  check(!ui->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey,juce::ModifierKeys::commandModifier,0)),"Command-SPACE was taken from the host");
  ui->keyStateChanged(false);check(ui->keyPressed(juce::KeyPress(juce::KeyPress::backspaceKey)),"BACKSPACE is not UNDO");blocks(4);
  check(view.loop[1].state.load()==Looper::Empty&&view.loop[0].state.load()!=Looper::Empty,"UNDO did not remove the newest loop");
  p.loop(Looper::Cmd::Clear);blocks(4);check(!p.holdingLoops(),"CLEAR left loops");
  juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);auto appOwner=std::make_unique<LifebloodProcessor>();juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
  auto& app=*appOwner;app.prepareToPlay(48000,256);std::unique_ptr<juce::AudioProcessorEditor> appEditor(app.createEditor());
  check(!appEditor->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)),"The standalone app took SPACE for the looper");for(int i=0;i<4;++i){b.clear();app.processBlockBypassed(b,m);}
  check(app.looper().loop[0].state.load()==Looper::Empty,"SPACE touched the standalone app's looper");
  check(appEditor->keyPressed(juce::KeyPress(juce::KeyPress::rightKey)),"RIGHT is not the standalone looper's");for(int i=0;i<4;++i){b.clear();app.processBlockBypassed(b,m);}
  check(app.looper().loop[0].state.load()!=Looper::Empty,"RIGHT did not press REC / PLAY in the standalone app");
  app.loop(Looper::Cmd::Clear);for(int i=0;i<4;++i){b.clear();app.processBlockBypassed(b,m);}check(!app.holdingLoops(),"CLEAR left the app's loops");}
 // TEMPO typed: to a tenth of a BPM and within range; Escape leaves it.
 {juce::Component* found=nullptr;std::function<void(juce::Component&)> find=[&](juce::Component& c){if(c.getComponentID()=="loopTempo")found=&c;for(auto* k:c.getChildren())find(*k);};find(*ui);
  auto* tempo=dynamic_cast<jedipalm::TempoWindow*>(found);check(tempo!=nullptr,"No TEMPO window");
  const auto bpm=[&]{return p.state.getRawParameterValue("loopTempo")->load();};
  tempo->typeForTesting("97.34",true);check(std::abs(bpm()-97.3f)<.01f,"A typed tempo was not set to the tenth");
  tempo->typeForTesting("150",false);check(std::abs(bpm()-97.3f)<.01f,"Escape changed the tempo");
  tempo->typeForTesting("999",true);check(std::abs(bpm()-240.f)<.01f,"A typed tempo went past the top");
  auto* q=p.state.getParameter("loopTempo");q->setValueNotifyingHost(q->convertTo0to1(120.f));}
 // A board in use: tuner on and through, loop 1 playing, loop 2 recording.
 p.setCurrentProgram(3);p.prepareToPlay(48000,256);
 for(auto [id,value]:{std::pair{"tunerOn",1.f},std::pair{"tunerMute",0.f},std::pair{"eqMid",-5.f},std::pair{"loopBars",0.f},std::pair{"loopCount",0.f},std::pair{"loopTempo",120.f}}){auto* q=p.state.getParameter(id);q->setValueNotifyingHost(q->convertTo0to1(value));}
 p.loop(Looper::Cmd::RecPlay);
 juce::Random noise(421);juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;for(int step=0;step<220;++step){if(step==140)p.loop(Looper::Cmd::Pad,1);for(int block=0;block<6;++block){for(int sample=0;sample<256;++sample){float t=float(step*6*256+block*256+sample)/48000.f;float envelope=.015f+.35f*std::exp(-7.f*std::fmod(t,.55f));float x=(noise.nextFloat()-.5f)*envelope+.25f*envelope*std::sin(t*2*juce::MathConstants<float>::pi*110.f);audio.setSample(0,sample,x);audio.setSample(1,sample,x*.9f);}tracking=true;p.processBlock(audio,midi);tracking=false;}ui->advanceVisualsForTesting();}ui->advanceVisualsForTesting();check(allocations==0,"Callback with active graphics allocated");
 check(p.looper().loop[0].state.load()==Looper::Playing&&p.looper().loop[1].state.load()==Looper::Recording,"The preview's loops are not playing and recording");
 juce::File file(argv[1]);juce::PNGImageFormat png;
 const auto save=[&](const juce::Image& image,const juce::String& suffix){auto out=file.getSiblingFile(file.getFileNameWithoutExtension()+suffix+".png");out.deleteFile();auto stream=out.createOutputStream();check(stream!=nullptr&&png.writeImageToStream(image,*stream),"Cannot write a preview");};
 save(editor->createComponentSnapshot(editor->getLocalBounds(),true,1.5f),"");
 save(editor->createComponentSnapshot(juce::Rectangle<int>(528,572,444,448),true,3.f),"-looper");
 save(editor->createComponentSnapshot(juce::Rectangle<int>(28,96,944,448),true,2.f),"-top");
 ui->expandEqForTesting(true);save(editor->createComponentSnapshot(editor->getLocalBounds(),true,1.5f),"-eq");ui->expandEqForTesting(false);
 ui->showSetupForTesting(true);save(editor->createComponentSnapshot(editor->getLocalBounds(),true,1.5f),"-setup");
 check(ui->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),"ESCAPE does not close SETUP");
  // Complete Chain tab: the same 1000x1194 board, so switching between the
  // four plugins never resizes the host window.
  {
   auto chainOwner=std::make_unique<LifebloodProcessor>(true);auto& cp=*chainOwner;
   check(cp.isHostedInChain(),"Hosted in the Chain did not select the Chain layout");
   cp.prepareToPlay(48000,256);
   std::unique_ptr<juce::AudioProcessorEditor> chainEditor(cp.createEditor());
   check(chainEditor!=nullptr,"No Chain editor");
   chainEditor->setSize(1000,1194);
   auto portraitShot=chainEditor->createComponentSnapshot(chainEditor->getLocalBounds(),true,1.f);
   check(portraitShot.getWidth()==1000&&portraitShot.getHeight()==1194,"Chain tab is not the shared size");
   save(portraitShot,"-chain");}
  editor->setSize(600,716);save(editor->createComponentSnapshot(editor->getLocalBounds(),true,1.f),"-small");
  // LOOP LENGTH's menu: the usual lengths, then CUSTOM. Clicked as a player
  // clicks it, chosen from, and clicked again, it opens every time, and the
  // window shows the length chosen, CUSTOM's included.
  {editor->setSize(1000,1194);juce::ComboBox* length=nullptr;
   std::function<void(juce::Component&)> findIn=[&](juce::Component& c){if(c.getComponentID()=="loopBars")length=dynamic_cast<juce::ComboBox*>(&c);for(auto* k:c.getChildren())findIn(*k);};findIn(*editor);
   check(length!=nullptr,"No LOOP LENGTH window");
   const auto click=[&]{const auto at=length->getLocalBounds().getCentre().toFloat();const auto when=juce::Time::getCurrentTime();
    length->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),at,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,length,length,when,at,when,1,false));
    check(length->isPopupActive(),"LOOP LENGTH's menu does not open when clicked");length->showPopup();};
   const auto shows=[&](const char* text,int bars){ui->advanceVisualsForTesting();check(length->getText()==text&&p.loopBars()==bars,"LOOP LENGTH does not show the length chosen");};
   click();
   juce::Component* menu=nullptr;for(int i=0;i<juce::Desktop::getInstance().getNumComponents();++i)if(auto* c=juce::Desktop::getInstance().getComponent(i);c!=editor.get())menu=c;
   check(menu!=nullptr,"LOOP LENGTH did not open its menu");
   save(menu->createComponentSnapshot(menu->getLocalBounds(),true,2.f),"-length-menu");
   ui->chooseLoopLengthForTesting(107);juce::PopupMenu::dismissAllActiveMenus();shows("7 BARS",7);
   click();ui->chooseLoopLengthForTesting(109);juce::PopupMenu::dismissAllActiveMenus();shows("9 BARS",9);
   click();ui->chooseLoopLengthForTesting(0);juce::PopupMenu::dismissAllActiveMenus();shows("9 BARS",9);
   click();ui->chooseLoopLengthForTesting(3);juce::PopupMenu::dismissAllActiveMenus();shows("4 BARS",4);
   click();ui->chooseLoopLengthForTesting(105);juce::PopupMenu::dismissAllActiveMenus();shows("5 BARS",5);
   check(!length->isPopupActive(),"LOOP LENGTH's menu stays open after a choice");}
 }
 std::cout<<"PASS: sustain, noise floor, compressor, looper, click, peak guard, PDC, variable blocks, sample rates, mono/stereo, presets, state, zero callback allocations\n";
 }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
