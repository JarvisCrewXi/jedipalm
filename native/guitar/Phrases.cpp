#include "Phrases.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace guitar::phrases {
namespace {
// Concert-pitch chords, low to high, as a hand holds them.
constexpr std::array<int,6> chordG{43,47,50,55,59,67},chordG2{43,47,50,55,62,67};
constexpr std::array<int,5> chordAm{45,52,57,60,64},chordC{48,52,55,60,64},chordCadd9{48,52,55,62,67};
constexpr std::array<int,6> chordEm{40,47,52,55,59,64};
constexpr std::array<int,4> chordD{50,57,62,66};

struct Build {
    Phrase p;
    int current=keys::open;                  // the articulation latched now
    double lastStroke=-9;bool lastUp=true;   // the pick's last stroke
    Build(const char* category,const char* name,double bpm,double beats,const char* about){p.category=category;p.name=name;p.bpm=bpm;p.beats=beats;p.about=about;}
    void add(double beat,double length,Note::Kind kind,int value,int velocity){p.notes.push_back({beat,length,kind,value,velocity});}
    // The articulation and overlap a phrase starts from, so it plays the same
    // whatever was latched before it.
    Build& start(int articulation=keys::open,int overlap=keys::legato){key(0,articulation);key(0,overlap);current=articulation;return *this;}
    void key(double beat,int keyswitch,double length=.0625){add(beat,length,Note::keyswitch,keyswitch,100);}
    void use(double beat,int articulation){if(articulation!=current){key(beat,articulation);current=articulation;}}
    void tech(double beat,double length,int t,int velocity=100){add(beat,length,Note::technique,t,velocity);}
    void low(double beat,double length,int offset,int velocity){add(beat,length,Note::offset,offset,velocity);}
    void power(double beat,double length,int offset,int velocity,bool octave=true){
        low(beat,length,offset,velocity);low(beat,length,offset+7,velocity);if(octave)low(beat,length,offset+12,velocity);}
    void at(double beat,double length,int pitch,int velocity){add(beat,length,Note::pitch,pitch,velocity);}
    // A stroke's direction, as a strumming hand keeps moving: every upstroke is
    // forced, and a downstroke straight after another, which the pick's own
    // alternation would play up.
    void pick(double beat,bool up){
        if(up)key(beat,keys::forceUp);else if(!lastUp&&beat-lastStroke<1.01)key(beat,keys::forceDown);
        lastStroke=beat;lastUp=up;
    }
    // An upstroke catches the top four strings.
    template<size_t N> void strum(double beat,double length,const std::array<int,N>& chord,int velocity,bool up=false){
        pick(beat,up);
        for(size_t i=up&&N>4?N-4:0;i<N;++i)at(beat,length,chord[i],velocity);
    }
    // A muted strum: on what the left hand holds, else the strings under it.
    void chuck(double beat,bool up,int velocity){lastStroke=beat;lastUp=up;tech(beat,.1,up?keys::mutedUp:keys::mutedDown,velocity);}
    void bass(double beat,double length,int pitch,int velocity,bool up=false){pick(beat,up);at(beat,length,pitch,velocity);}
    // A line where each note runs into the next, so it is hammered or pulled.
    void legatoLine(double beat,std::initializer_list<std::pair<double,int>> line,double last,int velocity){
        const auto* it=line.begin();
        for(size_t i=0;i<line.size();++i,++it){
            const double next=i+1<line.size()?(it+1)->first:it->first+last;
            at(it->first+beat,next-it->first+.04,it->second,i==0?velocity:velocity-14);
        }
    }
    // Picked a string at a time: each digit a note of the chord counted from
    // the lowest, left to ring until it is picked again or the chord ends.
    template<size_t N> void arpeggio(double from,const std::array<int,N>& chord,const char* order,double step,int velocity){
        const int n=int(std::strlen(order));const double end=from+n*step;
        for(int i=0;i<n;++i){
            if(order[i]=='.')continue;
            const size_t k=size_t(order[i]-'0');double until=end;
            for(int j=i+1;j<n;++j)if(order[j]==order[i]){until=from+j*step;break;}
            const int v=k==0?velocity:k==N-1?velocity-8:velocity-(i%2?20:14);
            at(from+i*step,until-(from+i*step)-.03,chord[k],v);
        }
    }
    // A riff on the sixteenth grid, above the lowest string: a digit is a chug
    // that many frets up under `mute`, x a dead note, a letter an open power
    // chord with its octave (a open, b a fret up ...), * the open string with
    // its fifth and ninth, ! with its tritone and octave, - a choke, . a rest.
    // Chugs stay short; chords ring to the next hit. After a rest the pick
    // starts down again, so a sixteenth leading straight into the next hit is
    // forced up, as the hand's own swing would play it.
    void riff(double from,const char* line,int mute){
        const int n=int(std::strlen(line));
        const double reset=.15*p.bpm/60.;   // the pick's own reset, in beats
        double last=-9;bool wasUp=true;
        for(int i=0;i<n;++i){
            const char c=line[i];if(c=='.')continue;
            const double t=from+i*.25;
            int next=i+1;while(next<n&&line[next]=='.')++next;
            const double gap=(next-i)*.25;
            const int accent=i%4==0?(i%16==0?122:116):i%2==0?104:94;
            if(c=='-'){key(t,keys::choke);continue;}
            bool up=t-last<=reset&&!wasUp;
            const char following=next<n?line[next]:line[0];
            if(!up&&i%2==1&&next==i+1&&following!='.'&&following!='-'){key(t,keys::forceUp);up=true;}
            last=t;wasUp=up;
            if(c>='0'&&c<='9'){use(t,mute);low(t,std::min(gap-.05,.45),c-'0',accent-4);continue;}
            if(c=='x'){use(t,keys::dead);low(t,.15,0,accent-14);continue;}
            use(t,keys::open);
            const double length=gap-.04;const int v=std::min(127,accent+2);
            if(c=='*'){low(t,length,0,v);low(t,length,7,v);low(t,length,14,v-6);}
            else if(c=='!'){low(t,length,0,v);low(t,length,6,v);low(t,length,12,v-4);}
            else power(t,length,c-'a',v);
        }
    }
};
}

