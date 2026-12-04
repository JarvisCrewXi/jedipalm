#pragma once
#include "Patterns.h"
#include "Scales.h"
#include "Tunings.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cstdint>
#include <limits>

namespace guitar {
// How a note is played. The mute amount each stands for is in Engine.cpp.
enum Articulation : std::uint8_t { Open, MuteOpen, MuteMedium, MuteTight, Dead, Pinch, Natural, articulationCount };
// What a new note does to the note it overlaps on the same string. FRETLESS
// glides every note of a line from the last, unpicked, while the string rings.
enum class Overlap : std::uint8_t { Legato, Slide, Repick, Fretless };
// How the allocator chooses strings and frets.
enum class Playstyle : std::uint8_t { Chug, Rhythm, Lead, Position1, Position2, Position3, Position4 };

// The note map, C3 = 60, counted from the keyswitch octave (C-2 by default).
namespace keys {
inline constexpr int velocityMode=0,open=1,muteTight=2,muteMedium=3,muteOpen=4,dead=5,pinch=6,natural=7,
                     legato=8,slide=9,repick=10,fretless=11;
inline constexpr int forceDown=12,forceUp=13,choke=14,scrape=15;
inline constexpr int forceString=16;     // 16 = string 8 ... 23 = string 1
inline constexpr int zone=24;            // keys below this many semitones above the octave are controls
inline constexpr int articulationKeys=12;
// Techniques sit at C7 and up whatever the keyswitch octave, above any note a
// tuning can play. Held: BEND (half and whole step, the last note), VIBRATO,
// HAMMER (the next note joins the last one, overlapping or not), SLIDE IN (the
// next notes slide in from below). Pressed: SLIDE OUT (what rings falls away
// down the neck), MUTED STRUM down and up.
inline constexpr int techniques=108;
inline constexpr int bendHalf=0,bendWhole=1,vibrato=2,hammer=3,slideIn=4,slideOut=5,mutedDown=6,mutedUp=7,techniqueCount=8;
}

// Velocity mode: the top velocity of each zone. Above the last is a pinch harmonic.
struct Zones {
    std::array<int,6> top{12,28,44,56,80,126};   // dead, tight, medium, open mute, soft open, hard open
    static constexpr int count=7;
    int zoneOf(int velocity) const noexcept {
        for(int i=0;i<6;++i)if(velocity<=top[size_t(i)])return i;
        return 6;
    }
    // Keeps the boundaries rising and inside 1..126, whatever a preset or a drag asks.
    void tidy() noexcept {
        int floor=0;
        for(auto& t:top){t=std::clamp(t,floor+1,126);floor=t;}
        for(int i=5;i>0;--i)if(top[size_t(i-1)]>=top[size_t(i)])top[size_t(i-1)]=top[size_t(i)]-1;
    }
};

struct Settings {
    int tuning=0;
    Playstyle playstyle=Playstyle::Chug;
    Overlap overlap=Overlap::Legato;
    bool latching=true;
    int keyBase=0;               // the keyswitch octave's first note
    float chordMs=12;            // note-ons this close together are one chord
    float strumMs=20;            // a chord's pick crosses six strings in this long (fewer in proportion), low to high on a downstroke
    float resetMs=150;           // a rest this long starts the picking on a downstroke again
    float ringOutMs=0;           // note-offs land this late
    float humanVelocity=.15f;    // 0..1: up to +/-12 velocity
    float humanTimingMs=0;       // notes land up to this late, never early
    int bendRange=2;
    // A note played alone brings the notes of a shape with it, on the strings
    // above: 0 single notes, 1 power chord (the fifth), 2 power chord and octave,
    // 3 octave, 4 major, 5 minor, 6 the scale's own triad on that note.
    int chord=0;
    int scaleRoot=0,scale=0;     // SCALE (Scales.h): the key and the scale
    int pattern=0;               // STRUM (Patterns.h): 0 off; else held notes are a chord the pattern strums
    double ppq=-1,barPpq=0;      // the host's position at the block's first sample while it plays (-1 stopped), and its bar's
    double bpm=120;
    float bendTimeMs=160;        // a BEND key's bend reaches its pitch this fast
    // The playable keys: false, each is its own pitch (C3 = 60); true, the key
    // two octaves above the keyswitch octave (C0 by default) is the lowest
    // string open in every tuning, so a part keeps its strings and frets when
    // the tuning changes. The tab defaults to true.
    bool fretMap=false;
    Zones zones;
    // The sound (Engine.cpp).
    float slideMs=80,vibratoRate=5.5f,pickAttack=.5f,noise=.4f,trimDb=0,fineCents=0,a4=440;
    int doubleTrack=0;           // 0 one take in the middle, 1 two takes, each at its own pan
    float tightnessMs=6,detuneCents=4;
    float panLeft=-1,panRight=1;   // the two takes' places, -1 left to 1 right
    int pickup=0;                // the pickup switch: 0 bridge, 1 both, 2 neck
    float pickupBlend=.5f;       // BOTH: the neck pickup's share, 0..1
    float tone=1;                // the guitar's tone knob, 0..1 (1 open)
    float pickNoise=.5f;         // the pick edge's click, 0..1 (.5 as it was)
    float scoop=0;               // 0..1: how often a note picked alone bends or slides in from just below
};

inline int pitchOfKey(int key,const Settings& s) noexcept {return s.fretMap?key-(s.keyBase+keys::zone)+lowestNote(tuning(s.tuning)):key;}
inline int keyOfPitch(int pitch,const Settings& s) noexcept {return s.fretMap?pitch-lowestNote(tuning(s.tuning))+s.keyBase+keys::zone:pitch;}

// One thing for a string to do, at a sample in the block.
struct Command {
    enum Kind : std::uint8_t { start,legato,slide,release,choke,scrape,silence,bend,vibrato,mute,bendString,slideOut };
    Kind kind=start;
    int offset=0;                // the sample in this block
    int delay=0;                 // samples after that before it happens: humanized timing, ring-out
    int string=-1,note=0,fret=0;
    Articulation articulation=Open;
    bool up=false,soft=false,fretless=false;   // fretless: no frets under the note (FRETLESS)
    float velocity=0;            // 0..1, humanized
    float value=0;               // bend semitones, vibrato depth, mute depth; bendString: its semitones; slideOut: how far it falls
    float span=0;                // bendString, slideOut: how long it takes, in samples
    float slideIn=0;             // start: semitones below the note it slides up from
    float scoop=0;               // start: semitones flat it starts, bending up into the note (a scoop)
    float squeak=0;              // start: 0..1, fingers shifting along a wound string to get there
    bool hammer=false;           // start: hammered on from nowhere, no pick
    float muteDepth=-1;          // a continuous palm mute in place of the articulation's (CC2), or -1
    std::uint32_t seed=0;
};

// Turns MIDI into a guitarist's decisions: the articulation, the string and
// fret, the pick direction, what an overlapping note does. It holds no audio
// and never allocates, so the checks can drive it note by note.
class Performer {
public:
    static constexpr int maxCommands=512;
    Performer(){reset();}
    void reset() noexcept;
    // One block. `clock` is the block's first sample on a clock that only moves
    // forward; `seedClock` seeds the humanizing (the host's song position while
    // it plays, so a bounce repeats exactly).
    void perform(const juce::MidiBuffer&,int samples,std::int64_t clock,std::int64_t seedClock,double rate,const Settings&) noexcept;
    const Command* begin() const noexcept {return commands.data();}
    const Command* end() const noexcept {return commands.data()+count;}
    int size() const noexcept {return count;}
    const Command& operator[](int i) const noexcept {return commands[size_t(i)];}

