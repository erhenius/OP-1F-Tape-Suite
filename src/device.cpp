#include "build_r4b_card.h"
#include "playback.h"
using namespace tape;
extern "C" const Op1fCard card asm("op1f_card_tape_suite");
void refreshCatalog(Catalog&);
int selectedTapeTrack();
void paintCharacter(void*,unsigned,unsigned,unsigned,unsigned,bool,int);
// The freestanding pack imports no integer division runtime.
static unsigned quotient(unsigned n,unsigned d){
    if(n<d)return 0;
    unsigned bit=1,result=0;
    while(d<=n/2){d<<=1;bit<<=1;}
    while(bit){if(n>=d){n-=d;result|=bit;}d>>=1;bit>>=1;}
    return result;
}
#include "texture.h"
static Catalog catalog;
static Song song;
static char saved[Song::Encoded];
static bool loadPending=true,dirty,readOnly,saveError;
static int row,col,scene,track,sectionSlot;
static bool sectionLoop,launchSkipped;
static unsigned skipTime;
static int zoomLevel=4; // Open at 16 bars and retain the selected scale across views.
static unsigned char queue[Tracks];
enum { Monkey,Hacker,Donkey };
static volatile unsigned mode;
static unsigned transitionStart,lastScan;
static bool scanPending=true;
static bool visible,gestureActive;
static unsigned lastGesture,gestureKind;
static int lastTapLane=-1,lastTapSlot;
static unsigned lastTapClock,lastTapToken,hintTime,hintIndex;
static bool hintShown;
static bool withinDoubleTap(unsigned blocks){
    return blocks<=130u*44100u/(1000u*BlockFrames);
}
static int previousTapePosition,gaze=1;
static const unsigned bg=OP1F_COLOUR(16,21,24),fg=OP1F_COLOUR(235,232,218),
 dim=OP1F_COLOUR(105,119,124),edge=OP1F_COLOUR(54,73,80),cyan=OP1F_COLOUR(70,230,240),
 gold=OP1F_COLOUR(255,195,66),red=OP1F_COLOUR(255,100,103);
