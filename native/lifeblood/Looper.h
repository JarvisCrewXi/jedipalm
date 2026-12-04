#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <numeric>
#include <vector>

namespace lifeblood {
// LOOPER: four loops on one sample-accurate clock.
//
// The first loop sets the clock. Arm it and the click counts in two or four
// beats, the loop records exactly the bars on LOOP LENGTH (any number from 1
// to 16 with CUSTOM), and it turns into playback on the next downbeat by
// itself. Nothing depends on when a switch
// is pressed, so the loop is as tight as the clock. Loops two to four need no
// click: each waits for the next boundary of its own length (or of the first
// loop's, when it is longer), records once round from there and stops as it
// comes back to its top, so every loop stays in bar with the first. (3.2's
// cycle recording, which started on the next bar line and recorded on round
// past the top, went in 3.3: it kept recording after the loop came round.)
// Pressed up to half a beat late, a loop still starts on the boundary just
// gone, taken from a short history of the input; armed while another is
// still to record, it queues up behind it.
//
// Stopping never throws a recording away. STOP, or the loop's pad, while it
// records keeps what it has: those bars play, the rest of the loop is silent,
// and UNDO takes it back. Stopped less than a beat in, it is dropped.
//
// What you hear is what you played. The input is recorded `latency` samples
// late (the round trip and processing between a note being played and its
// arriving here), and played `advance` samples early (the processing still
// to come after this point), so a note played on the click comes back on the
// beat, and a loop played against another lands where it was heard. The
// click is added after everything (addClick) and is never recorded. Its
// switch is AUTO until pressed: on until the first loop plays, which is what
// counting in and playing to the click needs, then off. ON keeps it going
// through every loop and every count-in; OFF counts in silently.
//
// EXPORT: the loops as they play, mixed and as long as it takes all of them
// to line up again, so the file loops seamlessly. The audio thread hands the
// message thread a description of what plays (askForMix, withMix); the
// message thread mixes the file from the loops' own audio while they play on.
//
// The seam is played, not cut. When a loop's last bar ends, whatever is
// still ringing (a chord, a delay or reverb tail) folds into the start of the
// loop, fading out over up to three seconds, so it carries across the seam
// as it would have. It is heard from the second pass, since on the first the
// real tail is still sounding. The fold runs a few milliseconds behind a
// detector listening for anything that rises out of the decay, so it stops
// short of the next thing you play, and it stops when another loop starts
// recording.
//
// Threads: commands come from the message side through a lock-free queue,
// with any audio they might need already allocated (and zeroed there, so no
// page is first touched by the audio thread). Finished audio goes back the
// same way to be freed. The audio thread never allocates or frees, and every
// event lands on an exact sample, so the result is the same at any block size.

// One loop's audio, sized for its bars at the clock it was recorded on.
struct Take {
 Take(int barCount,int samplesPerBar)
  :bars(barCount),barSamples(samplesPerBar),length(int64_t(barCount)*samplesPerBar),
   left(size_t(length),0.f),right(size_t(length),0.f) {}
 int bars,barSamples;int64_t length;
 std::vector<float> left,right;
};

// Single producer, single consumer.
template<typename T,int N> class Mailbox {
public:
 bool push(const T& v) noexcept {
  const int h=head.load(std::memory_order_relaxed),next=(h+1)%N;
  if(next==tail.load(std::memory_order_acquire))return false;
  items[size_t(h)]=v;head.store(next,std::memory_order_release);return true;
 }
 bool pop(T& v) noexcept {
  const int t=tail.load(std::memory_order_relaxed);
  if(t==head.load(std::memory_order_acquire))return false;
  v=items[size_t(t)];tail.store((t+1)%N,std::memory_order_release);return true;
 }
private:
 std::array<T,N> items{};std::atomic<int> head{0},tail{0};
};

enum ClickMode:int {ClickAuto,ClickOn,ClickOff};

struct LooperSettings {
 double bpm=120;                        // the tempo a first loop would be recorded at
 int countBeats=4;                      // click before a first loop: 4 or 8 beats
 float click=.5f;                       // click level, 0 to 1
 int clickMode=ClickAuto;               // the click's switch
 std::array<float,4> level{1,1,1,1};    // each loop's gain
};

// The loops as they play, for EXPORT: each one's audio, where it sits on the
// clock and its level. Muted loops, and loops still to record, are left out.
struct Mixdown {
 struct Part {const Take* take=nullptr;int64_t start=0;float gain=1;};
 static constexpr int longest=128;   // bars; beyond this the loops never line up in a file
 std::array<Part,4> parts{};int count=0,barSamples=0;double rate=0;
 // Bars until every loop is back at its start: the least common multiple of
 // their lengths, or just the longest loop if that would run past `longest`.
 int bars() const noexcept {
  int lcm=1,most=1;
  for(int k=0;k<count;++k){const int b=parts[size_t(k)].take->bars;most=std::max(most,b);if(lcm<=longest)lcm=std::lcm(lcm,b);}
  return lcm<=longest?lcm:most;
 }
 int64_t length() const noexcept {return int64_t(bars())*barSamples;}
 // Samples [from, from + n) of the mix, from the first loop's first downbeat.
 void render(int64_t from,int n,float* left,float* right) const noexcept {
  for(int i=0;i<n;++i){left[i]=0;right[i]=0;}
  for(int k=0;k<count;++k){
   const auto& part=parts[size_t(k)];const int64_t len=part.take->length;
   for(int i=0;i<n;++i){
    int64_t p=(from+i-part.start)%len;if(p<0)p+=len;
    left[i]+=part.gain*part.take->left[size_t(p)];right[i]+=part.gain*part.take->right[size_t(p)];
   }
  }
 }
};

class Looper {
public:
 static constexpr int loops=4,beatsPerBar=4,overviewBins=96,maxBars=16;
 enum State:int {Empty,Armed,Recording,Playing,Muted};
 // PadNewest: the pad of the newest loop (a footswitch has no pad per loop).
 enum class Cmd:int {Pad,RecPlay,Stop,Undo,Clear,ClearLoop,PadNewest};