    // For the screen and the checks.
    int articulationKey() const noexcept {return momentaryArticulation>=0?momentaryArticulation:latchedArticulation;}
    Overlap overlapMode() const noexcept {return momentaryOverlap>=0?Overlap(momentaryOverlap):overlap;}
    float handPosition() const noexcept {return hand;}
    int forcedString() const noexcept {return forceString;}
    bool sustainHeld() const noexcept {return sustain;}
    bool techniqueHeld(int t) const noexcept {return t>=0&&t<keys::techniqueCount&&techniqueDown[size_t(t)];}
    // A preset's or a session's articulation and overlap, set as if latched,
    // whatever the keyswitch mode (a press let go at once undoes a momentary one).
    void latch(int articulation,int overlapKey) noexcept {latchedArticulation=std::clamp(articulation,0,keys::legato-1);overlap=Overlap(std::clamp(overlapKey,0,3));}
    int rejected=0;              // notes the tuning cannot play, since reset
    int lastVelocity=0;
    static std::uint32_t hash(std::int64_t time,int a,int b,int c) noexcept;

private:
    struct StringState { int note=-1,key=-1,previousKey=-1; };
    struct Pending { int note=0,velocity=0,offset=0; };
    // How the right hand plays a set of notes: picked as the keys come (the
    // default), or a stroke of a STRUM pattern or a MUTED STRUM key.
    struct Stroke {
        bool pattern=false;      // not keys: no keyDown, no overlap, no CHORD of the keys' own
        int up=-1;               // -1 the picking decides
        int articulation=-1;     // -1 the keyswitches decide
        float velocity=1,strumMs=-1,lateMs=0;   // lateMs: the stroke lands this late (a hand is never on the grid)
        int top=0;               // only the highest `top` notes (an upstroke), 0 all
        int bottom=0;            // only the lowest `bottom` notes (a chug), 0 all
        int only=-1;             // only this one, counted from the lowest (an arpeggio)
        const std::array<int,maxStrings>* strings=nullptr;   // the strings, decided already
    };
    std::array<Command,maxCommands> commands{};int count=0;
    std::array<std::int8_t,128> keyString{};
    std::array<bool,128> keyDown{},sustained{};
    std::array<StringState,maxStrings> strings{};
    std::array<std::int8_t,128> companionOf{};   // a note CHORD added: the key that brought it, or -1
    int latchedArticulation=keys::velocityMode,momentaryArticulation=-1,momentaryOverlap=-1;
    Overlap overlap=Overlap::Legato;int lastOverlapSetting=-1;
    bool forceDown=false,forceUp=false,sustain=false;int forceString=-1;
    static constexpr std::int64_t never=std::numeric_limits<std::int64_t>::min()/2;
    std::int64_t groupTime=never,lastPick=never;std::uint8_t groupMask=0;bool groupUp=false,lastUp=true;
    float hand=3,muteDepth=-1;int lastKey=-1;
    std::int64_t now=0;std::array<std::int64_t,maxStrings> releasedAt{};   // the block's clock; when each string's note was let go
    std::array<bool,keys::techniqueCount> techniqueDown{};
    int bentString=-1;float cc1=0;
    std::array<int,maxStrings> lastFret{};std::array<std::int64_t,maxStrings> lastAt{};
    std::array<std::uint8_t,128> heldVelocity{};
    bool strumming=false;                    // placing a pattern's stroke: the chord's own ringing strings are no obstacle
    std::int64_t patternOrigin=never,lastStep=-1,pendingAt=never,pendingStep=-1,stopAt=never;

