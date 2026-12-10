#include "build_r4b_card.h"
#include "playback.h"
extern "C" const Op1fCard card asm("op1f_card_tape_suite");
namespace tape {
static inline void barrier(){asm volatile("":::"memory");}
static volatile unsigned command,armed,consumed,published,nativeRun,available,period,underruns;
static volatile unsigned blockClock;
unsigned audioClock(){return blockClock;}
static unsigned stopClock,stopToken;
void studioStopPress(){
    unsigned now=blockClock;
    if(stopToken==command && now-stopClock<=345){requestStop();stopToken=0;}
    else{stopClock=now;stopToken=command;}
}
static volatile unsigned endSeq=~0u;
static unsigned producerCommand,seq,readErrors,pass;
struct Cue { LaunchTime timing; unsigned slot; };
struct TrackClock {
    unsigned remaining,visits,row,next;
    unsigned char jumps[Rows];
};
struct Transport {
    Playheads heads;
    unsigned nextRow,currentRow,barOffset,barFrames;
    unsigned char jumps[Rows];
    bool ended;
    Cue cues[Tracks];
    unsigned sharedTiming,independentMask;
    Sections sections;
    unsigned parked;
    TrackClock clocks[Tracks];
};
static Transport transport,checkpoints[QueueBlocks];
static unsigned checkpointSeq[QueueBlocks],checkpointToken[QueueBlocks];
// Only the display thread copies cursors. The audio thread reads complete packets.
static void copyTransport(Transport& to,const Transport& from){
    typedef unsigned Word __attribute__((may_alias));
    static_assert(sizeof(Transport)%sizeof(Word)==0,"whole-word cursor state");
    volatile Word* dst=(volatile Word*)&to;
    const Word* src=(const Word*)&from;
    unsigned bytes=from.independentMask?sizeof(Transport):__builtin_offsetof(Transport,clocks);
    for(unsigned i=0;i<bytes/sizeof(Word);++i)dst[i]=src[i];
}
static Playheads& heads=transport.heads;
static unsigned& nextRow=transport.nextRow;
static unsigned& currentRow=transport.currentRow;
static unsigned char (&jumps)[Rows]=transport.jumps;
static bool& ended=transport.ended;
struct Edit { bool set; Cue cue; unsigned pressed,token; };
static Edit edits[Tracks];
struct Packet {Stereo frames[BlockFrames];PlayDisplay display;};
static const Packet* volatile heardPacket;
static Packet ring[QueueBlocks][2];
static volatile unsigned readyBank[QueueBlocks];
struct Window {
    Stereo samples[SourceFrames] __attribute__((aligned(32)));
    unsigned page,failedPass;
    bool valid;
};
// Retain both sides of a clip that loops across a read-window boundary.
static Window windows[Tracks*2];
static unsigned windowTrack[Tracks*2], lastUse[Tracks*2], cacheClock, recent[Tracks];
static long long left[BlockFrames],right[BlockFrames];
static int limit(long long x){return x>2147483647LL?2147483647:x<(-2147483647LL-1)?(-2147483647-1):(int)x;}
static inline int addToMaster(int input,int sample){
#if defined(OP1F_HOST) && !defined(__bfin__)
    return limit((long long)input+sample);
#else
    int result;
    asm("%0 = %1 + %2 (S);" : "=d"(result) : "d"(input),"d"(sample) : "ASTAT");
    return result;
#endif
}
Owner requestedOwner(){return (Owner)(command&3);}
bool stockRunning(){return nativeRun!=0;}
bool audioAvailable(){return available!=0;}
static const Packet* lastPacket(){
    unsigned token=command;
    return (token&3) && token==armed?heardPacket:0;
}
const PlayDisplay* heardDisplay(){
    const Packet* p=lastPacket();
    return p?&p->display:0;
}
unsigned audioRow(){const Packet* p=lastPacket();return p?p->display.row:~0u;}
unsigned audioFaults(){return readErrors;}
unsigned outputUnderruns(){return underruns;}
void requestPlay(Owner who){
    if((who==Arranger || who==Launcher || who==Studio) && requestedOwner()==Stopped && !nativeRun && available)
        command=((command+4)&~3u)|who;
}
void requestStop(){command=(command+4)&~3u;}
unsigned nextAudioBlock(){return producerCommand==command?consumed:0;}
unsigned transportToken(){return command;}
// The producer normally runs ahead of the loudspeaker. Use the first unplayed
// packet's checkpoint for a gesture, including another cue already armed there.
static const Transport& upcoming(){
    unsigned n=consumed;
    return (int)(seq-n)>0?checkpoints[n&(QueueBlocks-1)]:transport;
}
unsigned currentLiveSlot(unsigned t){
    if(t>=Tracks || producerCommand!=command || requestedOwner()==Stopped)return Empty;
    if(edits[t].set && edits[t].cue.timing==Immediate)return edits[t].cue.slot;
    const Lane& lane=upcoming().heads.lanes[t];
    return lane.source==LiveClip?lane.slot:Empty;
}
unsigned scheduledLiveSlot(unsigned t){
    if(t>=Tracks || producerCommand!=command || requestedOwner()==Stopped)return Empty;
    if(edits[t].set)return edits[t].cue.slot;
    const Transport& s=upcoming();
    if(s.cues[t].timing!=Immediate)return s.cues[t].slot;
    return s.heads.lanes[t].source==LiveClip?s.heads.lanes[t].slot:Empty;
}
static Sections pendingSections,originalSections;
static unsigned pendingToken;
static bool launchVoice[Tracks];
static bool sectionsChanged;
static volatile unsigned lastPark;
unsigned sectionPark(){return lastPark;}
void clearSectionPark(){lastPark=0;}
static const Sections& activeSections(){
    static const Sections empty={};
    if(sectionsChanged && pendingToken==command)return pendingSections;
    return producerCommand==command?transport.sections:empty;
}
static unsigned reservedTracks(const Transport& state){
    unsigned mask=0;
    for(unsigned t=0;t<Tracks;++t)
        if(state.heads.lanes[t].source!=Silent || state.cues[t].timing!=Immediate ||
           (edits[t].set && edits[t].token==command && edits[t].cue.slot!=Empty))mask|=1u<<t;
    return mask;
}
static unsigned bitCount(unsigned mask){
    unsigned n=0;while(mask){mask&=mask-1;++n;}return n;
}
bool launchSection(const Catalog& c,unsigned t,unsigned slot,bool loop,bool stopOnly){
    const Clip* clip=c.get(t,slot);
    if(!clip || nativeRun || !available || tapeWritableByRecorder())return false;
    if(stopOnly && requestedOwner()==Stopped)return true;
    if(requestedOwner()==Stopped)requestPlay(Studio);
    if(requestedOwner()==Stopped)return false;
    if(producerCommand!=command && requestedOwner()!=Studio)return false;
    unsigned reserved=producerCommand==command?reservedTracks(upcoming()):0;
    Sections next=activeSections();
    if(!sectionsChanged || pendingToken!=command){
        originalSections=next;
        for(unsigned i=0;i<Tracks;++i)launchVoice[i]=false;
    }
    bool removed=false;
    if(stopOnly)for(unsigned i=0;i<Tracks;++i){
        Section& v=next.voices[i];
        if(v.stop==clip->stop && v.start==clip->start && v.track==t){
            v.stop=0;launchVoice[i]=false;removed=true;break;
        }
    }
    if(!removed){
        if(stopOnly)return true;
        if(!next.launch(t,slot,*clip,loop,bitCount(reserved)))return false;
        for(unsigned i=0;i<Tracks;++i){
            const Section& v=next.voices[i];
            if(v.stop==clip->stop && v.start==clip->start && v.track==t)launchVoice[i]=true;
        }
    }
    pendingSections=next;pendingToken=command;sectionsChanged=true;return true;
}
bool liveLaunch(const Catalog& c,unsigned t,unsigned slot,LaunchTime timing,unsigned pressed){
    if(requestedOwner()==Stopped || t>=Tracks)return false;
    if(slot!=Empty && !c.get(t,slot))return false;
    if(producerCommand==command && upcoming().heads.lanes[t].source==SongClip)return false;
    if(slot!=Empty && activeSections().count() && producerCommand==command &&
       bitCount(reservedTracks(upcoming())|(1u<<t))+activeSections().count()>Tracks)return false;
    edits[t].set=true;edits[t].token=command;edits[t].cue.slot=slot;edits[t].cue.timing=timing;
    edits[t].pressed=pressed==~0u?consumed:pressed;
    return true;
}
static void fire(const Catalog& c,unsigned track,unsigned slot){
    if(slot!=Empty){
        if(heads.lanes[track].source==Silent){
            unsigned active=transport.sections.count();
            for(unsigned t=0;t<Tracks;++t)if(heads.lanes[t].source!=Silent)++active;
            if(active>=Tracks)return;
        }
        heads.launch(c,track,slot);
    }
    else if(heads.lanes[track].source==LiveClip)heads.lanes[track].silence();
}
struct Sink {
    unsigned base,mute;
    bool discard;
    unsigned sounding;
    bool sharedCache;
    void span(unsigned t,unsigned dest,unsigned first,unsigned n){
        if(discard || (mute&(1u<<t)))return;
        sounding&=~(1u<<t); // A loop may issue multiple spans within this packet.
        unsigned end=dest+n;
        while(n){
            unsigned page=first&~(SourceFrames-1u),offset=first-page;
            unsigned run=SourceFrames-offset;if(run>n)run=n;
            unsigned way;
            if(!sharedCache){
                way=2*t+recent[t];
                if(windows[way].page!=page || windowTrack[way]!=t)way^=1;
                recent[t]=way&1;
            }else{
                way=0;
                for(unsigned k=0;k<Tracks*2;++k){
                    if(windowTrack[k]==t && windows[k].page==page){way=k;break;}
                    if(cacheClock-lastUse[k]>cacheClock-lastUse[way])way=k;
                }
                lastUse[way]=++cacheClock;
            }
            Window& w=windows[way];
            if(windowTrack[way]!=t || w.page!=page || (!w.valid && w.failedPass!=pass)){
                windowTrack[way]=t;w.page=page;w.valid=readTapeWindow(t,page,w.samples);
                if(!w.valid){w.failedPass=pass;++readErrors;}
            }
            if(w.valid){
                if(dest+run==end)sounding|=1u<<t;
                for(unsigned i=0;i<run;++i){
                    left[base+dest+i]+=w.samples[offset+i].left;
                    right[base+dest+i]+=w.samples[offset+i].right;
                }
            }
            n-=run;first+=run;dest+=run;
        }
    }
};
unsigned barLength(){
    unsigned p=period;
    if(!p)return 88200; // 4/4 at 120 BPM before the first tempo sample
    return ((p>>8)*3u)>>3; // period * 384 / 2^18
}
// Preserve fractional bar position when the tempo changes. The maximum bar
// length derived from period fits in 23 bits, including the doubled remainder.
static void updateBar(){
    unsigned length=barLength();
    if(!length)length=1;
    if(length==transport.barFrames)return;
    unsigned old=transport.barFrames,rem=0,scaled=0;
    if(old)for(int bit=23;bit>=0;--bit){
        scaled<<=1;
        rem=rem*2+((length&(1u<<bit))?transport.barOffset:0);
        while(rem>=old){rem-=old;++scaled;}
    }
    transport.barOffset=scaled;transport.barFrames=length;
}
static unsigned waitFrames(const Transport& s,unsigned t,LaunchTime timing){
    const Lane& lane=s.heads.lanes[t];
    if(timing==LoopEnd && lane.source==LiveClip)return lane.stop-lane.start-lane.offset;
    return s.barFrames-s.barOffset;
}
static void applyEdits(const Catalog& c,unsigned start){
    for(unsigned t=0;t<Tracks;++t){
        Edit& edit=edits[t];
        if(!edit.set)continue;
        edit.set=false;
        Cue cue=edit.cue;
        unsigned age=start-edit.pressed;
        if(cue.timing!=Immediate && age && (int)age>0){
            // A key can arrive before a boundary and reach the display just
            // after it. Use the first available sample in that case.
            unsigned slot=edit.pressed&(QueueBlocks-1);
            bool valid=checkpointSeq[slot]==edit.pressed && checkpointToken[slot]==producerCommand;
            unsigned left=valid?waitFrames(checkpoints[slot],t,cue.timing):0;
            if(age>=QueueBlocks || age*BlockFrames>=left)cue.timing=Immediate;
        }
        if(cue.timing==LoopEnd && heads.lanes[t].source!=LiveClip)cue.timing=NextBar;
        transport.cues[t]=cue;
        if(cue.timing==Immediate)fire(c,t,cue.slot);
    }
}
static unsigned followingRow(const Song& song,unsigned row,unsigned char* jumps){
    if(jumps[row]<song.repeats[row]){
        ++jumps[row];return song.loopTarget[row];
    }
    jumps[row]=0;return row+1;
}
// Clocks count down to the next independent boundary. heads.rowRemaining
// counts the shared span to that boundary, including across output packets.
static void enterIndependent(const Catalog& c,const Song& song){
    unsigned span=~0u,best=0;
    for(unsigned t=0;t<Tracks;++t){
        if(!(transport.independentMask&(1u<<t)))continue;
        TrackClock& clock=transport.clocks[t];
        Lane& lane=heads.lanes[t];
        if(!clock.remaining){
            if(clock.next>song.lastRow){
                if(lane.source==SongClip)lane.silence();
                continue;
            }
            clock.row=clock.next;
            clock.next=followingRow(song,clock.row,clock.jumps);
            ++clock.visits;
            unsigned slot=song.cells[clock.row][t];
            const Clip* clip=c.get(t,slot);
            if(clip){
                lane.bind(SongClip,slot,*clip);
                clock.remaining=lane.stop-lane.start-lane.offset;
            }else{
                if(lane.source==SongClip)lane.silence();
                clock.remaining=transport.barFrames;
            }
        }
        if(clock.visits>best){best=clock.visits;currentRow=clock.row;}
        if(clock.remaining<span)span=clock.remaining;
    }
    if(!best){ended=true;return;}
    heads.rowRemaining=span;
    for(unsigned t=0;t<Tracks;++t){
        TrackClock& clock=transport.clocks[t];
        if((transport.independentMask&(1u<<t)) && clock.remaining)clock.remaining-=span;
    }
}
static bool hasNextIndependentRow(const Song& song){
    for(unsigned t=0;t<Tracks;++t){
        const TrackClock& clock=transport.clocks[t];
        if((transport.independentMask&(1u<<t)) && (clock.remaining || clock.next<=song.lastRow))return true;
    }
    return false;
}
static void startIndependent(const Song& song,unsigned first){
    unsigned mask=0;
    for(unsigned t=0;t<Tracks;++t){
        TrackClock& clock=transport.clocks[t];
        for(unsigned r=0;r<Rows;++r){
            clock.jumps[r]=0;
            if(r<=song.lastRow && song.cells[r][t]!=Empty)mask|=1u<<t;
        }
        clock.row=clock.next=first;clock.remaining=clock.visits=0;
    }
    transport.independentMask=mask?mask:1; // memory-only or empty arrangement
}
static void prepare(const Catalog& c,const Song& song,unsigned mute,bool discard,Packet& out){
    for(unsigned i=0;i<BlockFrames;++i)left[i]=right[i]=0;
    updateBar();
    unsigned written=0;
    PlayDisplay& display=out.display;
    display.row=display.slots=~0u;
    for(unsigned t=0;t<Tracks;++t)display.rows[t]=255;
    while(written<BlockFrames && !ended){
        const unsigned sections=transport.sections.count();
        unsigned priorMask=0;
        if(sections)for(unsigned t=0;t<Tracks;++t)if(heads.lanes[t].source!=Silent)priorMask|=1u<<t;
        if(heads.owner==Arranger && !heads.rowRemaining){
            if(transport.independentMask){
                enterIndependent(c,song);
                if(ended)break;
            }else{
                if(nextRow>song.lastRow){ended=true;break;}
                currentRow=nextRow;
                unsigned bar=transport.barFrames;
                if(song.timing<Independent)transport.sharedTiming=song.timing;
                Duration policy=(Duration)transport.sharedTiming;
                heads.enterRow(c,song.cells[currentRow],policy,bar,bar*song.bars);
                nextRow=followingRow(song,currentRow,jumps);
            }
        }
        // Row assignments are resolved before a Donkey cue on the same sample.
        unsigned span=BlockFrames-written;
        unsigned toBar=transport.barFrames-transport.barOffset;
        if(toBar<span)span=toBar;
        for(unsigned t=0;t<Tracks;++t){
            Cue& cue=transport.cues[t];
            if(heads.lanes[t].source==SongClip)cue.timing=Immediate;
            if(cue.timing!=Immediate){
                unsigned wait=waitFrames(transport,t,cue.timing);
                if(wait<span)span=wait;
            }
        }
        // An arrangement can be edited while sections sound. Admit at most
        // the remaining lanes even if that edit fills a previously empty row.
        if(sections){
            unsigned occupied=sections;
            for(unsigned t=0;t<Tracks;++t)
                if((priorMask&(1u<<t)) && heads.lanes[t].source!=Silent)++occupied;
            for(unsigned t=0;t<Tracks;++t){
                if((priorMask&(1u<<t)) || heads.lanes[t].source==Silent)continue;
                if(occupied<Tracks)++occupied;else heads.lanes[t].silence();
            }
        }
        Sink sink={written,mute,discard,0,sections!=0};
        unsigned due=0;
        if(heads.owner==Arranger && heads.rowRemaining<span)span=heads.rowRemaining;
        for(unsigned t=0;t<Tracks;++t){
            const Cue& cue=transport.cues[t];
            if(cue.timing!=Immediate && span==waitFrames(transport,t,cue.timing))due|=1u<<t;
        }
        written+=heads.owner==Studio?span:heads.render(span,sink);
        unsigned primarySounding=sink.sounding;
        if(sections)transport.sections.render(span,sink,transport.parked);
        sink.sounding=primarySounding;
        if(heads.owner==Studio && !transport.sections.count())ended=true;
        if(!discard && (written==BlockFrames || !heads.rowRemaining)){
            display.row=heads.owner==Arranger?currentRow:~0u;
            display.slots=~0u;
            for(unsigned t=0;t<Tracks;++t){
                display.rows[t]=(transport.independentMask&(1u<<t))?transport.clocks[t].row:display.row;
                if(sink.sounding&(1u<<t)){
                    const Lane& lane=heads.lanes[t];
                    unsigned length=lane.stop-lane.start;
                    display.length[t]=length;
                    display.elapsed[t]=lane.offset?lane.offset:length; // Last sample just before a wrap.
                    unsigned shift=4*t;
                    display.slots=(display.slots&~(15u<<shift))|(heads.lanes[t].slot<<shift);
                }
            }
        }
        transport.barOffset+=span;
        if(transport.barOffset==transport.barFrames)transport.barOffset=0;
        for(unsigned t=0;due;++t,due>>=1)if(due&1){
            Cue& cue=transport.cues[t];fire(c,t,cue.slot);cue.timing=Immediate;
        }
        if(heads.owner==Arranger && !heads.rowRemaining)
            ended=transport.independentMask?!hasNextIndependentRow(song):nextRow>song.lastRow;
        if(ended && transport.sections.count()){
            // Finish the arrangement while independent Monkey sections keep sounding.
            heads.stop();heads.start(Studio);transport.independentMask=0;ended=false;
            for(unsigned t=0;t<Tracks;++t)transport.cues[t].timing=Immediate;
        }
    }
    display.parked=transport.parked;
    for(unsigned t=0;t<Tracks;++t)display.sectionMask[t]=0;
    for(unsigned i=0;i<Tracks;++i){
        const Section& v=transport.sections.voices[i];
        display.sectionTrack[i]=v.stop?v.track:Tracks;
        display.sectionCursor[i]=v.stop?v.position:0;
        if(v.stop){
            display.sectionMask[v.track]|=1u<<v.slot;
        }
    }
    if(written<BlockFrames)display.slots=~0u;
    if(!discard)for(unsigned i=0;i<BlockFrames;++i){out.frames[i].left=limit(left[i]);out.frames[i].right=limit(right[i]);}
}
void serviceAudio(const Catalog& c,const Song& song,const unsigned char* queued,unsigned firstRow,unsigned mute){
    available=op1f_stage(&card,1)!=0;
    unsigned token=command;
    Owner owner=(Owner)(token&3);
    if(owner==Stopped)return;
    if(!available || nativeRun || tapeWritableByRecorder()){requestStop();return;}
    if(producerCommand!=token){
        lastPark=0;
        if(owner==Arranger && firstRow>song.lastRow){requestStop();return;}
        armed=0;consumed=published=seq=0;endSeq=~0u;ended=false;
        transport.barOffset=transport.barFrames=0;updateBar();
        nextRow=firstRow;heardPacket=0;
        transport.independentMask=0;transport.sharedTiming=song.timing;
        if(owner==Arranger && song.timing==Independent)startIndependent(song,firstRow);
        readErrors=underruns=0;
        for(unsigned r=0;r<Rows;++r)jumps[r]=0;
        heads.stop();heads.start(owner);
        // A zero stop marks a free section; launch initializes its remaining fields.
        for(unsigned i=0;i<Tracks;++i)transport.sections.voices[i].stop=0;
        transport.parked=0;
        if(pendingToken!=token)sectionsChanged=false;
        for(unsigned t=0;t<Tracks;++t){
            if(edits[t].token!=token)edits[t].set=false;
            transport.cues[t].timing=Immediate;
            for(unsigned k=0;k<2;++k){windows[2*t+k].page=~0u;windows[2*t+k].valid=false;lastUse[2*t+k]=0;}
            if(owner==Launcher)heads.launch(c,t,queued[t]);
        }
        producerCommand=token;
    }
    ++pass;
    unsigned start=consumed,target=start+LeadBlocks;
    bool changed=false;
    for(unsigned t=0;t<Tracks;++t)changed|=edits[t].set;
    if(changed){
        if((int)(seq-start)>0){seq=start;copyTransport(transport,checkpoints[start&(QueueBlocks-1)]);}
        applyEdits(c,seq);
    }
    // Add each requested voice at the producer frontier. Queued packets keep
    // playing and existing voices retain their exact next sample positions.
    if(sectionsChanged && pendingToken==token){
        for(unsigned i=0;i<Tracks;++i){
            const Section& old=originalSections.voices[i];
            const Section& desired=pendingSections.voices[i];
            if(!old.stop || (old.track==desired.track && old.start==desired.start && old.stop==desired.stop))continue;
            for(unsigned j=0;j<Tracks;++j){
                Section& v=transport.sections.voices[j];
                if(v.track==old.track && v.start==old.start && v.stop==old.stop)v.stop=0;
            }
        }
        for(unsigned i=0;i<Tracks;++i)if(launchVoice[i]){
            const Section& v=pendingSections.voices[i];
            Clip clip={v.start,v.stop};
            transport.sections.launch(v.track,v.slot,clip,v.loop,bitCount(reservedTracks(transport)));
        }
        sectionsChanged=false;
        if(transport.sections.count()){ended=false;endSeq=~0u;}
    }
    // A long producer stall must not make the display replay unbounded history.
    if((int)(consumed-seq)>128){requestStop();return;}
    while((int)(target-seq)>0 && command==token && !ended){
        unsigned slot=seq&(QueueBlocks-1);
        copyTransport(checkpoints[slot],transport);
        checkpointSeq[slot]=seq;checkpointToken[slot]=token;
        unsigned bank=readyBank[slot]^1u;
        Packet& packet=ring[slot][bank];
        prepare(c,song,mute,(int)(consumed-seq)>0,packet);
        barrier();readyBank[slot]=bank;
        ++seq;barrier();if((int)(seq-published)>0)published=seq;
        if(ended)endSeq=seq;
    }
    if(command==token){barrier();armed=token;}
}
extern "C" void suite_process(const Op1fBlock*) asm("suite_process");
void suite_process(const Op1fBlock* b){
    if(!b || b->bytes<36 || b->frames!=BlockFrames || !b->left || !b->right)return;
    ++blockClock;nativeRun=b->playing;
    if(nativeRun)lastPark=0;period=b->period;
    unsigned token=command;
    if(!(token&3))return;
    if(nativeRun){requestStop();return;}
    if(token!=armed)return;
    unsigned index=consumed;
    if(endSeq!=~0u && (int)(index-endSeq)>=0){requestStop();return;}
    if((int)(published-index)>0){
        barrier();
        unsigned slot=index&(QueueBlocks-1);const Packet& p=ring[slot][readyBank[slot]];heardPacket=&p;
        if(p.display.parked)lastPark=p.display.parked;
        for(unsigned i=0;i<BlockFrames;++i){
            b->left[i]=addToMaster(b->left[i],p.frames[i].left);
            b->right[i]=addToMaster(b->right[i],p.frames[i].right);
        }
    }else {++underruns;heardPacket=0;}
    barrier();consumed=index+1;
}
}