 // What the board shows: written by the audio thread once a block.
 struct View {
  struct Loop {
   std::atomic<int> state{Empty},bars{0};
   std::atomic<float> phase{0},level{0},startsIn{0};   // startsIn: beats until an armed loop records
   std::array<std::atomic<float>,overviewBins> overview{};
  };
  std::array<Loop,loops> loop;
  std::atomic<bool> running{false},locked{false},counting{false},clickOn{true};   // clickOn: what the switch's lamp shows
  std::atomic<int> beatsToGo{0},bar{0},beat{0},bars{0};
  std::atomic<float> bpm{120};
 };

 Looper()=default;
 Looper(const Looper&)=delete;Looper& operator=(const Looper&)=delete;
 ~Looper(){const std::lock_guard<std::mutex> lock(messageSide);release();}

 // Message thread, audio stopped. Loops survive a new block size but not a
 // new sample rate, which would play them back at the wrong speed.
 void prepare(double sampleRate){
  const std::lock_guard<std::mutex> lock(messageSide);
  const bool keep=prepared&&sampleRate==rate;
  if(!keep){release();rate=sampleRate;}
  fadeStep=float(1/(.01*rate));foldFadeStep=float(1/(.006*rate));
  lookahead=std::max(1,int(std::lround(.01*rate)));ramp=std::max(1,int(std::lround(.0015*rate)));
  attack=float(std::exp(-1/(.0005*rate)));decay=float(std::exp(-1/(.08*rate)));smoothing=float(std::exp(-1/(.02*rate)));
  clickLength=int(.03*rate);
  size_t h=1;while(h<size_t(1.5*rate))h<<=1;
  for(auto& c:history)c.assign(h,0.f);
  historyMask=h-1;historyAt=0;
  if(!keep)reset();
  if(!locked)publishedBarSamples.store(barSamplesFor(120),std::memory_order_relaxed);
  prepared=true;
  publish();
 }

