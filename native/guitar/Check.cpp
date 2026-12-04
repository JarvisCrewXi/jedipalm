#include "Engine.h"
#include "Phrases.h"
#include "Riffs.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <set>

// Allocation counter: anything allocated while processing is a dropout
// waiting for a busy session, so the audio path must never allocate.
namespace {thread_local bool tracking=false;thread_local size_t allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

using namespace guitar;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static float db(float x){return 20.f*std::log10(std::max(x,1e-9f));}

struct Audio { std::vector<float> left,right; };
static Audio render(const riffs::Riff& riff,double seconds,const Settings& s,double rate=48000,int blockSize=256,double* compute=nullptr,std::int64_t seedStart=-1){
    Engine e;e.prepare(rate,blockSize);
    Audio out;const auto total=size_t(seconds*rate);out.left.assign(total,0);out.right.assign(total,0);
    juce::MidiBuffer midi;midi.ensureSize(4096);
    double elapsed=0;size_t leaked=0;
    for(size_t at=0;at<total;){
        const int n=int(std::min<size_t>(size_t(blockSize),total-at));
        riffs::block(riff,rate,juce::int64(at),n,midi);
        const auto begin=std::chrono::steady_clock::now();
        tracking=true;allocations=0;
        e.process(out.left.data()+at,out.right.data()+at,n,midi,s,seedStart>=0?seedStart+juce::int64(at):-1);
        tracking=false;leaked+=allocations;
        elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
        at+=size_t(n);
    }
    check(leaked==0,"The engine allocated while processing");
    for(size_t i=0;i<total;++i)check(std::isfinite(out.left[i])&&std::isfinite(out.right[i])&&std::abs(out.left[i])<4&&std::abs(out.right[i])<4,"Nonfinite or unbounded audio");
    if(compute)*compute=elapsed;
    return out;
}
static float peakOf(const std::vector<float>& x,size_t from,size_t to){float p=0;for(size_t i=from;i<std::min(to,x.size());++i)p=std::max(p,std::abs(x[i]));return p;}
static float rmsOf(const std::vector<float>& x,size_t from,size_t to){double e=0;size_t n=0;for(size_t i=from;i<std::min(to,x.size());++i,++n)e+=double(x[i])*x[i];return n?float(std::sqrt(e/double(n))):0.f;}
// The fundamental by normalised autocorrelation, refined between lags.
static double cents(double f,double target){return 1200.*std::log2(f/target);}
// The fundamental as a tuner hears it: the spectrum's peak within a semitone
// of the guess. (The waveform's period reads a few cents sharp on a stiff
// string, whose overtones run sharp.)
static double fundamentalOf(const std::vector<float>& x,size_t from,size_t to,double rate,double guess){
    const size_t n=to-from;
    const auto power=[&](double f){
        const double w=2*3.14159265358979*f/rate;double re=0,im=0;
        for(size_t i=0;i<n;++i){const double h=.5-.5*std::cos(2*3.14159265358979*double(i)/double(n-1));re+=h*x[from+i]*std::cos(w*double(i));im-=h*x[from+i]*std::sin(w*double(i));}
        return re*re+im*im;};
    double best=guess,top=-1;
    for(double f=guess*.944;f<=guess*1.059;f+=.25)if(const double p=power(f);p>top){top=p;best=f;}
    const double centre=best;
    for(double f=centre-.3;f<=centre+.3;f+=.005)if(const double p=power(f);p>top){top=p;best=f;}
    return best;
}

// How strong the spectrum is at a partial (dB, the peak within 1.5 % of f).
static float partialDb(const std::vector<float>& x,size_t from,size_t to,double rate,double f){
    const size_t n=to-from;double top=0;
    for(double g=f*.985;g<=f*1.015;g+=f*.0015){
        const double w=2*3.14159265358979*g/rate;double re=0,im=0;
        for(size_t i=0;i<n;++i){const double h=.5-.5*std::cos(2*3.14159265358979*double(i)/double(n-1));re+=h*x[from+i]*std::cos(w*double(i));im-=h*x[from+i]*std::sin(w*double(i));}
        top=std::max(top,re*re+im*im);
    }
    return 10.f*float(std::log10(std::max(top,1e-30)));
}

// The performer alone: what it decides for a block of MIDI.
struct Decisions {
    Performer p;Settings s;juce::MidiBuffer midi;juce::int64 clock=0;
    std::vector<Command> last;
    void send(std::initializer_list<juce::MidiMessage> messages,double afterMs=0){
        clock+=juce::int64(afterMs*48.);
        midi.clear();for(const auto& m:messages)midi.addEvent(m,0);
        p.perform(midi,256,clock,clock,48000,s);
        last.assign(p.begin(),p.end());
    }
    const Command* first(Command::Kind k) const {for(const auto& c:last)if(c.kind==k)return &c;return nullptr;}
};
static juce::MidiMessage on(int key,int velocity=100){return juce::MidiMessage::noteOn(1,key,juce::uint8(velocity));}
static juce::MidiMessage off(int key){return juce::MidiMessage::noteOff(1,key);}

int main(){
    try{
        // ── 1. Velocity mode: the zones choose the articulation.
        {Decisions d;
         const std::array<std::pair<int,Articulation>,7> cases{{{5,Dead},{20,MuteTight},{36,MuteMedium},{50,MuteOpen},{70,Open},{100,Open},{127,Pinch}}};
         for(auto [velocity,expected]:cases){d.send({on(42,velocity)},400);auto* c=d.first(Command::start);check(c&&c->articulation==expected,"A velocity zone chose the wrong articulation");d.send({off(42)},10);}
         d.send({on(42,70)},400);check(d.first(Command::start)->soft,"Velocity 70 is not the soft layer");d.send({off(42)},10);
         d.send({on(42,100)},400);check(!d.first(Command::start)->soft,"Velocity 100 is not the hard layer");d.send({off(42)},10);
         d.s.zones.top={20,40,60,80,100,120};
         d.send({on(42,30)},400);check(d.first(Command::start)->articulation==MuteTight,"Edited zones were not used");d.send({off(42)},10);
         std::cout<<"velocity zones: dead, three palm mutes, soft and hard open, pinch at 127; editable\n";}

        // ── 2. Keyswitches latch by default; momentary when asked.
        {Decisions d;
         d.send({on(keys::muteTight),off(keys::muteTight)});
         d.send({on(42,120)},400);check(d.first(Command::start)->articulation==MuteTight,"A latched keyswitch did not hold");d.send({off(42)},10);
         d.send({on(keys::velocityMode),off(keys::velocityMode)},10);
         d.send({on(42,120)},400);check(d.first(Command::start)->articulation==Open,"Velocity mode did not come back");d.send({off(42)},10);
         d.s.latching=false;
         d.send({on(keys::dead)},10);d.send({on(42,120)},400);check(d.first(Command::start)->articulation==Dead,"A held momentary keyswitch did not apply");
         d.send({off(42),off(keys::dead)},10);d.send({on(42,120)},400);check(d.first(Command::start)->articulation==Open,"A momentary keyswitch stayed on after release");d.send({off(42)},10);
         d.s.latching=true;d.s.keyBase=12;
         d.send({on(12+keys::pinch),off(12+keys::pinch)},10);d.send({on(42,90)},400);check(d.first(Command::start)->articulation==Pinch,"The keyswitch octave did not move");
         std::cout<<"keyswitches: latching, momentary, octave shift\n";}

        // ── 3. Alternate picking: down-up while the notes keep coming, down after a rest.
        {Decisions d;
         std::vector<bool> ups;
         for(int i=0;i<6;++i){d.send({on(30,100)},i?83:400);ups.push_back(d.first(Command::start)->up);d.send({off(30)},60);d.clock-=60*48;}
         check(!ups[0]&&ups[1]&&!ups[2]&&ups[3]&&!ups[4]&&ups[5],"Sixteenths at 180 BPM did not alternate down-up");
         d.send({on(30,100)},300);check(!d.first(Command::start)->up,"A rest did not reset the pick to a downstroke");d.send({off(30)},10);
         d.send({on(keys::forceUp)},50);d.send({on(30,100)},10);check(d.first(Command::start)->up,"FORCE UP did not force an upstroke");d.send({off(30),off(keys::forceUp)},10);
         d.send({on(keys::forceDown)},10);d.send({on(30,100)},10);bool a=d.first(Command::start)->up;d.send({off(30)},10);d.send({on(30,100)},10);
         check(!a&&!d.first(Command::start)->up,"FORCE DOWN did not hold every stroke down");d.send({off(30),off(keys::forceDown)},10);
         d.send({on(keys::forceUp)},50);d.send({on(40),on(47),on(52),on(56),on(59),on(64)},10);
         int caught=0;for(const auto& k:d.last)caught+=k.kind==Command::start;
         check(caught==4,"A forced upstroke on a chord did not catch only its top strings");
         d.send({off(40),off(47),off(52),off(56),off(59),off(64),off(keys::forceUp)},50);
         std::cout<<"alternate picking, the rest reset, force down / up; a forced upstroke catches a chord's top strings\n";}

        // ── 4. Strings and frets: chords lie under the hand.
        {Decisions d;d.s.tuning=14;d.s.playstyle=Playstyle::Rhythm;   // 6-string E standard
         d.send({on(40),on(47),on(52),on(56),on(59),on(64)},400);
         std::array<int,6> fret{};int n=0;for(const auto& c:d.last)if(c.kind==Command::start)fret[size_t(c.string)]=c.fret,++n;
         check(n==6&&fret[5]==0&&fret[4]==2&&fret[3]==2&&fret[2]==1&&fret[1]==0&&fret[0]==0,"An open E chord was not voiced 0-2-2-1-0-0");
         d.send({off(40),off(47),off(52),off(56),off(59),off(64)},10);
         d.s.tuning=0;d.s.playstyle=Playstyle::Chug;
         d.send({on(30),on(37),on(42)},400);
         std::vector<std::pair<int,int>> placed;for(const auto& c:d.last)if(c.kind==Command::start)placed.push_back({c.note,c.string});
         check(placed.size()==3,"A power chord lost a note");
         int lo=99,hi=0;std::set<int> strings;for(auto [note,string]:placed){strings.insert(string);const int f=note-tuning(0).open[size_t(string)];if(f>0){lo=std::min(lo,f);hi=std::max(hi,f);}}
         check(strings.size()==3&&(hi<lo||hi-lo<=4),"A power chord was not playable");
         check(placed[0].second==7,"Chug did not put the low F# on the open 8th string");
         d.send({off(30),off(37),off(42)},10);
         d.send({on(keys::forceString)},10);d.send({on(42)},400);
         check(d.first(Command::start)->string==7&&d.first(Command::start)->fret==12,"FORCE STRING 8 did not move the note to the 8th string");
         d.send({off(42),off(keys::forceString)},10);
         const int before=d.p.rejected;d.send({on(25)},400);check(d.p.rejected==before+1&&!d.first(Command::start),"A note below the 8-string was not rejected");
         d.s.tuning=14;d.send({on(35)},400);check(d.p.rejected==before+2,"A note below the 6-string was not rejected");
         std::cout<<"strings and frets: open E 0-2-2-1-0-0, power chords, force string, out-of-range notes refused\n";}

        // ── 4b. A click: its force key places the note exactly, before or just
        //        after it. CHORD builds the shape up from the root's string.
        {Decisions d;d.s.tuning=0;d.s.playstyle=Playstyle::Chug;   // 8-string F# standard
         const int string6=keys::forceString+maxStrings-1-5;          // string 6, E1 (40)
         d.send({on(string6),on(47)},400);auto* c=d.first(Command::start);
         check(c&&c->string==5&&c->fret==7,"A forced note did not play on its string and fret");
         d.send({off(47),off(string6)},10);
         d.send({on(47),on(string6)},400);c=d.first(Command::start);
         check(c&&c->string==5&&c->fret==7,"A force key just after its note did not place it");
         d.send({off(47),off(string6)},10);
         const auto starts=[&]{std::vector<std::array<int,3>> v;for(const auto& k:d.last)if(k.kind==Command::start)v.push_back({k.note,k.string,k.fret});return v;};
         d.s.chord=1;d.send({on(30)},400);auto shape=starts();
         check(shape.size()==2&&shape[0][0]==30&&shape[0][1]==7&&shape[1][0]==37&&shape[1][1]==6&&shape[1][2]==2,"POWER CHORD did not add the fifth on the string above");
         d.send({off(30)},10);int released=0;for(const auto& k:d.last)released+=k.kind==Command::release;
         check(released==2,"Letting go of the root did not release its power chord");
         d.s.chord=2;d.send({on(string6),on(47)},400);shape=starts();
         check(shape.size()==3&&shape[0][1]==5&&shape[0][2]==7&&shape[1][0]==54&&shape[1][1]==4&&shape[1][2]==9&&shape[2][0]==59&&shape[2][1]==3&&shape[2][2]==9,
               "POWER CHORD + OCTAVE did not build 7-9-9 up from the forced string");
         d.send({off(47),off(string6)},10);
         d.s.chord=3;d.send({on(string6),on(47)},400);shape=starts();
         check(shape.size()==2&&shape[1][0]==59&&shape[1][1]==3&&shape[1][2]==9,"OCTAVES did not put the octave two strings up");
         d.send({off(47),off(string6)},10);
         d.s.chord=1;d.send({on(42),on(49)},400);
         check(starts().size()==2,"CHORD added notes to a chord the player played");
         d.send({off(42),off(49)},10);
         const int before=d.p.rejected;const int string1=keys::forceString+maxStrings-1;
         d.send({on(string1),on(69)},400);shape=starts();
         check(shape.size()==1&&shape[0][1]==0&&d.p.rejected==before,"A power chord on the top string did not quietly play the root alone");
         d.send({off(69),off(string1)},10);
         std::cout<<"clicks: force keys place notes in either order; power chord, power chord + octave and octaves build up from the root\n";}

        // ── 4c. The note map: C0 is the lowest string open in every tuning, and
        //        the key octave moves it with the keyswitches.
        {Decisions d;d.s.fretMap=true;
         for(int t:{0,1,6,7,14,18}){
             d.s.tuning=t;d.send({},400);d.send({on(24)},10);auto* c=d.first(Command::start);
             check(c&&c->string==tuning(t).strings-1&&c->fret==0&&c->note==lowestNote(tuning(t)),"C0 was not the lowest string open");
             d.send({off(24)},10);check(d.first(Command::release)!=nullptr,"C0's note-off did not release it");
         }
         d.s.tuning=0;d.send({},400);d.send({on(keys::forceString+maxStrings-1-7),on(31)},10);auto* c=d.first(Command::start);
         check(c&&c->note==37&&c->string==7&&c->fret==7,"C0 + 7 was not the 7th fret of the lowest string");
         d.send({off(31),off(keys::forceString+maxStrings-1-7)},10);
         d.s.keyBase=12;d.send({},400);d.send({on(36)},10);c=d.first(Command::start);
         check(c&&c->note==30,"With the keyswitches at C-1, C1 was not the lowest string open");d.send({off(36)},10);
         d.s.keyBase=0;d.send({},400);d.send({on(24+12)},10);
         d.s.tuning=6;d.send({},10);check(d.first(Command::release)!=nullptr,"A new tuning under a held note did not let it go");
         d.send({off(24+12)},10);
         std::cout<<"note map: C0 is the lowest string open in six tunings; frets hold their keys; the key octave moves it; a retune lets held notes go\n";}

        // ── 4d. CHORD triads: barre shapes built up from the root's string, and
        //        the scale's own triad on each degree.
        {Decisions d;d.s.tuning=14;d.s.playstyle=Playstyle::Rhythm;   // 6-string E standard
         const int string6=keys::forceString+maxStrings-1-5;
         const auto frets=[&]{std::array<int,6> f{};f.fill(-1);for(const auto& k:d.last)if(k.kind==Command::start&&k.string<6)f[size_t(k.string)]=k.fret;return f;};
         d.s.chord=4;d.send({on(string6),on(40)},400);
         check(frets()==std::array<int,6>{0,0,1,2,2,0},"MAJOR on the open low E was not an open E chord");d.send({off(40),off(string6)},10);
         d.s.chord=5;d.send({on(string6),on(45)},400);
         check(frets()==std::array<int,6>{5,5,5,7,7,5},"MINOR at the 5th fret was not an Am barre");d.send({off(45),off(string6)},10);
         d.s.chord=4;d.s.tuning=0;d.send({},400);d.send({on(keys::forceString),on(32)},10);   // 8-string, string 8, fret 2
         std::vector<int> notes;for(const auto& k:d.last)if(k.kind==Command::start)notes.push_back(k.note);
         std::set<int> classes;for(int n:notes)classes.insert((n-32)%12);
         check(notes.size()==6&&classes==std::set<int>{0,4,7},"MAJOR on an 8-string's low string was not a six-string major chord");
         d.send({off(32),off(keys::forceString)},10);
         // Scale chords in C major: E is minor, F major, B diminished.
         d.s.tuning=14;d.send({},400);d.s.chord=6;d.s.scale=1;d.s.scaleRoot=0;
         for(auto [root,third,fifth]:std::array<std::array<int,3>,3>{{{40,3,7},{41,4,7},{47,3,6}}}){
             d.send({on(root)},400);std::set<int> got;for(const auto& k:d.last)if(k.kind==Command::start)got.insert((k.note-root)%12);
             check(got==std::set<int>{0,third,fifth},"A Scale chord did not take its third and fifth from the scale");
             d.send({off(root)},10);}
         d.s.scaleRoot=9;d.s.scale=11;d.send({on(45)},400);   // A minor pentatonic: A is minor
         std::set<int> got;for(const auto& k:d.last)if(k.kind==Command::start)got.insert((k.note-45)%12);
         check(got==std::set<int>{0,3,7},"A pentatonic Scale chord did not use its parent minor scale");d.send({off(45)},10);
         std::cout<<"chords: open E and an Am barre, a full major on an 8-string's low string, scale chords minor / major / diminished\n";}

        // ── 4e. Techniques at C7: BEND, HAMMER, SLIDE IN / OUT, MUTED STRUM.
        {Decisions d;d.s.tuning=0;
         const int c7=keys::techniques;
         d.send({on(59)},400);const int string=d.first(Command::start)->string;
         d.send({on(c7+keys::bendWhole)},50);auto* c=d.first(Command::bendString);
         check(c&&c->string==string&&c->value==2.f,"BEND 1 did not bend the last note's string up a whole step");
         d.send({off(c7+keys::bendWhole)},50);c=d.first(Command::bendString);check(c&&c->value==0.f,"Letting go of BEND did not let the string down");
         d.send({off(59)},10);
         d.send({on(c7+keys::bendHalf),on(62)},400);
         const Command* lastBend=nullptr;for(const auto& k:d.last)if(k.kind==Command::bendString)lastBend=&k;
         check(lastBend&&lastBend->value==1.f&&d.first(Command::start)&&lastBend->string==d.first(Command::start)->string,"A note played with BEND ½ held did not bend");
         d.send({off(c7+keys::bendHalf),off(62)},10);
         // HAMMER: the next note joins the last though they do not overlap.
         d.send({on(52)},400);d.send({off(52)},100);d.send({on(c7+keys::hammer),on(55)},20);
         c=d.first(Command::legato);check(c&&c->hammer&&!d.first(Command::start),"HAMMER did not join a note to the one just let go");
         d.send({off(55),off(c7+keys::hammer)},10);
         d.send({on(c7+keys::hammer),on(70)},600);check(d.first(Command::start)&&d.first(Command::start)->hammer,"HAMMER from nowhere was picked");
         d.send({off(70),off(c7+keys::hammer)},10);
         const int string3=keys::forceString+maxStrings-1-2;   // the G string: 62 is its 7th fret
         d.send({on(string3),on(62),on(c7+keys::slideIn)},400);c=d.first(Command::start);
         check(c&&c->fret==7&&c->slideIn==3.f,"SLIDE IN did not slide the note in from three frets below");
         d.send({on(c7+keys::slideOut)},200);c=nullptr;for(const auto& k:d.last)if(k.kind==Command::slideOut&&k.string==2)c=&k;
         check(c&&c->value==-7.f,"SLIDE OUT did not slide the ringing note down the neck");
         d.send({off(c7+keys::slideOut),off(c7+keys::slideIn),off(62),off(string3)},10);
         d.send({on(c7+keys::mutedDown)},400);int dead=0;for(const auto& k:d.last)dead+=k.kind==Command::start&&k.articulation==Dead;
         check(dead==6,"MUTED STRUM did not scratch six strings");
         d.send({on(40),on(47),on(52)},400);d.send({on(c7+keys::mutedUp)},100);
         std::vector<int> onStrings;for(const auto& k:d.last)if(k.kind==Command::start){check(k.articulation==Dead&&k.up,"A muted upstroke was not dead and up");onStrings.push_back(k.note);}
         check(onStrings.size()==3,"MUTED STRUM over a held chord did not mute its strings");
         std::cout<<"techniques: bends up and down, bend from the pick, hammer joining and from nowhere, slide in / out, muted strums\n";}

        // ── 4f. A keyswitch at the same sample as its note applies to it, in either order.
        {Decisions d;
         d.send({on(42,110),on(keys::muteTight),off(keys::muteTight)},400);
         check(d.first(Command::start)->articulation==MuteTight,"A keyswitch just after its note at the same sample was missed");
         d.send({off(42)},10);
         std::cout<<"same-sample keyswitches apply to their notes in either order\n";}

        // ── 4g. STRUM: held notes are a chord; the pattern plays it on the host's sixteenths.
        {Decisions d;d.s.tuning=14;d.s.pattern=4;d.s.bpm=120;   // down-up eighths
         // One bar at 120 BPM is 96000 samples: 375 blocks of 256.
         const auto bar=[&](std::initializer_list<juce::MidiMessage> first,std::vector<std::vector<Command>>& strokes){
             for(int block=0;block<375;++block){
                 d.s.ppq=double(block)*256./24000.;d.s.barPpq=0;
                 d.midi.clear();if(block==0)for(const auto& m:first)d.midi.addEvent(m,0);
                 d.p.perform(d.midi,256,d.clock,d.clock,48000,d.s);d.clock+=256;
                 std::vector<Command> starts;for(const auto& k:d.p)if(k.kind==Command::start)starts.push_back(k);
                 if(!starts.empty())strokes.push_back(starts);
             }};
         std::vector<std::vector<Command>> strokes;bar({on(40),on(47),on(52),on(55),on(59),on(64)},strokes);
         check(strokes.size()==8,"Down-up eighths did not strum eight times in a bar");
         for(size_t i=0;i<strokes.size();++i){
             check(strokes[i][0].up==(i%2==1),"The strokes did not alternate down and up");
             check(i%2==1?strokes[i].size()==4:strokes[i].size()==6,"An upstroke did not catch only the top strings");
         }
         // Let go, the strings ring on to the next sixteenth (a chord may come), then stop.
         int released=0,early=0;
         for(int block=0;block<30;++block){
             d.s.ppq=double(375+block)*256./24000.;
             d.midi.clear();if(block==0)for(int k:{40,47,52,55,59,64})d.midi.addEvent(off(k),0);
             d.p.perform(d.midi,256,d.clock,d.clock,48000,d.s);d.clock+=256;
             for(const auto& k:d.p)if(k.kind==Command::release){++released;early+=block==0;}
         }
         check(released==6&&early==0,"Letting go of the chord did not stop its strings on the next sixteenth");
         // Stopped: the first stroke comes once the chord window has gathered the chord.
         d.s.ppq=-1;d.s.pattern=10;   // gallop
         d.midi.clear();d.midi.addEvent(on(40),0);d.midi.addEvent(on(47),100);d.p.perform(d.midi,1024,d.clock,d.clock,48000,d.s);
         int first=-1,count=0;for(const auto& k:d.p)if(k.kind==Command::start){if(first<0)first=k.offset;++count;check(k.articulation==MuteMedium,"A gallop step was not palm muted");}
         check(first==int(std::lround(d.s.chordMs*48))&&count==2,"Stopped, the pattern did not start when the chord was gathered");
         d.clock+=1024;
         std::cout<<"strum patterns: eight alternating strokes a bar, upstrokes on the top strings, release stops them, stopped start after the chord window\n";}

        // ── 4g1b. A pattern of several bars plays the bar the host is in, and
        //         its random steps repeat exactly at the same song position.
        {const auto run=[&](int pattern,int bars,double startPpq){
             Decisions d;d.s.tuning=14;d.s.pattern=pattern;d.s.bpm=120;d.s.humanVelocity=0;
             std::vector<int> perBar(size_t(bars),0);std::vector<int> kinds;
             const int blocks=bars*375;
             for(int block=0;block<blocks;++block){
                 const double ppq=startPpq+double(block)*256./24000.;
                 d.s.ppq=ppq;d.s.barPpq=std::floor(ppq/4.)*4.;
                 d.midi.clear();if(block==0)for(int k:{40,47,52})d.midi.addEvent(on(k,110),0);
                 d.p.perform(d.midi,256,d.clock,juce::int64(ppq*24000.),48000,d.s);d.clock+=256;
                 bool stroke=false;for(const auto& k:d.p)if(k.kind==Command::start){stroke=true;kinds.push_back(int(k.articulation)*1000+k.note+int(k.velocity*100.f)*7);}
                 if(stroke)++perBar[size_t(block/375)];
             }
             return std::make_pair(perBar,kinds);};
         int chugAndHit=-1,chaos=-1;for(int i=0;i<int(strumPatterns.size());++i){if(juce::String(strumPatterns[size_t(i)].name)=="Chug and hit")chugAndHit=i;if(juce::String(strumPatterns[size_t(i)].name)=="Djent chaos")chaos=i;}
         const auto two=run(chugAndHit,2,0.).first;
         check(two[0]==7&&two[1]==6,"A two-bar pattern did not play its second bar in bar 2");
         check(run(chaos,2,0.).second==run(chaos,2,0.).second,"A pattern's random steps did not repeat at the same song position");
         check(run(chaos,2,0.).second!=run(chaos,2,8.).second,"A pattern's random steps were the same everywhere in the song");
         for(const auto& x:strumPatterns){const int n=int(std::strlen(x.steps));check(n%16==0&&n<=64,"A strum pattern is not whole bars, one to four");}
         std::cout<<"strum patterns of two and four bars play bar by bar; random steps repeat at the same song position\n";}

        // ── 4g2. A chord from the keys is strummed: STRUM is the time across
        //        six strings, so an open E takes about that long and a power
        //        chord its share; the root takes the pick hardest.
        {Decisions d;d.s.humanVelocity=0;
         const auto spread=[&](std::initializer_list<int> notes){
             std::vector<juce::MidiMessage> m;for(int n:notes)m.push_back(on(n,100));
             d.clock+=48*400;d.midi.clear();for(const auto& x:m)d.midi.addEvent(x,0);
             d.p.perform(d.midi,256,d.clock,d.clock,48000,d.s);d.last.assign(d.p.begin(),d.p.end());
             int lo=1<<30,hi=0;for(const auto& c:d.last)if(c.kind==Command::start){lo=std::min(lo,c.delay);hi=std::max(hi,c.delay);}
             d.midi.clear();for(int n:notes)d.midi.addEvent(off(n),0);d.clock+=48*400;d.p.perform(d.midi,256,d.clock,d.clock,48000,d.s);
             return float(hi-lo)/48.f;};
         const float open=spread({40,47,52,56,59,64}),power=spread({40,47,52});
         check(open>12&&open<26,"An open chord from the keys is not strummed across about 20 ms");
         check(power>3&&power<10,"A power chord's strum is not tight");
         d.clock+=48*400;d.midi.clear();for(int n:{40,47,52})d.midi.addEvent(on(n,100),0);
         d.p.perform(d.midi,256,d.clock,d.clock,48000,d.s);
         float root=0,others=0;for(auto it=d.p.begin();it!=d.p.end();++it)if(it->kind==Command::start){if(it->note==40)root=it->velocity;else others=std::max(others,it->velocity);}
         check(root>others*1.08f,"A power chord's root is not picked harder than its fifth and octave");
         std::cout<<"strummed chords: open E across "<<open<<" ms, a power chord "<<power<<" ms, its root picked hardest\n";}

        // ── 4h. The pattern library: every phrase plays in every tuning and map, and writes as MIDI.
        {const auto library=phrases::library();
         check(library.size()>=32,"The pattern library is short");
         std::set<juce::String> categories;
         for(const auto& phrase:library){
             categories.insert(phrase.category);
             check(!phrase.notes.empty()&&phrase.bpm>40&&phrase.beats>=4,"A phrase is empty or has no length");
             for(int t=0;t<int(tunings.size());++t)for(bool map:{true,false}){
                 Settings s;s.tuning=t;s.fretMap=map;
                 for(const auto& n:phrase.notes){
                     const int key=phrases::keyOf(n,s);
                     check(key>=0,"A phrase note has no key in some tuning");
                     check(n.beat>=0&&n.beat<phrase.beats,"A phrase note lies outside its phrase");
                     if(n.kind==phrases::Note::offset||n.kind==phrases::Note::pitch){
                         const int pitch=pitchOfKey(key,s);
                         check(pitch>=lowestNote(tuning(t))&&pitch<=highestNote(tuning(t)),"A phrase note is out of a tuning's range");
                     }
                 }
             }
         }
         check(categories.size()==4,"The library does not have its four categories");
         for(const auto& c:categories){int k=0;for(const auto& phrase:library)k+=phrase.category==c;check(k==8,"A category does not have its eight phrases");}
         const auto file=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("jedipalm-phrase-check.mid");
         Settings s;s.fretMap=true;
         check(phrases::write(library[0],s,file),"A phrase did not write as MIDI");
         juce::FileInputStream in(file);juce::MidiFile midi;check(in.openedOk()&&midi.readFrom(in),"A written phrase did not read back");
         int ons=0;for(auto* e:*midi.getTrack(0))ons+=e->message.isNoteOn();
         int expected=0;for(const auto& n:library[0].notes)expected+=phrases::keyOf(n,s)>=0;
         check(ons==expected,"A written phrase lost notes");
         file.deleteFile();
         std::cout<<"pattern library: "<<library.size()<<" phrases in 4 categories, in range in every tuning and both maps, written and read back as MIDI\n";}

        // ── 5. Overlap: legato, a trill back, slide, re-pick.
        {Decisions d;
         d.send({on(40)},400);const int string=d.first(Command::start)->string;
         d.send({on(42)},150);auto* c=d.first(Command::legato);check(c&&c->string==string&&c->up,"An overlapping note was not a hammer-on on the same string");
         d.send({off(42)},100);c=d.first(Command::legato);check(c&&c->note==40&&!c->up,"Letting go of the hammered note did not pull off to the held one");
         d.send({off(40)},100);check(d.first(Command::release)!=nullptr,"The held note did not release");
         d.send({on(keys::slide),off(keys::slide)},10);d.send({on(40)},400);d.send({on(43)},150);
         check(d.first(Command::slide)!=nullptr,"Slide mode did not slide");d.send({off(40),off(43)},50);
         d.send({on(keys::repick),off(keys::repick)},10);d.send({on(40)},400);d.send({on(42)},150);
         check(d.first(Command::start)!=nullptr&&!d.first(Command::legato),"Re-pick mode did not pick the overlapping note");d.send({off(40),off(42)},50);
         d.send({on(keys::legato),off(keys::legato)},10);d.send({on(40)},400);d.send({on(48)},150);
         check(d.first(Command::start)!=nullptr,"An overlap wider than five semitones was not picked");
         // FRETLESS: a line glides note to note on one string, unpicked, held or
         // let go a moment before; after a long rest it is picked again.
         d.send({off(40),off(48)},50);
         d.send({on(keys::fretless),off(keys::fretless)},10);d.send({on(45)},800);const int glide=d.first(Command::start)->string;
         check(d.first(Command::start)->fretless,"A FRETLESS note was not fretless");
         d.send({off(45)},100);d.send({on(49)},150);c=d.first(Command::slide);
         check(c&&c->fretless&&c->string==glide&&!d.first(Command::start),"FRETLESS did not glide to a note after a short rest");
         d.send({on(52)},100);c=d.first(Command::slide);check(c&&c->fretless&&c->string==glide,"FRETLESS did not glide to an overlapping note");
         d.send({off(49),off(52)},50);d.send({on(47)},1200);check(d.first(Command::start)!=nullptr,"FRETLESS glided after a long rest");
         d.send({off(47)},50);d.send({on(keys::legato),off(keys::legato)},10);
         std::cout<<"overlap: hammer-on, pull-off back to the held note, slide, re-pick, wide intervals picked; FRETLESS glides a line\n";}

        // ── 5b. A chord glides as a hand slides its shape: CHORD's power chord
        //        on FRETLESS and on Slide, every string and none picked, and
        //        the old key let go ends nothing; two keys at once move as a
        //        pair. A soft (palm-muted) note is picked, never slid into.
        {Decisions d;d.s.chord=1;
         const auto count=[&](Command::Kind k){int n=0;for(const auto& c:d.last)n+=c.kind==k;return n;};
         d.send({on(keys::fretless),off(keys::fretless)},10);
         d.send({on(40)},400);const int strings=count(Command::start);check(strings>=2,"A power chord did not pick its strings");
         d.send({off(40)},100);d.send({on(43)},150);
         bool fretless=true;for(const auto& c:d.last)fretless=fretless&&(c.kind!=Command::slide||c.fretless);
         check(count(Command::slide)==strings&&count(Command::start)==0&&fretless,"A FRETLESS power chord did not glide on every string");
         d.send({off(43)},100);check(count(Command::release)==strings,"A glided power chord did not let go of every string");
         d.send({on(keys::slide),off(keys::slide)},10);
         d.send({on(45)},800);check(count(Command::start)==strings,"A power chord after a rest was not picked");
         d.send({on(47)},150);check(count(Command::slide)==strings&&count(Command::start)==0,"A Slide power chord did not slide on every string");
         d.send({off(45)},50);check(count(Command::release)==0,"Letting go of the old chord's key ended the new one");
         d.send({off(47)},50);check(count(Command::release)==strings,"A slid power chord did not let go of every string");
         d.s.chord=0;
         d.send({on(40),on(47)},400);check(count(Command::start)==2,"Two keys did not pick two strings");
         d.send({on(42),on(49)},150);check(count(Command::slide)==2&&count(Command::start)==0,"Two held keys did not slide as a pair");
         d.send({off(40),off(47),off(42),off(49)},50);
         d.send({on(40)},400);d.send({on(43,40)},150);
         check(count(Command::start)==1&&count(Command::slide)==0,"A soft note slid instead of being picked as a palm mute");
         d.send({off(40),off(43)},50);d.send({on(keys::legato),off(keys::legato)},10);
         std::cout<<"chords glide: a "<<strings<<"-string power chord on FRETLESS and Slide, two keys as a pair; soft notes picked\n";}

        // ── 6. The sustain pedal holds note-offs; ring-out delays them.
        {Decisions d;
         d.send({juce::MidiMessage::controllerEvent(1,64,127),on(40)},400);d.send({off(40)},100);
         check(!d.first(Command::release),"A note released with the pedal down");
         d.send({juce::MidiMessage::controllerEvent(1,64,0)},100);check(d.first(Command::release)!=nullptr,"Lifting the pedal did not release the note");
         d.s.ringOutMs=100;d.send({on(40)},400);d.send({off(40)},100);
         check(d.first(Command::release)&&d.first(Command::release)->delay==4800,"Ring-out did not delay the release by 100 ms");
         // The same key again while its first strike rings on under the pedal:
         // lifting it must let go of every string either strike started.
         {Decisions twice;std::set<int> started,released;
          const auto send=[&](std::initializer_list<juce::MidiMessage> m,double ms){twice.send(m,ms);for(const auto& c:twice.last){if(c.kind==Command::start)started.insert(c.string);if(c.kind==Command::release)released.insert(c.string);}};
          send({juce::MidiMessage::controllerEvent(1,64,127),on(45)},400);send({off(45)},100);send({on(45)},400);send({off(45)},100);
          send({juce::MidiMessage::controllerEvent(1,64,0)},100);
          check(!started.empty()&&std::includes(released.begin(),released.end(),started.begin(),started.end()),"A key struck twice under the pedal left a string ringing that nothing releases");}
         // A panic sends no note-offs: the control keys it caught held let go too.
         for(int panic:{120,123}){Decisions held;held.send({on(keys::techniques+keys::hammer),on(keys::forceUp)},10);
          check(held.p.techniqueHeld(keys::hammer),"HAMMER was not held");
          held.send({juce::MidiMessage::controllerEvent(1,panic,0)},10);
          check(!held.p.techniqueHeld(keys::hammer)&&held.p.forcedString()<0,"A MIDI panic left a technique key held");}
         std::cout<<"sustain pedal and ring-out\n";}

        Settings plain;plain.humanVelocity=0;
        // ── 7. Pitch: in tune at every rate, and the bend lands where it should.
        {for(double rate:{44100.,48000.,96000.,192000.}){
             riffs::Riff r;riffs::note(r,.05,1.2,45,100);
             auto a=render(r,1.0,plain,rate,512);
             const double f=fundamentalOf(a.left,size_t(.3*rate),size_t(.8*rate),rate,110.);
             if(std::abs(cents(f,110.))>=3)std::cout<<"open A at "<<rate<<": "<<cents(f,110.)<<" cents\n";
             check(std::abs(cents(f,110.))<3,"An open A is out of tune");
         }
         riffs::Riff r;riffs::note(r,.05,1.5,45,100);riffs::bend(r,.06,16383);
         auto a=render(r,1.2,plain);
         const double bent=fundamentalOf(a.left,size_t(.5*48000),size_t(1.0*48000),48000,110.*std::pow(2.,2./12.));
         if(std::abs(cents(bent,110.*std::pow(2.,2./12.)))>=4)std::cout<<"bent to "<<bent<<" Hz\n";
         check(std::abs(cents(bent,110.*std::pow(2.,2./12.)))<4,"A full bend up is not two semitones");
         riffs::Riff q;riffs::note(q,.05,1.5,57,100);riffs::note(q,.1,1.,keys::techniques+keys::bendWhole,100);
         auto k=render(q,1.,plain);
         const double keyBent=fundamentalOf(k.left,size_t(.6*48000),size_t(.95*48000),48000,220.*std::pow(2.,2./12.));
         check(std::abs(cents(keyBent,220.*std::pow(2.,2./12.)))<6,"BEND 1 did not reach a whole step");
         std::cout<<"in tune within 3 cents at 44.1, 48, 96 and 192 kHz; a full bend is two semitones, BEND 1 a whole step\n";}

        // ── 7b. A ringing note holds its pitch: the two polarizations and the
        //        finger's drift stay under a cent and a half, so octaves and a
        //        chord's notes do not beat out of tune.
        {float worst=0;
         for(int note:{45,53,41}){
             riffs::Riff r;riffs::note(r,.05,2.6,note,92);auto a=render(r,2.5,plain);
             const double f0=440.*std::pow(2.,double(note-69)/12.);double lo=1e9,hi=-1e9;
             for(double t=.4;t+.25<=2.3;t+=.25){const double c=cents(fundamentalOf(a.left,size_t(t*48000),size_t((t+.25)*48000),48000,f0),f0);lo=std::min(lo,c);hi=std::max(hi,c);}
             worst=std::max(worst,float(hi-lo));
         }
         if(worst>=1.5f)std::cout<<"a held note wanders "<<worst<<" cents\n";
         check(worst<1.5f,"A held note's pitch wanders");
         // A pinch rings one harmonic, two octaves up, well over its neighbours.
         riffs::Riff r;riffs::keyswitch(r,0,keys::pinch);riffs::note(r,.05,1.,40,112);auto a=render(r,1.,plain);
         const double f0=440.*std::pow(2.,(40.-69.)/12.);const size_t from=size_t(.15*48000),to=size_t(.6*48000);
         const float squeal=partialDb(a.left,from,to,48000,4*f0);
         const float neighbour=std::max({partialDb(a.left,from,to,48000,f0),partialDb(a.left,from,to,48000,3*f0),partialDb(a.left,from,to,48000,5*f0)});
         check(squeal-neighbour>8,"A pinch harmonic does not ring its one harmonic");
         // FRETLESS: a line's fourth note is about as loud as its first.
         riffs::Riff f;riffs::keyswitch(f,0,keys::open);riffs::keyswitch(f,.01,keys::fretless);
         riffs::note(f,.05,1.,64,100);riffs::note(f,1.,1.,67,100);riffs::note(f,2.,1.,69,100);riffs::note(f,3.,1.,71,100);
         auto line=render(f,4.,plain);
         const float first=db(rmsOf(line.left,size_t(.3*48000),size_t(.6*48000))),fourth=db(rmsOf(line.left,size_t(3.4*48000),size_t(3.7*48000)));
         check(fourth>first-9,"A FRETLESS line dies away");
         std::cout<<"a held note within "<<worst<<" cents; a pinch's harmonic "<<squeal-neighbour<<" dB over its neighbours; a FRETLESS line's fourth note "<<fourth-first<<" dB from its first\n";}

        // ── 8. Onset: the pick is heard at once, every articulation and velocity.
        {const float threshold=std::pow(10.f,-50.f/20.f);int worst=0;
         for(int art:{keys::open,keys::muteTight,keys::muteMedium,keys::muteOpen,keys::dead,keys::pinch,keys::natural})
          for(int velocity:{20,64,100,127}){
             riffs::Riff r;riffs::keyswitch(r,0,art);riffs::note(r,.1,.3,40,velocity);
             auto a=render(r,.2,plain);
             const size_t at=size_t(.1*48000);size_t first=at;while(first<a.left.size()&&std::abs(a.left[first])<threshold)++first;
             worst=std::max(worst,int(first-at));
         }
         check(worst<=48,"A note took longer than 1 ms to sound");
         std::cout<<"onset: "<<worst/48.f<<" ms at worst (every articulation, velocity 20 to 127)\n";}

        // ── 9. Level: the DI a real guitar gives the chain. The captures' own DI
        //       (Samples/CH1_DI.wav) has isolated picks peaking around -10 to
        //       -15 dBFS, the hardest near -5, with about 11 dB of crest.
        {const auto level=[&](int key,int velocity,float& rms){riffs::Riff r;riffs::note(r,.05,1.,key,velocity);auto a=render(r,1.1,plain);
             rms=db(rmsOf(a.left,size_t(.15*48000),size_t(.25*48000)));return db(peakOf(a.left,0,a.left.size()));};
         float rms=0,ignored=0;
         const float peak=level(40,100,rms),hard=level(40,127,ignored),quiet=level(40,20,ignored);
         float highest=-99,lowest=0;for(int key:{30,35,45,52,59,64,76}){const float p=level(key,100,ignored);highest=std::max(highest,p);lowest=std::min(lowest,p);}
         std::cout<<"level: velocity 100 open E peaks "<<peak<<" dBFS ("<<peak-rms<<" dB over its RMS), 127 "<<hard<<", 20 "<<quiet
                  <<"; across the neck "<<lowest<<" to "<<highest<<" dBFS\n";
         check(peak>-14&&peak<-7,"A velocity-100 open pick is not at a DI's level");
         check(hard>-9&&hard<-2,"A velocity-127 pick is not at a hard pick's level");
         check(peak-rms>7&&peak-rms<16,"The pick's crest is unlike a DI's");
         check(peak-quiet>8,"Velocity barely changes the level");
         check(highest-lowest<6,"Some strings are much louder than others");}

        // ── 10. Palm mutes die away fast; open notes ring.
        {const auto tail=[&](int art){riffs::Riff r;riffs::keyswitch(r,0,art);riffs::note(r,.05,2.,30,100);auto a=render(r,.6,plain);return db(rmsOf(a.left,size_t(.35*48000),size_t(.55*48000)));};
         const float open=tail(keys::open),tight=tail(keys::muteTight),dead=tail(keys::dead);
         check(open-tight>30&&tight>dead,"A tight palm mute does not die away against an open string");
         std::cout<<"300 ms after the pick: open "<<open<<" dB, tight palm mute "<<tight<<" dB, dead "<<dead<<" dB\n";}

        // ── 11. CC120 silences at once; CC123 lets the notes go.
        {riffs::Riff r;riffs::note(r,.05,2.,40,110);riffs::note(r,.05,2.,47,110);riffs::controller(r,.5,120,0);
         auto a=render(r,.6,plain);check(peakOf(a.left,size_t(.5*48000)+64,a.left.size())<1e-4f,"All sound off did not silence");
         riffs::Riff q;riffs::note(q,.05,2.,40,110);riffs::controller(q,.5,123,0);
         auto b=render(q,1.,plain);check(rmsOf(b.left,size_t(.8*48000),size_t(1.*48000))<rmsOf(b.left,size_t(.3*48000),size_t(.5*48000))*.01f,"All notes off did not release");
         std::cout<<"CC120 silences, CC123 releases\n";}

        // ── 12. Bounces repeat: the same MIDI renders the same samples at any buffer size.
        {Settings s;s.humanVelocity=.4f;s.humanTimingMs=8;s.doubleTrack=1;
         const auto riff=riffs::chugs(180,3);
         const auto a=render(riff,3,s,48000,256,nullptr,0),b=render(riff,3,s,48000,256,nullptr,0),c=render(riff,3,s,48000,61,nullptr,0),d=render(riff,3,s,48000,1024,nullptr,0);
         check(a.left==b.left&&a.right==b.right,"Two renders of the same MIDI differ");
         check(a.left==c.left&&a.left==d.left&&a.right==c.right&&a.right==d.right,"The buffer size changed the sound");
         std::cout<<"two bounces are identical, at 61, 256 and 1024-sample buffers, humanized and double tracked\n";}

        // ── 13. Double tracking: two performances, one each side; off, one in the middle.
        {const auto riff=riffs::chugs(180,1);Settings s=plain;
         auto mono=render(riff,1,s);check(mono.left==mono.right,"A single take is not centred");
         s.doubleTrack=1;auto wide=render(riff,1,s);
         double diff=0,energy=0;for(size_t i=0;i<wide.left.size();++i){diff+=std::abs(wide.left[i]-wide.right[i]);energy+=std::abs(wide.left[i]);}
         check(diff>energy*.3,"Double tracking did not make two takes");
         std::cout<<"double tracking: two takes, left and right\n";
         // Each take sits at its own pan: both in the middle is centred, both
         // hard left leaves the right silent.
         s.panLeft=s.panRight=0;auto centred=render(riff,1,s);
         float apart=0;for(size_t i=0;i<centred.left.size();++i)apart=std::max(apart,std::abs(centred.left[i]-centred.right[i]));
         check(apart<1e-4f*peakOf(centred.left,0,centred.left.size()),"Both takes in the middle are not centred");
         s.panLeft=s.panRight=-1;auto left=render(riff,1,s);
         check(peakOf(left.right,0,left.right.size())==0&&peakOf(left.left,0,left.left.size())>.01f,"Both takes hard left still reach the right");
         std::cout<<"pans: both centred is mono, both hard left leaves the right silent\n";}

        // ── 13b. The pickup switch moves the tone and not the level; the tone
        //         knob takes the top; pick noise is the pick's click; scoops
        //         start some single notes from below.
        {// brightness: the top, by the second difference; body: the mids, by the first.
         const auto brightness=[&](int pickup,float tone,float& level,float& body){Settings s=plain;s.pickup=pickup;s.tone=tone;riffs::Riff r;riffs::note(r,.05,1.,52,100);auto a=render(r,1.,s);
             const size_t from=size_t(.1*48000),to=size_t(.9*48000);double e=0,d=0,d1=0;
             for(size_t i=from+2;i<to;++i){e+=double(a.left[i])*a.left[i];const double x=a.left[i]-2*a.left[i-1]+a.left[i-2],y=a.left[i]-a.left[i-1];d+=x*x;d1+=y*y;}
             level=db(rmsOf(a.left,from,to));body=float(std::sqrt(d1/e));return float(std::sqrt(d/e));};
         float bridgeLevel=0,bothLevel=0,neckLevel=0,toneLevel=0,bridgeBody=0,bothBody=0,neckBody=0,ignored=0;
         const float bridge=brightness(0,1,bridgeLevel,bridgeBody),both=brightness(1,1,bothLevel,bothBody),neck=brightness(2,1,neckLevel,neckBody),rolled=brightness(0,0,toneLevel,ignored);
         check(neck<bridge*.85f&&neckBody<bridgeBody*.9f,"The neck pickup is not darker than the bridge");
         check(std::abs(bothBody-bridgeBody)>bridgeBody*.04f&&std::abs(both-neck)>neck*.04f,"BOTH sounds like one of the pickups alone");
         check(std::abs(neckLevel-bridgeLevel)<1.5f&&std::abs(bothLevel-bridgeLevel)<2.f,"The pickup switch changes the level");
         check(rolled<bridge*.65f,"The tone knob at 0 does not take the top");
         const auto click=[&](float amount){Settings s=plain;s.pickNoise=amount;riffs::Riff r;riffs::note(r,.05,1.,45,110);auto a=render(r,.2,s);
             double d=0;for(size_t i=size_t(.05*48000)+1;i<size_t(.054*48000);++i){const double x=a.left[i]-a.left[i-1];d+=x*x;}return d;};
         const double quiet=click(0),loud=click(1);
         check(loud>quiet*1.3,"Pick noise does not change the pick");
         const auto scooped=[&](float amount){Decisions d;d.s.scoop=amount;int n=0;
             for(int i=0;i<40;++i){const int key=45+i%12;d.send({on(key,96)},120);
                 for(const auto& c:d.last)if(c.kind==Command::start&&(c.scoop>0||c.slideIn>0))++n;
                 d.send({off(key)},120);}
             return n;};
         const int none=scooped(0),most=scooped(1);
         check(none==0,"Scoops play with NOTE SCOOPS at zero");
         check(most>=16&&most<=36,"NOTE SCOOPS at full does not scoop about two notes in three");
         std::cout<<"pickups: the neck "<<100.f*(1.f-neck/bridge)<<"% darker than the bridge ("<<neckLevel-bridgeLevel<<" dB), both "<<100.f*(1.f-bothBody/bridgeBody)<<"% less mids ("<<bothLevel-bridgeLevel
                  <<" dB); tone at 0 "<<100.f*(1.f-rolled/bridge)<<"% darker; pick noise "
                  <<10.*std::log10(loud/std::max(quiet,1e-30))<<" dB more click at full; scoops "<<most<<" of 40 notes at full, none at zero\n";}

        // ── 14. CPU: 16th chugs at 180 BPM with power chords, double tracked.
        {Settings s;s.doubleTrack=1;double compute=0;render(riffs::chugs(180,10),10,s,48000,128,&compute);
         const double load=compute/10.*100;
         std::cout<<"16th chugs at 180 BPM, double tracked: "<<load<<"% of one core at 48 kHz\n";
         check(load<6,"The guitar source is too heavy");}

        std::cout<<"all checks passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}
}
