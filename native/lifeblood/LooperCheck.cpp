// Engine checks for the LOOPER: timing to the sample, latency, sync between
// loops, the seam, the click, EXPORT, threads and cost. Plain C++, no host needed.
#include "Looper.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <string>
#include <thread>
#include <vector>

// Every allocation and free is counted; process() and addClick() must make none.
static std::atomic<long> outstanding{0},audioThreadHeap{0};
static thread_local bool onAudioThread=false;
void* operator new(size_t n){if(onAudioThread)++audioThreadHeap;++outstanding;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](size_t n){return operator new(n);}
void operator delete(void* p) noexcept {if(!p)return;if(onAudioThread)++audioThreadHeap;--outstanding;std::free(p);}
void operator delete[](void* p) noexcept {operator delete(p);}
void operator delete(void* p,size_t) noexcept {operator delete(p);}
void operator delete[](void* p,size_t) noexcept {operator delete(p);}

using lifeblood::Looper;using Cmd=Looper::Cmd;
static int failures=0;
static void check(bool ok,const std::string& what){if(!ok){++failures;std::printf("FAIL  %s\n",what.c_str());}}

struct Event {int64_t at;Cmd cmd;int loop=0;int bars=4;};
struct Rig {
 double rate=48000;int block=64,latency=0,advance=0;
 lifeblood::LooperSettings settings;
 std::function<float(int64_t,int)> input=[](int64_t,int){return 0.f;};
 std::vector<Event> events;
 std::vector<int64_t> probes;std::function<void(int64_t,const Looper::View&)> probe;
 std::function<void(int64_t,lifeblood::LooperSettings&)> automate;
 // The message thread's turn after each block: EXPORT's questions.
 std::function<void(int64_t,Looper&)> message;
 std::vector<float> in[2],out[2],click[2];
 double seconds=0;
 void run(int64_t length){
  for(int c=0;c<2;++c){in[c].assign(size_t(length),0);out[c].assign(size_t(length),0);click[c].assign(size_t(length),0);}
  {
   Looper looper;looper.prepare(rate);
   for(int64_t t=0;t<length;t++){in[0][size_t(t)]=input(t,0);in[1][size_t(t)]=input(t,1);}
   std::vector<float> L,R,CL,CR;L.reserve(8192);R.reserve(8192);CL.reserve(8192);CR.reserve(8192);
   size_t e=0,pr=0;int64_t t=0;
   while(t<length){
    while(e<events.size()&&events[e].at<=t){looper.send(events[e].cmd,events[e].loop,events[e].bars);++e;}
    int64_t end=std::min<int64_t>(t+block,length);
    if(e<events.size()&&events[e].at<end)end=events[e].at;
    if(pr<probes.size()&&probes[pr]>t&&probes[pr]<end)end=probes[pr];
    const int n=int(end-t);
    L.assign(in[0].begin()+t,in[0].begin()+end);R.assign(in[1].begin()+t,in[1].begin()+end);CL.assign(size_t(n),0.f);CR.assign(size_t(n),0.f);
    if(automate)automate(t,settings);
    looper.setLatency(latency,advance);
    const auto t0=std::chrono::steady_clock::now();
    onAudioThread=true;
    looper.process(L.data(),R.data(),n,settings);
    looper.addClick(CL.data(),CR.data(),n);
    onAudioThread=false;
    seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
    for(int i=0;i<n;++i){out[0][size_t(t+i)]=L[size_t(i)];out[1][size_t(t+i)]=R[size_t(i)];click[0][size_t(t+i)]=CL[size_t(i)];click[1][size_t(t+i)]=CR[size_t(i)];}
    t=end;
    while(pr<probes.size()&&probes[pr]<=t){if(probe)probe(probes[pr],looper.view());++pr;}
    looper.collect();
    if(message)message(t,looper);
   }
  }
 }
 // What the loops added: the output less the input that passes straight through.
 float loop(int64_t t,int c=0) const {return out[c][size_t(t)]-in[c][size_t(t)];}
};
static std::vector<int64_t> nonzero(const std::vector<float>& a,const std::vector<float>& b,int64_t from,int64_t to,float floor=1e-6f){
 std::vector<int64_t> at;for(int64_t t=from;t<to;++t)if(std::abs(a[size_t(t)]-b[size_t(t)])>floor)at.push_back(t);return at;
}
static float rms(const std::vector<float>& a,int64_t from,int64_t to){double s=0;for(int64_t t=from;t<to;++t)s+=double(a[size_t(t)])*a[size_t(t)];return float(std::sqrt(s/double(std::max<int64_t>(1,to-from))));}

