#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>
#include "Analysis.h"
#include "Dsp.h"
#include "Parameters.h"
#include "Velvet.h"
#include "Wraith.h"
#include <juce_dsp/juce_dsp.h>
namespace revenant {
// The board's pedals, each of which the Complete Chain can place anywhere
// around the amp. On the board itself Velvet comes first, as a drive pedal
// goes in front of modulation and time: Velvet > Chorus > Flanger > Delay >
// Tremolo > Wraith.
namespace pedal {enum : int {chorus,flanger,delay,velvet,tremolo,wraith,count};}
inline constexpr std::array<int,pedal::count> boardOrder{pedal::velvet,pedal::chorus,pedal::flanger,pedal::delay,pedal::tremolo,pedal::wraith};

class Engine {
public:
 void prepare(double,int);
 // The whole board, in its own order.
 void process(juce::AudioBuffer<float>&,int,const Settings&) noexcept;
 // Routed, as the Complete Chain runs it: begin once per block (no longer
 // than capacity()), run each group of the board's pedals where it sits,
 // finish once. INPUT goes on at the start of every group and comes off at
 // the end of all but the last, which gives OUTPUT instead: pedals split
 // across the amp hand it the level they took, so the amp hears the same
 // level wherever they sit. A group is one pass, so a single group is
 // exactly the board on its own.
 void begin(int samples,const Settings&,bool newBlock=true) noexcept;
 void run(juce::AudioBuffer<float>&,int inputs,const int* pedals,int count,bool firstGroup,bool lastGroup) noexcept;
 void finish() noexcept;
 int capacity() const noexcept {return int(values.size());}
 // Nothing looks ahead and nothing is oversampled at the board's rate, so
 // the board reports no latency and a bypassed board is sample-for-sample
 // its input.
 int latency() const noexcept {return 0;}

 Analysis* analysis=nullptr;
 std::atomic<bool> recalled{false};   // set by a preset recall: the delay jumps to its time instead of gliding
 float inputPeak=0,outputPeak=0,echoPeak=0,wraithPeak=0;
 float delayMilliseconds=420,tremoloHertz=4.6f;
 // Velvet comes on at the level it was off. For each setting of its knobs and
 // INPUT, the makeup that does that is learned once from the playing
 // (K-weighted, in 50 ms blocks, silence and fading tails left out): eased in
 // after the first block, locked after eight seconds and kept here, and the
 // state carries what was learned. No knob, no compression: one held gain.
 struct VelvetLevels {
  static constexpr int size=512;
  std::array<std::atomic<std::uint64_t>,size> slot{};
  static std::uint64_t pack(std::uint32_t key,float db) noexcept {std::uint32_t bits;std::memcpy(&bits,&db,4);return (std::uint64_t(key)<<32)|bits;}
  std::optional<float> find(std::uint32_t key) const noexcept {
   for(int probe=0,i=int(key%size);probe<16;++probe,i=(i+1)%size){
    const auto v=slot[size_t(i)].load(std::memory_order_relaxed);if(v==0)return std::nullopt;
    if(std::uint32_t(v>>32)==key){const auto bits=std::uint32_t(v);float db;std::memcpy(&db,&bits,4);return db;}
   }
   return std::nullopt;
  }
  void keep(std::uint32_t key,float db) noexcept {
   if(key==0||!std::isfinite(db))return;
   for(int probe=0,i=int(key%size);probe<16;++probe,i=(i+1)%size){
    const auto v=slot[size_t(i)].load(std::memory_order_relaxed);
    if(v==0||std::uint32_t(v>>32)==key){slot[size_t(i)].store(pack(key,db),std::memory_order_relaxed);return;}
   }
   slot[size_t(key%size)].store(pack(key,db),std::memory_order_relaxed);   // full here: the newest wins
  }
  juce::String text() const {juce::String t;for(const auto& s:slot)if(const auto v=s.load(std::memory_order_relaxed)){const auto bits=std::uint32_t(v);float db;std::memcpy(&db,&bits,4);t<<juce::String::toHexString(juce::int64(v>>32))<<":"<<juce::String(db,2)<<" ";}return t.trim();}
  void read(const juce::String& t) noexcept {juce::StringArray pairs;pairs.addTokens(t," ",{});for(const auto& pair:pairs){const auto key=std::uint32_t(pair.upToFirstOccurrenceOf(":",false,false).getHexValue64());const float db=pair.fromFirstOccurrenceOf(":",false,false).getFloatValue();if(key!=0&&db>-40&&db<20)keep(key,db);}}
 } velvetLevels;
 bool velvetUnity=true;   // off only for checks of the raw voice
 float velvetMakeup() const noexcept {return velvetGainDb;}   // dB, for the checks
 int velvetHeard() const noexcept {return velvetBlocks;}       // 50 ms blocks heard for the settings now

private:
 bool sleeping=false;
 std::array<Velvet,2> velvet;
 // Both sides of Velvet are worked out once while they have heard the same
 // since a reset (a mono guitar in front of the amp); the right takes the
 // left's state the moment they part, which is exactly where it would be.
 bool velvetShared=true;
 float velvetBlend=0,velvetGlide=.002f;   // Velvet's switch and MIX, eased over 10 ms: a distortion switched in at once clicks
 Wraith wraith;
 void reset() noexcept;

