#include "Engine.h"
#include <cmath>
#include <optional>
namespace spectre {
namespace {
float dbGain(float x){return x==0.f?1.f:std::pow(10.f,x*.05f);}
float safe(float x){return std::isfinite(x)?std::clamp(x,-16.f,16.f):0.f;}
}

void Engine::prepare(double sr,int block){
 rate=std::clamp(sr,8000.,384000.);
 // Room for a block longer than promised without allocating on the audio
 // thread; process() splits anything longer still.
 const size_t room=size_t(std::max(block,4096));
 values.assign(room,{});
 for(auto* v:{&aBanshee,&aBoard,&aPhantom,&fixedNow,&gainIn,&gainOut,&heard,&treadle,&raw[0],&raw[1],&x[0],&x[1]})v->assign(room,0.f);
 phantomIdle.assign(room,0);picked.assign(room,0);
 doppel.prepare(rate);voicing.prepare(rate);phantom.prepare(rate);brain.prepare(rate);ambience.prepare(rate);
 for(auto& v:smooth)v.reset(rate,.03);
 smooth[Treadle].reset(rate,.005);
 for(auto& v:enabled)v.reset(rate,.01);
 steady.reset(rate,.015);volume.reset(rate,.004);wetGain.reset(rate,.01);
 bloomUp=float(1.-std::exp(-16./(.05*rate)));bloomDown=float(1.-std::exp(-16./(2.5*rate)));   // per 16 samples
 keyHold=int(10*rate);first=true;samples=0;reset();
}

void Engine::reset() noexcept {
 doppel.reset();voicing.reset();phantom.reset();brain.reset();ambience.reset();toneState=toneSide=0;bloomDecay=.6f;keyQuiet=1<<30;keyActive=false;lastTone=-1;counter=0;frozen=false;
}

void Engine::process(juce::AudioBuffer<float>& buffer,int inputs,const Settings& s,const juce::AudioBuffer<float>* key) noexcept {
 const int n=buffer.getNumSamples(),room=capacity();
 if(buffer.getNumChannels()<=0||room<=0)return;
 for(int at=0;at<n;at+=room){
  const int length=std::min(room,n-at);
  juce::AudioBuffer<float> part(buffer.getArrayOfWritePointers(),buffer.getNumChannels(),at,length);
  std::optional<juce::AudioBuffer<float>> keyPart;
  if(key&&key->getNumSamples()>=n)keyPart.emplace(const_cast<float* const*>(key->getArrayOfReadPointers()),key->getNumChannels(),at,length);
  begin(length,s,keyPart?&*keyPart:nullptr,at==0);run(part,inputs,boardOrder.data(),pedal::count,true,true);finish();
 }
}

// What the ears hear for this sample: the sidechain while it is live, else the board's own input.
float Engine::ears(int i,float own) noexcept {
 if(keys==0){keyQuiet=keyHold;return own;}
 float k=0;for(int c=0;c<keys;++c)k+=keyed->getSample(c,i);k=safe(k/float(keys));
 if(k!=0.f)keyQuiet=0;else if(keyQuiet<keyHold)++keyQuiet;
 return keyQuiet<keyHold?k:own;
}

void Engine::begin(int n,const Settings& s,const juce::AudioBuffer<float>* key,bool newBlock) noexcept {
 now=s;samples=std::clamp(n,0,capacity());counterAt=counter;
 for(int p=0;p<Count;++p){
  const auto& info=parameters[size_t(p)];
  const float v=std::isfinite(s.value[size_t(p)])?std::clamp(s.value[size_t(p)],info.lo,info.hi):info.initial;
  if(first)smooth[size_t(p)].setCurrentAndTargetValue(v);else smooth[size_t(p)].setTargetValue(v);
 }
 const float on[3]={s.on[0]?1.f:0.f,s.bypass?0.f:1.f,s.on[2]?1.f:0.f};
 for(size_t e=0;e<3;++e){if(first)enabled[e].setCurrentAndTargetValue(on[e]);else enabled[e].setTargetValue(on[e]);}
 if(first)steady.setCurrentAndTargetValue(s.steady?1.f:0.f);else steady.setTargetValue(s.steady?1.f:0.f);
 mode=std::clamp(s.swellMode,0,modeCount-1);
 doppelWanted=s.on[1]!=s.rise;   // RISE is the opposite of the switch while held
 filterControls.mode=std::clamp(s.filterMode,0,2);filterControls.down=s.filterDown;
 autoControls.source=std::clamp(s.autoSource,0,autoCount-1);autoControls.shape=std::clamp(s.autoShape,0,shapeCount-1);autoControls.sync=s.autoSync;
 brain.setHost(s.hostBpm,s.hostPpq,s.hostPlaying);
 autoOn=autoControls.source!=Brain::Pedal;
 if(first)doppel.snapTo(doppelWanted?s.value[Interval]+s.value[Detune]*.01f:0.f);
 // The ambience: which room, and what the knobs make of it. HALO lays
 // Wraith's octave halo over it; BLOOM's room is the cathedral.
 wraith.mode=mode==BloomMode?revenant::Wraith::cathedral:revenant::Wraith::hall;
 wraith.duck=false;
 ambient=s.on[0]&&!s.bypass&&mode!=Volume;
 if(newBlock)inputPeak=outputPeak=ambiencePeak=0;
 keyed=key;keys=key&&key->getNumSamples()>=samples?std::min(2,key->getNumChannels()):0;
 doppelDelay=0;
 // Bypassed with the ambience silent: the input untouched, the lines kept full.
 asleep=s.bypass&&!enabled[1].isSmoothing()&&enabled[1].getCurrentValue()==0&&ambience.asleep();
 if(asleep){
  for(auto& v:smooth)v.skip(samples);for(auto& v:enabled)v.skip(samples);steady.skip(samples);volume.skip(samples);wetGain.skip(samples);
  first=false;return;
 }
 fresh=first;first=false;
 for(int i=0;i<samples;++i){
  const auto k=size_t(i);
  auto& v=values[k];for(int p=0;p<Count;++p)v[size_t(p)]=smooth[size_t(p)].getNextValue();
  aBanshee[k]=enabled[0].getNextValue();aBoard[k]=enabled[1].getNextValue();aPhantom[k]=enabled[2].getNextValue();fixedNow[k]=steady.getNextValue();
  phantomIdle[k]=aPhantom[k]==0.f&&!enabled[2].isSmoothing()&&!s.on[2];
  // INPUT and OUTPUT only cost a pow when they move.
  if(v[Input]!=gainDb[0]){gainDb[0]=v[Input];gain[0]=dbGain(v[Input]);}
  if(v[Output]!=gainDb[1]){gainDb[1]=v[Output];gain[1]=dbGain(v[Output]);}
  gainIn[k]=gain[0];gainOut[k]=gain[1];
 }
}

// ── AUTO ── moves the treadle when no foot does; it always listens, so
// switching to it mid-song lands on the beat and the playing. It hears the
// first group's input (after INPUT) when the sidechain is quiet.
void Engine::listen(int used) noexcept {
 for(int i=0;i<samples;++i){
  const auto k=size_t(i);
  float m=0;for(int c=0;c<used;++c)m+=x[size_t(c)][k];m/=float(used);
  heard[k]=ears(i,m);
  if(asleep){brain.process(heard[k],autoControls);picked[k]=0;continue;}
  const auto& v=values[k];
  autoControls.speed=v[AutoSpeed];autoControls.sens=v[AutoSens];autoControls.depth=v[AutoDepth];autoControls.bpm=v[Tempo];
  const float moved=brain.process(heard[k],autoControls);
  picked[k]=brain.picked();
  treadle[k]=autoOn?moved:v[Treadle]*.01f;
 }
}

void Engine::run(juce::AudioBuffer<float>& buffer,int inputs,const int* pedals,int count,bool firstGroup,bool lastGroup) noexcept {
 juce::ScopedNoDenormals noDenormals;
 const int channels=buffer.getNumChannels(),n=std::min(samples,buffer.getNumSamples());
 if(channels<=0||n<=0)return;
 const int used=std::min(channels,2),highest=std::min(inputs,channels)-1;
 for(int c=0;c<2;++c){auto* r=raw[size_t(c)].data();for(int i=0;i<n;++i)r[i]=inputs>0?safe(buffer.getSample(std::min(c,highest),i)):0.f;}
 const float* dry[2]={raw[0].data(),raw[1].data()};
 float* xs[2]={x[0].data(),x[1].data()};
 if(asleep){
  for(int c=0;c<2;++c)std::copy(dry[c],dry[c]+n,xs[c]);
  if(firstGroup)listen(used);
  for(int k=0;k<count;++k){
   if(pedals[k]==pedal::doppel)for(int i=0;i<n;++i){float m=0;for(int c=0;c<used;++c)m+=xs[c][i];doppel.push(m/float(used),used>1?.5f*(xs[0][i]-xs[1][i]):0.f);}
   else if(pedals[k]==pedal::phantom)for(int i=0;i<n;++i)phantom.track(heard[size_t(i)]);
  }
  for(int i=0;i<n;++i)for(int c=0;c<channels;++c){
   const float y=c<2?dry[c][i]:0.f;buffer.setSample(c,i,y);
   if(c<2&&firstGroup)inputPeak=std::max(inputPeak,std::abs(y));
   if(c<2&&lastGroup)outputPeak=std::max(outputPeak,std::abs(y));
  }
  return;
 }
 for(int i=0;i<n;++i)for(int c=0;c<used;++c){
  xs[c][i]=dry[c][i]*gainIn[size_t(i)];
  if(firstGroup)inputPeak=std::max(inputPeak,std::abs(xs[c][i]));
 }
 if(used==1)std::copy(xs[0],xs[0]+n,xs[1]);
 if(firstGroup)listen(used);
 for(int k=0;k<count;++k)switch(pedals[k]){
  case pedal::doppel:shift(used);break;
  case pedal::phantom:filter(used);break;
  case pedal::banshee:swell(channels,used);break;
  default:break;
 }
 for(int i=0;i<n;++i){
  const auto k=size_t(i);
  const float gain=lastGroup?gainOut[k]:1.f/gainIn[k],through=aBoard[k];
  for(int c=0;c<channels;++c){
   if(c>=2){buffer.setSample(c,i,0);continue;}
   const float out=dry[c][i]+(xs[c][i]*gain-dry[c][i])*through;
   buffer.setSample(c,i,out);
   if(lastGroup)outputPeak=std::max(outputPeak,std::abs(out));
  }
 }
}

// ── DOPPEL ── a fixed interval, gliding there when switched on or by RISE.
// It shifts the mono sum and, in stereo, the side with it on the same heads
// (Shifter), so at full MIX none of the original pitch is left; it adds its
// change to each channel, so at zero MIX the board is its input exactly.
void Engine::shift(int used) noexcept {
 float* xs[2]={x[0].data(),x[1].data()};
 for(int i=0;i<samples;++i){
  const auto k=size_t(i);const auto& v=values[k];
  if((counterAt+unsigned(i))%16==0){   // a sample counter, so any block size gives the same audio
   doppel.setGlide(std::max(.5f,v[ShiftGlide]));
   if(v[ShiftTone]!=lastTone){
    lastTone=v[ShiftTone];
    const double hz=1200.*std::pow(16.,double(lastTone)*.01);   // 1.2 kHz to past hearing
    toneCoeff=float(1.-std::exp(-2.*3.141592653589793*std::min(hz,.45*rate)/rate));
   }
  }
  float m=0;for(int c=0;c<used;++c)m+=xs[c][i];m/=float(used);
  const float side=used>1?.5f*(xs[0][i]-xs[1][i]):0.f;
  if(attackSplice&&picked[k])doppel.attack();
  const float target=doppelWanted?v[Interval]+v[Detune]*.01f:0.f;
  if(!doppelWanted&&doppel.wetness()==0.f&&std::abs(doppel.currentShift())<.02f){
   doppel.push(m,side);toneState=m;toneSide=side;
  } else {
   float ys=0;
   const float raw=used>1?doppel.process(m,target,side,ys):doppel.process(m,target);
   const float wet=doppel.wetness(),mix=v[ShiftMix]*.01f;
   voicing.follow(doppel.currentShift());
   // Its voicing and TONE colour the shifted voice only, never the dry note.
   const float y=raw+(voicing.process(raw,0)-raw)*wet;
   toneState+=(y-toneState)*toneCoeff;
   const float voice=y+(toneState-y)*wet;
   const float d=(voice-m)*mix;   // the shifter fades itself in and out
   float e=0;
   if(used>1){
    const float s=ys+(voicing.process(ys,1)-ys)*wet;
    toneSide+=(s-toneSide)*toneCoeff;
    e=(s+(toneSide-s)*wet-side)*mix;
   }
   doppelDelay=std::max(doppelDelay,doppel.delayMilliseconds()*wet);
   xs[0][i]+=d+e;xs[1][i]+=d-e;
  }
 }
}

// ── PHANTOM ── its detector hears the dry input; its filter, what reaches it.
void Engine::filter(int used) noexcept {
 float* xs[2]={x[0].data(),x[1].data()};
 for(int i=0;i<samples;++i){
  const auto k=size_t(i);
  if(phantomIdle[k]){phantom.track(heard[k]);continue;}
  const auto& v=values[k];
  float m=0;for(int c=0;c<used;++c)m+=xs[c][i];m/=float(used);
  filterControls.sens=v[FilterSens];filterControls.peak=v[FilterPeak];filterControls.response=v[FilterResponse];filterControls.range=v[FilterRange];
  filterControls.pedal=now.filterWah?treadle[k]:-1.f;
  const float y=phantom.process(heard[k],m,filterControls);
  const float f=m+(y-m)*v[FilterMix]*.01f*aPhantom[k];
  for(int c=0;c<2;++c)xs[c][i]+=f-m;
 }
}

// ── BANSHEE ── the treadle from MIN to the toe, or full while STEADY
// (PHANTOM's wah still follows the treadle).
void Engine::swell(int channels,int used) noexcept {
 float* xs[2]={x[0].data(),x[1].data()};
 for(int i=0;i<samples;++i){
  const auto k=size_t(i);const auto& v=values[k];const float t=treadle[k];
  const float amount=v[SwellMin]*.01f+(1-v[SwellMin]*.01f)*(t+(1-t)*fixedNow[k]);
  // VOLUME and SWELL scale the board; the others leave it where it is.
  // WASH, HALO and FREEZE turn the ambience up with the treadle; SWELL and
  // BLOOM send it everything (SWELL's send is already swelled).
  const bool scales=mode==Volume||mode==Swell;
  volume.setTargetValue(scales?volumeGain(amount):1.f);
  wetGain.setTargetValue(mode==Wash||mode==HaloMode||mode==Freeze?amount:1.f);
  if(fresh&&i==0){volume.setCurrentAndTargetValue(volume.getTargetValue());wetGain.setCurrentAndTargetValue(wetGain.getTargetValue());}
  const float gV=1+(volume.getNextValue()-1)*aBanshee[k],gW=wetGain.getNextValue();
  // FREEZE hangs at the toe; STEADY keeps its ambience full and open instead.
  if(mode==Freeze&&!now.steady){if(amount>.92f)frozen=true;else if(amount<.85f)frozen=false;}else frozen=false;
  float board[2]={xs[0][i]*gV,xs[1][i]*gV};
  float wl=0,wr=0;
  if(ambient||!ambience.asleep()){
   if((counterAt+unsigned(i))%16==0){
    // MIX: Wraith's level runs to 4x at 1; BANSHEE's full MIX is .6 of it,
    // an ambience a little over the note, for pads; halfway sits under it.
    wraith.level=v[SwellMix]*.006f;wraith.tone=v[SwellGlass]*.01f;
    // BLOOM: the space grows as fast as the treadle and shrinks over a few
    // seconds, so heeling back never chops a long tail off.
    const float grow=.6f+(std::min(10.f,v[SwellDecay]*2.f)-.6f)*amount;
    bloomDecay+=(grow-bloomDecay)*(grow>bloomDecay?bloomUp:bloomDown);
    wraith.decay=mode==BloomMode?bloomDecay:v[SwellDecay];
    wraith.bloom=mode==BloomMode?amount:mode==Swell?.35f:mode==HaloMode?.3f:.2f;
    wraith.shimmer=mode==HaloMode?1.f:0.f;
    wraith.freeze=frozen;
   }
   wraith.engaged=ambient?aBanshee[k]*aBoard[k]:0.f;
   ambience.tick(board[0],used>1?board[1]:board[0],wraith,wl,wr);
   wl*=gW;wr*=gW;ambiencePeak=std::max(ambiencePeak,std::max(std::abs(wl),std::abs(wr)));
  }
  for(int c=0;c<2;++c)xs[c][i]=board[c]+(channels==1?.5f*(wl+wr):c==0?wl:wr);
  if(i==samples-1){swellAmount=now.on[0]?amount:0.f;swellGain=gV;}
 }
}

void Engine::finish() noexcept {
 const auto& s=now;
 if(asleep){
  outputPeak=inputPeak;bansheeActive=doppelActive=phantomActive=false;doppelShift=0;delayMilliseconds=0;keyActive=keyQuiet<keyHold;return;
 }
 counter+=unsigned(samples);
 decayNow=mode==BloomMode?bloomDecay:std::clamp(s.value[SwellDecay],.3f,10.f);
 phantomActive=s.on[2];filterHz=phantom.cutoffHz();filterSweep=phantom.sweep();
 bansheeActive=s.on[0];doppelActive=doppelWanted||doppel.wetness()>0.f;
 doppelShift=doppelActive?doppel.currentShift():0.f;
 delayMilliseconds=doppelDelay;
 treadleNow=autoOn?brain.position()*std::clamp(s.value[AutoDepth],0.f,100.f)*.01f:std::clamp(s.value[Treadle],0.f,100.f)*.01f;
 keyActive=keyQuiet<keyHold;picks=brain.pickCount();tempoNow=brain.tempo(autoControls);tempoLocked=brain.locked(autoControls);tempoFromHost=s.hostBpm>0;
}
}