 // Message thread. A press that may start a recording carries the audio for
 // it, sized for the clock the audio thread last published.
 void send(Cmd cmd,int loop=0,int bars=4){
  const std::lock_guard<std::mutex> lock(messageSide);
  drain();
  Take* take=nullptr;
  if(needsAudio(cmd,std::clamp(loop,0,loops-1)))
   take=new Take(std::clamp(bars,1,maxBars),publishedBarSamples.load(std::memory_order_acquire));
  if(!commands.push({cmd,loop,take}))delete take;
 }
 // Message side: frees what the audio thread has finished with. Hosts may
 // prepare on another thread than the one that collects, so the message
 // side takes a lock between its own calls; the audio thread never does.
 void collect(){const std::lock_guard<std::mutex> lock(messageSide);drain();}

 const View& view() const noexcept {return shown;}

 // Message thread, EXPORT. askForMix asks the audio thread for what plays
 // now; once mixReady, withMix calls `use` with it. Takes are only freed on
 // this side, under this lock, and each one freed moves `generation` on, so an
 // answer is used only if no loop has been freed since it was asked for.
 // False if the answer is stale or there is nothing to mix.
 int askForMix(){const std::lock_guard<std::mutex> lock(messageSide);asked=generation;const int ask=++asks;mixAsk.store(ask,std::memory_order_release);return ask;}
 bool mixReady(int ask) const noexcept {return mixDone.load(std::memory_order_acquire)==ask;}
 template<typename Use> bool withMix(int ask,Use&& use){
  const std::lock_guard<std::mutex> lock(messageSide);
  if(!prepared||!mixReady(ask)||asked!=generation||mix.count==0)return false;
  use(static_cast<const Mixdown&>(mix));return true;
 }

 // Audio thread. The delay between a note being played and its arriving
 // here, and the delay still to come between here and the output.
 void setLatency(int samples,int ahead=0) noexcept {latency=std::clamp(samples,0,int(.5*rate));advance=std::clamp(ahead,0,int(.25*rate));}
 bool isLocked() const noexcept {return locked;}

 // Audio thread: records the input and adds the loops to it, in place. A
 // mono buffer passes the same pointer (or none) for the right channel.
 void process(float* left,float* right,int n,const LooperSettings& s) noexcept {
  blockStart=now;blockLength=n;
  if(!prepared||n<=0)return;
  for(auto& p:pending)if(p&&retired.push(p))p=nullptr;
  for(size_t k=0;k<loops;++k)target[k]=std::isfinite(s.level[k])?std::clamp(s.level[k],0.f,4.f):1.f;
  clickGain=std::isfinite(s.click)?std::clamp(s.click,0.f,1.f):0.f;
  clickMode=s.clickMode==ClickOn||s.clickMode==ClickOff?s.clickMode:ClickAuto;
  if(const int ask=mixAsk.load(std::memory_order_acquire);ask!=mixDone.load(std::memory_order_relaxed))answerMix(ask);
  if(!locked)publishedBarSamples.store(barSamplesFor(s.bpm),std::memory_order_release);
  Command c;while(commands.pop(c))handle(c,s);
  const bool mono=!right||right==left;
  for(int i=0;i<n;++i){
   const float inL=left[i],inR=mono?inL:right[i];
   float addL=0,addR=0;
   play(addL,addR);
   record(inL,inR);
   if(mono)left[i]=inL+.5f*(addL+addR);
   else{left[i]=inL+addL;right[i]=inR+addR;}
   ++now;
  }
  publish();
 }

