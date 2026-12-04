#pragma once
#include "Performer.h"
#include <atomic>
#include <vector>

namespace guitar {
// The GUITAR source: MIDI in, a DI guitar out, at the level a real guitar
// reaches the chain. Until the recorded library arrives the strings are
// physically modelled (a plucked string per voice, with pick position,
// pickup and palm-mute damping), behind the same performer the samples will
// use. Everything is allocated in prepare(); process() never allocates,
// locks or reads a clock, so a bounce repeats bit for bit.
class Engine {
public:
    static constexpr int maxTakes=2,slotsPerString=2;
    static constexpr int maxVoices=maxTakes*maxStrings*slotsPerString;
    static constexpr int grainsPerTake=8;
    static constexpr int lineSize=1<<14;   // the longest string: 11.7 Hz at 192 kHz
    static constexpr int chunk=16;         // modulation updates on this grid of the clock

    void prepare(double rate,int maximumBlock);
    void reset() noexcept;
    // Audio thread: a preset's or session's articulation and overlap.
    void latch(int articulation,int overlapKey) noexcept {perform.latch(articulation,overlapKey);articulationKey=perform.articulationKey();overlapMode=int(perform.overlapMode());}
    // Writes `samples` of DI to left and right (the same signal, unless double tracked).
    // `seedClock` is the host's song position while it plays, or -1.
    void process(float* left,float* right,int samples,const juce::MidiBuffer&,const Settings&,std::int64_t seedClock) noexcept;
    bool stereo(const Settings& s) const noexcept {return s.doubleTrack!=0;}
    const Performer& performer() const noexcept {return perform;}

    // What the screen shows, per string: the note sounding (-1 none), its fret,
    // its articulation and how loud it is.
    struct StringView { std::atomic<int> note{-1},fret{0},articulation{0};std::atomic<float> level{0}; };
    std::array<StringView,maxStrings> view;
    std::atomic<int> articulationKey{0},overlapMode{0},lastVelocity{0},rejected{0},forcedString{-1};
    std::atomic<int> techniques{0};                       // the held technique keys, a bit each
    std::atomic<int> picks{0};                            // counts the notes started, picked or legato
    std::array<std::atomic<std::uint32_t>,4> keysDown{};  // every MIDI key held, from the host and the screen
    std::atomic<float> hand{3},peak{0};
    std::atomic<bool> sustain{false};

private:
    struct Voice {
        bool active=false,releasing=false,cutting=false,waiting=false;
        int string=0,take=0,note=0,fret=0,releaseDelay=-1,fretStep=0;
        std::int64_t startAt=-1,queuedAt=0;   // a waiting note starts at startAt; queuedAt is when it was asked for
        float* line=nullptr;float* twinLine=nullptr;int write=0;
        // Two polarizations: the string swings across the pickup and along
        // it, a hair apart in pitch, the second decaying slower. Together they
        // beat gently and fall away in two slopes, as a real string does.
        double period=100,twinPeriod=100;float periodStep=0,twinPeriodStep=0;
        float cents=0,twinCents=0,twinLevel=0,twinDecay=1;
        float slideFrom=0,slidePos=1,slideStep=0,detune=0;
        float fallDepth=0,fallPos=1,fallStep=0;            // SLIDE OUT: semitones it falls, how far along
        float sag=0,sagTarget=0;                           // a fretted note let go sags a few cents as the finger lifts
        float glide=0,glideFall=1;                         // semitones sharp: a hard pick stretches the string, and it settles
        float drift=0,driftPhase=0,driftRate=0,driftDepth=0;   // a fretting finger is never quite still
        float stiff=0;std::array<float,8> ap{},twinAp{};   // stiffness: four allpasses, so the overtones run sharp
        float decay=2,decayTarget=2,tail=0,hold=0;int tailAt=0,age=0;   // decay: T60 s; a palm mute's grip, then the ring it leaves
        float bright=.1f,brightTarget=.1f,last=0,twinLast=0,loop=.999f,twinLoop=.999f,lag=.1f,twinLag=.1f;   // bright: the loss filter's pole; loop: the loss per trip; lag: the delay of the filters
        float build=0,buildFall=1,bloom=0,bloomFall=1,attack=1,attackStep=0;   // a picked note builds over its first milliseconds, and a hard one blooms
        float pickupDelay=10,pickupMix=.6f,neckDelay=30,neckMix=.55f,level=1,fade=1,fadeStep=0,envelope=0;   // the bridge pickup's comb, and the neck one's
        float mute=0,velocity=0;bool soft=false,up=false,fretless=false,hammer=false;Articulation articulation=Open;
        float onsetLevel=0,swell=1;int swellLeft=0;   // FRETLESS: how loud the line began; a glide's swell back toward it, per trip
        std::uint32_t random=1;
        Command pending;   // the start it waits to make (humanized timing, take 2's spread)
    };
    struct Grain {
        bool active=false;int length=0,at=0;float amp=0,low=0,band=0,freq=.1f,freqEnd=.1f,q=.5f;std::uint32_t random=1;int shape=0;
        float phase=0,rate=0,rateMul=1;   // a pick scrape: the winding's clicks, per sample, slowing as the hand does
    };
    struct Biquad {
        float b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        float run(float x) noexcept {const float y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
    };
    double rate=48000;std::int64_t clock=0,applying=0;
    std::vector<float> lines;
    std::array<Voice,maxVoices> voices{};
    std::array<std::array<Grain,grainsPerTake>,maxTakes> grains{};
    std::array<Biquad,maxTakes> pickup{};std::array<float,maxTakes> dcIn{},dcOut{},cableState{},toneState{};float cable=.3f;
    // The pickup switch: the neck pickup's share of what is heard (0 the bridge alone, 1 the neck alone),
    // and the guitar's tone knob, a capacitor taking the top.
    float neckShare=0,toneCoef=1;int tunedPickup=-1;float tunedShare=-1,tunedTone=-1;
    void tunePickup() noexcept;
    float bend=0,bendTarget=0,vibrato=0,vibratoTarget=0,vibratoNow=0,vibratoPhase=0,vibratoWander=0,muteDepth=-1;
    // The BEND keys, per string: from, to, how far along, and the bend now.
    std::array<float,maxStrings> bendFrom{},bendTo{},bendPos{},bendStep{},stringBend{};
    std::array<bool,128> rawDown{};
    Performer perform;
    Settings settings;

    Voice* current(int take,int string) noexcept;
    Voice* sounding(int take,int string,const Voice* except=nullptr) noexcept;
    Voice* queued(int take,int string) noexcept;
    Voice* fresh(int take,int string) noexcept;
    void apply(const Command&) noexcept;
    void start(Voice&,const Command&) noexcept;
    void excite(Voice&,float amount,int harmonic,bool add,bool pick) noexcept;
    float slideOf(const Voice&) const noexcept;
    void fretTick(Voice&) noexcept;
    void legato(Voice&,const Command&,bool slide) noexcept;
    void release(Voice&,bool fast) noexcept;
    void grain(int take,int shape,float amp,float ms,std::uint32_t seed) noexcept;
    void updateChunk(std::int64_t now) noexcept;
    void render(int from,int to,float* left,float* right) noexcept;
    float periodFor(const Voice&,float cents) const noexcept;
    float poleAt(float pole) const noexcept;
    float loopFor(Voice&) const noexcept;
    void lossFor(Voice&,float mute) const noexcept;
};
}