static const char* const names[]={"STUDIO MONKEY","HACKER MAN","DJ DONKEY"};
static const char* const memoryNames[]={"--","M1","M2"};
// One key-thread producer and one frame-thread consumer. No audio-thread input.
struct Event {unsigned key; int steps; unsigned pressBlock,token;};
static volatile Event events[64];
static volatile unsigned head,tail;
static inline void fence(){asm volatile("":::"memory");}
static void post(unsigned key,int steps){
    unsigned next=(head+1)&63;
    if(next==tail)return;
    events[head].key=key;events[head].steps=steps;events[head].token=transportToken();events[head].pressBlock=key==15?audioClock():nextAudioBlock();fence();head=next;
}
extern "C" int suite_input(const Op1fInput*) asm("suite_input");
int suite_input(const Op1fInput* e){
    if(e->bytes<40)return 0;
    // Transport keys may arrive on the audio thread. Publish a single word.
    if(e->what==OP1F_DOWN || e->what==OP1F_DOWN_SHIFT){
        if(e->key==35 && requestedOwner()!=Stopped){
            if(requestedOwner()==Studio)studioStopPress();else requestStop();
            return 1;
        }
        if(e->key==33 && requestedOwner()!=Stopped){requestStop();return 0;}
        if(e->key==34 && requestedOwner()!=Stopped)return 1;
        if(e->key==34 && e->mine && e->mode==2 && mode!=Monkey){
            if(!stockRunning() && (mode==Donkey || (!loadPending && !readOnly)))requestPlay(mode==Hacker?Arranger:Launcher);
            return 1;
        }
    }
    if(e->thread!=OP1F_KEY_THREAD || e->mode!=2)return 0;
    if(e->what==OP1F_UP)return 1;
    if(e->shift && e->key>=61 && e->key<=64)return 1;
    if(e->what==OP1F_DOWN_SHIFT && e->key>=54 && e->key<=57){
        if(e->key==57){
            if(!e->mine)return 0;
            op1f_page_close(&card);return 1;
        }
        if(!e->mine && !op1f_page_show(&card,0,OP1F_PAGE_STAYS))return 0;
        post(4,e->key-54);return 1;
    }
    if(!e->mine)return 0;
    if(e->what!=OP1F_TURN && e->key>=10 && e->key<=12 && requestedOwner()!=Stopped)requestStop();
    if(mode==Monkey && e->what==OP1F_TURN && e->key==0){
        clearSectionPark();
        return 0; // Native tape applies the scrub; the overview follows its position.
    }
    if(mode==Monkey){
        if(e->what==OP1F_DOWN && e->key==57){post(19,1);return 1;}
        if(e->what==OP1F_DOWN && (e->key==54 || e->key==55)){
            post(e->key==54?15:16,1);return 1;
        }
        if(e->what==OP1F_TURN && e->key==3){
            post(18,e->turn/1024);return 1;
        }
        if(e->key==56 && (e->what==OP1F_DOWN || e->what==OP1F_DOWN_SHIFT)){
            post(14,1);return 1;
        }
        return 0;
    }
    if(e->what==OP1F_TURN && e->key<4){
        post(e->key+(e->shift && mode==Hacker?10:0),e->turn/1024);return 1;
    }
    if((e->key>=61&&e->key<=64)||(e->key>=54&&e->key<=57)){
        if(e->key==54 && e->what==OP1F_DOWN)post(5,1);
        if(mode==Donkey && e->what==OP1F_DOWN && (e->key==55 || e->key==56))post(e->key==55?7:8,1);
        if(mode==Donkey && e->key==57 && e->what==OP1F_DOWN)post(6,1);
        
        return 1;
    }
    return 0;
}
extern "C" void suite_changed(unsigned,unsigned,unsigned) asm("suite_changed");
void suite_changed(unsigned where,unsigned which,unsigned how){
    if(where==OP1F_KEEP_TAPE && !which && (how==OP1F_KEPT_START || how==OP1F_KEPT_MADE || how==OP1F_KEPT_LOADED)){
        requestStop();monkey::trail.active=false;scanPending=true;loadPending=true;dirty=false;readOnly=false;saveError=false;
        tail=head;row=col=scene=track=0;
        for(int t=0;t<Tracks;++t)queue[t]=Empty;
    }
}
static void restore(){
    int got=op1f_value_get(&card,OP1F_KEEP_TAPE,0,"tape_suite_song",saved,sizeof saved);
    if(got==OP1F_NOT_NOW)return;
    song.clear();
    readOnly=got!=OP1F_NO_FILE && (got<0 || !song.decode(saved,(unsigned)got));
    song.updateEnd();loadPending=false;
}
static void persist(){
    if(!dirty || loadPending || readOnly)return;
    song.encode(saved);
    int status=op1f_value_set(&card,OP1F_KEEP_TAPE,0,"tape_suite_song",saved);
    if(status==0)dirty=false;
    saveError=status!=0 && status!=OP1F_NOT_NOW;
}
static void changeCell(unsigned column,int delta){
    if(readOnly||loadPending)return;
    unsigned char& value=song.cells[row][column];
    int next;
    if(column==Tracks)next=clamp((int)value+delta,0,2);
    else {
        int base=catalog.get(column,value)?value:-1;
        next=clamp(base+delta,-1,(int)catalog.count[column]-1);
        if(next<0)next=Empty;
    }
    if(next!=value){value=next;song.updateEnd();dirty=true;}
}
// A manual row turn temporarily browses the song. A fresh transport token
// or a blue click returns the viewport to the selected track's audible row.
static unsigned browseToken=~0u;
static int focusRow(const PlayDisplay& d){return col<Tracks?d.rows[col]:d.row;}
static void apply(unsigned key,int delta,unsigned ms,unsigned pressBlock,unsigned token){
    if(key!=15)lastTapLane=-1;
    if(mode==Monkey && key==19){
        hintIndex=hintShown && ms-hintTime<3500?(hintIndex+1)&3:0;
        hintShown=true;hintTime=ms;return;
    }
    if(mode==Monkey && (key==15 || key==16 || key==18)){
        int lane=selectedTapeTrack();
        if(key==16)sectionLoop=!sectionLoop;
        if(lane<0 || lane>=Tracks)return;
        sectionSlot=clamp(sectionSlot+(key==18?delta:0),0,catalog.count[lane]?catalog.count[lane]-1:0);
        if(key==15){
            bool twice=lane==lastTapLane && sectionSlot==lastTapSlot &&
                token==lastTapToken && withinDoubleTap(pressBlock-lastTapClock);
            launchSkipped=!launchSection(catalog,lane,sectionSlot,sectionLoop,twice);
            lastTapLane=twice || launchSkipped?-1:lane;lastTapSlot=sectionSlot;
            lastTapClock=pressBlock;lastTapToken=transportToken();skipTime=ms;
        }
        return;
    }
    if(key==14 && mode==Monkey){zoomLevel=zoomLevel?zoomLevel-1:4;return;}
    if(key==4){mode=delta;transitionStart=ms;gestureActive=false;return;}
    const int oldRow=row, oldCol=col, oldTrack=track, oldScene=scene;
    const unsigned oldCell=song.cells[row][col], oldMemory=song.cells[row][Tracks];
    const unsigned oldTarget=song.loopTarget[row], oldRepeats=song.repeats[row];
    const unsigned oldTiming=song.timing, oldBars=song.bars;
    bool launched=false;
    if(mode==Hacker){
        if(key==5){browseToken=~0u;return;}
        const PlayDisplay* playing=heardDisplay();
        if((key==1 || key==2 || key==3 || key==10 || key==11) &&
           browseToken!=transportToken() && playing && playing->row<Rows){
            row=focusRow(*playing);
            browseToken=transportToken();
        }
        if(key>=10 && key<=13 && !readOnly && !loadPending){
            if(key==10)song.loopTarget[row]=clamp(song.loopTarget[row]+delta,0,row);
            if(key==11)song.repeats[row]=clamp(song.repeats[row]+delta,0,15);
            if(key==12)song.timing=clamp(song.timing+delta,0,Independent);
            if(key==13)song.bars=clamp(song.bars+delta,1,64);
            if(key==11)song.updateEnd();
            dirty=true;
        }
        if(key==0)col=clamp(col+delta,0,Tracks);
        if(key==1)row=clamp(row+delta,0,Rows-1);
        if(key==2)changeCell(col,delta);
        if(key==3)changeCell(Tracks,delta);
    }
    if(mode==Donkey){
        if(key==0)track=clamp(track+delta,0,Tracks-1);
        if(key==1)scene=clamp(scene+delta,0,Slots-1);
        if(key>=5 && key<=8){
            bool wholeScene=key==6;
            LaunchTime timing=key==7?NextBar:key==8?LoopEnd:Immediate;
            bool running=(token&3)!=Stopped;
            if(running && token!=transportToken())return;
            for(int t=0;t<Tracks;++t){
                if(!wholeScene && t!=track)continue;
                bool assigned=catalog.get(t,scene)!=0;
                if(!wholeScene && !assigned)continue;
                unsigned prior=running?currentLiveSlot(t):queue[t];
                unsigned next=!assigned || (!wholeScene && prior==(unsigned)scene)?Empty:scene;
                if(running)launched|=liveLaunch(catalog,t,next,timing,pressBlock);
                else if(queue[t]!=next){queue[t]=next;launched=true;}
            }
        }
    }
    bool moved=oldRow!=row || oldCol!=col || oldTrack!=track || oldScene!=scene ||
        oldCell!=song.cells[row][col] || oldMemory!=song.cells[row][Tracks] ||
        oldTarget!=song.loopTarget[row] || oldRepeats!=song.repeats[row] ||
        oldTiming!=song.timing || oldBars!=song.bars;
    if((moved || launched) && (!gestureActive || ms-lastGesture>=220)){
        lastGesture=ms;gestureActive=true;
        gestureKind=launched?3:gestureKind==1?2:1;
    }
}
static void label(void* c,int x,int y,int t,int slot,unsigned color){
    char s[]={(char)('1'+t),digit(slot),0};
    op1f_paint_text(c,x,y,s,color,2);
}
static void line(void* c,int x,int y,int x2,int y2,unsigned colour){
    op1f_paint_line(c,x,y,x2,y2,1,colour);
}
static void outline(void* c,int x,int y,int w,int h,unsigned colour){
    line(c,x,y,x+w,y,colour);line(c,x,y+h,x+w,y+h,colour);
    line(c,x,y,x,y+h,colour);line(c,x+w,y,x+w,y+h,colour);
}
static void grid(void* c,unsigned mute){
    bool tracker=mode==Hacker;
    const PlayDisplay* playing=heardDisplay();
    bool running=tracker && playing && playing->row<Rows;
    bool following=running && browseToken!=transportToken();
    int editRow=following?focusRow(*playing):row;
    int first=tracker?(editRow&~7):(scene>7?7:0);
    const unsigned green=OP1F_COLOUR(130,236,163);
    for(int t=0;t<Tracks;++t){
        int x=25+34*t;bool muted=mute&(1u<<t);
        if(muted)op1f_paint_box(c,x-1,31,32,165,OP1F_COLOUR(24,27,29));
        char number[]={(char)('1'+t),0};op1f_paint_text(c,x+8,31,number,muted?dim:fg,1);
        if(running){
            unsigned r=playing->rows[t],slot=playing->slot(t);
            char live[]={digit(r>>4),digit(r),' ',slot==Empty?'-':(char)('1'+t),slot==Empty?'-':digit(slot),0};
            unsigned ink=muted?dim:green;
            op1f_paint_text(c,x,197,live,ink,1);
            if((int)r<first || (int)r>=first+8){
                bool above=(int)r<first;
                int tip=above?31:38,base=above?38:31;
                line(c,x+18,base,x+21,tip,ink);line(c,x+21,tip,x+24,base,ink);
            }
        }
        for(int i=0;i<8;++i){
            int y=46+i*19, index=first+i;
            int slot=tracker?song.cells[index][t]:index;
            bool exists=catalog.get(t,slot)!=0;
            if(!tracker)outline(c,x-1,y-2,30,17,muted?dim:edge);
            bool active=running && playing->rows[t]==index;
            if(active){
                unsigned heard=playing->slot(t);
                op1f_paint_box(c,x,y-1,28,16,muted?edge:OP1F_COLOUR(32,64,48));
                unsigned ink=muted?dim:(slot!=Empty && !exists && heard==Empty)?red:green;
                if(heard!=Empty)label(c,x+2,y,t,heard,ink);
                else op1f_paint_text(c,x+2,y,"--",ink,2);
            }else if(exists || (tracker && slot!=Empty)){
                unsigned colour=!exists?red:muted?dim:fg;
                if(!tracker && exists && !muted){
                    if(playing && playing->slot(t)==(unsigned)slot){
                        unsigned length=playing->length[t];
                        unsigned width=quotient(28*playing->elapsed[t]+length-1,length);
                        op1f_paint_box(c,x,y-1,width,16,OP1F_COLOUR(27,89,61));
                        line(c,x,y+14,x+width-1,y+14,green);
                        colour=green;
                    }
                    else if((requestedOwner()==Stopped?queue[t]:scheduledLiveSlot(t))==(unsigned)slot)colour=gold;
                }
                label(c,x+2,y,t,slot,colour);
            }else if(tracker)op1f_paint_text(c,x+10,y+3,".",edge,1);
            if((tracker && t==col && index==editRow)||(!tracker && t==track && index==scene))
                outline(c,x-1,y-2,30,17,cyan);
        }
    }
    for(int i=0;i<8;++i){
        int n=first+i,y=47+19*i;char s[]={digit(n>>4),digit(n),0};
        op1f_paint_text(c,6,y+2,tracker?s:s+1,dim,1);
        if(tracker){
            if(n==editRow){
                line(c,0,y+1,4,y+5,cyan);line(c,4,y+5,0,y+9,cyan);
            }
            if(n==song.lastRow)line(c,6,y+14,320,y+14,red);
            if(song.repeats[n])op1f_paint_box(c,0,y+10,3,3,gold);
            if(running && n==(int)playing->row)op1f_paint_box(c,297,y-1,24,15,OP1F_COLOUR(32,64,48));
            op1f_paint_text(c,302,y+2,memoryNames[song.cells[n][Tracks]],gold,1);
            if(col==Tracks && editRow==n)outline(c,297,y-3,24,17,cyan);
        }
    }
    if(tracker)op1f_paint_text(c,300,31,"MEM",gold,1);
    if(tracker){
        char endLabel[]={'E','N','D',' ',digit(song.lastRow>>4),digit(song.lastRow),0};
        op1f_paint_text(c,256,8,endLabel,red,1);
        const char* policies[]={"SHORTEST","LONGEST","FIXED","M8"};
        op1f_paint_text(c,145,8,policies[song.timing],dim,1);
        char setting[]={'L',digit(song.loopTarget[editRow]>>4),digit(song.loopTarget[editRow]),'x','0',0,0};
        unsigned repeats=song.repeats[editRow];
        setting[4]=repeats<10?'0'+repeats:'1';
        if(repeats>=10)setting[5]='0'+repeats-10;
        op1f_paint_text(c,260,209,setting,gold,1);
        if(song.timing==2){
            unsigned b=song.bars;char len[]={(char)('0'+b/10),(char)('0'+b%10),'B',0};
            op1f_paint_text(c,207,8,len,gold,1);
        }
    }
    char cursor[]={'P','L','A','Y',' ','F','R','O','M',' ',digit(row>>4),digit(row),0};
    const char* status=tracker?(readOnly?"SONG FORMAT: READ ONLY":saveError?"SONG SAVE PENDING":following?"FOLLOW":running?"EDIT":row>song.lastRow?"CURSOR PAST END":cursor):"BLUE NOW  OCHRE BAR  GREY LOOP";
    op1f_paint_text(c,7,209,status,saveError||readOnly?red:dim,1);
}
int tapePosition64();
bool trackUnmuted(int);
static unsigned muteMask(){
    unsigned mute=0;
    for(int t=0;t<Tracks;++t)if(!trackUnmuted(t))mute|=1u<<t;
    return mute;
}
static void overview(void* c,unsigned mute,unsigned pos,int selected,bool shift){
    using namespace monkey;
    const View view(pos,barLength(),zoomLevel);
    const char* const scales[]={"1 BAR","2 BARS","4 BARS","8 BARS","16 BARS"};
    op1f_paint_text(c,83,30,scales[zoomLevel],dim,1);
    const unsigned liveRed=OP1F_COLOUR(255,54,76);
    if((unsigned)selected<Tracks){
        char target[]={'R','E','C',' ','T',(char)('1'+selected),0};
        if(trail.active){
            op1f_paint_box(c,6,30,7,7,liveRed);
            op1f_paint_box(c,384,13,5,8,liveRed);
            op1f_paint_box(c,382,15,9,4,liveRed);
            op1f_paint_text(c,397,14,"RECORDING",liveRed,1);
        }
        op1f_paint_text(c,trail.active?18:6,30,target,trail.active?liveRed:fg,1);
    }
    const PlayDisplay* heard=heardDisplay();
    ruler(c,view);
    loopRange(c,view,readTapeLoop(),shift);
    for(unsigned t=0;t<Tracks;++t){
        int y=FirstLane+Pitch*t;
        bool muted=(mute&(1u<<t))!=0;
        LaneImage& lane=lanes[t];
        if(!lane.matches(view,t,muted,catalog))lane.rebuild(view,t,muted,catalog);
        op1f_paint_block(c,Left,y,Width,Height,lane.pixels,Width,-1);
        for(unsigned j=0;j<lane.count;++j)if(lane.labels[j]>=0){
            char id[]={(char)('1'+t),digit(j),0};
            op1f_paint_text(c,Left+lane.labels[j]+3,y+4,id,muted?dim:bg,1);
        }
        for(unsigned j=0;j<catalog.count[t];++j){
            const Clip& clip=catalog.clips[t][j];
            if(clip.stop<=view.start || clip.start>=view.end)continue;
            int x=Left+view.x(clip.start),w=view.x(clip.stop)-view.x(clip.start);
            if(w<1)w=1;
            if(heard && (heard->sectionMask[t]&(1u<<j)))op1f_paint_box(c,x,y+Height-3,w,3,gold);
            if((int)t==selected && (int)j==sectionSlot){
                outline(c,x,y,w,Height-1,0);
                if(w>=3)outline(c,x+1,y+1,w-2,Height-3,0xffff);
                if(w>=5)outline(c,x+2,y+2,w-4,Height-5,0);
                else line(c,x,y-1,x+w,y-1,0xffff);
            }
        }
        if(heard)for(unsigned i=0;i<Tracks;++i){
            unsigned frame=heard->sectionCursor[i];
            if(heard->sectionTrack[i]!=t || frame<view.start || frame>=view.end)continue;
            int x=Left+view.x(frame);
            line(c,x-1,y+2,x-1,y+Height-3,0);
            line(c,x,y+2,x,y+Height-3,0xffff);
        }
        char number[]={(char)('1'+t),0};op1f_paint_text(c,6,y+4,number,muted?dim:fg,1);
        if((int)t==selected)outline(c,2,y,14,14,trail.active?liveRed:cyan);
        line(c,22,y+17,475,y+17,edge);
    }
    int head=Left+view.x(pos);
    int liveY=FirstLane+Pitch*trail.track;
    if(trail.active)drawTrail(c,view,liveY,head,catalog);
    line(c,head,62,head,222,fg);
    if(trail.active){
        op1f_paint_box(c,head,liveY-1,2,17,0xffff);
        line(c,head+2,liveY,head+2,liveY+14,liveRed);
    }
    for(int i=0;i<4;++i)line(c,head-3+i,58+i,head+3-i,58+i,trail.active?liveRed:fg);
}
extern "C" void suite_frame(const Op1fFrame*) asm("suite_frame");
void suite_frame(const Op1fFrame* f){
    if(f->bytes<40)return;
    if(loadPending)restore();
    if(f->disk){if(requestedOwner()!=Stopped)requestStop();visible=false;monkey::trail.active=false;tail=head;return;}
    int raw=tapePosition64();
    unsigned pos=raw<0?0:((unsigned)raw>>6);
    if(!stockRunning() && requestedOwner()==Stopped && sectionPark())pos=sectionPark();
    int selected=selectedTapeTrack();
    bool wasRecording=monkey::trail.active;
    monkey::trail.observe(tapeWritableByRecorder(),selected,pos,f->ms);
    if(wasRecording && !monkey::trail.active)scanPending=true;
    if(f->page!=&card || f->mode!=2){
        visible=false;tail=head;persist();
        if(requestedOwner()!=Stopped){
            if(f->ms-lastScan>=100){refreshCatalog(catalog);lastScan=f->ms;}
            serviceAudio(catalog,song,queue,row,muteMask());
        }
        return;
    }
    if(!visible){transitionStart=f->ms;visible=true;}
    if(scanPending || f->ms-lastScan>=100 || f->ms==transitionStart){
        refreshCatalog(catalog);lastScan=f->ms;scanPending=false;
    }
    while(tail!=head){
        unsigned i=tail;fence();unsigned key=events[i].key;int delta=events[i].steps;unsigned pressBlock=events[i].pressBlock,token=events[i].token;
        fence();tail=(i+1)&63;apply(key,delta,f->ms,pressBlock,token);
    }
    unsigned mute=muteMask();
    serviceAudio(catalog,song,queue,row,mute);
    persist();
    if(!f->canvas)return;
    unsigned ms=f->ms-transitionStart,phase=ms<600?0:ms<700?1:ms<800?2:ms<850?3:4;
    void* c=f->canvas;
    op1f_paint_box(c,0,0,480,224,bg);
    if(phase){
        op1f_paint_text(c,6,7,names[mode],fg,2);
        if(mode==Monkey)overview(c,mute,pos,selected,f->shift!=0);else grid(c,mute);
        const char* owner=requestedOwner()==Arranger?"MAN PLAY":requestedOwner()==Launcher?"DJ PLAY":stockRunning()?"TAPE PLAY":"";
        if(mode!=Monkey || !monkey::trail.active)op1f_paint_text(c,410,8,owner,gold,1);
        if(mode!=Monkey && !audioAvailable())op1f_paint_text(c,374,209,"AUDIO OFF",red,1);
        if(audioFaults() || outputUnderruns()){
            unsigned io=audioFaults(),late=outputUnderruns();
            char counters[]={'I','O',' ',digit(io>>8),digit(io>>4),digit(io),' ',
                             'L','A','T','E',' ',digit(late>>8),digit(late>>4),digit(late),0};
            op1f_paint_text(c,383,209,counters,red,1);
        }
        if(mode==Hacker && requestedOwner()==Arranger && audioRow()<Rows){
            char now[]={digit(audioRow()>>4),digit(audioRow()),0};
            op1f_paint_text(c,350,8,now,cyan,1);
        }
    }
    bool playing=mode==Monkey?stockRunning():mode==Hacker?requestedOwner()==Arranger:requestedOwner()!=Stopped;
    if(mode==Monkey){
        int pos=tapePosition64();
        if(playing && pos!=previousTapePosition)gaze=pos>previousTapePosition?1:-1;
        previousTapePosition=pos;
    }
    unsigned age=f->ms-lastGesture;
    unsigned gesture=gestureActive && age<220?gestureKind:0;
    paintCharacter(c,mode,phase,f->ms,gesture,playing,gaze);
    if(phase && mode==Monkey){
        if(!monkey::trail.active){
            const char* const tips[]={"K1 TAP / 2x STOP","K2 PUSH LOOP / 1x","K3 PUSH ZOOM","K4 TURN SECTION"};
            const char* tip=hintShown && f->ms-hintTime<3500?tips[hintIndex]:"K4 PUSH: HELP";
            op1f_paint_text(c,345,17,tip,dim,1);
        }
        op1f_paint_box(c,343,26,137,16,bg);
        op1f_paint_text(c,345,30,(requestedOwner()==Studio || requestedOwner()==Stopped)?"CONTROL":"VIEW",cyan,1);
        op1f_paint_text(c,410,30,launchSkipped && f->ms-skipTime<900?"SKIPPED":sectionLoop?"LOOP":"1x",gold,1);
    }
}