 // Audio thread, after process() on the same block: the click, added after
 // everything so it is never recorded and never coloured by an effect.
 void addClick(float* left,float* right,int n) const noexcept {
  // AUTO clicks through the first loop's count-in and recording; ON whenever
  // the clock runs.
  const int64_t to=clickMode==ClickOff?clickFrom:clickMode==ClickOn?(running?std::numeric_limits<int64_t>::max()/2:clickFrom):clickTo;
  if(to<=clickFrom||clickGain<=0||n<=0)return;
  const int64_t a=blockStart,b=blockStart+std::min(n,blockLength);
  if(b<=clickFrom||a>=to+clickLength)return;
  const double beat=double(barSamples)/beatsPerBar;
  const int64_t first=int64_t(std::floor(double(a-clickLength-origin)/beat))-1,last=int64_t(std::ceil(double(b-origin)/beat))+1;
  for(int64_t j=first;j<=last;++j){
   const int64_t at=origin+beatOffset(j);
   if(at<clickFrom||at>=to)continue;
   const bool accent=((j%beatsPerBar)+beatsPerBar)%beatsPerBar==0;
   // 3.1: twice 3.0's level, to be heard over a guitar at full CLICK.
   const double hz=accent?1500.:1000.,amp=(accent?.84:.56)*clickGain*clickGain;
   for(int64_t t=std::max(a,at);t<std::min(b,at+clickLength);++t){
    const double x=double(t-at)/rate,edge=std::min(1.,x/.0005);
    const float v=float(amp*edge*std::exp(-x/.006)*std::sin(6.283185307179586*hz*x));
    left[t-a]+=v;if(right&&right!=left)right[t-a]+=v;
   }
  }
 }

private:
 struct Slot {
  Take* take=nullptr;
  bool armed=false,recording=false,live=false,muted=false,folding=false,stopping=false;
  // start: where its top sits on the clock; from: the bar line it starts
  // recording on, at or after its top; foldAt: where its seam's fold begins.
  int64_t start=0,from=0,playFrom=0,recordFrom=0,seam=0,foldAt=0,span=0,folded=0;
  float fade=0,gain=1,meter=0,floor=0,foldGain=1;
  int order=0;
  std::array<float,overviewBins> overview{};
 };
 struct Tail {Take* take=nullptr;int64_t base=0;float fade=0,gain=1;};   // base: when its position 0 played
 struct Command {Cmd cmd=Cmd::Pad;int loop=0;Take* take=nullptr;};

 static int64_t floorDiv(int64_t a,int64_t b) noexcept {const int64_t q=a/b;return q*b>a?q-1:q;}
 static int64_t ceilDiv(int64_t a,int64_t b) noexcept {return -floorDiv(-a,b);}
 int barSamplesFor(double bpm) const noexcept {
  return std::max(1,int(std::lround(beatsPerBar*60.*rate/(std::isfinite(bpm)?std::clamp(bpm,30.,300.):120.))));
 }
 int64_t beatOffset(int64_t j) const noexcept {return int64_t(std::llround(double(j)*double(barSamples)/beatsPerBar));}
 static int64_t position(const Slot& L,int64_t t) noexcept {const int64_t len=L.take->length,p=(t-L.start)%len;return p<0?p+len:p;}
 // A point in a loop's audio, wrapped round its length.
 static int64_t wrap(const Slot& L,int64_t i) noexcept {const int64_t len=L.take->length,p=i%len;return p<0?p+len:p;}
 // Where in its audio a loop's recording begins.
 static int64_t offset(const Slot& L) noexcept {return L.from-L.start;}

 bool needsAudio(Cmd cmd,int k) const noexcept {
  const auto state=[&](int j){return shown.loop[size_t(j)].state.load(std::memory_order_relaxed);};
  if(cmd==Cmd::Pad)return state(k)==Empty;
  if(cmd!=Cmd::RecPlay)return false;
  bool empty=false,playing=false;
  for(int j=0;j<loops;++j){const int s=state(j);empty|=s==Empty;playing|=s==Playing||s==Muted;}
  // Stopped with loops, the switch plays them rather than recording.
  return empty&&!(playing&&!shown.running.load(std::memory_order_relaxed));
 }