    Command& add(Command::Kind,int offset) noexcept;
    void control(int key,int velocity,bool down,int offset,const Settings&) noexcept;
    void play(Pending*,int n,std::int64_t clock,std::int64_t seedClock,double rate,const Settings&,const Stroke&) noexcept;
    int shape(Pending*,int n,std::array<int,maxStrings>& chosen,const Tuning&,const Settings&,bool mark) noexcept;
    void technique(int t,bool down,int velocity,int offset,std::int64_t clock,std::int64_t seedClock,double rate,const Settings&) noexcept;
    void mutedStrum(bool up,int velocity,int offset,std::int64_t clock,std::int64_t seedClock,double rate,const Settings&) noexcept;
    void bendLast(int offset,double rate,const Settings&) noexcept;
    // STRUM
    void patternStep(std::int64_t step,int offset,std::int64_t clock,std::int64_t seedClock,double rate,const Settings&) noexcept;
    void stopStrings(int offset) noexcept;   // the hand lays across what rings
    int heldChord(Pending*,int offset) const noexcept;
    void release(int key,int offset,double rate,const Settings&) noexcept;
    void releaseAll(int offset) noexcept;    // CC123, or the key map moving under held notes
    void releaseControls() noexcept;         // a panic: the held techniques, forced strings, momentary keyswitches
    int keyMap=-1;                           // the tuning, keyswitch octave and map the held notes came from
    void releaseKey(int key,int offset,double rate,const Settings&) noexcept;
    void endNote(int key,int offset,double rate,const Settings&) noexcept;
    bool overlapPlay(const Pending&,std::int64_t clock,double rate,const Settings&) noexcept;
    // The last chord picked from the keys: its strings and notes, and the key
    // that brought it (CHORD) or its lowest. On Slide or FRETLESS the next
    // chord glides there from it, a hand sliding the shape.
    std::array<std::int8_t,maxStrings> chordString{},chordNote{};int chordCount=0,chordRoot=-1;
    bool chordGlide(Pending*,int n,std::int64_t clock,double rate,const Settings&) noexcept;
    // Strings for a chord's notes (sorted low to high): -1 where none fits.
    void allocate(const Pending*,int n,const Tuning&,const Settings&,std::array<int,maxStrings>& out) noexcept;
    float cost(const int* notes,const int* chosen,int n,const Tuning&,const Settings&) const noexcept;
};
}