int main(){
 const long heapBefore=outstanding.load();

 // 1. The first loop: count-in, exact length, playback on its own downbeat.
 // 120 BPM at 48 kHz is 96000 samples a bar; a press at 1000 with a four
 // beat count-in puts bar one at 97000. Two bars record to 289000 and play
 // from there, with every note exactly where it was played, pass after pass.
 for(int latency:{0,480,4096}){
  Rig r;r.latency=latency;r.settings.countBeats=4;
  const int64_t origin=97000,len=192000,beat=24000;
  // Played on each beat, arriving `latency` late, and silent afterwards.
  r.input=[&](int64_t t,int c){const int64_t x=t-origin-latency-100;return x>=0&&x<len&&x%beat==0?(c?.5f:1.f):0.f;};
  r.events={{1000,Cmd::Pad,0,2}};
  r.probes={50000,150000,300000};
  int s1=-1,s2=-1,s3=-1,beatsToGo=-1;
  r.probe=[&](int64_t t,const Looper::View& v){if(t==50000){s1=v.loop[0].state;beatsToGo=v.beatsToGo;}if(t==150000)s2=v.loop[0].state;if(t==300000)s3=v.loop[0].state;};
  r.run(origin+4*len);
  std::vector<int64_t> expect;for(int pass=1;pass<4;++pass)for(int k=0;k<8;++k)expect.push_back(origin+pass*len+k*beat+100);
  const auto got=nonzero(r.out[0],r.in[0],0,origin+4*len);
  bool exact=got==expect;for(auto t:got)exact&=r.loop(t)==1.f&&r.loop(t,1)==.5f;
  check(exact,"latency "+std::to_string(latency)+": first loop plays every note on its beat, pass after pass ("+std::to_string(got.size())+" notes)");
  check(s1==Looper::Armed&&beatsToGo==2&&s2==Looper::Recording&&s3==Looper::Playing,"the first loop counts in, records, then plays by itself");
  // The click: four count-in beats from the press, then every beat of the
  // loop's two bars, accented on each downbeat, and silence after.
  std::vector<int64_t> clicks;for(int64_t t=1;t<origin+4*len;++t)if(r.click[0][size_t(t-1)]==0&&r.click[0][size_t(t)]!=0)clicks.push_back(t-1);
  bool grid=clicks.size()==12;for(size_t j=0;grid&&j<clicks.size();++j)grid&=clicks[j]==1000+int64_t(j)*beat;
  check(grid,"the click counts in four and runs only through the first loop ("+std::to_string(clicks.size())+" clicks)");
  check(rms(r.click[0],1000,1000+1440)>1.3f*rms(r.click[0],25000,25000+1440),"the downbeat click is accented");
 }

 // 1b. Played early by the latency still to come after the looper (the amp
 // and the rest when it sits before them): the same notes, `advance` samples
 // sooner here, so they leave the last stage on the beat.
 {
  Rig r;r.latency=480;
  const int64_t origin=97000,len=192000,beat=24000,ahead=256;
  r.input=[&](int64_t t,int){const int64_t x=t-origin-480-100;return x>=0&&x<len&&x%beat==0?1.f:0.f;};
  r.events={{1000,Cmd::Pad,0,2}};
  r.advance=ahead;
  r.run(origin+3*len-1000);
  std::vector<int64_t> expect;for(int pass=1;pass<3;++pass)for(int k=0;k<8;++k)expect.push_back(origin+pass*len+k*beat+100-ahead);
  check(nonzero(r.out[0],r.in[0],0,origin+3*len-1000)==expect,"played early by the processing still to come after the looper");
 }

 // 2. An eight-beat count-in, two bars of click, and a tempo that cannot
 // move once the clock runs.
 {
  Rig r;r.settings.countBeats=8;r.settings.bpm=100;
  const int64_t bar=115200,origin=500+230400;
  r.input=[&](int64_t t,int){return t==origin+7?1.f:0.f;};
  r.events={{500,Cmd::Pad,0,1}};
  r.automate=[&](int64_t t,lifeblood::LooperSettings& s){if(t>origin)s.bpm=140;};
  r.run(origin+4*bar);
  const auto got=nonzero(r.out[0],r.in[0],0,origin+4*bar);
  check(got==std::vector<int64_t>{origin+bar+7,origin+2*bar+7,origin+3*bar+7},"eight-beat count-in at 100 BPM, and the tempo stays locked while a loop exists");
 }

 // 3. A second loop waits for the next boundary of its own length, a press
 // half a beat late still catches the boundary just gone, and a loop armed
 // while another waits or records queues up behind it.
 {
  Rig r;
  const int64_t origin=96000,bar=96000,len=4*bar;
  std::vector<int64_t> notes;
  // Loop 2 (1 bar) pressed mid-bar 3 of pass 2: records bar 4.
  // Loop 3 (1 bar) pressed 100 ms after the next bar line: records that bar.
  // Loop 4 (2 bars) pressed with loop 3 still to play: queues behind it.
  const int64_t pass2=origin+len;
  r.events={{0,Cmd::Pad,0,4},{pass2+2*bar+40000,Cmd::Pad,1,1},{pass2+4*bar+4800,Cmd::Pad,2,1},{pass2+4*bar+9000,Cmd::Pad,3,2}};
  r.input=[&](int64_t t,int){
   if(t==pass2+3*bar+1000)return .25f;      // in loop 2's bar
   if(t==pass2+4*bar+2000)return .125f;     // before loop 3's press: from the history
   if(t==pass2+6*bar+3000)return .0625f;    // loop 4's first bar
   if(t==pass2+7*bar+5000)return .03125f;   // loop 4's second bar
   return 0.f;};
  r.probes={pass2+4*bar+9100};int s2=-1,s3=-1,s4=-1;float in4=-1;
  r.probe=[&](int64_t,const Looper::View& v){s2=v.loop[1].state;s3=v.loop[2].state;s4=v.loop[3].state;in4=v.loop[3].startsIn;};
  r.run(pass2+12*bar);
  // Loop 2 repeats every bar from bar 5 (pass2+4 bars) on.
  bool two=true,three=true,four=true;
  for(int64_t b=4;b<12;++b)two&=r.loop(pass2+b*bar+1000)==.25f;
  for(int64_t b=5;b<12;++b)three&=r.loop(pass2+b*bar+2000)==.125f;
  for(int64_t b=8;b<12;b+=2)four&=r.loop(pass2+b*bar+3000)==.0625f&&r.loop(pass2+(b+1)*bar+5000)==.03125f;
  check(two,"a one-bar loop pressed mid-bar records the next bar and repeats on every bar line");
  check(three,"pressed 100 ms late, a loop still starts on the bar line just gone");
  // Two bars long, it waits for the two-bar line after loop 3's bar.
  check(four&&r.loop(pass2+5*bar+3000)==0&&r.loop(pass2+6*bar+3000)==0,"a loop armed behind another records after it, on its own grid");
  check(s2==Looper::Playing&&s3==Looper::Recording&&s4==Looper::Armed&&std::abs(in4-(192000.f-9100.f)/24000.f)<1e-3f,"the board sees who plays, who records and when the next one starts");
 }

 // 3b. Pressed on bar 2 of a four-bar loop, a loop waits for the top,
 // records once round, 1 to 4, and stops as the loop comes back round: what
 // is played after that is not recorded (3.2 recorded on past the top).
 for(int latency:{0,480}){
  Rig r;r.latency=latency;
  const int64_t origin=96000,bar=96000,len=4*bar,pass2=origin+len,pass3=pass2+len;
  r.events={{0,Cmd::Pad,0,4},{pass2+bar+2000,Cmd::Pad,1,4}};
  const float note[4]={.5f,.25f,.125f,.0625f};
  // One note in each bar of pass 3, one in bar 2 of pass 2 (before the top)
  // and one in bar 1 of pass 4 (after it came round): neither recorded.
  r.input=[&](int64_t t,int){
   for(int b=0;b<4;++b)if(t==pass3+b*bar+1000+100*b+latency)return note[b];
   if(t==pass2+bar+30000+latency||t==pass3+len+20000+latency)return .03125f;
   return 0.f;};
  r.probes={pass2+2*bar,pass3+2*bar+48000,pass3+len+48000};int st[3]={};float ph[3]={},in[3]={};int n=0;
  r.probe=[&](int64_t,const Looper::View& v){st[n]=v.loop[1].state;ph[n]=v.loop[1].phase;in[n]=v.loop[1].startsIn;++n;};
  r.run(pass3+5*len);
  bool placed=true;
  for(int b=0;b<4;++b)for(int pass=1;pass<5;++pass)placed&=r.loop(pass3+b*bar+pass*len+1000+100*b)==note[b];
  bool clean=true;for(int pass=1;pass<5;++pass)clean&=r.loop(pass3+bar+pass*len+30000)==0&&r.loop(pass3+pass*len+20000)==0;
  check(placed&&clean,"latency "+std::to_string(latency)+": pressed on bar 2, a loop waits for the top, records 1 to 4 and stops when the loop comes round");
  check(st[0]==Looper::Armed&&std::abs(in[0]-8.f)<1e-3f&&st[1]==Looper::Recording&&std::abs(ph[1]-.625f)<2e-3f&&st[2]==Looper::Playing,
        "the board shows it waiting, then recording from the top, then playing");
 }

 // 3c. STOP keeps a loop that is recording: the bar and a half it has play
 // in place when the loops start again, the rest is silent. Stopped less
 // than a beat in, a loop is dropped; still waiting, it is dropped.
 {
  Rig r;
  const int64_t origin=96000,bar=96000,beat=24000,len=4*bar,pass2=origin+len;
  const int64_t stopAt=pass2+bar+bar/2,playAt=pass2+3*bar+777,shortAt=playAt+5*bar+100;
  // Then loop 3 is stopped half a beat into its recording, and loop 4 while
  // it still waits for its bar line.
  r.events={{0,Cmd::Pad,0,4},{pass2+300,Cmd::Pad,1,4},{stopAt,Cmd::Stop},{playAt,Cmd::RecPlay},
            {shortAt,Cmd::Pad,2,4},{shortAt+beat/2,Cmd::Stop},{shortAt+bar,Cmd::RecPlay},{shortAt+bar+40000,Cmd::Pad,3,4},{shortAt+bar+50000,Cmd::Stop}};
  r.input=[&](int64_t t,int){
   if(t==pass2+1000)return .5f;             // loop 2's bar 1
   if(t==pass2+bar+1000)return .25f;        // its bar 2, before STOP
   if(t==pass2+2*bar+1000)return .125f;     // after STOP: not kept
   if(t==shortAt+1000)return .0625f;        // loop 3, stopped half a beat in
   return 0.f;};
  r.probes={stopAt+100,shortAt+beat,shortAt+bar+60000};int kept=-1,dropped=-1,waiting=-1;
  r.probe=[&](int64_t t,const Looper::View& v){if(t==stopAt+100)kept=v.loop[1].state;else if(t==shortAt+beat)dropped=v.loop[2].state;else waiting=v.loop[3].state;};
  r.run(shortAt+2*bar);
  // Started again from the top at playAt: loop 2's top is pass 2's.
  check(kept==Looper::Playing&&r.loop(playAt+1000)==.5f&&r.loop(playAt+bar+1000)==.25f&&r.loop(playAt+2*bar+1000)==0&&r.loop(playAt+4*bar+1000)==.5f,
        "STOP keeps a loop that is recording, and its bars play in place");
  check(rms(r.out[0],playAt+bar+bar/2+480,playAt+4*bar)==0,"the rest of the loop is silent");
  check(dropped==Looper::Empty&&waiting==Looper::Empty,"stopped less than a beat in, or still waiting, a loop is dropped");
 }

 // 3d. Its pad while a loop records keeps it too, and the clock runs on:
 // what it has plays from the next time round, in time.
 {
  Rig r;
  const int64_t origin=96000,bar=96000,len=4*bar,pass2=origin+len;
  r.events={{0,Cmd::Pad,0,4},{pass2+500,Cmd::Pad,1,4},{pass2+bar+bar/2,Cmd::Pad,1}};
  r.input=[&](int64_t t,int){
   if(t==pass2+1000)return .5f;             // loop 2's first bar
   if(t==pass2+bar+1000)return .25f;        // its second
   if(t==pass2+2*bar+1000)return .125f;     // after its pad: not kept
   return 0.f;};
  r.probes={pass2+bar+bar/2+100};int st=-1;bool running=false;
  r.probe=[&](int64_t,const Looper::View& v){st=v.loop[1].state;running=v.running;};
  r.run(pass2+3*len);
  bool time=true;for(int pass=1;pass<3;++pass)time&=r.loop(pass2+pass*len+1000)==.5f&&r.loop(pass2+pass*len+bar+1000)==.25f&&r.loop(pass2+pass*len+2*bar+1000)==0;
  check(st==Looper::Playing&&running&&time,"its pad while a loop records keeps what it has, in time, and the loops play on");
 }

 // 3e. The first loop stopped half way still sets the clock: its bars play
 // from the top, at its full length.
 {
  Rig r;
  const int64_t origin=96000,bar=96000;
  const int64_t playAt=origin+3*bar+7;
  r.events={{0,Cmd::Pad,0,4},{origin+2*bar,Cmd::Stop},{playAt,Cmd::RecPlay}};
  r.input=[&](int64_t t,int){return t==origin+1000?.5f:0.f;};
  r.probes={origin+2*bar+100};bool locked=false;int bars=0;
  r.probe=[&](int64_t,const Looper::View& v){locked=v.locked;bars=v.bars;};
  r.run(playAt+9*bar);
  check(locked&&bars==4&&nonzero(r.out[0],r.in[0],origin+2*bar,playAt+9*bar)==std::vector<int64_t>{playAt+1000,playAt+4*bar+1000,playAt+8*bar+1000},
        "the first loop stopped half way keeps its bars and its four-bar clock");
 }

 // 3f. A loop longer than the first restarts from its own top: eight bars
 // over four, started on the first loop's second pass, plays its bar 1 first
 // when REC / PLAY starts the loops again, and the first loop is unmoved.
 {
  Rig r;
  const int64_t origin=96000,bar=96000,len=4*bar,pass2=origin+len;
  const int64_t stopAt=pass2+9*bar+100,playAt=stopAt+bar+333;
  r.events={{0,Cmd::Pad,0,4},{pass2+500,Cmd::Pad,1,8},{stopAt,Cmd::Stop},{playAt,Cmd::RecPlay}};
  r.input=[&](int64_t t,int){
   if(t==origin+2*bar+1000)return .25f;     // loop 1's bar 3
   if(t==pass2+1000)return .5f;             // loop 2's bar 1
   if(t==pass2+5*bar+1000)return .125f;     // loop 2's bar 6
   return 0.f;};
  r.run(playAt+17*bar);
  bool top=true;for(int pass=0;pass<2;++pass)top&=r.loop(playAt+pass*8*bar+1000)==.5f&&r.loop(playAt+pass*8*bar+5*bar+1000)==.125f;
  bool first=true;for(int pass=0;pass<4;++pass)first&=r.loop(playAt+pass*len+2*bar+1000)==.25f;
  check(top&&first,"a loop longer than the first restarts from its own top, and the first stays in place");
 }

 // 4. Mute fades out in 10 ms and back in on the beat it would have played;
 // stop silences everything, and REC·PLAY starts again from the top.
 {
  Rig r;
  const int64_t origin=96000,bar=96000;
  r.input=[&](int64_t t,int){const int64_t x=t-origin;return x>=0&&x<bar?float(std::sin(.05*double(x)))*.5f:0.f;};
  const int64_t muteAt=origin+2*bar+30000,unmuteAt=origin+3*bar+50000,stopAt=origin+5*bar+20000,playAt=origin+6*bar+777;
  r.events={{0,Cmd::Pad,0,1},{muteAt,Cmd::Pad,0},{unmuteAt,Cmd::Pad,0},{stopAt,Cmd::Stop},{playAt,Cmd::RecPlay}};
  r.run(origin+9*bar);
  const auto ref=[&](int64_t t){const int64_t x=(t-origin)%bar;return float(std::sin(.05*double(x)))*.5f*(x<72?float(x)/72.f:1.f);};
  const float half=r.loop(muteAt+239)/ref(muteAt+239);
  check(std::abs(half-.5f)<.01f&&rms(r.out[0],muteAt+482,unmuteAt)==0,"mute fades out in 10 ms and stays silent");
  bool back=true;for(int64_t t=unmuteAt+480;t<unmuteAt+5000;++t)back&=std::abs(r.loop(t)-ref(t))<1e-6f;
  check(back,"unmuted, the loop comes back in time with where it would have been");
  check(rms(r.out[0],stopAt+482,playAt)==0,"STOP silences the loops in 10 ms");
  bool top=true;for(int64_t t=playAt;t<playAt+bar;++t){const int64_t x=t-playAt;top&=std::abs(r.loop(t)-float(std::sin(.05*double(x)))*.5f*(x<72?float(x)/72.f:1.f))<1e-6f;}
  check(top,"REC·PLAY starts the loops again from the top, at once");
 }

 // 5. UNDO takes the newest loop, CLEAR all of them and the clock: the next
 // loop counts in again at the new tempo.
 {
  Rig r;
  const int64_t origin=96000,bar=96000;
  r.input=[&](int64_t t,int){if(t==origin+100)return .5f;if(t==origin+3*bar+200)return .25f;return 0.f;};
  const int64_t undoAt=origin+6*bar+1000,clearAt=origin+8*bar,again=origin+9*bar;
  r.events={{0,Cmd::Pad,0,1},{origin+2*bar+50000,Cmd::Pad,1,1},{undoAt,Cmd::Undo},{clearAt,Cmd::Clear},{again,Cmd::Pad,2,1}};
  r.automate=[&](int64_t t,lifeblood::LooperSettings& s){s.bpm=t>=clearAt?60:120;};
  r.probes={clearAt+100};bool unlocked=false;r.probe=[&](int64_t,const Looper::View& v){unlocked=!v.locked&&!v.running;};
  r.run(again+400000);
  check(r.loop(origin+5*bar+200)==.25f&&r.loop(origin+7*bar+200)==0&&r.loop(origin+7*bar+100)==.5f,"UNDO removes the newest loop and keeps the rest");
  check(unlocked&&rms(r.out[0],clearAt+480,again+192000)==0,"CLEAR empties every loop and frees the clock");
  std::vector<int64_t> clicks;for(int64_t t=again+1;t<again+400000;++t)if(r.click[0][size_t(t-1)]==0&&r.click[0][size_t(t)]!=0)clicks.push_back(t-1);
  check(clicks.size()>=4&&clicks[0]==again&&clicks[1]==again+48000,"after CLEAR the next loop counts in again, at the new tempo");
 }

 // 6. The seam. A note rung in the last bar keeps ringing past the end of
 // the loop: from the second pass that tail is folded into the loop's start,
 // fading out, while the first pass leaves it to the real one. Something new
 // played soon after the seam is not folded in.
 for(int variant=0;variant<2;++variant){
  Rig r;
  const int64_t origin=96000,bar=96000,seam=origin+bar,newNote=seam+9600;
  const auto ring=[&](int64_t t){const int64_t x=t-(origin+72000);return x>=0?float(.5*std::exp(-double(x)/48000.)*std::sin(2*3.141592653589793*220*double(x)/48000.)):0.f;};
  const auto pluck=[&](int64_t t){const int64_t x=t-newNote;return variant==1&&x>=0?float(.5*std::exp(-double(x)/24000.)*std::sin(2*3.141592653589793*330*double(x)/48000.)):0.f;};
  r.input=[&](int64_t t,int){return ring(t)+pluck(t);};
  r.events={{0,Cmd::Pad,0,1}};
  r.run(origin+4*bar);
  // Pass 1 starts at the seam: positions 0..span hold nothing but the fold.
  check(rms(r.out[0],seam,seam+48000)>0&&std::abs(rms(r.out[0],seam,seam+9000)-rms(r.in[0],seam,seam+9000))<1e-7f,"seam "+std::to_string(variant)+": the first pass adds nothing to the real tail");
  double err=0,ref=0;int64_t folded=0;
  for(int64_t w=0;w<48000;++w){
   const float got=r.loop(seam+bar+w),weight=1-float(w)/48000.f;
   // Folded exactly until the detector hears the new note (a few
   // samples in), then faded out within the lookahead.
   if(variant==0||w<9100){const float want=weight*ring(seam+w);err+=double(got-want)*(got-want);ref+=double(want)*want;}
   if(got!=0)folded=w;
  }
  if(variant==0)check(std::sqrt(err/ref)<1e-5,"the tail is folded into the loop's start from the second pass");
  else check(std::sqrt(err/ref)<1e-5&&folded<9600,"a new note after the seam stops the fold before it starts (fold ends "+std::to_string(folded)+")");
 }

 // 6b. A loop queued straight after another: what follows the seam belongs
 // to the new loop, so none of it is folded into the old one's start.
 {
  Rig r;
  const int64_t origin=96000,bar=96000;
  const auto tone=[](int64_t t){return float(std::sin(double(t)*.031))*.3f;};
  r.input=[&](int64_t t,int){return t>=origin?tone(t):0.f;};
  r.events={{0,Cmd::Pad,0,1},{origin+5000,Cmd::Pad,1,1}};
  r.run(origin+5*bar);
  // Loop 1 plays its own bar with nothing folded in. Loop 2 plays the
  // second bar, and since the note simply carries on past its end, that
  // continuation folds into its start, as a held note should.
  bool clean=true;
  for(int64_t w=600;w<48000;++w)clean&=std::abs(r.loop(origin+3*bar+w)-tone(origin+w)-tone(origin+bar+w)-(1-float(w)/48000.f)*tone(origin+2*bar+w))<1e-5f;
  check(clean,"a loop recorded straight after another takes what follows the seam; nothing folds back");
 }

 // 6c. Stopped with loops, an empty pad counts in again and starts
 // everything from the top as it records. With loops, the click on AUTO
 // stays silent through that count-in; ON counts it in.
 for(int mode:{lifeblood::ClickAuto,lifeblood::ClickOn}){
  Rig r;r.settings.clickMode=mode;
  const int64_t origin=96000,bar=96000,beat=24000;
  const int64_t stopAt=origin+3*bar+100,pressAt=origin+4*bar+5000,again=pressAt+4*beat;
  r.input=[&](int64_t t,int){if(t==origin+300)return .5f;if(t==again+400)return .25f;return 0.f;};
  r.events={{0,Cmd::Pad,0,1},{stopAt,Cmd::Stop},{pressAt,Cmd::Pad,2,1}};
  r.run(again+4*bar);
  std::vector<int64_t> clicks;for(int64_t t=pressAt;t<again;++t)if(r.click[0][size_t(t-1)]==0&&r.click[0][size_t(t)]!=0)clicks.push_back(t-1);
  if(mode==lifeblood::ClickAuto)check(clicks.empty(),"with loops, AUTO keeps the click off through an empty pad's count-in");
  else check(clicks.size()==4&&clicks[0]==pressAt&&clicks[3]==pressAt+3*beat,"an empty pad while stopped counts in four, with the click ON");
  check(rms(r.out[0],stopAt+500,again)==0&&r.loop(again+300)==.5f&&r.loop(again+bar+300)==.5f&&r.loop(again+bar+400)==.25f,"then the loops restart from the top while it records");
 }

 // 6d. The click's switch and level. AUTO: through the first loop only, its
 // lamp out once a loop plays. ON: every beat while the clock runs. OFF:
 // never, not even the count-in. At full CLICK the downbeat peaks at -2.2
 // dBFS and the other beats at -6.1, twice 3.0's level.
 {
  const int64_t origin=97000,len=192000,beat=24000,end=origin+4*len;
  const auto clicksIn=[](const Rig& r,int64_t from,int64_t to){std::vector<int64_t> c;for(int64_t t=std::max<int64_t>(from,1);t<to;++t)if(r.click[0][size_t(t-1)]==0&&r.click[0][size_t(t)]!=0)c.push_back(t-1);return c;};
  for(int mode:{lifeblood::ClickAuto,lifeblood::ClickOn,lifeblood::ClickOff}){
   Rig r;r.settings.click=1;r.settings.clickMode=mode;
   r.events={{1000,Cmd::Pad,0,2}};
   r.probes={50000,origin+len+1000};bool before=false,after=false;
   r.probe=[&](int64_t t,const Looper::View& v){(t==50000?before:after)=v.clickOn.load();};
   r.run(end);
   const auto c=clicksIn(r,0,end);
   if(mode==lifeblood::ClickAuto)check(c.size()==12&&before&&!after,"AUTO: the click runs through the first loop, and its lamp goes out once a loop plays");
   if(mode==lifeblood::ClickOn){bool grid=c.size()==size_t((end-1000+beat-1)/beat);for(size_t j=0;grid&&j<c.size();++j)grid&=c[j]==1000+int64_t(j)*beat;
    check(grid&&before&&after,"ON: the click plays every beat while the loops play ("+std::to_string(c.size())+" clicks)");}
   if(mode==lifeblood::ClickOff)check(c.empty()&&!before&&!after,"OFF: no click at all, not even the count-in");
   if(mode==lifeblood::ClickAuto){
    const auto peak=[&](int64_t from){float m=0;for(int64_t t=from;t<from+1440;++t)m=std::max(m,std::abs(r.click[0][size_t(t)]));return m;};
    const float strong=peak(1000),weak=peak(1000+beat);
    check(strong>.77f&&strong<.775f&&weak>.49f&&weak<.495f,"at full CLICK the downbeat peaks at "+std::to_string(strong)+" and the other beats at "+std::to_string(weak)+", twice 3.0's level");
   }
  }
  // Switched ON while the loops play, it comes in on the next beat, in time.
  Rig r;const int64_t switchAt=origin+2*len+5000;
  r.events={{1000,Cmd::Pad,0,2}};
  r.automate=[&](int64_t t,lifeblood::LooperSettings& s){s.clickMode=t>=switchAt?lifeblood::ClickOn:lifeblood::ClickAuto;};
  r.run(end);
  const auto c=clicksIn(r,origin+len,end);
  bool grid=!c.empty()&&c[0]==origin+2*len+beat;for(size_t j=0;grid&&j<c.size();++j)grid&=c[j]==c[0]+int64_t(j)*beat;
  check(grid&&c.back()+beat>=end,"switched ON while the loops play, the click comes in on the next beat, in time");
 }

 // 6e. CUSTOM lengths: a seven-bar loop plays every seven bars, and a second
 // seven-bar loop pressed just after its seam takes the bars since from the
 // history and lines up with it.
 {
  Rig r;const int64_t origin=96000,bar=96000,len=7*bar;
  r.input=[&](int64_t t,int){if(t==origin+100)return .5f;if(t==origin+len+3*bar+200)return .25f;return 0.f;};
  r.events={{0,Cmd::Pad,0,7},{origin+len+1000,Cmd::Pad,1,7}};
  r.probes={origin+len+500};int bars=0;r.probe=[&](int64_t,const Looper::View& v){bars=v.loop[0].bars.load();};
  r.run(origin+4*len);
  const std::vector<int64_t> want{origin+len+100,origin+2*len+100,origin+2*len+3*bar+200,origin+3*len+100,origin+3*len+3*bar+200};
  check(bars==7&&nonzero(r.out[0],r.in[0],0,origin+4*len)==want,"a custom seven-bar loop plays every seven bars, and a second one lines up with it");
 }

 // 7. Same answer at any block size, including one sample and odd sizes,
 // with nothing allocated or freed on the audio thread.
 {
  const auto scenario=[](int block){
   Rig r;r.block=block;r.latency=333;
   r.input=[](int64_t t,int c){uint32_t x=uint32_t(t*2654435761u+uint32_t(c)*40503u);x^=x>>13;x*=0x5bd1e995u;x^=x>>15;return (float(x&0xffff)/65535.f-.5f)*.3f;};
   const int64_t bar=96000;
   r.events={{100,Cmd::Pad,0,2},{3*bar+11,Cmd::Pad,1,1},{4*bar+3333,Cmd::RecPlay,0,4},{5*bar+77,Cmd::Pad,0},{6*bar+99,Cmd::Pad,0},
             {7*bar+5,Cmd::Stop},{7*bar+30000,Cmd::RecPlay},{9*bar+123,Cmd::Undo},{10*bar,Cmd::ClearLoop,1},{11*bar,Cmd::Pad,3,1},{14*bar,Cmd::Clear},{14*bar+50,Cmd::Pad,0,1}};
   r.run(17*bar);return r;
  };
  const Rig ref=scenario(64);
  bool same=true;
  for(int block:{1,7,333,1024,4096}){const Rig r=scenario(block);same&=r.out[0]==ref.out[0]&&r.out[1]==ref.out[1]&&r.click[0]==ref.click[0];}
  check(same,"identical output at block sizes 1, 7, 64, 333, 1024 and 4096");
  check(audioThreadHeap.load()==0,"nothing allocated or freed on the audio thread ("+std::to_string(audioThreadHeap.load())+")");
  check(rms(ref.out[0],0,17*96000)>0,"the scenario plays");
 }

 // 7b. EXPORT: what the loops play, mixed at their levels, from the first
 // loop's downbeat for the bars it takes them all to come round together (two
 // and three bars: six), sample for sample what the looper plays. A muted
 // loop is left out, all muted is nothing to export, and once loops are freed
 // an earlier answer is refused.
 {
  Rig r;const int64_t origin=96000,bar=96000;
  const auto noise=[](int64_t t,int c){uint32_t x=uint32_t(t*2654435761u+uint32_t(c)*40503u);x^=x>>13;x*=0x5bd1e995u;x^=x>>15;return (float(x&0xffff)/65535.f-.5f)*.3f;};
  r.input=[&](int64_t t,int c){return t>=origin&&t<origin+5*bar?noise(t,c):0.f;};
  r.settings.level={1,.5f,1,1};
  const int64_t askAt=origin+8*bar+123,muteAt=origin+14*bar+500,askOne=origin+15*bar,muteAll=origin+15*bar+40000,askNone=origin+15*bar+60000;
  const int64_t unmuteAt=origin+15*bar+70000,askLast=origin+15*bar+90000,clearAt=origin+16*bar,late=clearAt+20000;
  r.events={{0,Cmd::Pad,0,2},{origin+2*bar+1000,Cmd::Pad,1,3},{muteAt,Cmd::Pad,1},{muteAll,Cmd::Pad,0},{unmuteAt,Cmd::Pad,0},{clearAt,Cmd::Clear}};
  std::vector<float> mix[2];int bars=0,count=0,barsOne=0,countOne=0;bool both=false,one=false,noneSeen=false,none=false,lastOk=false,stale=false;
  std::array<int,4> ask{};const std::array<int64_t,4> when{askAt,askOne,askNone,askLast};
  const auto renderAll=[&](const lifeblood::Mixdown& m){bars=m.bars();count=m.count;const int64_t n=m.length();mix[0].resize(size_t(n));mix[1].resize(size_t(n));
   for(int64_t at=0;at<n;at+=4096){const int k=int(std::min<int64_t>(4096,n-at));m.render(at,k,mix[0].data()+at,mix[1].data()+at);}};
  const auto nothing=[](const lifeblood::Mixdown&){};
  r.message=[&](int64_t t,Looper& looper){
   for(size_t i=0;i<when.size();++i)if(t>=when[i]&&!ask[i]){ask[i]=looper.askForMix();return;}
   if(ask[0]&&!ask[1]&&!both&&looper.mixReady(ask[0]))both=looper.withMix(ask[0],renderAll);
   if(ask[1]&&!ask[2]&&!one&&looper.mixReady(ask[1]))one=looper.withMix(ask[1],[&](const lifeblood::Mixdown& m){barsOne=m.bars();countOne=m.count;});
   if(ask[2]&&!ask[3]&&!noneSeen&&looper.mixReady(ask[2])){noneSeen=true;none=!looper.withMix(ask[2],nothing);}
   if(ask[3]&&t<clearAt&&looper.mixReady(ask[3]))lastOk=looper.withMix(ask[3],nothing);
   if(t>=late&&looper.mixReady(ask[3]))stale=!looper.withMix(ask[3],nothing);
  };
  r.run(late+1000);
  double worst=0;
  for(int c=0;c<2;++c)for(int64_t x=8*bar;both&&x<14*bar;++x)worst=std::max(worst,double(std::abs(r.loop(origin+x,c)-mix[c][size_t(x%int64_t(mix[c].size()))])));
  check(both&&count==2&&bars==6&&mix[0].size()==size_t(6*bar)&&worst<1e-5,"EXPORT is six bars of two loops (2 and 3 bars), sample for sample what plays (worst "+std::to_string(worst)+")");
  check(rms(mix[0],0,6*bar)>.01f,"and it is not silence");
  check(one&&countOne==1&&barsOne==2,"a muted loop is left out of the export");
  check(noneSeen&&none,"every loop muted: nothing to export");
  check(lastOk&&stale,"once CLEAR frees the loops, an answer from before is refused");
 }

 // 8. Bars at other rates: 44.1 and 96 kHz count the same musical time.
 for(double rate:{44100.,96000.}){
  Rig r;r.rate=rate;r.settings.bpm=90;
  const int64_t bar=std::llround(4*60*rate/90),origin=1000+bar;
  r.input=[&](int64_t t,int){return t==origin+50?1.f:0.f;};
  r.events={{1000,Cmd::Pad,0,1}};
  r.run(origin+3*bar);
  check(nonzero(r.out[0],r.in[0],0,origin+3*bar)==std::vector<int64_t>{origin+bar+50,origin+2*bar+50},"one bar at 90 BPM is "+std::to_string(bar)+" samples at "+std::to_string(int(rate))+" Hz");
 }

 // 9. Mashing every control in every state never breaks or leaks.
 {
  Rig r;r.block=128;
  r.input=[](int64_t t,int){return float(std::sin(double(t)*.01))*.2f;};
  uint32_t seed=7;
  for(int64_t t=0;t<40*96000;t+=1+int64_t((seed=seed*1664525u+1013904223u)>>20)){
   const Cmd cmd=Cmd(int((seed>>8)%6));r.events.push_back({t,cmd,int((seed>>4)%4),1<<int((seed>>12)%5)});
  }
  r.run(40*96000);
  bool finite=true;for(float v:r.out[0])finite&=std::isfinite(v)&&std::abs(v)<20;
  check(finite,"thousands of random presses: always finite and bounded ("+std::to_string(r.events.size())+" presses)");
 }
 // 9b. Real threads, as in a host: presses, collection and the screen's
 // reads on one thread while another plays. Built with -fsanitize=thread this
 // is the race check; here it must stay finite and allocation-free.
 {
  Looper looper;looper.prepare(48000);
  std::atomic<bool> done{false},finite{true};std::atomic<long> blocks{0};
  std::thread audio([&]{
   std::vector<float> L(128),R(128);lifeblood::LooperSettings s;double phase=0;onAudioThread=true;
   while(!done.load(std::memory_order_acquire)){
    for(size_t i=0;i<128;++i){L[i]=R[i]=float(std::sin(phase))*.2f;phase+=.01;}
    looper.setLatency(333,100);looper.process(L.data(),R.data(),128,s);looper.addClick(L.data(),R.data(),128);
    for(float v:L)if(!std::isfinite(v)||std::abs(v)>20)finite=false;
    blocks.fetch_add(1,std::memory_order_relaxed);
   }
   onAudioThread=false;
  });
  uint32_t seed=11;long presses=0;float seen=0;const auto start=std::chrono::steady_clock::now();
  while(std::chrono::steady_clock::now()-start<std::chrono::milliseconds(1500)){
   seed=seed*1664525u+1013904223u;
   looper.send(Cmd(int((seed>>8)%6)),int((seed>>4)%4),1<<int((seed>>12)%3));++presses;
   looper.collect();
   const auto& v=looper.view();seen+=v.bpm.load()+float(v.locked.load())+float(v.beatsToGo.load());
   for(const auto& lane:v.loop)seen+=lane.phase.load()+float(lane.state.load())+lane.overview[7].load();
   std::this_thread::sleep_for(std::chrono::microseconds(200));
  }
  done.store(true,std::memory_order_release);audio.join();looper.collect();
  check(finite.load()&&std::isfinite(seen)&&blocks.load()>1000,"two real threads: "+std::to_string(presses)+" presses over "+std::to_string(blocks.load())+" blocks, always finite");
 }
 check(audioThreadHeap.load()==0,"nothing allocated or freed on a real audio thread");
 const long left=outstanding.load()-heapBefore;   // counted before the message below allocates
 check(left==0,"every loop buffer is freed ("+std::to_string(left)+" left)");

 // 10. Cost: four loops playing, one recording, 48 kHz in 128-sample blocks.
 {
  Rig r;r.block=128;
  r.input=[](int64_t t,int){return float(std::sin(double(t)*.01))*.2f;};
  const int64_t bar=96000;
  r.events={{0,Cmd::Pad,0,2},{3*bar,Cmd::Pad,1,2},{5*bar,Cmd::Pad,2,2},{7*bar,Cmd::Pad,3,2}};
  r.run(60*48000);
  const double load=100*r.seconds/60;
  std::printf("      looper cost: %.3f%% of one core\n",load);
  // A sanitizer's instrumentation, not the looper, sets the pace there.
#if defined(__has_feature)
#if !__has_feature(thread_sanitizer)&&!__has_feature(address_sanitizer)
  check(load<1.5,"the looper costs under 1.5% of a core");
#endif
#else
  check(load<1.5,"the looper costs under 1.5% of a core");
#endif
 }

 std::printf(failures?"\nLooper checks FAILED (%d)\n":"\nLooper checks PASS\n",failures);
 return failures?1:0;
}
