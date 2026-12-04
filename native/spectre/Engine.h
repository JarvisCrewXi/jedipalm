#pragma once
#include "Brain.h"
#include "Parameters.h"
#include "Phantom.h"
#include "Shifter.h"
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include "../revenant/Wraith.h"   // after JUCE, which it uses
namespace spectre {
// The board's pedals that carry sound, each of which the Complete Chain can
// place anywhere around the amp. AUTO only moves the treadle, so it has no
// place in the line.
namespace pedal {enum : int {doppel,phantom,banshee,count};}
inline constexpr std::array<int,pedal::count> boardOrder{pedal::doppel,pedal::phantom,pedal::banshee};
// DOPPEL, PHANTOM, then BANSHEE, on the mono sum of the input. DOPPEL's and
// PHANTOM's change is added to every channel (out = in + (processed - mono)),
// so with them off or at unison the input passes sample for sample. BANSHEE
// comes last, as a volume pedal and a reverb do: it scales the board and
// adds its ambience (Revenant's Wraith, stereo) on top. The dry note under
// the ambience is never moved, delayed or filtered.
class Engine {
public:
 void prepare(double,int);
 // key: a sidechain for the ears (AUTO's pick detector and PHANTOM's
 // envelope), usually the dry DI when Spectre sits after delays and reverbs,
 // which would otherwise blur every pick. It is used while it carries any
 // signal, and the board's own input again after ten seconds of digital
 // silence on it (a host with no sidechain source chosen sends zeros).
 void process(juce::AudioBuffer<float>&,int,const Settings&,const juce::AudioBuffer<float>* key=nullptr) noexcept;
 // Routed, as the Complete Chain runs it: begin once per block (no longer
 // than capacity()), run each group of the board's pedals where it sits,
 // finish once. The first group's input is what the ears fall back on and
 // where AUTO listens from. INPUT goes on at the start of every group and
 // comes off at the end of all but the last, which gives OUTPUT instead. A
 // group is one pass: DOPPEL and PHANTOM each add their change to every
 // channel, so the three together are exactly the board on its own.
 void begin(int samples,const Settings&,const juce::AudioBuffer<float>* key=nullptr,bool newBlock=true) noexcept;
 void run(juce::AudioBuffer<float>&,int inputs,const int* pedals,int count,bool firstGroup,bool lastGroup) noexcept;
 void finish() noexcept;
 int capacity() const noexcept {return int(values.size());}
 // Like the hardware it reports no latency: DOPPEL's voice sits 10 to 25 ms
 // behind while it shifts, and nothing else delays anything.
 int latency() const noexcept {return 0;}

 float inputPeak=0,outputPeak=0;
 float doppelShift=0;                     // semitones DOPPEL is at now (glided)
 float delayMilliseconds=0;               // how far behind DOPPEL's voice is
 bool bansheeActive=false,doppelActive=false,phantomActive=false;
 float filterHz=400,filterSweep=0;       // where PHANTOM's filter is now, and how far open (0..1)
 float treadleNow=0;                      // where the treadle is, whoever moves it (0..1)
 float swellAmount=0,swellGain=1,ambiencePeak=0,decayNow=4;bool frozen=false;   // BANSHEE now: the treadle from MIN, the volume, the ambience
 unsigned picks=0;                        // picks AUTO has heard, for the screen's lamp
 double tempoNow=120;bool tempoLocked=false,tempoFromHost=false;
 bool keyActive=false;                    // the ears are on the sidechain now
 bool attackSplice=true;                  // DOPPEL restarts on each pick (off only to measure)
 const Shifter& shifter() const noexcept {return doppel;}

private:
 double rate=48000;bool first=true;unsigned counter=0;
 Shifter doppel;Phantom phantom;Phantom::Controls filterControls;Brain brain;Brain::Controls autoControls;
 revenant::Wraith ambience;revenant::WraithControls wraith;
 std::array<juce::SmoothedValue<float>,Count> smooth;
 std::array<juce::SmoothedValue<float>,3> enabled;   // BANSHEE's switch, bypass, PHANTOM's switch (DOPPEL fades itself)
 juce::SmoothedValue<float> steady,volume,wetGain;   // STEADY glides in and out, so latching it never clicks
 float toneState=0,toneSide=0,toneCoeff=1,lastTone=-1;ShiftVoicing voicing;
 float gainDb[2]={0,0},gain[2]={1,1};   // INPUT and OUTPUT, in dB and as gains
 int keyQuiet=1<<30,keyHold=480000;   // samples since the sidechain last carried signal
 float bloomDecay=.6f,bloomUp=.3f,bloomDown=.006f;   // BLOOM's DECAY, gliding
 void reset() noexcept;

 // This block, from begin(): the settings, what they resolve to, and every
 // control's value at each sample; then what the ears heard and AUTO did,
 // from the first group, for the groups after it.
 Settings now;const juce::AudioBuffer<float>* keyed=nullptr;int samples=0,keys=0,mode=0;unsigned counterAt=0;
 bool asleep=false,fresh=false,doppelWanted=false,autoOn=false,ambient=false;float doppelDelay=0;
 std::vector<std::array<float,Count>> values;
 std::vector<float> aBanshee,aBoard,aPhantom,fixedNow,gainIn,gainOut,heard,treadle;
 std::vector<unsigned char> phantomIdle,picked;
 std::array<std::vector<float>,2> raw,x;
 float ears(int i,float own) noexcept;
 void listen(int used) noexcept;
 void shift(int used) noexcept;void filter(int used) noexcept;void swell(int channels,int used) noexcept;
};
}