std::vector<Phrase> library(){
    std::vector<Phrase> all;
    // ── CHUGS: palm-muted rhythm above the lowest string, in any tuning.
    {Build b("Chugs","Gallop",150,8,"Eighth and two sixteenths, palm muted, into open power chords");
     b.start(keys::muteMedium);
     b.riff(0,"0.000.000.00d.f.0.000.001.11g.f.",keys::muteMedium);all.push_back(b.p);}
    {Build b("Chugs","Thrash",180,8,"Alternate-picked sixteenths, half-step stabs, power-chord pushes");
     b.start(keys::muteMedium);
     b.riff(0,"0000100000001000d.d.0000f.f.g.f.",keys::muteMedium);all.push_back(b.p);}
    {Build b("Chugs","Djent pulse",118,8,"Tight off-grid chugs in threes around a ringing add9");
     b.start(keys::muteTight);
     b.riff(0,"0..0..0..0..*...0..0..0.00.0*.00",keys::muteTight);all.push_back(b.p);}
    {Build b("Chugs","Breakdown",80,8,"Half-time chugs, a tritone hit choked, dead-note stops");
     b.start(keys::muteMedium);
     b.riff(0,"0..0..0.!.....-.0.0.0..0..0.xxxx",keys::muteMedium);all.push_back(b.p);}
    {Build b("Chugs","Bounce",150,8,"Hardcore bounce: open hits answered by chugs");
     b.start(keys::muteMedium);
     b.riff(0,"a..0..a..0..f.d.a..0..a..0..0000",keys::muteMedium);all.push_back(b.p);}
    {Build b("Chugs","Seven-eight",140,8,"Groups of seven sixteenths over a four-four bar");
     b.start(keys::muteTight);
     b.riff(0,"a..0.00a..0.00d..0.00a..0.000000",keys::muteTight);all.push_back(b.p);}
    {Build b("Chugs","Nu bounce",95,8,"Chug, dead note, chug, then an octave hit");
     b.start(keys::muteTight);
     b.riff(0,"0.x0.x0.m...0x0x0.x0.x0.g...f.d.",keys::muteTight);all.push_back(b.p);}
    {Build b("Chugs","Groove",105,8,"Open hits choked short, chug pairs between");
     b.start(keys::muteMedium);
     b.riff(0,"a.-00.0.c.-00.d.a.-00.0.f.g.f.d.",keys::muteMedium);all.push_back(b.p);}

    // ── STRUMS: chords as a hand voices and strums them.
    {Build b("Strums","Pop progression",100,16,"G, D, Em, C: down, down-up, up-down-up, open strings on the change");
     b.start(keys::open,keys::repick);
     constexpr std::array<int,3> change{55,59,64};
     const auto bar=[&](double t,const auto& chord){
         b.strum(t,.95,chord,106);b.strum(t+1,.45,chord,92);b.strum(t+1.5,.95,chord,76,true);
         b.strum(t+2.5,.45,chord,82,true);b.strum(t+3,.45,chord,94);b.strum(t+3.5,.3,change,64,true);};
     bar(0,chordG);bar(4,chordD);bar(8,chordEm);bar(12,chordC);all.push_back(b.p);}
    {Build b("Strums","Folk chuck",92,8,"Down, chuck, up: a muted strum on two and four, G to Cadd9");
     b.start(keys::open,keys::repick);
     const auto bar=[&](double t,const auto& chord){
         b.strum(t,1.2,chord,104);b.chuck(t+1,false,100);b.strum(t+1.5,.95,chord,74,true);
         b.strum(t+2.5,.6,chord,80,true);b.chuck(t+3,false,96);b.strum(t+3.5,.4,chord,68,true);};
     bar(0,chordG2);bar(4,chordCadd9);all.push_back(b.p);}
    {Build b("Strums","Funk sixteenths",100,8,"E9 stabs and dead strums, a half-step slide into the one");
     b.start(keys::open,keys::repick);
     constexpr std::array<int,5> ninth{52,56,62,66,71},below{51,55,61,65,70};
     const char* groove="C.xCxxCx.xC.xcxSC.xCxxCxC.xxC.xS";   // C stab, c ghost, S a half step below, x dead
     for(int i=0;i<32;++i){
         const char c=groove[i];if(c=='.')continue;
         const double t=i*.25;const bool up=i%2==1;
         if(c=='x'){b.use(t,keys::dead);b.strum(t,.1,ninth,up?66:i%4==0?90:80,up);}
         else{b.use(t,keys::open);b.strum(t,.2,c=='S'?below:ninth,c=='c'?76:c=='S'?100:up?96:i%4==0?114:104,up);}
     }
     all.push_back(b.p);}
    {Build b("Strums","Offbeat skank",150,8,"Short upstroke chops on the offbeats, Am to D");
     b.start(keys::open,keys::repick);
     constexpr std::array<int,4> am{57,60,64,69},d{57,62,66,69};
     for(int i=0;i<8;++i)b.strum(i+.5,i==7?.3:.16,i<4?am:d,i%2?106:100,true);
     all.push_back(b.p);}
    {Build b("Strums","Boom-chick",116,8,"Country: bass on one and three, strums between, a walk back to G");
     b.start(keys::open,keys::repick);
     constexpr std::array<int,4> g{50,55,59,67},c{52,55,60,64};
     b.bass(0,1.4,43,104);b.strum(1,.35,g,90);b.strum(1.5,.2,g,68,true);
     b.bass(2,1.4,47,96);b.strum(3,.35,g,88);b.strum(3.5,.2,g,66,true);
     b.bass(4,1.4,48,104);b.strum(5,.35,c,90);b.strum(5.5,.2,c,68,true);
     b.bass(6,.9,43,96);b.bass(7,.45,45,92);b.bass(7.5,.45,47,88,true);
     all.push_back(b.p);}
    {Build b("Strums","Rock eighths",140,8,"Downpicked power chords, palm muted, open accents in three-three-two");
     b.start(keys::open,keys::repick);
     constexpr std::array<int,3> a5{45,52,57},g5{43,50,55},d5{50,57,62},e5{40,47,52};
     const char* accents="OppOppOpOppOppO.";
     for(int i=0;i<16;++i){
         const char c=accents[i];if(c=='.')continue;
         const auto& chord=i<8?a5:i<11?g5:i<14?d5:e5;
         const double t=i*.5;
         b.use(t,c=='O'?keys::open:keys::muteOpen);
         b.strum(t,c=='O'?(i==14?.95:.45):.4,chord,c=='O'?(i%8==0?122:116):i%2?96:102);
     }
     all.push_back(b.p);}
    {Build b("Strums","Ballad arpeggio",72,16,"Am, Fmaj7, C, G picked string by string, left to ring");
     b.start(keys::open,keys::repick);
     constexpr std::array<int,5> fmaj7{41,48,53,57,64},g{43,50,55,59,67};
     b.arpeggio(0,chordAm,"02341232",.5,92);b.arpeggio(4,fmaj7,"02341232",.5,90);
     b.arpeggio(8,chordC,"02341232",.5,92);b.arpeggio(12,g,"02341232",.5,88);
     all.push_back(b.p);}
    {Build b("Strums","Indie arpeggio",132,16,"Cadd9, G, Em7, Dsus4: moving bass under two droning top strings");
     b.start(keys::open,keys::repick);
     constexpr std::array<int,5> g{43,50,55,62,67},em7{40,47,55,62,67},dsus{45,50,57,62,67};
     b.arpeggio(0,chordCadd9,"03431343",.5,94);b.arpeggio(4,g,"03431343",.5,94);
     b.arpeggio(8,em7,"03431343",.5,94);b.arpeggio(12,dsus,"03431343",.5,90);
     all.push_back(b.p);}

    // ── LEADS: single-note lines at concert pitch, inside every tuning's reach.
    {Build b("Leads","Blues bend",92,8,"A minor pentatonic: bend to the root, pull-offs, a bend to the fifth with vibrato");
     b.start(keys::open);
     b.at(0,1.54,67,108);b.tech(.12,.88,keys::bendWhole);b.at(1.5,.45,64,94);
     b.legatoLine(2,{{0,62},{.5,60},{.75,57}},1.,104);b.tech(3,.75,keys::vibrato);
     b.at(4,2.04,62,110);b.tech(4.15,1.45,keys::bendWhole);b.tech(4.9,.7,keys::vibrato);
     b.legatoLine(6,{{0,60},{.5,57}},1.4,98);b.tech(6.9,1.,keys::vibrato);
     all.push_back(b.p);}
    {Build b("Leads","Legato run",132,8,"Three notes a string down E minor, picked once a string, then back up to B");
     b.start(keys::open);
     const std::array<int,12> down{79,78,76,74,72,71,69,67,66,64,62,60};
     for(int i=0;i<12;++i)b.at(i/3.,i%3==2?1/3.-.04:1/3.+.04,down[size_t(i)],i==0?112:i%3==0?106:90);
     const std::array<int,6> up{64,66,67,69,71,72};
     for(int i=0;i<6;++i)b.at(4+i/3.,i==2?1/3.-.04:1/3.+.04,up[size_t(i)],i%3==0?106:90);
     b.at(6,1.95,71,96);b.tech(6.5,1.4,keys::vibrato);
     all.push_back(b.p);}
    {Build b("Leads","Slide melody",92,8,"Slides into and between the notes, vibrato, a slide away");
     b.start(keys::open,keys::slide);
     b.tech(0,.3,keys::slideIn);b.at(0,1.04,67,104);b.at(1,.54,69,98);b.at(1.5,1.54,72,106);b.tech(2.2,.8,keys::vibrato);
     b.at(3,.54,69,96);b.at(3.5,.45,67,92);
     b.tech(4,.3,keys::slideIn);b.at(4,.79,74,106);b.at(4.75,.29,76,96);b.at(5,1.04,79,108);b.tech(5.4,.55,keys::vibrato);
     b.at(6,.54,76,96);b.at(6.5,.29,74,94);b.at(6.75,1.2,69,104);b.tech(7,.6,keys::vibrato);b.tech(7.65,.1,keys::slideOut);
     all.push_back(b.p);}
    {Build b("Leads","Tremolo melody",170,8,"Tremolo-picked sixteenths carrying an E minor melody");
     b.start(keys::open);
     const std::array<int,8> line{71,72,71,67,69,67,66,64};
     for(int n=0;n<8;++n)for(int i=0;i<4;++i)b.at(n+i*.25,.22,line[size_t(n)],i==0?110:i%2?92:100);
     all.push_back(b.p);}
    {Build b("Leads","Neoclassical",126,8,"A harmonic minor in falling fours, every note picked, the leading tone home");
     b.start(keys::open,keys::repick);
     const std::array<int,24> run{81,80,77,76, 80,77,76,74, 77,76,74,72, 76,74,72,71, 74,72,71,69, 72,71,69,68};
     for(int i=0;i<24;++i)b.at(i*.25,.22,run[size_t(i)],i%4==0?108:i%2?92:98);
     b.at(6,1.95,69,108);b.tech(6.5,1.4,keys::vibrato);
     all.push_back(b.p);}
    {Build b("Leads","Soaring melody",76,8,"A long-note melody: hammered into the A, slid up to E, a bend with vibrato");
     b.start(keys::open);
     b.at(0,.79,64,100);b.at(.75,.29,67,90);b.at(1,2.04,69,104);b.tech(1.8,1.2,keys::vibrato);
     b.at(3,.54,72,100);b.at(3.5,.45,71,90);
     b.tech(4,.3,keys::slideIn);b.at(4,2.04,76,108);b.tech(4.8,1.2,keys::vibrato);
     b.at(6,1.95,74,98);b.tech(6.15,1.8,keys::bendWhole);b.tech(6.8,1.15,keys::vibrato);
     all.push_back(b.p);}
    {Build b("Leads","Unison bend",100,8,"A string bent up to the note beside it, then double stops");
     b.start(keys::open,keys::repick);
     const auto stops=[&](double t,int lo,int hi,double length,int v){b.at(t,length,lo,v);b.at(t,length,hi,v);};
     b.at(0,1.9,69,100);b.at(.08,1.82,67,110);b.tech(.2,1.7,keys::bendWhole);b.tech(1,.9,keys::vibrato);
     stops(2,67,72,.45,98);stops(2.5,67,72,.45,88);stops(3,64,69,.9,100);
     b.at(4,1.9,76,104);b.at(4.08,1.82,74,112);b.tech(4.2,1.7,keys::bendWhole);b.tech(5,.9,keys::vibrato);
     stops(6,72,76,.45,100);stops(6.5,69,72,.45,90);stops(7,64,69,.95,102);b.tech(7.3,.65,keys::vibrato);
     all.push_back(b.p);}
    {Build b("Leads","Pinch squeal",140,8,"Tight chugs, then pinch harmonics bent up with vibrato");
     b.start(keys::muteTight);
     for(int i=0;i<6;++i)b.low(i*.25,.2,0,i%2?96:114);
     b.use(1.5,keys::pinch);b.low(1.5,2.45,5,122);b.tech(1.9,1.,keys::bendHalf);b.tech(2.4,1.5,keys::vibrato);
     b.use(4,keys::muteTight);for(int i=0;i<6;++i)b.low(4+i*.25,.2,0,i%2?96:114);
     b.use(5.5,keys::pinch);b.low(5.5,2.45,3,122);b.tech(5.8,1.2,keys::bendWhole);b.tech(6.3,1.3,keys::vibrato);b.tech(7.7,.1,keys::slideOut);
     all.push_back(b.p);}

    // ── TECHNIQUES: one at a time, to see how each is programmed.
    {Build b("Techniques","Palm mute levels",120,8,"One riff open, then PM open, medium, tight and dead");
     b.start(keys::open);
     const auto part=[&](double t,int articulation,int eighths){
         b.use(t,articulation);
         for(int i=0;i<eighths;++i)b.low(t+i*.5,articulation==keys::open?.45:.4,i==3?3:0,i%2?100:i==0?118:110);};
     part(0,keys::open,4);part(2,keys::muteOpen,4);part(4,keys::muteMedium,4);part(6,keys::muteTight,2);
     b.use(7,keys::dead);for(int i=0;i<4;++i)b.low(7+i*.25,.15,0,i%2?96:110);
     all.push_back(b.p);}
    {Build b("Techniques","Harmonics",84,8,"HARMONIC chimes at the twelfth and seventh frets, then PINCH squeals");
     b.start(keys::natural,keys::repick);
     const std::array<int,8> chime{62,67,71,76,69,74,78,83};
     for(int i=0;i<8;++i)b.at(i*.5,3.95-i*.5,chime[size_t(i)],i%4==0?104:96);
     b.use(4,keys::pinch);b.low(4,1.45,5,122);b.tech(4.5,.95,keys::vibrato);
     b.low(5.5,.95,3,118);b.low(6.5,1.45,0,122);b.tech(7,.9,keys::vibrato);
     all.push_back(b.p);}
    {Build b("Techniques","Hammer and pull",100,8,"A held note trilled, a pull-off run, then HAMMER joining notes that do not overlap");
     b.start(keys::open);
     b.at(0,1.95,69,108);for(int k=0;k<4;++k)b.at(.25+k*.5,.22,72,94-2*k);
     b.legatoLine(2,{{0,72},{.25,69},{.5,67},{.75,64},{1,67},{1.25,69},{1.5,67}},.45,104);
     b.tech(4,3.9,keys::hammer);
     const std::array<std::pair<double,int>,7> taps{{{4,57},{4.5,60},{5,62},{5.5,60},{6,57},{6.5,55},{7,57}}};
     for(const auto& [t,note]:taps)b.at(t,t==7?.9:.45,note,t==4?100:88);
     all.push_back(b.p);}
    {Build b("Techniques","Bends and vibrato",88,8,"BEND half step, BEND whole step with VIBRATO, bend-release-pull, a held vibrato");
     b.start(keys::open);
     b.at(0,1.9,71,106);b.tech(.4,1.,keys::bendHalf);
     b.at(2,1.9,74,108);b.tech(2.3,1.3,keys::bendWhole);b.tech(2.9,.7,keys::vibrato);
     b.at(4,1.04,74,108);b.tech(4.1,.6,keys::bendWhole);b.at(5,.54,72,96);b.at(5.5,2.45,69,104);b.tech(6,1.9,keys::vibrato);
     all.push_back(b.p);}
    {Build b("Techniques","Slides",96,8,"SLIDE IN, the Slide overlap between notes, SLIDE OUT, then slid-in power chords");
     b.start(keys::open,keys::slide);
     b.tech(0,.3,keys::slideIn);b.at(0,1.04,69,104);b.at(1,1.04,72,100);b.at(2,1.95,74,106);b.tech(2.6,.8,keys::vibrato);b.tech(3.5,.1,keys::slideOut);
     b.tech(4,.3,keys::slideIn);b.power(4,1.45,7,114,false);b.power(5.5,.45,5,104,false);
     b.tech(6,.3,keys::slideIn);b.power(6,1.95,3,114,false);b.tech(7.5,.1,keys::slideOut);
     all.push_back(b.p);}
    {Build b("Techniques","Fretless glide",76,8,"FRETLESS: one pick, then the line glides note to note and sings on");
     b.start(keys::open,keys::fretless);
     // Notes that touch or leave small gaps: each glides out of the last, unpicked.
     const std::array<std::array<double,3>,9> line{{{0,1.,64},{1,.5,67},{1.5,1.5,69},{3,.45,71},{3.5,.5,69},{4,1.,67},{5,.5,66},{5.5,1.4,64},{7,.95,62}}};
     for(const auto& n:line)b.at(n[0],n[1],int(n[2]),n[0]<.1?104:86);
     b.tech(5.6,1.2,keys::vibrato);
     all.push_back(b.p);}
    {Build b("Techniques","Muted strums",100,8,"MUTED STRUM down and up alone: a scratch groove, accents on two and four");
     b.start();
     const char* groove="d.duD.dud.duD.dud.duD.dud.duDuDu";   // even steps down, odd up; capitals accented
     for(int i=0;i<32;++i){const char c=groove[i];if(c=='.')continue;
         b.chuck(i*.25,c=='u'||c=='U',c=='D'?112:c=='U'?98:c=='d'?86:72);}
     all.push_back(b.p);}
    {Build b("Techniques","Choke and scrape",110,8,"A pick SCRAPE in, power chords CHOKED short, chugs, a scrape back round");
     b.start(keys::open);
     b.key(0,keys::scrape,.75);
     b.power(1,.5,0,122);b.key(1.5,keys::choke);
     b.use(2,keys::muteMedium);b.low(2,.4,0,112);b.low(2.5,.4,0,100);
     b.use(3,keys::open);b.power(3,.25,3,118);b.key(3.25,keys::choke);b.power(3.5,.45,5,120);
     b.power(4,.5,0,122);b.key(4.5,keys::choke);b.power(4.75,.25,0,116);b.key(5,keys::choke);
     b.power(5.5,.5,6,120);b.key(6,keys::choke);
     b.use(6,keys::muteMedium);for(int i=0;i<4;++i)b.low(6+i*.25,.2,0,i%2?96:112);
     b.key(7,keys::scrape,.75);
     all.push_back(b.p);}
    return all;
}

