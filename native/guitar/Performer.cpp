#include "Performer.h"
#include <algorithm>
#include <cmath>

namespace guitar {
namespace {
constexpr std::array<int,4> positionFret{0,5,7,12};
// A small, fast generator: the same seed gives the same humanizing every bounce.
struct Random {
    std::uint32_t state;
    explicit Random(std::uint32_t s) noexcept : state(s?s:0x9e3779b9u) {}
    float next() noexcept {state^=state<<13;state^=state>>17;state^=state<<5;return float(state>>8)*(1.f/16777216.f);}
};
bool wound(const Tuning& t,int string) noexcept {return t.open[size_t(string)]<=52;}   // a D string and below
}

std::uint32_t Performer::hash(std::int64_t time,int a,int b,int c) noexcept {
    std::uint64_t x=std::uint64_t(time)*0x9e3779b97f4a7c15ull^(std::uint64_t(std::uint32_t(a))<<32)^(std::uint64_t(std::uint32_t(b))<<16)^std::uint64_t(std::uint32_t(c));
    x^=x>>30;x*=0xbf58476d1ce4e5b9ull;x^=x>>27;x*=0x94d049bb133111ebull;x^=x>>31;
    return std::uint32_t(x)^std::uint32_t(x>>32);
}

void Performer::reset() noexcept {
    count=0;keyString.fill(-1);keyDown.fill(false);sustained.fill(false);
    for(auto& s:strings)s={};
    latchedArticulation=keys::velocityMode;momentaryArticulation=momentaryOverlap=-1;
    lastOverlapSetting=-1;forceDown=forceUp=sustain=false;forceString=-1;companionOf.fill(-1);keyMap=-1;
    groupTime=lastPick=never;groupMask=0;groupUp=false;lastUp=true;hand=3;muteDepth=-1;lastKey=-1;chordCount=0;chordRoot=-1;
    techniqueDown.fill(false);bentString=-1;cc1=0;lastFret.fill(-99);lastAt.fill(never);releasedAt.fill(never);heldVelocity.fill(0);
    strumming=false;patternOrigin=never;lastStep=-1;pendingAt=never;pendingStep=-1;stopAt=never;
}

Command& Performer::add(Command::Kind kind,int offset) noexcept {
    // Past the end, the last slot is overwritten rather than anything allocated.
    auto& c=commands[size_t(std::min(count,maxCommands-1))];
    if(count<maxCommands)++count;
    c=Command{};c.kind=kind;c.offset=offset;return c;
}

void Performer::perform(const juce::MidiBuffer& midi,int samples,std::int64_t clock,std::int64_t seedClock,double rate,const Settings& s) noexcept {
    count=0;now=clock;
    if(int(s.overlap)!=lastOverlapSetting){overlap=s.overlap;lastOverlapSetting=int(s.overlap);}
    const int chordSamples=int(std::lround(double(s.chordMs)*rate*.001));
    std::array<Pending,maxStrings*2> batch{};int batched=0;
    const auto flush=[&]{
        if(batched==0)return;
        for(int i=0;i<batched;++i)companionOf[size_t(batch[size_t(i)].note)]=-1;
        play(batch.data(),batched,clock+batch[0].offset,seedClock+batch[0].offset,rate,s,Stroke{});batched=0;};
    // A new tuning, keyswitch octave or key map would send held notes' note-offs
    // to other pitches: let them go first.
    const int map=s.tuning*1024+s.keyBase*2+(s.fretMap?1:0);
    if(map!=keyMap){if(keyMap>=0)releaseAll(0);keyMap=map;}

    // STRUM: held notes are a chord, and the pattern's steps play it. Each step
    // lands after any MIDI at its sample, so a chord on the beat is whole when
    // its stroke comes. Playing, the steps are the host's sixteenths; stopped,
    // they count from the chord, once its notes have had the chord window to arrive.
    const bool patterned=patternLength(s.pattern)>0;
    if(!patterned){patternOrigin=pendingAt=never;if(stopAt!=never){stopStrings(0);stopAt=never;}}
    if(s.ppq>=0)patternOrigin=never;
    const double perStep=60./std::clamp(s.bpm,20.,999.)/4.*rate;
    const auto anyHeld=[&]{for(int k=0;k<128;++k)if(keyDown[size_t(k)])return true;return false;};
    int cursor=0;   // the steps before this sample have been played
    const auto runSteps=[&](int to){
        if(!patterned){cursor=std::max(cursor,to);return;}
        while(cursor<to){
            int at=-1;std::int64_t step=-1;
            if(s.ppq>=0){
                const double base=s.ppq*4.,k=std::ceil(base+double(cursor)/perStep-1e-6);
                at=int(std::lround((k-base)*perStep));step=std::int64_t(k);
            } else if(patternOrigin!=never){
                const double k=std::max(0.,std::ceil(double(clock+cursor-patternOrigin)/perStep-1e-9));
                at=int(patternOrigin+std::int64_t(std::llround(k*perStep))-clock);step=std::int64_t(k);
            }
            // A chord pressed just after a step still gets that step's stroke.
            if(pendingAt!=never&&pendingAt<clock+to&&(at<0||pendingAt-clock<=at)){
                const int when=std::max(cursor,int(pendingAt-clock));pendingAt=never;
                if(pendingStep!=lastStep){flush();patternStep(pendingStep,when,clock+when,seedClock+when,rate,s);lastStep=pendingStep;}
                cursor=when+1;continue;
            }
            if(at<0||at>=to)break;
            at=std::max(at,cursor);
            if(step!=lastStep){flush();patternStep(step,at,clock+at,seedClock+at,rate,s);lastStep=step;}
            cursor=at+1;
        }
        cursor=std::max(cursor,to);
    };
    const auto hold=[&](int pitch,int velocity,int offset){
        // A chord arriving before the last one's strings were due to stop: they ring into it.
        if(stopAt!=never){if(stopAt<=clock+offset)stopStrings(int(std::max<std::int64_t>(0,stopAt-clock)));stopAt=never;}
        const bool was=anyHeld();
        keyDown[size_t(pitch)]=true;heldVelocity[size_t(pitch)]=std::uint8_t(velocity);lastVelocity=velocity;
        if(was)return;
        if(s.ppq<0){patternOrigin=clock+offset+chordSamples;lastStep=-1;return;}
        const double position=s.ppq*4.+double(offset)/perStep,k=std::floor(position);
        if(std::int64_t(k)!=lastStep&&(position-k)*perStep+double(chordSamples)<.5*perStep){pendingAt=clock+offset+chordSamples;pendingStep=std::int64_t(k);}
    };
    const auto letGo=[&](int pitch,int offset){
        keyDown[size_t(pitch)]=false;
        if(anyHeld())return;
        // Strumming, a hand lets the last stroke ring into the change and
        // stops the strings on the next sixteenth only if no chord came.
        if(!sustain){
            if(!patterned)stopStrings(offset);
            else if(s.ppq>=0){const double position=s.ppq*4.+double(offset)/perStep;stopAt=clock+std::int64_t(std::llround((std::floor(position)+1.-s.ppq*4.)*perStep));}
            else stopAt=clock+offset+std::int64_t(std::llround(perStep));
        }
        patternOrigin=pendingAt=never;
    };

    for(const auto event:midi){
        const auto* d=event.data;const int offset=std::clamp(event.samplePosition,0,std::max(0,samples-1));
        if(event.numBytes<1)continue;
        const int status=d[0]&0xf0;
        const int a=event.numBytes>1?d[1]&0x7f:0,b=event.numBytes>2?d[2]&0x7f:0;
        const bool on=status==0x90&&b>0,off=status==0x80||(status==0x90&&b==0);
        // Techniques, at C7 and up. HAMMER and SLIDE IN shape the notes played
        // with them, in either order, as force keys do; the rest act at once.
        if((on||off)&&a>=keys::techniques&&a<keys::techniques+keys::techniqueCount){
            const int t=a-keys::techniques;
            if(t==keys::hammer||t==keys::slideIn){techniqueDown[size_t(t)]=on;continue;}
            runSteps(offset);flush();
            technique(t,on,b,offset,clock+offset,seedClock+offset,rate,s);
            continue;
        }
        // Note-ons close enough together are one chord: gathered, then placed together.
        if(on&&a>=s.keyBase+keys::zone){
            const int pitch=pitchOfKey(a,s);
            if(pitch<0||pitch>127)continue;
            if(patterned){runSteps(offset);hold(pitch,b,offset);continue;}
            if(batched>0&&(batched==int(batch.size())||offset-batch[0].offset>chordSamples))flush();
            batch[size_t(batched++)]={pitch,b,offset};continue;
        }
        // A force-string key held with a chord's notes, or just after them (a
        // DAW may play same-time events in either order), still places them.
        // So does a keyswitch or a pick-direction key at the very sample of
        // the notes waiting to be placed.
        const int key=a-s.keyBase;
        if(on&&key>=keys::forceString&&key<keys::forceString+maxStrings){control(key,b,true,offset,s);continue;}
        if(on&&key>=0&&key<keys::choke&&batched>0&&offset==batch[size_t(batched-1)].offset){control(key,b,true,offset,s);continue;}
        runSteps(offset);
        flush();
        if(on||off){
            if(a>=s.keyBase&&a<s.keyBase+keys::zone)control(key,b,on,offset,s);
            else if(off&&a>=s.keyBase+keys::zone){
                const int pitch=pitchOfKey(a,s);
                if(pitch>=0&&pitch<128){if(patterned)letGo(pitch,offset);else release(pitch,offset,rate,s);}
            }
        } else if(status==0xb0){
            if(a==64){
                const bool held=b>=64;
                if(sustain&&!held){
                    sustain=false;
                    for(int k=0;k<128;++k)if(sustained[size_t(k)]){sustained[size_t(k)]=false;if(!keyDown[size_t(k)])endNote(k,offset,rate,s);}
                    if(patterned&&!anyHeld())stopStrings(offset);
                }
                sustain=held;
            } else if(a==1){cc1=float(b)/127.f;add(Command::vibrato,offset).value=techniqueDown[size_t(keys::vibrato)]?std::max(cc1,.75f):cc1;}
            else if(a==2){muteDepth=float(b)/127.f;add(Command::mute,offset).value=muteDepth;}
            // A panic (all sound off, all notes off) sends no note-offs, so the
            // control keys it caught held (HAMMER, BEND, a forced string, a
            // momentary keyswitch) are let go too: held on, every note after it
            // came out hammered or on one string until that key was tapped.
            else if(a==120){
                add(Command::silence,offset);
                for(auto& st:strings)st={};
                keyString.fill(-1);sustained.fill(false);groupMask=0;companionOf.fill(-1);bentString=-1;stopAt=never;
                keyDown.fill(false);releaseControls();
            } else if(a==123){releaseAll(offset);releaseControls();}
        } else if(status==0xe0){
            const int value=a|(b<<7);
            add(Command::bend,offset).value=float(value-8192)/8192.f*float(std::clamp(s.bendRange,1,24));
        }
    }
    flush();
    runSteps(samples);
    if(stopAt!=never&&stopAt<clock+samples){stopStrings(int(std::max<std::int64_t>(0,stopAt-clock)));stopAt=never;}
}

void Performer::control(int key,int velocity,bool down,int offset,const Settings& s) noexcept {
    if(key<keys::articulationKeys){
        const bool overlapKey=key>=keys::legato;
        if(down){
            if(s.latching){if(overlapKey)overlap=Overlap(key-keys::legato);else latchedArticulation=key;}
            else{if(overlapKey)momentaryOverlap=key-keys::legato;else momentaryArticulation=key;}
        } else if(!s.latching){
            if(overlapKey&&momentaryOverlap==key-keys::legato)momentaryOverlap=-1;
            if(!overlapKey&&momentaryArticulation==key)momentaryArticulation=-1;
        }
        return;
    }
    if(key==keys::forceDown){forceDown=down;return;}
    if(key==keys::forceUp){forceUp=down;return;}
    if(key==keys::choke){
        if(!down)return;
        add(Command::choke,offset).velocity=float(std::max(velocity,40))/127.f;
        for(auto& st:strings)st={};
        keyString.fill(-1);groupMask=0;companionOf.fill(-1);bentString=-1;
        return;
    }
    if(key==keys::scrape){if(down)add(Command::scrape,offset).velocity=float(velocity)/127.f;return;}
    // Force string: 16 is string 8, 23 string 1.
    const int string=maxStrings-1-(key-keys::forceString);
    if(down)forceString=string;else if(forceString==string)forceString=-1;
}

void Performer::technique(int t,bool down,int velocity,int offset,std::int64_t clock,std::int64_t seedClock,double rate,const Settings& s) noexcept {
    techniqueDown[size_t(t)]=down;
    switch(t){
        case keys::bendHalf: case keys::bendWhole: bendLast(offset,rate,s);break;
        case keys::vibrato: add(Command::vibrato,offset).value=down?std::max(cc1,.75f):cc1;break;
        case keys::slideOut:{
            if(!down)break;
            // What rings falls away toward the nut, fading as it goes.
            const auto& tune=tuning(s.tuning);
            const float span=float(std::clamp(double(s.slideMs)*4.,180.,600.)*rate*.001);
            for(int i=0;i<maxStrings;++i){
                auto& st=strings[size_t(i)];if(st.note<0)continue;
                const int fret=st.note-tune.open[size_t(i)];
                auto& c=add(fret>=2?Command::slideOut:Command::release,offset);
                c.string=i;c.note=st.note;c.value=-float(std::min(fret,12));c.span=span;
                c.seed=hash(seedClock,st.note,i,11);
                if(st.key>=0&&keyString[size_t(st.key)]==i)keyString[size_t(st.key)]=-1;
                st={};
            }
            bentString=-1;
            break;}
        case keys::mutedDown: case keys::mutedUp: if(down)mutedStrum(t==keys::mutedUp,velocity,offset,clock,seedClock,rate,s);break;
        default: break;
    }
}

// The BEND keys bend the string of the last note played: up a half or a whole
// step while held, back down when let go. A new note bends in its turn.
void Performer::bendLast(int offset,double rate,const Settings& s) noexcept {
    const int target=techniqueDown[size_t(keys::bendWhole)]?2:techniqueDown[size_t(keys::bendHalf)]?1:0;
    int string=lastKey>=0?keyString[size_t(lastKey)]:-1;
    if(string<0&&lastKey>=0)for(int i=0;i<maxStrings;++i)if(strings[size_t(i)].note==lastKey){string=i;break;}
    const float span=float(double(std::max(10.f,s.bendTimeMs))*rate*.001);
    if(bentString>=0&&(target==0||bentString!=string)){
        auto& c=add(Command::bendString,offset);c.string=bentString;c.value=0;c.span=span*.8f;bentString=-1;
    }
    if(target>0&&string>=0){
        auto& c=add(Command::bendString,offset);c.string=string;c.value=float(target);c.span=span*(target==2?1.25f:1.f);
        bentString=string;
    }
}

// A muted strum: the left hand lies across the strings without pressing, the
// pick scratches them. On what rings, if anything does; else on the lowest six
// strings under the hand.
void Performer::mutedStrum(bool up,int velocity,int offset,std::int64_t clock,std::int64_t seedClock,double rate,const Settings& s) noexcept {
    const auto& t=tuning(s.tuning);
    std::array<Pending,maxStrings*2> notes{};std::array<int,maxStrings> chosen{};chosen.fill(-1);int n=0;
    for(int i=t.strings-1;i>=0;--i)if(strings[size_t(i)].note>=0&&strings[size_t(i)].key>=0){notes[size_t(n)]={strings[size_t(i)].note,velocity,offset};chosen[size_t(n++)]=i;}
    if(n==0){
        const int fret=std::clamp(int(std::lround(hand)),0,maxFret);
        for(int i=t.strings-1;i>=std::max(0,t.strings-6);--i){notes[size_t(n)]={t.open[size_t(i)]+fret,velocity,offset};chosen[size_t(n++)]=i;}
    }
    Stroke k;k.pattern=true;k.up=up?1:0;k.articulation=Dead;k.strumMs=s.strumMs*1.15f;k.strings=&chosen;
    play(notes.data(),n,clock,seedClock,rate,s,k);
}

// VELOCITY MODE's soft zones are palm mutes and dead notes: those are
// picked, never slid or hammered into or out of.
static bool mutedZone(int art,int velocity,const Settings& s) noexcept {return art==keys::velocityMode&&s.zones.zoneOf(velocity)<=3;}

bool Performer::overlapPlay(const Pending& p,std::int64_t clock,double rate,const Settings& s) noexcept {
    const auto mode=overlapMode();
    // HAMMER joins the note to the last one whether or not they overlap, while
    // its string still rings. FRETLESS glides to it, up to an octave, whether
    // the last is held or was let go less than 0.7 s ago.
    const bool hammer=techniqueDown[size_t(keys::hammer)];
    const bool fretless=mode==Overlap::Fretless&&!hammer;
    if(lastKey<0||p.note==lastKey||std::abs(p.note-lastKey)>(fretless?12:5))return false;
    const bool held=keyDown[size_t(lastKey)];
    if(!hammer&&!fretless&&(mode==Overlap::Repick||!held))return false;
    int string=keyString[size_t(lastKey)];
    if(string<0&&(hammer||fretless))for(int i=0;i<maxStrings;++i)if(strings[size_t(i)].note==lastKey){string=i;break;}
    if(string<0||strings[size_t(string)].note!=lastKey)return false;
    if(fretless&&!held&&(releasedAt[size_t(string)]==never||clock+p.offset-releasedAt[size_t(string)]>std::int64_t(.7*rate)))return false;
    if(forceString>=0&&forceString!=string)return false;   // the player chose another string
    const int art=articulationKey();
    if(art==keys::dead||mutedZone(art,p.velocity,s)||mutedZone(art,lastVelocity,s))return false;
    const int fret=p.note-tuning(s.tuning).open[size_t(string)];
    if(fret<0||fret>maxFret)return false;
    auto& c=add((mode==Overlap::Slide||fretless)&&!hammer?Command::slide:Command::legato,p.offset);
    c.string=string;c.note=p.note;c.fret=fret;c.up=p.note>lastKey;c.velocity=float(p.velocity)/127.f;c.hammer=hammer;c.fretless=fretless;
    auto& st=strings[size_t(string)];
    st.previousKey=held?lastKey:-1;st.note=p.note;st.key=p.note;releasedAt[size_t(string)]=never;
    keyString[size_t(p.note)]=std::int8_t(string);lastKey=p.note;lastVelocity=p.velocity;
    lastFret[size_t(string)]=fret;
    return true;
}

// A Slide or FRETLESS chord: played while the last one rings (or, on
// FRETLESS, just after it), it moves there as a hand slides a shape, each
// string gliding to its new note, none picked. CHORD's shape moves with its
// key; a chord of keys moves when it has as many notes, each on its string.
bool Performer::chordGlide(Pending* notes,int n,std::int64_t clock,double rate,const Settings& s) noexcept {
    const auto mode=overlapMode();
    if(techniqueDown[size_t(keys::hammer)]||(mode!=Overlap::Slide&&mode!=Overlap::Fretless))return false;
    const int art=articulationKey();
    if(chordCount<2||forceString>=0||art==keys::dead||mutedZone(art,notes[0].velocity,s)||mutedZone(art,lastVelocity,s))return false;
    const bool fretless=mode==Overlap::Fretless;
    const auto& t=tuning(s.tuning);
    std::array<int,maxStrings> target{};
    if(n==1){
        if(s.chord<=0||chordRoot<0)return false;
        for(int i=0;i<chordCount;++i)target[size_t(i)]=chordNote[size_t(i)]+notes[0].note-chordRoot;
    } else {
        if(n!=chordCount)return false;
        std::sort(notes,notes+n,[](const Pending& a,const Pending& b){return a.note<b.note;});
        std::array<int,maxStrings> order{};for(int i=0;i<n;++i)order[size_t(i)]=i;
        std::sort(order.begin(),order.begin()+n,[&](int a,int b){return chordNote[size_t(a)]<chordNote[size_t(b)];});
        for(int i=0;i<n;++i)target[size_t(order[size_t(i)])]=notes[i].note;
    }
    const std::int64_t at=clock+notes[0].offset;
    bool moves=false;
    for(int i=0;i<chordCount;++i){
        const int string=chordString[size_t(i)],from=chordNote[size_t(i)],to=target[size_t(i)],fret=to-t.open[size_t(string)];
        const auto& st=strings[size_t(string)];
        if(st.note!=from)return false;   // the string has moved on
        if(st.key<0&&!(fretless&&releasedAt[size_t(string)]!=never&&at-releasedAt[size_t(string)]<=std::int64_t(.7*rate)))return false;
        if(fret<0||fret>maxFret||std::abs(to-from)>(fretless?12:5))return false;
        moves=moves||to!=from;
    }
    if(!moves)return false;
    // The old notes give up their strings: letting their keys up ends nothing.
    for(int i=0;i<chordCount;++i){
        const int from=chordNote[size_t(i)];keyString[size_t(from)]=-1;
        if(companionOf[size_t(from)]>=0){companionOf[size_t(from)]=-1;keyDown[size_t(from)]=false;}
    }
    for(int i=0;i<n;++i)keyDown[size_t(notes[i].note)]=true;
    const float velocity=float(notes[0].velocity)/127.f;
    int top=-1,lowest=99;
    for(int i=0;i<chordCount;++i){
        const int string=chordString[size_t(i)],from=chordNote[size_t(i)],to=target[size_t(i)],fret=to-t.open[size_t(string)];
        if(to!=from){
            auto& c=add(Command::slide,notes[0].offset);
            c.string=string;c.note=to;c.fret=fret;c.up=to>from;c.velocity=velocity;c.fretless=fretless;
        }
        strings[size_t(string)]={to,to,-1};keyString[size_t(to)]=std::int8_t(string);releasedAt[size_t(string)]=never;
        lastFret[size_t(string)]=fret;lastAt[size_t(string)]=clock;
        if(n==1&&to!=notes[0].note){keyDown[size_t(to)]=true;companionOf[size_t(to)]=std::int8_t(notes[0].note);}
        chordNote[size_t(i)]=std::int8_t(to);top=std::max(top,to);
        if(fret>0)lowest=std::min(lowest,fret);
    }
    chordRoot=notes[0].note;lastKey=top;lastVelocity=notes[0].velocity;
    const int style=int(s.playstyle);
    if(style<int(Playstyle::Position1)&&lowest<99)hand=.65f*hand+.35f*float(lowest);
    return true;
}

// CHORD: a note played alone brings its shape's notes, on the strings above its
// own, where a hand would fret them. Returns the new count.
int Performer::shape(Pending* notes,int n,std::array<int,maxStrings>& chosen,const Tuning& t,const Settings& s,bool mark) noexcept {
    const auto root=notes[0];const int string=chosen[0];const int fret=root.note-t.open[size_t(string)];
    const auto place=[&](int note,int on){
        if(on<0||note>127||n>=maxStrings)return false;
        const int f=note-t.open[size_t(on)];if(f<0||f>maxFret)return false;
        if(mark&&keyDown[size_t(note)])return false;   // a key the player holds plays itself
        for(int i=0;i<n;++i)if(chosen[size_t(i)]==on||notes[i].note==note)return false;
        notes[n]={note,root.velocity,root.offset};chosen[size_t(n)]=on;++n;
        if(mark){companionOf[size_t(note)]=std::int8_t(root.note);keyDown[size_t(note)]=true;}
        return true;
    };
    switch(s.chord){
        case 1: place(root.note+7,string-1);break;
        case 2: place(root.note+7,string-1);place(root.note+12,string-2);break;
        case 3: place(root.note+12,string-2);break;
        default:{
            // A triad as a barre chord: on each string above, the chord tone
            // nearest the root's fret within the hand's reach.
            int third=4,fifth=7;
            if(s.chord==5)third=3;
            else if(s.chord==6){
                const int parent=scales[size_t(std::clamp(s.scale,0,int(scales.size())-1))].chordScale;
                third=scaleToneAbove(root.note,s.scaleRoot,parent,2)-root.note;fifth=scaleToneAbove(root.note,s.scaleRoot,parent,4)-root.note;
            }
            const int tones=1|(1<<(third%12))|(1<<(fifth%12));
            const std::array<int,5> reach=fret==0?std::array<int,5>{0,1,2,3,-1}:std::array<int,5>{fret,fret+1,fret+2,fret-1,fret+3};
            for(int on=string-1;on>=0&&on>string-6;--on)
                for(const int f:reach){
                    if(f<0||f>maxFret)continue;
                    const int note=t.open[size_t(on)]+f;
                    if((tones>>pitchClassAbove(note,root.note))&1){place(note,on);break;}
                }
        }
    }
    return n;
}

void Performer::play(Pending* notes,int n,std::int64_t clock,std::int64_t seedClock,double rate,const Settings& s,const Stroke& stroke) noexcept {
    if(n<=0)return;
    if(!stroke.pattern)for(int i=0;i<n;++i)keyDown[size_t(notes[i].note)]=true;
    const int chordSamples=int(std::lround(double(s.chordMs)*rate*.001));
    const bool inGroup=!stroke.pattern&&groupTime!=never&&clock>=groupTime&&clock-groupTime<=chordSamples;
    if(!stroke.pattern&&!inGroup&&(n>1||s.chord>0)&&chordGlide(notes,n,clock,rate,s))return;
    // A CHORD key makes a chord: one string of it never slides alone.
    if(!stroke.pattern&&!inGroup&&n==1&&!(s.chord>0&&chordCount>=2)&&overlapPlay(notes[0],clock,rate,s)){
        if(techniqueDown[size_t(keys::bendHalf)]||techniqueDown[size_t(keys::bendWhole)])bendLast(notes[0].offset,rate,s);
        return;
    }
    const int art=articulationKey();
    bool up;
    if(inGroup)up=groupUp;
    else{
        const std::int64_t reset=std::int64_t(double(s.resetMs)*rate*.001);
        if(stroke.up>=0)up=stroke.up==1;
        else if(forceDown)up=false;
        else if(forceUp)up=true;
        else up=lastPick==never||clock<lastPick||clock-lastPick>reset?false:!lastUp;
        lastUp=up;lastPick=clock;groupTime=clock;groupMask=0;groupUp=up;
    }
    const auto& t=tuning(s.tuning);
    std::array<int,maxStrings> chosen{};chosen.fill(-1);
    if(stroke.strings!=nullptr)chosen=*stroke.strings;   // in string order already
    else{
        std::sort(notes,notes+n,[](const Pending& a,const Pending& b){return a.note<b.note;});
        // More notes than strings: the highest cannot be played.
        for(int i=maxStrings;i<n;++i)if(!stroke.pattern){keyDown[size_t(notes[i].note)]=false;++rejected;}
        n=std::min(n,maxStrings);
        strumming=stroke.pattern;
        allocate(notes,n,t,s,chosen);
        strumming=false;
        if(n==1&&s.chord>0&&chosen[0]>=0)n=shape(notes,n,chosen,t,s,!stroke.pattern);
    }
    // Which of them this stroke catches: an upstroke the highest, a chug the
    // lowest, an arpeggio one.
    int placed=0;for(int i=0;i<n;++i)placed+=chosen[size_t(i)]>=0;
    int first=0,last=placed-1;
    if(stroke.top!=0)first=std::max(0,placed-(stroke.top>0?stroke.top:std::max(2,placed-placed/3)));
    if(stroke.bottom>0)last=std::min(last,stroke.bottom-1);
    if(stroke.only>=0&&placed>0)first=last=stroke.only%placed;
    // An upstroke the player asks for (PICK UP) catches a chord's top strings,
    // as a hand sweeping up does, not the bass.
    if(!stroke.pattern&&stroke.strings==nullptr&&forceUp&&!forceDown&&placed>=4&&stroke.top==0)first=placed>=5?2:1;
    const int sounding=std::max(0,last-first+1);
    // A chord picked at once: the pick crosses the strings in its direction,
    // and each string takes a little less of the stroke.
    const double strumMs=stroke.strumMs>=0?double(stroke.strumMs):double(s.strumMs);
    // STRUM is the time across six strings: a power chord's three take two
    // fifths of it, so chords sound strummed and chugs stay tight.
    const double strum=sounding>1?strumMs*rate*.001/5.:0.;
    const float share=1.f-.05f*float(std::max(0,sounding-1));
    const bool single=!stroke.pattern&&placed==1;
    int lowest=99,rank=-1;
    for(int i=0;i<n;++i){
        const auto& p=notes[i];const int string=chosen[size_t(i)];
        if(string<0){
            if(stroke.pattern)continue;
            keyDown[size_t(p.note)]=false;
            if(companionOf[size_t(p.note)]>=0)companionOf[size_t(p.note)]=-1;   // a shape note with no room: no warning
            else ++rejected;
            continue;
        }
        if(++rank<first||rank>last)continue;
        const int k=rank-first;
        const int fret=p.note-t.open[size_t(string)];
        const auto seed=hash(seedClock+(p.offset-notes[0].offset),p.note,string,1);
        Random random(seed);
        Articulation a=Open;bool soft=false;
        if(stroke.articulation>=0)a=Articulation(stroke.articulation);
        else switch(art){
            case keys::velocityMode:{
                constexpr std::array<Articulation,7> byZone{Dead,MuteTight,MuteMedium,MuteOpen,Open,Open,Pinch};
                const int zone=s.zones.zoneOf(p.velocity);a=byZone[size_t(zone)];soft=zone==4;break;}
            case keys::open: a=Open;soft=p.velocity<=s.zones.top[4];break;
            case keys::muteTight: a=MuteTight;break;
            case keys::muteMedium: a=MuteMedium;break;
            case keys::muteOpen: a=MuteOpen;break;
            case keys::dead: a=Dead;break;
            case keys::pinch: a=Pinch;break;
            case keys::natural: a=Natural;break;
            default: a=Open;soft=p.velocity<=s.zones.top[4];break;
        }
        // Across a strummed chord each string takes the pick a little
        // differently, the last ones a touch lighter as the stroke spends itself.
        // The root takes the pick hardest, so a power chord is its root with
        // the fifth and octave fused under it, not a fifth on top.
        const float root=sounding>1&&first==0?(k==0?1.1f:.93f):1.f;
        const float across=sounding>1?root*(1.f-.03f*float(k))*(1.f+.05f*(random.next()*2.f-1.f)):1.f;
        const int velocity=std::clamp(int(std::lround(float(p.velocity)*stroke.velocity*share*across+(random.next()*2.f-1.f)*s.humanVelocity*12.f)),1,127);
        auto& c=add(Command::start,p.offset);
        c.string=string;c.note=p.note;c.fret=fret;c.articulation=a;c.up=up;c.soft=soft;c.fretless=overlapMode()==Overlap::Fretless&&!stroke.pattern;
        c.velocity=float(velocity)/127.f;c.seed=seed;
        // Notes come low to high: a downstroke reaches them in that order.
        // The pick crosses the strings in an arc, never quite evenly.
        const double order=double(up?sounding-1-k:k)+(sounding>1?.3*(double(random.next())-.5):0.);
        c.delay=int(double(random.next()*s.humanTimingMs+stroke.lateMs)*rate*.001+strum*std::max(0.,order)*(1.25-.5*double(p.velocity)/127.));
        // CC2 replaces the zone's palm mute with a continuous one, open to tightest.
        if(muteDepth>=0&&a<=MuteTight&&stroke.articulation<0)c.muteDepth=muteDepth;
        if(single&&techniqueDown[size_t(keys::hammer)])c.hammer=true;
        if(!stroke.pattern&&techniqueDown[size_t(keys::slideIn)])c.slideIn=float(std::min(fret,3));
        // NOTE SCOOPS: a note picked alone sometimes starts a little flat and
        // bends into pitch, and now and then slides in from a fret or two below.
        if(single&&s.scoop>0&&!c.hammer&&c.slideIn<=0&&a!=Dead&&a!=Natural){
            Random scoop(hash(seedClock+(p.offset-notes[0].offset),p.note,string,23));
            if(scoop.next()<.7f*s.scoop){
                if(fret>=3&&scoop.next()<.3f*s.scoop)c.slideIn=scoop.next()<.6f?1.f:2.f;
                else c.scoop=.12f+.5f*s.scoop*scoop.next();
            }
        }
        // Fingers shifting along a wound string squeak on the way.
        if(!stroke.pattern&&k==0&&wound(t,string)&&lastAt[size_t(string)]!=never&&clock-lastAt[size_t(string)]<std::int64_t(.6*rate)){
            const int shift=std::abs(fret-lastFret[size_t(string)]);
            if(shift>=3&&fret>0)c.squeak=std::clamp(float(shift)/10.f,.25f,1.f);
        }
        lastFret[size_t(string)]=fret;lastAt[size_t(string)]=clock;releasedAt[size_t(string)]=never;
        auto& st=strings[size_t(string)];
        if(st.key>=0&&st.key!=p.note&&keyString[size_t(st.key)]==string)keyString[size_t(st.key)]=-1;
        // The same key struck again on another string: its one note-off can only
        // end one string, so the first strike lets go now rather than ring on
        // with nothing left that could ever release it.
        if(const int was=keyString[size_t(p.note)];stroke.strings==nullptr&&was>=0&&was!=string&&strings[size_t(was)].key==p.note){
            auto& r=add(Command::release,p.offset);r.string=was;r.note=p.note;r.delay=0;
            strings[size_t(was)].key=-1;strings[size_t(was)].previousKey=-1;releasedAt[size_t(was)]=now+p.offset;
        }
        // A muted strum's notes belong to no key.
        st={p.note,stroke.strings!=nullptr?-1:p.note,-1};
        if(stroke.strings==nullptr)keyString[size_t(p.note)]=std::int8_t(string);
        groupMask=std::uint8_t(groupMask|(1u<<string));
        if(stroke.strings==nullptr){lastKey=p.note;lastVelocity=p.velocity;}
        if(fret>0)lowest=std::min(lowest,fret);
    }
    if(!stroke.pattern&&stroke.strings==nullptr){
        if(!inGroup){chordCount=0;chordRoot=notes[0].note;}
        for(int i=0;i<n&&chordCount<maxStrings;++i)if(chosen[size_t(i)]>=0){chordString[size_t(chordCount)]=std::int8_t(chosen[size_t(i)]);chordNote[size_t(chordCount)]=std::int8_t(notes[i].note);++chordCount;}
    }
    const int style=int(s.playstyle);
    if(style>=int(Playstyle::Position1))hand=float(positionFret[size_t(style-int(Playstyle::Position1))]);
    else if(lowest<99)hand=.65f*hand+.35f*float(lowest);
    if(!stroke.pattern&&(techniqueDown[size_t(keys::bendHalf)]||techniqueDown[size_t(keys::bendWhole)]))bendLast(notes[0].offset,rate,s);
}

// STRUM: the pattern's step `step` (a sixteenth of the song while the host
// plays, or since the chord when it is stopped). A pattern of several bars
// plays the bar the host is in: bar 1 of the song is its first.
void Performer::patternStep(std::int64_t step,int offset,std::int64_t clock,std::int64_t seedClock,double rate,const Settings& s) noexcept {
    const int length=patternLength(s.pattern);if(length<=0)return;
    const std::int64_t bar=s.ppq>=0?std::int64_t(std::llround(s.barPpq*4.)):0,barNumber=s.ppq>=0?std::int64_t(std::llround(s.barPpq/4.)):0;
    const int index=int(((barNumber*16+step-bar)%length+length)%length);
    char c=strumPatterns[size_t(s.pattern)].steps[index];
    if(c=='?'){const float r=Random(hash(seedClock,int(step&0xffff),s.pattern,21)).next();c=r<.5f?'P':r<.72f?'D':'.';}
    if(c=='.')return;
    if(c=='-'){stopStrings(offset);return;}
    std::array<Pending,maxStrings*2> notes{};const int n=heldChord(notes.data(),offset);
    if(n==0)return;
    Stroke k;k.pattern=true;k.up=0;
    const int art=articulationKey();
    Random random(hash(seedClock,int(step&0xffff),s.pattern,9));
    switch(c){
        // A strumming hand takes 20 to 30 ms across a chord down, a little
        // less up; a pattern's stroke is never a block chord.
        case 'D': k.strumMs=std::max(s.strumMs*1.3f,8.f);break;
        case 'd': k.velocity=.8f;k.strumMs=std::max(s.strumMs*1.4f,8.f);break;
        case 'U': k.up=1;k.velocity=.86f;k.top=-1;k.strumMs=std::max(s.strumMs*1.05f,7.f);break;
        case 'u': k.up=1;k.velocity=.66f;k.top=-1;k.strumMs=std::max(s.strumMs*1.1f,7.f);break;
        case 'X': k.articulation=Dead;k.velocity=.95f;k.strumMs=s.strumMs*1.1f;break;
        case 'x': k.articulation=Dead;k.velocity=.72f;k.strumMs=s.strumMs*1.1f;break;
        case 'P': case 'p':
            // Palm muted, at the depth the keys choose; DEAD, PINCH and
            // HARMONIC play the stroke their way. OPEN and VELOCITY leave the
            // pattern's own medium mute.
            k.articulation=art==keys::muteTight?MuteTight:art==keys::muteOpen?MuteOpen:art==keys::dead?Dead:
                           art==keys::pinch?Pinch:art==keys::natural?Natural:MuteMedium;
            k.velocity=c=='P'?1.f:.84f;k.bottom=3;k.strumMs=s.strumMs*.7f;break;
        default:
            if(c<'1'||c>'9')return;
            k.only=c-'1';k.up=-1;k.velocity=.85f;break;
    }
    // A hand gives the beat a little more weight and the sixteenths between
    // a little less; no two strokes cross the strings at quite the same speed
    // or land quite on the grid.
    if(index%16==0)k.velocity*=1.08f;else if(index%4==0)k.velocity*=1.05f;else if(index%2==1)k.velocity*=.93f;
    k.velocity=std::min(1.f,k.velocity*(1.f+.05f*(random.next()*2.f-1.f)));
    if(k.strumMs>0)k.strumMs*=.85f+.3f*random.next();
    k.lateMs=3.5f*random.next()*random.next()+(k.up==1?1.5f:0.f);
    play(notes.data(),n,clock,seedClock,rate,s,k);
}

int Performer::heldChord(Pending* notes,int offset) const noexcept {
    int n=0;
    for(int k=0;k<128&&n<maxStrings;++k)if(keyDown[size_t(k)])notes[n++]={k,std::max(1,int(heldVelocity[size_t(k)])),offset};
    return n;
}

void Performer::stopStrings(int offset) noexcept {
    for(int i=0;i<maxStrings;++i)if(strings[size_t(i)].note>=0){auto& c=add(Command::release,offset);c.string=i;c.note=strings[size_t(i)].note;strings[size_t(i)]={};}
    keyString.fill(-1);
}

void Performer::releaseControls() noexcept {
    techniqueDown.fill(false);forceDown=forceUp=false;forceString=-1;momentaryArticulation=momentaryOverlap=-1;
}

void Performer::releaseAll(int offset) noexcept {
    for(int k=0;k<128;++k){keyDown[size_t(k)]=false;sustained[size_t(k)]=false;}
    for(int i=0;i<maxStrings;++i)if(strings[size_t(i)].note>=0){auto& c=add(Command::release,offset);c.string=i;c.note=strings[size_t(i)].note;strings[size_t(i)]={};}
    keyString.fill(-1);companionOf.fill(-1);patternOrigin=pendingAt=stopAt=never;
    if(bentString>=0){auto& c=add(Command::bendString,offset);c.string=bentString;c.value=0;c.span=1;bentString=-1;}
}

void Performer::release(int key,int offset,double rate,const Settings& s) noexcept {
    releaseKey(key,offset,rate,s);
    for(int k=0;k<128;++k)if(companionOf[size_t(k)]==key){companionOf[size_t(k)]=-1;releaseKey(k,offset,rate,s);}
}

void Performer::releaseKey(int key,int offset,double rate,const Settings& s) noexcept {
    keyDown[size_t(key)]=false;
    if(keyString[size_t(key)]<0)return;
    if(sustain){sustained[size_t(key)]=true;return;}
    endNote(key,offset,rate,s);
}

void Performer::endNote(int key,int offset,double rate,const Settings& s) noexcept {
    const int string=keyString[size_t(key)];keyString[size_t(key)]=-1;
    if(string<0)return;
    auto& st=strings[size_t(string)];
    if(st.note!=key)return;   // the string has moved on to another note
    // A trill: the legato note let go while the note it came from is held goes back to it.
    const int back=st.previousKey;
    if(back>=0&&keyDown[size_t(back)]&&overlapMode()!=Overlap::Repick){
        const int fret=back-tuning(s.tuning).open[size_t(string)];
        if(fret>=0&&fret<=maxFret){
            const bool fretless=overlapMode()==Overlap::Fretless;
            auto& c=add(overlapMode()==Overlap::Slide||fretless?Command::slide:Command::legato,offset);
            c.string=string;c.note=back;c.fret=fret;c.up=back>key;c.velocity=float(lastVelocity)/127.f;c.fretless=fretless;
            st.note=back;st.key=back;st.previousKey=-1;keyString[size_t(back)]=std::int8_t(string);lastKey=back;
            return;
        }
    }
    auto& c=add(Command::release,offset);
    c.string=string;c.note=key;c.delay=int(double(s.ringOutMs)*rate*.001);
    st.key=-1;st.previousKey=-1;releasedAt[size_t(string)]=now+offset+c.delay;
}

float Performer::cost(const int* notes,const int* chosen,int n,const Tuning& t,const Settings& s) const noexcept {
    float total=0;int lo=99,hi=-1,fretted=0;
    const int style=int(s.playstyle);
    const int target=style>=int(Playstyle::Position1)?positionFret[size_t(style-int(Playstyle::Position1))]:-1;
    for(int i=0;i<n;++i){
        const int string=chosen[i],fret=notes[i]-t.open[size_t(string)];
        if(fret>0){lo=std::min(lo,fret);hi=std::max(hi,fret);++fretted;}
        // Never cut a note the player is still holding if another string will do,
        // unless it is this same key struck again: that is re-picked where it rings.
        const auto& st=strings[size_t(string)];
        if(!strumming&&st.note>=0&&!(groupMask>>string&1))total+=st.key==notes[i]?0.f:st.key>=0&&keyDown[size_t(st.key)]?6.f:.4f;
        const float fromBottom=float(t.strings-1-string);   // 0 on the lowest string
        switch(s.playstyle){
            case Playstyle::Chug: total+=.45f*float(fret)+.9f*fromBottom;break;
            case Playstyle::Rhythm: total+=.12f*float(fret)+.3f*fromBottom;break;
            case Playstyle::Lead: total+=.25f*float(string)+(fret==0?.5f:0.f);break;
            default:{
                const int from=std::max(0,target-1),to=target+4;
                if(!(fret==0&&target==0)&&(fret<from||fret>to))total+=3.f*float(fret<from?from-fret:fret-to);
            }
        }
    }
    // FRETLESS: a line starts up the neck, with room to glide down as well as up.
    if(n==1&&!strumming&&overlapMode()==Overlap::Fretless){const int f=notes[0]-t.open[size_t(chosen[0])];total+=f<5?1.3f*float(5-f):f>14?.5f*float(f-14):0.f;}
    const float span=fretted>1?float(hi-lo):0.f;
    total+=span*.8f+(span>4?40.f*(span-4):0.f);
    const float position=fretted?float(lo):hand;
    if(s.playstyle==Playstyle::Rhythm)total+=.7f*std::abs(position-hand);
    if(s.playstyle==Playstyle::Lead)total+=std::abs(position-hand);
    return total;
}

void Performer::allocate(const Pending* notes,int n,const Tuning& t,const Settings& s,std::array<int,maxStrings>& out) noexcept {
    out.fill(-1);
    if(n<=0)return;
    std::array<int,maxStrings> pitch{};
    const int m=std::min(n,t.strings);
    for(int i=0;i<m;++i)pitch[size_t(i)]=notes[i].note;
    const auto fits=[&](int note,int string){const int f=note-t.open[size_t(string)];return f>=0&&f<=maxFret&&!(groupMask>>string&1);};
    // A held force-string key decides the lowest note's string when it can;
    // the rest of a chord is placed above it.
    int anchor=forceString>=0&&forceString<t.strings&&fits(pitch[0],forceString)?forceString:-1;
    if(n==1&&anchor>=0){out[0]=anchor;return;}
    // Low notes on low strings: string numbers fall as the notes rise, which
    // is how chords lie under the hand. Small enough to search exhaustively.
    std::array<int,maxStrings> chosen{},best{};float bestCost=1e30f;
    const auto search=[&](auto&& self,int i,int below)->void{
        if(i==m){const float c=cost(pitch.data(),chosen.data(),m,t,s);if(c<bestCost){bestCost=c;best=chosen;}return;}
        for(int string=below-1;string>=m-1-i;--string){
            if(!fits(pitch[size_t(i)],string)||(i==0&&anchor>=0&&string!=anchor))continue;
            chosen[size_t(i)]=string;self(self,i+1,string);
        }
    };
    search(search,0,t.strings);
    if(bestCost>=1e29f&&anchor>=0){anchor=-1;search(search,0,t.strings);}
    if(bestCost<1e29f){for(int i=0;i<m;++i)out[size_t(i)]=best[size_t(i)];return;}
    // No shape fits that way (unisons, or more notes than free strings): place
    // each note on its own best free string, and leave out what cannot be played.
    std::uint8_t used=groupMask;
    for(int i=0;i<m;++i){
        float bestOne=1e30f;int pick=-1;
        for(int string=0;string<t.strings;++string){
            const int f=pitch[size_t(i)]-t.open[size_t(string)];
            if(f<0||f>maxFret||(used>>string&1))continue;
            const int single=string;const float c=cost(&pitch[size_t(i)],&single,1,t,s);
            if(c<bestOne){bestOne=c;pick=string;}
        }
        if(pick>=0){out[size_t(i)]=pick;used=std::uint8_t(used|(1u<<pick));}
    }
}
}
