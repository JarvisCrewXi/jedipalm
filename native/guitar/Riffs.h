#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <vector>

// Riffs for the checks and the renderer: MIDI as a player would program it.
namespace guitar::riffs {
struct Event { double seconds; juce::MidiMessage message; };
using Riff=std::vector<Event>;

inline void note(Riff& r,double at,double length,int key,int velocity,int channel=1){
    r.push_back({at,juce::MidiMessage::noteOn(channel,key,juce::uint8(velocity))});
    r.push_back({at+length,juce::MidiMessage::noteOff(channel,key)});
}
inline void keyswitch(Riff& r,double at,int key){note(r,at,.01,key,100);}
inline void controller(Riff& r,double at,int number,int value){r.push_back({at,juce::MidiMessage::controllerEvent(1,number,value)});}
inline void bend(Riff& r,double at,int value){r.push_back({at,juce::MidiMessage::pitchWheel(1,value)});}
inline void sort(Riff& r){std::stable_sort(r.begin(),r.end(),[](const Event& a,const Event& b){
    if(a.seconds<b.seconds||a.seconds>b.seconds)return a.seconds<b.seconds;
    return a.message.isNoteOff()&&!b.message.isNoteOff();});}   // a note-off before a note-on at the same moment

// Sixteenth-note chugs on the lowest string, with power chords on the beat.
inline Riff chugs(double bpm,double seconds,int low=30,bool chords=true){
    Riff r;const double sixteenth=60./bpm/4.;int i=0;
    for(double t=0;t+sixteenth<=seconds;t+=sixteenth,++i){
        if(chords&&i%8==0){note(r,t,sixteenth*1.8,low+5,112);note(r,t,sixteenth*1.8,low+12,112);note(r,t,sixteenth*1.8,low+17,108);}
        else note(r,t,sixteenth*.85,low,i%4==0?100:84);
    }
    sort(r);return r;
}
// Open chords rung out, then a lead line with a slide and a bend.
inline Riff chordsAndLead(){
    Riff r;
    const int shapes[3][5]={{40,47,52,56,59},{45,52,57,61,64},{38,45,50,54,57}};
    for(int c=0;c<3;++c)for(int k=0;k<5;++k)note(r,c*1.2+k*.012,1.1,shapes[c][k],96);
    keyswitch(r,3.55,1);keyswitch(r,3.56,10);   // open, slide on overlap
    note(r,3.6,.5,64,104);note(r,4.0,.6,67,104);  // slide up a minor third
    keyswitch(r,4.55,9);                         // legato
    note(r,4.6,.25,69,100);note(r,4.8,.25,71,96);note(r,5.0,.5,69,96);
    bend(r,5.2,8192);bend(r,5.3,12288);bend(r,5.5,16383);bend(r,5.9,8192);
    note(r,6.1,.6,76,127);                        // a pinch harmonic in velocity mode
    keyswitch(r,6.05,0);
    sort(r);return r;
}
inline void block(const Riff& r,double rate,juce::int64 start,int n,juce::MidiBuffer& out){
    out.clear();
    for(const auto& e:r){
        const auto at=juce::int64(std::llround(e.seconds*rate));
        if(at<start||at>=start+n)continue;   // any order: a riff need not be sorted
        out.addEvent(e.message,int(at-start));
    }
}
inline double length(const Riff& r){return r.empty()?0.:r.back().seconds;}
}