 void handle(const Command& c,const LooperSettings& s) noexcept {
  const size_t k=size_t(std::clamp(c.loop,0,loops-1));
  Take* unused=c.take;
  switch(c.cmd){
   case Cmd::Pad:unused=pad(k,c.take,s);break;
   case Cmd::RecPlay:unused=recPlay(c.take,s);break;
   case Cmd::Stop:stop();break;
   case Cmd::Undo:undo();break;
   case Cmd::PadNewest:{const int n=newest();if(n>=0)unused=pad(size_t(n),c.take,s);break;}
   case Cmd::Clear:for(size_t j=0;j<loops;++j)remove(j);break;
   case Cmd::ClearLoop:remove(k);break;
  }
  retire(unused);
 }
 // A pad records its loop when empty, cancels it while it waits, keeps what
 // it has while it records, and mutes and unmutes it once it plays.
 Take* pad(size_t k,Take* take,const LooperSettings& s) noexcept {
  auto& L=slot[k];
  if(L.take&&!L.live){if(!keep(k))remove(k);return take;}
  if(L.take){L.muted=!L.muted;return take;}
  return record(k,take,s);
 }
 // REC·PLAY only ever adds: it plays stopped loops from the top, and
 // otherwise records the next empty loop.
 Take* recPlay(Take* take,const LooperSettings& s) noexcept {
  if(locked&&!running){start(0);return take;}
  for(size_t k=0;k<loops;++k)if(!slot[k].take)return record(k,take,s);
  return take;
 }
 Take* record(size_t k,Take* take,const LooperSettings& s) noexcept {
  if(!take)return nullptr;
  if(!locked){
   // The first loop sets the clock: its tempo, and its length as the cycle
   // the others are counted against. The click runs through its bars.
   barSamples=take->barSamples;cycle=take->length;locked=true;
   publishedBarSamples.store(barSamples,std::memory_order_release);
   start(countIn(s));clickTo=origin+cycle;
   arm(k,take,0);
   return nullptr;
  }
  if(take->barSamples!=barSamples)return take;
  // Loops exist, so AUTO is off: only ON clicks this count-in.
  if(!running)start(countIn(s));
  arm(k,take,recordStart(take->length));
  return nullptr;
 }
 int countIn(const LooperSettings& s) const noexcept {return s.countBeats<=4?4:8;}
 // The boundary a new loop starts recording on, on the grid of its own
 // length (or the first loop's, when that is shorter): the one just gone if
 // the press was within half a beat of it and the history still holds it,
 // else the next; never before the clock's first downbeat, nor before a loop
 // still to record has gone all the way round.
 int64_t recordStart(int64_t length) const noexcept {
  const int64_t grid=std::min(length,cycle),t=now-origin;
  int64_t at=floorDiv(t,grid)*grid;
  const int64_t late=t-at,missed=now-(origin+at+latency);
  if(late>std::min<int64_t>(barSamples/8,int64_t(.75*rate))||missed>int64_t(historyMask))at+=grid;
  int64_t after=0;
  for(const auto& L:slot)if(L.take&&!L.live)after=std::max(after,L.from+L.take->length);
  if(at<after)at=ceilDiv(after,grid)*grid;
  return std::max<int64_t>(at,0);
 }
 // Its top goes on the grid it shares with the first loop (its own length,
 // or the first loop's when that is shorter); recordStart puts `from` on
 // that grid, so a loop records from its top.
 void arm(size_t k,Take* take,int64_t from) noexcept {
  auto& L=slot[k];
  L=Slot{};
  const int64_t grid=std::min(take->length,cycle);
  L.take=take;L.armed=true;L.from=from;L.start=floorDiv(from,grid)*grid;
  L.playFrom=from+take->length-advance;L.recordFrom=origin+from+latency;
  L.order=++orders;L.gain=target[k];
  if(L.recordFrom<now){
   // A boundary already gone: what was played since comes from the history.
   const int64_t have=now-L.recordFrom;
   for(int64_t p=0;p<have;++p){
    const size_t h=size_t(int64_t(historyAt)-have+p)&historyMask;
    write(L,p,history[0][h],history[1][h]);
   }
   begin(k);
  }
 }
 // Starts the clock `beats` from now and every loop from its top.
 void start(int beats) noexcept {
  // From the top of the longest loop: one longer than the first can have its
  // top half way through its own cycle on the clock (an eight-bar loop over
  // four started on the first's second pass), and restarted from the clock's
  // zero it played its second half first. Moved back by whole cycles of the
  // first loop, so it and every loop that fits its cycle stay where they are.
  {
   const Slot* longest=nullptr;
   for(const auto& L:slot)if(L.take&&L.live&&(!longest||L.take->length>longest->take->length))longest=&L;
   if(longest&&cycle>0){
    const int64_t shift=wrap(*longest,longest->start);
    if(shift>0&&shift%cycle==0)for(auto& L:slot)if(L.take&&L.live)L.start-=shift;
   }
  }
  origin=now+beatOffset(beats);running=true;
  clickFrom=now;clickTo=now;
  for(auto& L:slot)if(L.live)L.playFrom=-advance;
 }
 // A loop recording keeps what it has; one still waiting is dropped.
 void stop() noexcept {
  for(size_t k=0;k<loops;++k)if(slot[k].take&&!slot[k].live&&!keep(k))remove(k);
  running=false;clickTo=clickFrom;
 }
 // Ends a recording where it has got to instead of throwing it away: the
 // bars it holds play from now on, in place, and the rest of the loop is
 // silent. What still rings folds in after them, as at a seam. Less than a
 // beat in, there is nothing to keep.
 bool keep(size_t k) noexcept {
  auto& L=slot[k];
  const int64_t have=now-L.recordFrom;
  if(!L.recording||have<barSamples/beatsPerBar)return false;
  seal(L,now,offset(L)+have);
  L.live=true;L.playFrom=now-origin;
  clickTo=std::min(clickTo,now);
  return true;
 }
 // The loop recorded (or armed) last; -1: none.
 int newest() const noexcept {
  int n=-1;
  for(size_t k=0;k<loops;++k)if(slot[k].take&&(n<0||slot[k].order>slot[size_t(n)].order))n=int(k);
  return n;
 }
 void undo() noexcept {const int n=newest();if(n>=0)remove(size_t(n));}
 // Empties a slot. A loop that is sounding fades out rather than stopping
 // on a step; when the last loop goes, so does the clock.
 void remove(size_t k) noexcept {
  auto& L=slot[k];
  if(L.take){
   Tail* free=nullptr;for(auto& T:tails)if(!T.take){free=&T;break;}
   if(L.fade>0&&free)*free={L.take,origin+L.start-advance,L.fade,L.gain};
   else retire(L.take);
  }
  L=Slot{};
  if(std::none_of(slot.begin(),slot.end(),[](const Slot& o){return o.take!=nullptr;})){locked=false;running=false;clickTo=clickFrom;cycle=0;}
 }
 void begin(size_t k) noexcept {
  auto& L=slot[k];L.armed=false;L.recording=true;
  for(size_t j=0;j<loops;++j)if(j!=k&&slot[j].folding)slot[j].stopping=true;
 }

