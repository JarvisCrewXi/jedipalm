#include "Engine.h"
#include <cmath>
namespace revenant {
namespace {
float dbGain(float x){return std::pow(10.f,x*.05f);}
float safe(float x){return std::isfinite(x)?std::clamp(x,-16.f,16.f):0.f;}
// Transparent below .7, firm above it. A plain tanh across the whole range
// would colour a digital repeat that is supposed to stay clean, but a feedback
// path with no ceiling at all runs away at repeats past 100%.
float softLimit(float x) noexcept {
 const float a=std::abs(x);
 return a<=.7f?x:std::copysign(.7f+.3f*std::tanh((a-.7f)/.3f),x);
}
// Voice placement. Each column sums to one, so changing mode never changes level.
constexpr float chorusBase[3][3]={{5.2f,0,0},{6.4f,9.1f,12.3f},{7.0f,9.6f,0}};
constexpr float chorusSpan[3][3]={{2.9f,0,0},{2.2f,2.6f,3.0f},{1.5f,1.7f,0}};
constexpr double chorusPhase[3][3]={{0,0,0},{0,1.0/3.0,2.0/3.0},{0,.5,0}};
constexpr float chorusPan[3][3][2]={{{1,1},{0,0},{0,0}},
                                    {{.534f,.133f},{.333f,.334f},{.133f,.533f}},
                                    {{1,0},{0,1},{0,0}}};
}

void Engine::prepare(double sr,int block){
 sleeping=false;
 rate=std::clamp(sr,8000.,384000.);
 // BS.1770's K-weighting at this rate, for Velvet's level.
 for(auto& pair:velvetWeighting){
  double k=std::tan(juce::MathConstants<double>::pi*1681.974450955533/rate),q=.7071752369554196,vh=std::pow(10.,3.999843853973347/20),vb=std::pow(vh,.4996667741545416),a=1+k/q+k*k;
  pair[0]={(vh+vb*k/q+k*k)/a,2*(k*k-vh)/a,(vh-vb*k/q+k*k)/a,2*(k*k-1)/a,(1-k/q+k*k)/a,0,0};
  k=std::tan(juce::MathConstants<double>::pi*38.13547087602444/rate);q=.5003270373238773;a=1+k/q+k*k;
  pair[1]={1,-2,1,2*(k*k-1)/a,(1-k/q+k*k)/a,0,0};
 }
 velvetBlockLength=std::max(1,int(rate*.05));velvetKey=0;velvetLocked=false;velvetDryBlock=velvetWetBlock=velvetDrySum=velvetWetSum=0;velvetCount=velvetBlocks=0;
 // Room for a block longer than promised (hosts do send them) without
 // allocating on the audio thread; process() splits anything longer still.
 const size_t room=size_t(std::max(block,4096));
 values.assign(room,{});switches.assign(room,{});delayTails.assign(room,1.f);wraithTails.assign(room,1.f);
 for(auto* v:{&raw[0],&raw[1],&x[0],&x[1],&seenIn,&seenOut,&seenChorus,&seenFlange,&seenTrem,&seenVelvet,&seenEcho,&seenWraith})v->assign(room,0.f);
 for(int c=0;c<2;++c){
  chorusLine[size_t(c)].prepare(int(rate*.05)+8);
  flangeLine[size_t(c)].prepare(int(rate*.04)+8);
  delayLine[size_t(c)].prepare(int(rate*(longestDelay+.2))+8);
  // Stage counts are the real thing: an MN3007 for the chorus, a long
  // BL3208-class line for the delay. They decide how dark each one goes.
  chorusBbd[size_t(c)].prepare(rate,1024);
  delayBbd[size_t(c)].prepare(rate,4096);
  repeat[size_t(c)].prepare(rate);
  tremSplit[size_t(c)].set(760,rate);
  chorusTone[size_t(c)].set(5200,rate);
  flangeDamp[size_t(c)].set(4200,rate);
  flangeWarmth[size_t(c)].set(7800,rate);
 }
 for(auto& voice:velvet)voice.prepare(rate);
 velvetGlide=float(1-std::exp(-1/(.01*rate)));velvetBlend=0;
 transport.prepare(rate);
 wraith.prepare(rate);
 for(auto& v:smooth)v.reset(rate,.03);
 for(auto& v:enabled)v.reset(rate,.025);
 first=true;samples=0;reset();
}

void Engine::reset() noexcept {
 for(auto& voice:velvet)voice.reset();velvetBlend=0;velvetShared=true;
 wraith.reset();
 for(int c=0;c<2;++c){
  chorusLine[size_t(c)].clear();flangeLine[size_t(c)].clear();delayLine[size_t(c)].clear();
  chorusBbd[size_t(c)].clear();delayBbd[size_t(c)].clear();repeat[size_t(c)].prepare(rate);
  tremSplit[size_t(c)].clear();chorusTone[size_t(c)].clear();flangeDamp[size_t(c)].clear();flangeWarmth[size_t(c)].clear();
  flangeFeedback[size_t(c)]=0;opticalLag[size_t(c)]=0;
 }
 chorusLfo.reset();flangeLfo.reset();tremLfo.reset();delayModLfo.reset(.31);
 delayGlide=.42;counter=0;chorusActive=-1;chorusFade=1;
}

void Engine::process(juce::AudioBuffer<float>& buffer,int inputs,const Settings& s) noexcept {
 const int n=buffer.getNumSamples(),room=capacity();
 if(buffer.getNumChannels()<=0||room<=0)return;
 for(int at=0;at<n;at+=room){
  const int length=std::min(room,n-at);
  juce::AudioBuffer<float> part(buffer.getArrayOfWritePointers(),buffer.getNumChannels(),at,length);
  begin(length,s,at==0);run(part,inputs,boardOrder.data(),pedal::count,true,true);finish();
 }
}

void Engine::begin(int n,const Settings& s,bool newBlock) noexcept {
 now=s;samples=std::clamp(n,0,capacity());counterAt=counter;
 for(int p=0;p<Count;++p){
  const auto& info=parameters[size_t(p)];
  const float v=std::isfinite(s.value[size_t(p)])?std::clamp(s.value[size_t(p)],info.lo,info.hi):info.initial;
  if(first)smooth[size_t(p)].setCurrentAndTargetValue(v);else smooth[size_t(p)].setTargetValue(v);
 }
 // Switch 0 was the tuner. It is retired, so it can neither mute nor colour.
 for(size_t e=0;e<8;++e){
  const float v=e==0?0.f:e<7?(s.on[e]?1.f:0.f):(s.bypass?0.f:1.f);
  if(first)enabled[e].setCurrentAndTargetValue(v);else enabled[e].setTargetValue(v);
 }
 const bool flagged=newBlock&&recalled.exchange(false);
 snap=first;recall=flagged&&!first;first=false;
 // A recalled preset is a new sound, so the last chain's repeats and room
 // do not trail into it as they do when a pedal is switched off by foot: a
 // DELAY or WRAITH the new preset has off fades out in 120 ms and is
 // cleared. Ringing on, a clean chain's room took the heavy chain's MIX and
 // voicing (up to four times as loud) and its echoes ran into the new tone
 // for a second or more.
 if(recall){tailLength=std::max(1,int(rate*.12));tailDelay=!s.on[4];tailWraith=!s.on[6];tailLeft=tailDelay||tailWraith?tailLength:0;}
 if(newBlock)inputPeak=outputPeak=echoPeak=wraithPeak=0;
 asleep=s.bypass&&!enabled[7].isSmoothing()&&enabled[7].getCurrentValue()==0;
 if(asleep){
  if(!sleeping){reset();sleeping=true;}
  for(auto& v:smooth)v.skip(samples);for(auto& v:enabled)v.skip(samples);
  return;
 }
 // Waking: reset() cleared the lines and put the delay back at 420 ms, so it
 // starts at its own time, as a preset does, rather than gliding there and
 // bending the first repeats after the bypass.
 if(sleeping){sleeping=false;snap=true;}

 // Host state, constant for the block. Deriving it here rather than per sample
 // keeps the result identical whatever block size the host hands us.
 bpm=std::isfinite(s.bpm)&&s.bpm>0?std::clamp(s.bpm,20.,300.):120.;
 tremBeats=divisions[size_t(std::clamp(s.tremDiv,0,5))];
 // SYNC in a DAW that is playing: on the beat, not only at its tempo. Each
 // block the pulse is drawn toward where the bar says it should be (a
 // transport start or a jump lands it at once).
 if(s.tremSync&&s.hostPlaying&&s.hostPpq>=0&&std::isfinite(s.hostPpq)){
  const double want=s.hostPpq/double(tremBeats);
  double gap=(want-std::floor(want))-tremLfo.phase;gap-=std::floor(gap+.5);
  if(std::abs(gap)>1e-9){const double to=tremLfo.phase+(std::abs(gap)>.25?gap:.2*gap);tremLfo.reset(to-std::floor(to));}
 }
 delayBeats=divisions[size_t(std::clamp(s.delayDiv,0,5))];
 if(chorusActive<0)chorusActive=std::clamp(s.chorusMode,0,2);

 clearAt=-1;clearDelay=clearWraith=false;
 for(int i=0;i<samples;++i){
  float tail=1;
  if(tailLeft>0){
   tail=float(--tailLeft)/float(tailLength);tail*=tail;
   if(tailLeft==0){clearAt=i;clearDelay=tailDelay;clearWraith=tailWraith;tailDelay=tailWraith=false;}
  }
  delayTails[size_t(i)]=tailDelay?tail:1.f;wraithTails[size_t(i)]=tailWraith?tail:1.f;
  auto& v=values[size_t(i)];for(int p=0;p<Count;++p)v[size_t(p)]=smooth[size_t(p)].getNextValue();
  auto& on=switches[size_t(i)];for(size_t e=0;e<8;++e)on[e]=enabled[e].getNextValue();
 }
}

void Engine::run(juce::AudioBuffer<float>& buffer,int inputs,const int* pedals,int count,bool firstGroup,bool lastGroup) noexcept {
 juce::ScopedNoDenormals noDenormals;
 const int channels=buffer.getNumChannels(),n=std::min(samples,buffer.getNumSamples());
 if(channels<=0||n<=0)return;
 const int highest=std::min(inputs,channels)-1;
 for(int c=0;c<2;++c){auto* r=raw[size_t(c)].data();for(int i=0;i<n;++i)r[i]=inputs>0?safe(buffer.getSample(std::min(c,highest),i)):0.f;}
 const float* dry[2]={raw[0].data(),raw[1].data()};
 if(asleep){
  for(int i=0;i<n;++i)for(int c=0;c<channels;++c){
   const float y=c<2?dry[c][i]:0.f;buffer.setSample(c,i,y);
   if(firstGroup)inputPeak=std::max(inputPeak,std::abs(y));
   if(lastGroup)outputPeak=std::max(outputPeak,std::abs(y));
  }
  return;
 }
 float* l=x[0].data();float* r=x[1].data();
 for(int i=0;i<n;++i){
  const float g=dbGain(values[size_t(i)][size_t(Input)]);
  l[i]=dry[0][i]*g;r[i]=dry[1][i]*g;
  if(firstGroup){inputPeak=std::max({inputPeak,std::abs(l[i]),std::abs(r[i])});seenIn[size_t(i)]=std::max(std::abs(dry[0][i]),std::abs(dry[1][i]));}
 }
 for(int k=0;k<count;++k)switch(pedals[k]){
  case pedal::chorus:chorus(n,channels);break;
  case pedal::flanger:flanger(n,channels);break;
  case pedal::delay:delay(n,channels);break;
  case pedal::velvet:drive(n);break;
  case pedal::tremolo:tremolo(n,channels);break;
  case pedal::wraith:room(n);break;
  default:break;
 }
 for(int i=0;i<n;++i){
  const auto& v=values[size_t(i)];
  if(lastGroup)seenOut[size_t(i)]=std::max(std::abs(l[i]),std::abs(r[i]));
  const float gain=lastGroup?dbGain(v[size_t(Output)]):1.f/dbGain(v[size_t(Input)]);
  const float y[2]={safe(l[i]*gain),safe(r[i]*gain)};
  const float on=switches[size_t(i)][7];
  for(int c=0;c<channels;++c){
   const int source=std::min(c,1);
   const float out=dry[source][i]+on*((c<2?y[source]:0.f)-dry[source][i]);
   buffer.setSample(c,i,out);
   if(lastGroup)outputPeak=std::max(outputPeak,std::abs(out));
  }
 }
}

void Engine::finish() noexcept {
 if(asleep||samples<=0)return;
 if(analysis){
  const unsigned every=std::max(1u,unsigned(rate/120.));
  for(int i=0;i<samples;++i)if((counterAt+unsigned(i))%every==0){
   const auto k=size_t(i);AnalysisFrame f;
   f.in=seenIn[k];f.out=seenOut[k];f.chorus=seenChorus[k];f.flange=seenFlange[k];
   f.trem=seenTrem[k];f.velvet=seenVelvet[k];f.echo=seenEcho[k];f.wraith=seenWraith[k];
   analysis->push(f);
  }
 }
 counter+=unsigned(samples);
}

// ── Chorus ─────────────────────────────────────────────────────────────
void Engine::chorus(int n,int channels) noexcept {
 float* xs[2]={x[0].data(),x[1].data()};
 const int wanted=std::clamp(now.chorusMode,0,2);
 // A change of chorus voicing dips the chorus to dry over 8 ms and comes
 // back in the new voicing: its voices sit at other delays, so a straight
 // swap was a click.
 const float step=float(1./(.008*rate));
 for(int i=0;i<n;++i){
  const auto& v=values[size_t(i)];const auto& on=switches[size_t(i)];
  // Filter coefficients are the only expensive per-sample work, so they move on
  // a sample counter rather than a block boundary: same audio at any block size.
  if((counterAt+unsigned(i))%16==0)for(int c=0;c<2;++c){chorusTone[size_t(c)].set(v[size_t(ChorusTone)],rate);chorusBbd[size_t(c)].setDelay(.007f,v[size_t(ChorusTone)]);}
  chorusLfo.setRate(v[size_t(ChorusRate)],rate);chorusLfo.advance();
  if(wanted!=chorusActive&&on[1]<=0)chorusFade=0;
  chorusFade=wanted==chorusActive?std::min(1.f,chorusFade+step):std::max(0.f,chorusFade-step);
  if(chorusFade<=0&&wanted!=chorusActive){chorusActive=wanted;for(auto& b:chorusBbd)b.clear();}
  const int mode=chorusActive;const bool bucket=mode==0;const int voices=mode==0?1:mode==1?3:2;
  const float depth=v[size_t(ChorusDepth)]*.01f,mix=v[size_t(ChorusMix)]*.01f*on[1]*chorusFade;
  float wet[2]={0,0};
  // Vintage's bucket chain goes on the way in, so the line always holds
  // plain audio (as the delay's does): reading companded samples back
  // across a change of voicing was a +6 dB burst.
  for(int c=0;c<2;++c)chorusLine[size_t(c)].push(bucket?chorusBbd[size_t(c)].write(xs[c][i]):xs[c][i]);
  for(int k=0;k<voices;++k){
   const float ms=chorusBase[mode][k]+chorusSpan[mode][k]*depth*chorusLfo.at(chorusPhase[mode][k]);
   const float delayed=ms*.001f*float(rate);
   for(int c=0;c<2;++c){
    // Mono hears both sides folded together: reading the left alone dropped
    // DIMENSION's second voice, which sits wholly on the right.
    const float pan=channels>1?chorusPan[mode][k][size_t(c)]:.5f*(chorusPan[mode][k][0]+chorusPan[mode][k][1]);
    if(pan>0)wet[c]+=pan*chorusLine[size_t(c)].read(delayed);
   }
  }
  for(int c=0;c<2;++c){
   // One filter pass per channel per sample. Running the bucket line's
   // reconstruction filter once per voice would filter three times over.
   // A gentle unity-slope saturation rounds peaks without a makeup-gain
   // jump. All voices share one reconstruction pass after summing.
   const float reconstructed=bucket?chorusBbd[size_t(c)].read(wet[c]):wet[c];
   const float voiced=chorusTone[size_t(c)].lp(std::tanh(reconstructed*.55f)/.55f);
   // A crossfade, so full mix is vibrato rather than a louder chorus.
   xs[c][i]+=mix*(voiced-xs[c][i]);
  }
  seenChorus[size_t(i)]=chorusLfo.value();
 }
}

// ── Flanger ────────────────────────────────────────────────────────────
void Engine::flanger(int n,int channels) noexcept {
 float* xs[2]={x[0].data(),x[1].data()};
 const int mode=std::clamp(now.flangerMode,0,2);
 for(int i=0;i<n;++i){
  const auto& v=values[size_t(i)];const auto& on=switches[size_t(i)];
  flangeLfo.setRate(v[size_t(FlangerRate)],rate);flangeLfo.advance();
  const float depth=v[size_t(FlangerDepth)]*.01f;
  const float regen=std::clamp(v[size_t(FlangerRegen)]*.01f,-.95f,.95f);
  const float manual=std::max(.15f,v[size_t(FlangerManual)]);
  for(int c=0;c<2;++c){
   const double offset=(channels>1&&c==1)?.25:0.;
   const float in=xs[c][i];
   const float pushed=in+regen*flangeFeedback[size_t(c)];
   flangeLine[size_t(c)].push(std::tanh(pushed*.65f)/.65f);
   float tap=0,blended=0;
   if(mode==2){
    // Barber pole: two taps on a rising ramp, cosine-crossfaded. The two
    // windows sum to exactly one, so the sweep climbs for ever with no seam.
    const float lo=manual,hi=manual+(9.5f-manual)*depth;
    for(int k=0;k<2;++k){
     double p=flangeLfo.phase+offset+.5*k;p-=std::floor(p);
     const float w=.5f-.5f*float(std::cos(pi2*p));
     tap+=w*flangeLine[size_t(c)].read((lo+(hi-lo)*float(p))*.001f*float(rate));
    }
    blended=.5f*(in+tap);
   }else if(mode==1){
    // Through zero: the dry side is delayed too, so the moving tap can pass
    // straight through it and reach real cancellation instead of a deep notch.
    const float centre=manual*.001f*float(rate),swing=centre*.96f*depth;
    const float dryTap=flangeLine[size_t(c)].read(centre);
    tap=flangeLine[size_t(c)].read(centre+swing*flangeLfo.at(offset));
    blended=.5f*(dryTap-tap);
   }else{
    const float m=.5f+.5f*flangeLfo.at(offset);
    tap=flangeLine[size_t(c)].read((manual+(9.5f-manual)*depth*m)*.001f*float(rate));
    blended=.5f*(in+tap);
   }
   tap=flangeDamp[size_t(c)].lp(tap);
   flangeFeedback[size_t(c)]=std::tanh(tap*.8f)/.8f;
   // Filter the combined path so the through-zero null remains intact.
   blended=flangeWarmth[size_t(c)].lp(blended);
   xs[c][i]+=on[2]*(blended-in);
  }
  seenFlange[size_t(i)]=flangeLfo.value();
 }
}

// ── Delay ──────────────────────────────────────────────────────────────
void Engine::delay(int n,int channels) noexcept {
 float* xs[2]={x[0].data(),x[1].data()};
 const int mode=std::clamp(now.delayMode,0,2);
 const float glide=std::exp(-1.f/float(rate*(mode==2?.02:.12)));
 const float repeatDrive=mode==0?.6f:mode==1?.45f:0.f;
 const bool pingPong=now.delayPing&&channels>1;
 for(int i=0;i<n;++i){
  const auto& v=values[size_t(i)];const auto& on=switches[size_t(i)];
  if(i==clearAt&&clearDelay)for(int c=0;c<2;++c){delayLine[size_t(c)].clear();delayBbd[size_t(c)].clear();repeat[size_t(c)].prepare(rate);}
  if((counterAt+unsigned(i))%16==0)for(int c=0;c<2;++c){repeat[size_t(c)].tone.set(v[size_t(DelayTone)],rate);delayBbd[size_t(c)].setDelay(float(delayGlide),v[size_t(DelayTone)]);}
  // The line holds 3 s: a synced half note down to 40 BPM, TAP's slowest.
  // Slower than that, a synced time halves until it fits, so the repeats
  // stay on the grid instead of being cut short off it.
  double synced=double(delayBeats)*60.0/bpm;
  while(synced>longestDelay)synced*=.5;
  const double target=std::clamp(now.delaySync?synced:double(v[size_t(DelayTime)])*.001,.001,longestDelay);
  // A preset must load at its own delay time. Gliding there from whatever the
  // line happened to be set to would bend the first repeat every time.
  if(snap&&i==0)delayGlide=target;
  // Nor a preset recalled from the footswitch. The chain before it went on
  // ringing through a line gliding from its time to the new one (500 to
  // 320 ms over half a second), and its repeats bent in pitch as they died.
  // The line jumps instead, the old read point fading into the new in 20 ms.
  const int fadeLength=std::max(1,int(rate*.02));
  if(recall&&i==0&&std::abs(target-delayGlide)*rate>1){delayFrom=delayGlide;delayGlide=target;delayFade=fadeLength;}
  delayGlide+=(1.0-double(glide))*(target-delayGlide);
  delayMilliseconds=float(delayGlide*1000);
  delayModLfo.setRate(.37,rate);delayModLfo.advance();
  const float wobble=mode==1?transport.advance():0.f;
  const double modulated=delayGlide*(1.0+double(v[size_t(DelayMod)])*.01*.0045*double(delayModLfo.value())+double(wobble));
  const float at=float(std::clamp(modulated,.0005,longestDelay+.1)*rate);
  const float from=delayFade>0?float(std::clamp(modulated*delayFrom/delayGlide,.0005,longestDelay+.1)*rate):at;
  const float fade=float(delayFade)/float(fadeLength);if(delayFade>0)--delayFade;
  // Trails: switched off, the delay hears nothing new but its repeats ring
  // out, as Wraith's rooms do. Off, the loop is held to 80% at most, so a
  // self-oscillating setting dies away instead of running on unattended.
  const float knob=std::clamp(v[size_t(DelayFeedback)]*.01f,0.f,1.1f),held=std::min(knob,.8f);
  const float feedback=held+on[4]*(knob-held);
  // Analog's bucket stages and soft repeat give a quiet repeat about 1.42x
  // its level each pass, Tape's head bump and saturation 1.46x at the lows,
  // so their repeats used to run away from 71% FEEDBACK. Taken back out of
  // the loop (not the first repeat, which keeps its level), FEEDBACK is the
  // same in every mode: each repeat that much of the last, endless near 100%.
  const float loopTrim=mode==0?1.f/1.42f:mode==1?1.f/1.46f:1.f;
  const float mix=v[size_t(DelayMix)]*.01f,tail=delayTails[size_t(i)];
  float voiced[2]={0,0};
  for(int c=0;c<2;++c){
   const float tap=tail*(fade>0?delayLine[size_t(c)].read(at)+fade*(delayLine[size_t(c)].read(from)-delayLine[size_t(c)].read(at)):delayLine[size_t(c)].read(at));
   voiced[c]=repeat[size_t(c)].tick(mode==0?delayBbd[size_t(c)].read(tap):tap,mode,repeatDrive);
  }
  for(int c=0;c<2;++c){
   const float back=pingPong?voiced[1-c]:voiced[c];
   // Feed a mono send to the first side; cross-feedback then alternates
   // repeats even when the guitar arrives equally in both stereo channels.
   // Only while the pedal is on: switched off it records nothing, so
   // switching it on never plays back notes played while it was off.
   const float send=on[4]*(pingPong?(c==0?.5f*(xs[0][i]+xs[1][i]):0.f):xs[c][i]);
   const float in=send+softLimit(feedback*loopTrim*back);
   delayLine[size_t(c)].push(mode==0?delayBbd[size_t(c)].write(in,on[4]):in);
  }
  for(int c=0;c<2;++c){
   const float wet=voiced[c]*mix;
   xs[c][i]+=wet;
   if(c==0)echoPeak=std::max(echoPeak,std::abs(wet)*on[4]);   // the screen shows a live delay, not its trail
  }
  seenEcho[size_t(i)]=echoPeak;
 }
}

// ── Velvet ─────────────────────────────────────────────────────────────
// Velvet's settings, as its level knows them: DRIVE, SCOOP, SMOOTH and MIX in
// half-percent steps and INPUT in half-decibel ones. New settings heard
// before take their level at once; new ones keep the level they had until
// the playing is heard.
void Engine::velvetSettings(const std::array<float,Count>& v) noexcept {
 std::uint32_t key=2166136261u;
 for(const float f:{v[VelvetDrive],v[VelvetBody],v[VelvetSmooth],v[VelvetMix],v[Input]}){key^=std::uint32_t(juce::roundToInt(f*2.f)+100000);key*=16777619u;}
 key|=1u;
 if(key==velvetKey)return;
 velvetKey=key;velvetDryBlock=velvetWetBlock=velvetDrySum=velvetWetSum=0;velvetCount=velvetBlocks=0;
 if(const auto known=velvetLevels.find(key)){velvetGoalDb=*known;velvetCoeff=float(std::exp(-1./(rate*.01)));velvetLocked=true;}   // with the knobs' own 30 ms ramp
 else velvetLocked=false;
}
void Engine::drive(int n) noexcept {
 float* l=x[0].data();float* r=x[1].data();
 for(int i=0;i<n;++i){
  const auto& v=values[size_t(i)];const auto& on=switches[size_t(i)];
  if((counterAt+unsigned(i))%16==0){for(auto& voice:velvet)voice.configure(v[VelvetDrive],v[VelvetBody],v[VelvetSmooth]);velvetSettings(v);}
  const float target=on[5]*v[VelvetMix]*.01f;
  velvetBlend+=velvetGlide*(target-velvetBlend);if(std::abs(target-velvetBlend)<1e-6f)velvetBlend=target;
  if(velvetBlend>0){
   const float a=l[i],b=r[i];float wa,wb;
   if(velvetShared&&a==b)wa=wb=velvet[0].tick(a);
   else{
    if(velvetShared){velvet[1]=velvet[0];velvetShared=false;}
    wa=velvet[0].tick(a);wb=velvet[1].tick(b);
   }
   const float ol=a+velvetBlend*(wa-a),orr=b+velvetBlend*(wb-b);
   // Heard only while Velvet is fully in: what went in against what comes out.
   if(velvetUnity&&!velvetLocked&&on[5]>=1.f&&std::abs(velvetBlend-target)<1e-3f){   // the blend settles a hair short of its target in float
    const float dl=velvetWeighting[0][1].tick(velvetWeighting[0][0].tick(a)),dr=velvetWeighting[1][1].tick(velvetWeighting[1][0].tick(b));
    const float wl=velvetWeighting[2][1].tick(velvetWeighting[2][0].tick(ol)),wr=velvetWeighting[3][1].tick(velvetWeighting[3][0].tick(orr));
    velvetDryBlock+=double(dl)*dl+double(dr)*dr;velvetWetBlock+=double(wl)*wl+double(wr)*wr;
    if(++velvetCount>=velvetBlockLength){
     const double dry=velvetDryBlock/velvetCount,wet=velvetWetBlock/velvetCount;velvetDryBlock=velvetWetBlock=0;velvetCount=0;
     const float heard=float(10*std::log10(std::max(dry,1e-20))),sofar=velvetBlocks>0?float(10*std::log10(velvetDrySum/velvetBlocks)):-200.f;
     if(heard>-65.f&&wet>1e-14&&(velvetBlocks<5||heard>sofar-12.f)){
      velvetDrySum+=dry;velvetWetSum+=wet;++velvetBlocks;
      velvetGoalDb=std::clamp(float(10*std::log10(velvetDrySum/velvetWetSum)),-30.f,12.f);
      velvetCoeff=float(std::exp(-1./(rate*(velvetBlocks==1?.03:.5))));
      if(velvetBlocks>=160){velvetLocked=true;velvetLevels.keep(velvetKey,velvetGoalDb);}
     }
    }
   }
   velvetGainDb=velvetGoalDb+velvetCoeff*(velvetGainDb-velvetGoalDb);
   const float g=velvetUnity?juce::Decibels::decibelsToGain(on[5]*velvetGainDb,-200.f):1.f;
   l[i]=ol*g;r[i]=orr*g;
  }else{for(auto& voice:velvet)voice.reset();velvetShared=true;}
  seenVelvet[size_t(i)]=std::min(1.f,std::max(std::abs(l[i]),std::abs(r[i]))*2);
 }
}

// ── Tremolo ────────────────────────────────────────────────────────────
void Engine::tremolo(int n,int channels) noexcept {
 float* xs[2]={x[0].data(),x[1].data()};
 const int mode=std::clamp(now.tremMode,0,2);
 for(int i=0;i<n;++i){
  const auto& v=values[size_t(i)];const auto& on=switches[size_t(i)];
  float visual=1;
  const float depth=v[size_t(TremDepth)]*.01f,shape=v[size_t(TremShape)]*.01f;
  const double hz=now.tremSync?(bpm/60.0)/double(tremBeats):double(v[size_t(TremRate)]);
  // Preserve the optical asymmetry without letting a fast rate smear
  // the whole off phase away. Cap lag to a fraction of the cycle.
  const double lagScale=std::min(1.,2./hz);
  const float rise=std::exp(-1.f/float(rate*.004*lagScale));
  const float fall=std::exp(-1.f/float(rate*.016*lagScale));
  tremLfo.setRate(hz,rate);tremLfo.advance();
  tremoloHertz=float(hz);
  const double spread=double(v[size_t(TremSpread)])/360.0;
  for(int c=0;c<2;++c){
   const double offset=(channels>1&&c==1)?spread:0.;
   const float m=tremLfo.at(offset,shape),in=xs[c][i];
   float wet;
   if(mode==2){
    // Harmonic: the bands are exactly complementary, so at zero depth they
    // sum back to the input and the pedal is genuinely transparent.
    float lo,hi;tremSplit[size_t(c)].tick(in,lo,hi);
    const float swing=depth*m;
    wet=(lo*(1+swing)+hi*(1-swing))/(1.f+depth*.45f);
    if(c==0)visual=(1+swing)/(1.f+depth*.45f);
   }else{
    // The cell lights quickly and darkens slowly. That asymmetry is what a
    // real optical tremolo's lopsided pulse actually is.
    const float target=.5f-.5f*m;
    const float k=target>opticalLag[size_t(c)]?rise:fall;
    opticalLag[size_t(c)]=k*opticalLag[size_t(c)]+(1-k)*target;
    // Finish the cell's travel at both endpoints. Without this, its
    // asymptotic lag leaves a residual signal even at full depth.
    // Smoothstep keeps the transition continuous, including the silence edge.
    const float travel=std::clamp((opticalLag[size_t(c)]-.02f)/.96f,0.f,1.f);
    const float attenuation=travel*travel*(3.f-2.f*travel);
    const float g=1.f-depth*attenuation;
    if(mode==0)wet=in*g;
    else{
     // Bias: starving the stage compresses and adds even harmonics as it dips.
     const float grit=depth*opticalLag[size_t(c)],drive=1.f+3.f*grit;
     const float shaped=std::tanh(in*drive)/drive;
     wet=(in+grit*(shaped-in))*g;
    }
    if(c==0)visual=g;
   }
   xs[c][i]+=on[3]*(wet-in);
  }
  seenTrem[size_t(i)]=visual;
 }
}

// ── Wraith ─────────────────────────────────────────────────────────────
// It washes everything before it. The reverb is only ever added: the note
// underneath is exactly as played at every setting, so turning MIX up never
// takes the pick attack away. The reverb keeps sounding after the footswitch
// lifts, so a tail trails off instead of being cut.
void Engine::room(int n) noexcept {
 float* l=x[0].data();float* r=x[1].data();
 WraithControls controls;
 controls.mode=std::clamp(now.wraithMode,0,2);controls.freeze=now.wraithFreeze;controls.duck=now.wraithDuck;
 for(int i=0;i<n;++i){
  const auto& v=values[size_t(i)];const auto& on=switches[size_t(i)];
  if(i==clearAt&&clearWraith)wraith.reset();
  controls.level=v[size_t(WraithMix)]*.01f;controls.decay=v[size_t(WraithDecay)];
  controls.bloom=v[size_t(WraithBloom)]*.01f;controls.shimmer=v[size_t(WraithShimmer)]*.01f;
  controls.tone=v[size_t(WraithGlass)]*.01f;controls.engaged=on[6];
  float wl=0,wr=0;wraith.tick(l[i],r[i],controls,wl,wr);
  const float tail=wraithTails[size_t(i)];
  l[i]+=tail*wl;r[i]+=tail*wr;
  wraithPeak=std::max(wraithPeak,wraith.peak);
  seenWraith[size_t(i)]=wraith.peak;
 }
}
}