int keyOf(const Note& n,const Settings& s) noexcept {
    int key=-1;
    switch(n.kind){
        case Note::offset: key=keyOfPitch(lowestNote(tuning(s.tuning))+n.value,s);break;
        case Note::pitch: key=keyOfPitch(n.value,s);break;
        case Note::keyswitch: key=s.keyBase+n.value;break;
        case Note::technique: key=keys::techniques+n.value;break;
    }
    return key>=0&&key<128?key:-1;
}

bool write(const Phrase& p,const Settings& s,const juce::File& file){
    constexpr int ticks=960;
    juce::MidiMessageSequence track;
    track.addEvent(juce::MidiMessage::textMetaEvent(3,"JediPalm Guitar - "+p.name),0);
    track.addEvent(juce::MidiMessage::tempoMetaEvent(int(std::lround(60000000./p.bpm))),0);
    track.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4,4),0);
    for(const auto& n:p.notes){
        const int key=keyOf(n,s);if(key<0)continue;
        // Keyswitches a tick early: a DAW may send same-time notes in any order.
        const double at=std::max(0.,n.beat*ticks-(n.kind==Note::keyswitch?1:0));
        track.addEvent(juce::MidiMessage::noteOn(1,key,juce::uint8(std::clamp(n.velocity,1,127))),at);
        track.addEvent(juce::MidiMessage::noteOff(1,key),std::max(at+1,(n.beat+n.length)*ticks));
    }
    track.addEvent(juce::MidiMessage::endOfTrack(),p.beats*ticks);
    track.updateMatchedPairs();track.sort();
    juce::MidiFile midi;midi.setTicksPerQuarterNote(ticks);midi.addTrack(track);
    file.getParentDirectory().createDirectory();
    juce::TemporaryFile temp(file);
    {juce::FileOutputStream out(temp.getFile());if(!out.openedOk()||!midi.writeTo(out))return false;}
    return temp.overwriteTargetFileWithTemporary();
}

juce::File folder(){return juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("JediPalm").getChildFile("Guitar Patterns");}
juce::File fileFor(const Phrase& p){return folder().getChildFile(juce::File::createLegalFileName(p.category+" - "+p.name+".mid"));}
}