 void play(float& addL,float& addR) noexcept {
  const int64_t t=now-origin;
  for(size_t k=0;k<loops;++k){
   auto& L=slot[k];
   L.gain=target[k]+smoothing*(L.gain-target[k]);
   if(!L.take||L.armed)continue;
   const int64_t p=position(L,t+advance);
   // At its own downbeat a loop comes in at once (its first samples carry
   // their own fade); anywhere else it fades in and out.
   if(running&&t>=L.playFrom)L.live=true;
   // A restart from silence onto a top that holds a folded-in tail fades in
   // over the 1.5 ms ramp instead (it began on a step: a click).
   if(running&&t>=L.playFrom&&!L.muted)
    L.fade=p==0&&std::abs(L.take->left[0])+std::abs(L.take->right[0])<=1e-4f?1.f:std::min(1.f,L.fade+(p<ramp?1.f/float(ramp):fadeStep));
   else L.fade=std::max(0.f,L.fade-fadeStep);
   if(L.fade>0){
    const float g=L.fade*L.gain,l=g*L.take->left[size_t(p)],r=g*L.take->right[size_t(p)];
    addL+=l;addR+=r;L.meter=std::max(L.meter,std::max(std::abs(l),std::abs(r)));
   }
  }
  for(auto& T:tails)if(T.take){
   const int64_t len=T.take->length,q=(now-T.base)%len,p=q<0?q+len:q;
   addL+=T.fade*T.gain*T.take->left[size_t(p)];addR+=T.fade*T.gain*T.take->right[size_t(p)];
   if((T.fade-=fadeStep)<=0){retire(T.take);T=Tail{};}
  }
 }
 void record(float inL,float inR) noexcept {
  history[0][historyAt]=inL;history[1][historyAt]=inR;historyAt=(historyAt+1)&historyMask;
  const float x=std::max(std::abs(inL),std::abs(inR));
  envelope=x+(x>envelope?attack:decay)*(envelope-x);
  for(size_t k=0;k<loops;++k){
   auto& L=slot[k];
   if(!L.take)continue;
   if(L.armed&&now>=L.recordFrom)begin(k);
   if(L.recording){
    const int64_t p=now-L.recordFrom;
    write(L,p,inL,inR);
    // Once round, back where it began: that is the seam.
    if(p+1>=L.take->length)seal(L,now+1,offset(L));
   }else if(L.folding)fold(L);
  }
 }
 // The recording ends at `seam`; what still rings from there folds into
 // the loop's audio from point `at` on.
 void seal(Slot& L,int64_t seam,int64_t at) noexcept {
  L.recording=false;L.folding=true;L.stopping=false;L.foldGain=1;L.folded=0;
  L.seam=seam;L.foldAt=wrap(L,at);L.span=std::min<int64_t>(int64_t(3*rate),L.take->length/2);
 }
 // The p-th sample since the loop started recording, in its place in the
 // loop: from the bar it started on, round past its end to its top.
 void write(Slot& L,int64_t p,float l,float r) noexcept {
  if(p<0||p>=L.take->length)return;
  // A loop that starts under a ringing note cannot begin with a step.
  const float in=p<ramp?float(p)/float(ramp):1.f;
  const int64_t i=wrap(L,offset(L)+p);
  L.take->left[size_t(i)]=l*in;L.take->right[size_t(i)]=r*in;
  auto& bin=L.overview[size_t(i*overviewBins/L.take->length)];
  bin=std::max(bin,std::max(std::abs(l),std::abs(r)));
 }
 void fold(Slot& L) noexcept {
  const int64_t q=now-L.seam,w=q-lookahead;
  if(q<0)return;
  // Anything rising 4 dB out of the decay is new playing, not the tail.
  if(!L.stopping){
   L.floor=q==0?envelope:std::min(L.floor,envelope);
   if(envelope>1.6f*L.floor+1e-3f)L.stopping=true;
  }
  if(L.stopping)L.foldGain=std::max(0.f,L.foldGain-foldFadeStep);
  if(w>=0&&w<L.span){
   const float weight=L.foldGain*(1-float(w)/float(L.span));
   if(weight>0){
    const size_t h=(historyAt-1-size_t(lookahead))&historyMask,i=size_t(wrap(L,L.foldAt+w));
    L.take->left[i]+=weight*history[0][h];L.take->right[i]+=weight*history[1][h];++L.folded;
   }
  }
  if(w+1>=L.span||L.foldGain<=0){
   L.folding=false;
   // Nothing carried across: fade the last moment recorded instead, so the
   // cut is not a step either.
   if(L.folded==0){
    for(int64_t i=0;i<std::min<int64_t>(ramp,L.take->length);++i){
     const float g=float(i)/float(ramp);const size_t j=size_t(wrap(L,L.foldAt-1-i));
     L.take->left[j]*=g;L.take->right[j]*=g;
    }
   }
  }
 }
 // Never frees here: the message thread does that. Should both queues fill
 // (nothing collecting), the audio is kept rather than freed on this thread.
 void retire(Take* t) noexcept {
  if(!t||retired.push(t))return;
  for(auto& p:pending)if(!p){p=t;return;}
 }
 // Audio thread: describes what plays now for EXPORT, at the top of a block.
 void answerMix(int ask) noexcept {
  // Not while a loop it would include is still folding its seam: the
  // message thread would read audio still being written (a click in the
  // file). The next block asks again; a fold lasts at most three seconds.
  if(locked)for(const auto& L:slot)if(L.take&&L.live&&!L.muted&&L.folding)return;
  mix=Mixdown{};mix.barSamples=barSamples;mix.rate=rate;
  if(locked)for(size_t k=0;k<loops;++k){const auto& L=slot[k];if(L.take&&L.live&&!L.muted)mix.parts[size_t(mix.count++)]={L.take,L.start,target[k]};}
  mixDone.store(ask,std::memory_order_release);
 }
 void reset() noexcept {
  for(auto& L:slot)L=Slot{};
  for(auto& T:tails)T=Tail{};
  locked=running=false;cycle=0;now=origin=blockStart=clickFrom=clickTo=0;orders=0;envelope=0;
 }
 void drain(){Take* t=nullptr;while(retired.pop(t)){delete t;++generation;}}
 // Audio stopped: everything still held is freed here.
 void release(){
  ++generation;
  for(auto& L:slot){delete L.take;L.take=nullptr;}
  for(auto& T:tails){delete T.take;T.take=nullptr;}
  for(auto& p:pending){delete p;p=nullptr;}
  Command c;while(commands.pop(c))delete c.take;
  drain();
 }
 void publish() noexcept {
  const int64_t t=now-origin;
  const double beat=double(barSamples)/beatsPerBar;
  for(size_t k=0;k<loops;++k){
   auto& L=slot[k];auto& v=shown.loop[k];
   const int state=!L.take?Empty:L.armed?Armed:!L.live?Recording:L.muted?Muted:Playing;
   float phase=0;
   if(state==Recording)phase=float(wrap(L,offset(L)+now-L.recordFrom))/float(L.take->length);
   else if(state>=Playing&&running&&t>=0)phase=float(position(L,t+advance))/float(L.take->length);
   v.state.store(state,std::memory_order_relaxed);
   v.bars.store(L.take?L.take->bars:0,std::memory_order_relaxed);
   v.phase.store(std::clamp(phase,0.f,1.f),std::memory_order_relaxed);
   v.startsIn.store(state==Armed?float(double(origin+L.from-now)/beat):0.f,std::memory_order_relaxed);
   v.level.store(L.meter,std::memory_order_relaxed);L.meter*=.5f;
   for(size_t b=0;b<size_t(overviewBins);++b)v.overview[b].store(L.overview[b],std::memory_order_relaxed);
  }
  const bool counting=locked&&running&&t<0;
  bool anyLive=false;for(const auto& L:slot)anyLive|=L.take&&L.live;
  shown.clickOn.store(clickMode==ClickOn||(clickMode==ClickAuto&&!anyLive),std::memory_order_relaxed);
  const int64_t into=locked&&running&&t>=0&&cycle>0?t%cycle:-1;
  shown.running.store(running,std::memory_order_relaxed);
  shown.locked.store(locked,std::memory_order_relaxed);
  shown.counting.store(counting,std::memory_order_relaxed);
  shown.beatsToGo.store(counting?int(std::ceil(double(-t)/beat)):0,std::memory_order_relaxed);
  shown.bar.store(into>=0?int(into/barSamples)+1:0,std::memory_order_relaxed);
  shown.beat.store(into>=0?int(double(into%barSamples)/beat)+1:0,std::memory_order_relaxed);
  shown.bars.store(locked&&barSamples>0?int(cycle/barSamples):0,std::memory_order_relaxed);
  shown.bpm.store(float(beatsPerBar*60.*rate/double(locked?barSamples:publishedBarSamples.load(std::memory_order_relaxed))),std::memory_order_relaxed);
 }

 double rate=48000;bool prepared=false;
 std::array<Slot,loops> slot{};
 std::array<Tail,8> tails{};
 std::array<Take*,16> pending{};
 std::array<float,loops> target{1,1,1,1};
 std::array<std::vector<float>,2> history;size_t historyMask=0,historyAt=0;
 Mailbox<Command,64> commands;Mailbox<Take*,64> retired;std::mutex messageSide;
 std::atomic<int> publishedBarSamples{96000};
 View shown;
 int64_t now=0,origin=0,cycle=0,blockStart=0,clickFrom=0,clickTo=0;
 int barSamples=96000,latency=0,advance=0,lookahead=480,ramp=72,clickLength=1440,blockLength=0,orders=0,clickMode=ClickAuto;
 // EXPORT's hand-over: the audio thread writes mix; generation (loops freed)
 // and asked (the generation at the last ask) belong to the message side.
 Mixdown mix;
 std::atomic<int> mixAsk{0},mixDone{0};int asks=0,generation=0,asked=0;
 bool locked=false,running=false;
 float fadeStep=.002f,foldFadeStep=.0035f,clickGain=0,envelope=0,attack=0,decay=0,smoothing=0;
};
}