 double rate=48000;bool first=true;
 std::array<juce::SmoothedValue<float>,Count> smooth;
 std::array<juce::SmoothedValue<float>,8> enabled;   // seven footswitches (the first retired), then bypass

 std::array<Line,2> chorusLine,flangeLine,delayLine;
 std::array<Bbd,2> chorusBbd,delayBbd;
 std::array<Repeat,2> repeat;
 std::array<Split,2> tremSplit;
 std::array<OnePole,2> chorusTone,flangeDamp,flangeWarmth;
 std::array<float,2> flangeFeedback{},opticalLag{};
 Lfo chorusLfo,flangeLfo,tremLfo,delayModLfo;
 Transport transport;
 double delayGlide=.42,delayFrom=.42;int delayFade=0,tailLeft=0,tailLength=1;bool tailDelay=false,tailWraith=false;unsigned counter=0;
 static constexpr double longestDelay=3.0;   // seconds
 int chorusActive=-1;float chorusFade=1;   // the voicing playing, and its dip on a change

 // This block, from begin(): the settings, what they resolve to, and every
 // control's value at each sample, so each pedal's pass reads the same
 // values the board would at that sample.
 Settings now;int samples=0;bool asleep=false,snap=false,recall=false;unsigned counterAt=0;
 double bpm=120;float tremBeats=1,delayBeats=1;
 int clearAt=-1;bool clearDelay=false,clearWraith=false;   // where a recall's trailing delay and room end
 std::vector<std::array<float,Count>> values;std::vector<std::array<float,8>> switches;
 std::vector<float> delayTails,wraithTails;
 std::array<std::vector<float>,2> raw,x;
 // For the screen: what each pass saw at each sample.
 std::vector<float> seenIn,seenOut,seenChorus,seenFlange,seenTrem,seenVelvet,seenEcho,seenWraith;
 void chorus(int,int) noexcept;void flanger(int,int) noexcept;void delay(int,int) noexcept;
 void drive(int) noexcept;void tremolo(int,int) noexcept;void room(int) noexcept;
 // Velvet's level (VelvetLevels): the settings' key, what is heard, the gain.
 struct KWeight {double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;float tick(float x) noexcept {const double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return float(y);}};
 std::array<std::array<KWeight,2>,4> velvetWeighting;   // dry left, dry right, wet left, wet right
 std::uint32_t velvetKey=0;bool velvetLocked=false;
 float velvetGainDb=0,velvetGoalDb=0,velvetCoeff=0;
 double velvetDryBlock=0,velvetWetBlock=0,velvetDrySum=0,velvetWetSum=0;int velvetCount=0,velvetBlocks=0,velvetBlockLength=2400;
 void velvetSettings(const std::array<float,Count>&) noexcept;
};
}
