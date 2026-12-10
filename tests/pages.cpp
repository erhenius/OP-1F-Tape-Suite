#include "../src/device.cpp"
#include "../src/catalog.cpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>
const Op1fCard card={};
static Store model;
static char document[Song::Encoded];

static unsigned saveCalls,failNext,blocks;
static bool opened,recording;
static int position=64000;
static tape::TapeLoop nativeLoop={};
static unsigned loopPixels[480];
tape::TapeLoop tape::readTapeLoop(){return nativeLoop;}
static unsigned playing,tapeReads,recColour,poseHash,laneHash[Tracks],laneBlits,ticks,trailWidth;
static unsigned clockPeriod=60211200;
static bool recordStatus;
static unsigned cellWidth[Tracks][8];
static char firstBar[12],zoomText[12];
static char endLabel[8],cursorLabel[24],liveLabels[Tracks][6],topRow[3];
static unsigned silentCells;
extern "C" void suite_process(const Op1fBlock*) asm("suite_process");
static int stereoL[64],stereoR[64];
static void sound(){
    memset(stereoL,0,sizeof stereoL);memset(stereoR,0,sizeof stereoR);
    Op1fBlock b={};b.bytes=36;b.frames=64;b.left=stereoL;b.right=stereoR;b.period=clockPeriod;b.playing=playing;suite_process(&b);
}
static int transport(unsigned key){
    Op1fInput e={};e.bytes=40;e.key=key;e.mine=opened;e.mode=2;e.what=OP1F_DOWN;e.thread=0;
    return suite_input(&e);
}
void refreshCatalog(Catalog& target){readCatalog(target,&model);}
static int selected=0;
int selectedTapeTrack(){return selected;}
int tapePosition64(){return position;}
bool trackUnmuted(int t){return t!=1;}
void op1f_paint_box(void*,int x,int y,int w,int h,unsigned ink){
    if(mode==Donkey && ink==OP1F_COLOUR(27,89,61) && h==16)
        cellWidth[(x-25)/34][(y-45)/19]=w;
    if(y<=54 && y+h>54)for(int col=x;col<x+w;++col)loopPixels[col]=ink;
}
void op1f_paint_line(void*,int x,int y,int x2,int y2,int,unsigned ink){
    if(y==54 && y2==54)for(int col=x;col<=x2;++col)loopPixels[col]=ink;
    if(mode==Monkey && x==x2 && (y==52 || y==57) && y2==62)++ticks;
}
static char recordLabel[7];
int op1f_paint_text(void*,int x,int y,const char* s,unsigned color,int){
    if(mode==Hacker){
        if(y==197 && x>=25 && x<25+34*Tracks)strcpy(liveLabels[(x-25)/34],s);
        if(y==49 && x==6)strcpy(topRow,s);
        if(x==27+7*34 && !strcmp(s,"--"))++silentCells;
    }
    if(mode==Monkey && x==83 && y==30)strcpy(zoomText,s);
    if(mode==Monkey && x==monkey::Left+3 && y==45)strcpy(firstBar,s);
    if(mode==Monkey && !strcmp(s,"RECORDING"))recordStatus=true;
    if((x==6 || x==18) && y==30 && strncmp(s,"REC T",5)==0){strcpy(recordLabel,s);recColour=color;}
    if(x==256 && y==8)strcpy(endLabel,s);
    if(x==7 && y==209 && mode==Hacker)strcpy(cursorLabel,s);
    return 0;
}
void op1f_paint_block(void*,int x,int y,int w,int h,const unsigned short* data,int stride,int key){
    assert(data && w<=stride && x>=0 && y>=0 && x+w<=480 && y+h<=224);
    if(key==-1 && stride==16 && h==monkey::Height){
        assert(y==monkey::FirstLane+monkey::Pitch*selected);trailWidth+=w;return;
    }
    bool lane=x==monkey::Left && w==monkey::Width && h==monkey::Height && key==-1;
    unsigned hash=5381;
    for(int row=0;row<h;++row)for(int col=0;col<w;++col)hash=hash*33+data[row*stride+col];
    if(lane){++laneBlits;laneHash[(y-monkey::FirstLane)/monkey::Pitch]=hash;}
    else{++blocks;poseHash=hash;}
}
int op1f_page_show(const Op1fCard*,void*,unsigned){opened=true;return 1;}
void op1f_page_close(const Op1fCard*){opened=false;}
int op1f_value_get(const Op1fCard*,unsigned,unsigned,const char*,char* out,unsigned room){
    if(!document[0])return OP1F_NO_FILE;
    assert(strlen(document)+1<=room);memcpy(out,document,strlen(document)+1);return strlen(document);
}
int op1f_value_set(const Op1fCard*,unsigned,unsigned,const char*,const char* value){
    ++saveCalls;
    if(failNext){--failNext;return OP1F_NOT_NOW;}
    strcpy(document,value);return 0;
}
static void tick(unsigned time,bool shift=false){
    memset(cellWidth,0,sizeof cellWidth);memset(liveLabels,0,sizeof liveLabels);silentCells=0;ticks=laneBlits=trailWidth=0;recordStatus=false;
    Op1fFrame f={};f.bytes=40;f.ms=time;f.shift=shift;f.mode=2;f.page=opened?&card:0;f.canvas=&model;
    suite_frame(&f);
}
static int input(unsigned what,unsigned key,int turns=0,bool shift=false){
    Op1fInput e={};e.bytes=40;e.thread=OP1F_KEY_THREAD;e.mine=opened;e.mode=2;e.key=key;
    e.what=what;e.shift=shift || what==OP1F_DOWN_SHIFT;e.turn=1024*turns;return suite_input(&e);
}
static void checkLoopRuler(){
    using namespace monkey;
    const int bar=88200,in=Left+28,out=Left+224,mid=in+9;
    for(unsigned key=45;key<=47;++key){
        assert(!transport(key)); // Physical number keys go directly to stock.
        assert(!input(OP1F_DOWN_SHIFT,key));
    }
    assert(input(OP1F_TURN,3,1) && input(OP1F_TURN,3,-1));
    nativeLoop.in=bar/4;nativeLoop.out=bar*2;nativeLoop.set=true;
    tick(908);
    assert(loopPixels[in-2]==loopInInk && loopPixels[in]==backdrop);
    assert(loopPixels[out]==loopOutInk && loopPixels[mid]==loopLineInk);
    tick(908,true);assert(loopPixels[in]==loopInInk && loopPixels[out]==backdrop);
    nativeLoop.set=false;tick(908);
    assert(loopPixels[in-2]==loopInInk && loopPixels[out]==idleOutInk && loopPixels[mid]==idleLineInk);
    nativeLoop.set=true;nativeLoop.rolling=true;tick(908,true);
    assert(loopPixels[in]==backdrop && loopPixels[in-2]==loopInInk && loopPixels[out]==bg && loopPixels[mid]==bg);
    nativeLoop.engaged=true;tick(908);assert(loopPixels[out]==loopOutInk && loopPixels[mid]==loopLineInk);
    nativeLoop.out=nativeLoop.in;nativeLoop.set=false;tick(908);
    assert(loopPixels[in-2]==loopInInk && loopPixels[mid]==bg && loopPixels[out]==bg);
    nativeLoop.out=bar*9;nativeLoop.set=true;position=bar*4*64;tick(908);
    assert(loopPixels[Left]==loopLineInk && loopPixels[Left+Width]==loopLineInk);
    position=bar*8*64;tick(908);assert(loopPixels[Left]==loopLineInk && loopPixels[Left+112]==loopOutInk);
    nativeLoop.out=bar*2;tick(908);assert(loopPixels[Left]==bg);
    position=64000;nativeLoop.in=bar*2+1;tick(908);assert(loopPixels[out]==bg);
    nativeLoop.in=nativeLoop.out=0;nativeLoop.set=nativeLoop.rolling=nativeLoop.engaged=false;
}
static void checkMonkeyZoom(){
    using namespace monkey;
    const unsigned bar=88200;
    position=(5*bar+bar/2)*64;
    assert(!input(OP1F_TURN,2,1) && !input(OP1F_TURN,2,1,true));
    unsigned reads=tapeReads;
    nativeLoop.in=5*bar+bar/4;nativeLoop.out=5*bar+3*bar/4;nativeLoop.set=true;
    for(int i=0;i<2;++i)assert(input(OP1F_DOWN,56));
    tick(908);
    assert(!strcmp(zoomText,"1 BAR") && ticks==5 && !strcmp(firstBar,"06"));
    assert(loopPixels[Left+112-2]==loopInInk && loopPixels[Left+336]==loopOutInk);
    assert(lanes[0].start==5*bar && lanes[0].bars==1);
    // Quarter ticks, cache and page bounds must follow every scale.
    for(int level=4;level>=1;--level){
        assert(input(OP1F_DOWN,56));tick(908);
        unsigned bars=1u<<level;assert(ticks==bars*4+1 && lanes[0].bars==bars);
        View v(position>>6,bar,level);
        assert(v.start==(5/bars)*bars*bar && v.end==v.start+bars*bar);
        assert(v.x(v.start+bar)==(int)(Width/bars));
        assert(loopPixels[Left+v.x(nativeLoop.out)]==loopOutInk);
    }
    assert(input(OP1F_DOWN,56));tick(908);assert(!strcmp(zoomText,"1 BAR"));
    View last(LastFrame,bar,0);
    assert(last.pixelsFor(LastFrame)==(unsigned)(((unsigned long long)LastFrame*Width)/bar));
    for(unsigned i=0;i<3;++i)assert(input(OP1F_DOWN,56));
    selected=2;recording=true;position=bar*64;tick(908);position+=4410*64;tick(930);
    assert(trailWidth==6);
    assert(input(OP1F_DOWN,56));tick(930);assert(trailWidth==12 && monkey::trail.anchor==bar);
    for(int i=0;i<4;++i)assert(input(OP1F_DOWN,56));recording=false;position=64000;tick(930);
    assert(!strcmp(zoomText,"4 BARS") && reads==tapeReads);
    nativeLoop.in=nativeLoop.out=0;nativeLoop.set=false;
}
int main(){
    for(int t=0;t<Tracks;++t)for(int slot=0;slot<15;++slot){
        int id=511-(15*t+slot);Record& r=model.records[id];r.track=t;r.start=2000*slot;r.stop=r.start+1800;
        model.present[id/16]|=1u<<(id%16);
    }
    suite_changed(OP1F_KEEP_TAPE,0,OP1F_KEPT_START);
    assert(input(OP1F_DOWN_SHIFT,54));tick(50);
    assert(catalog.count[7]==15 && catalog.clips[0][11].start==22000);
    assert(zoomLevel==4);assert(input(OP1F_DOWN,56));assert(input(OP1F_DOWN,56));tick(650);tick(750);tick(850);tick(900);assert(blocks==5);
    for(selected=0;selected<Tracks;++selected){tick(901+selected);assert(recordLabel[5]=='1'+selected);}
    assert(laneBlits==8 && ticks==17 && !strcmp(firstBar,"01"));
    assert(monkey::lanes[1].muted && laneHash[1]!=laneHash[0]);
    unsigned initial=laneHash[0];
    checkLoopRuler();
    checkMonkeyZoom();
    selected=1;recording=true;tick(909);
    assert(recColour==OP1F_COLOUR(255,54,76) && !strcmp(recordLabel,"REC T2"));
    assert(recordStatus && trailWidth==1 && monkey::trail.anchor==1000);
    position+=4096*64;tick(950);assert(recordStatus && trailWidth>5);
    recording=false;tick(951);assert(!recordStatus && !trailWidth && laneHash[0]==initial);
    position=352800*64;tick(952);assert(!strcmp(firstBar,"05") && laneHash[0]!=initial);
    clockPeriod=30105600;sound();tick(953);assert(!strcmp(firstBar,"09"));
    clockPeriod=60211200;sound();position=64000;tick(954);
    assert(!strcmp(firstBar,"01") && laneHash[0]==initial && !tapeReads);
    monkey::Trail probe={};probe.observe(true,2,9000,10);probe.observe(true,2,8000,30);
    assert(probe.anchor==9000 && probe.direction==-1);
    probe.observe(true,2,7000,50);assert(probe.anchor==9000);
    probe.observe(true,3,6500,60);assert(probe.anchor==6500);
    probe.observe(true,3,235000,70);assert(probe.anchor==235000);
    probe.observe(false,3,235000,80);assert(!probe.active);
    // The paint callback receives different actual mascot pixels in the final page.
    playing=1;sound();position+=200;tick(1024);unsigned neutral=poseHash;
    position+=200;tick(1152);assert(poseHash!=neutral && !tapeReads);
    position-=500;tick(1536);assert(poseHash!=neutral);
    playing=0;sound();
    selected=-1;recordLabel[0]=0;tick(1934);assert(!recordLabel[0]);
    assert(input(OP1F_DOWN,4)==0); // Regular tape hold still belongs to the unit.
    assert(input(OP1F_DOWN_SHIFT,55));tick(2024);assert(mode==Hacker);
    tick(2624);tick(2724);tick(2824);tick(2874);
    failNext=1;assert(input(OP1F_TURN,2,12));tick(3024);assert(dirty && !document[0]);
    tick(3025);assert(!dirty && !!document[0]);
    assert(song.cells[0][0]==11);char original[Song::Encoded];strcpy(original,document);
    model.present[(511-11)/16]&=~(1u<<((511-11)%16));tick(3224);
    assert(catalog.clips[0][11].start==24000); // label 1B follows replacement content
    for(int slot=10;slot<15;++slot){int id=511-slot;model.present[id/16]&=~(1u<<(id%16));}
    tick(3424);assert(!catalog.get(0,11) && song.cells[0][0]==11 && strcmp(document,original)==0);
    // A row-09 clip extends END, and playing starts at the ochre cursor.
    assert(input(OP1F_TURN,1,9));assert(input(OP1F_TURN,2,2));tick(3425);
    assert(song.lastRow==9 && !strcmp(endLabel,"END 09") && !strcmp(cursorLabel,"PLAY FROM 09"));
    assert(transport(34));tick(3426);sound();assert(audioRow()==9 && stereoL[0]==2100);
    tick(3584);unsigned hackerPose=poseHash;tick(3712);assert(poseHash!=hackerPose);
    assert(transport(35));sound();
    assert(input(OP1F_TURN,2,-2));tick(3724);assert(song.lastRow==0 && !strcmp(cursorLabel,"CURSOR PAST END"));
    assert(transport(34));tick(3725);assert(requestedOwner()==Stopped);
    assert(input(OP1F_TURN,1,-9));tick(3726);
    assert(input(OP1F_DOWN_SHIFT,56));tick(4498);assert(mode==Donkey);
    tick(5098);tick(5198);tick(5298);tick(5348);
    assert(input(OP1F_DOWN,54));tick(5448);assert(queue[0]==0 && !cellWidth[0][0]);
    // Transport arrives on the base's non-key thread. Switch pages mid-song.
    assert(transport(34));tick(5449);sound();assert(stereoL[3]==103 && stereoR[3]==-103);
    unsigned donkeyPose=poseHash;tick(5632);assert(poseHash!=donkeyPose && cellWidth[0][0]==1);
    assert(input(OP1F_TURN,1,1));assert(input(OP1F_DOWN,55));tick(5633);
    assert(scheduledLiveSlot(0)==1 && currentLiveSlot(0)==0 && cellWidth[0][0]==1 && !cellWidth[0][1]);
    assert(input(OP1F_DOWN,56));tick(5634);assert(scheduledLiveSlot(0)==1);
    assert(input(OP1F_DOWN,54));tick(5635);sound();assert(stereoL[3]==2103);
    tick(5636);assert(!cellWidth[0][0] && cellWidth[0][1]==1);
    assert(input(OP1F_DOWN_SHIFT,54));tick(5706);assert(mode==Monkey);
    sound();assert(stereoL[3]==2167 && requestedOwner()==Launcher);
    assert(transport(35));sound();assert(!stereoL[3] && requestedOwner()==Stopped);
    assert(!transport(34)); // Monkey delegates Play to native tape.
    assert(input(OP1F_DOWN_SHIFT,55));tick(5707);assert(mode==Hacker);
    song.cells[0][0]=0;
    assert(transport(34));tick(5708);sound();assert(stereoL[3]==103 && requestedOwner()==Arranger);
    assert(transport(35));sound();
    model.records[511].stop=77;model.records[511-30].stop=1057;
    song.clear();
    for(unsigned n=0;n<12;++n)song.cells[n][0]=song.cells[n][1]=song.cells[n][2]=0;
    song.updateEnd();
    assert(input(OP1F_TURN,2,3,true));tick(7000);
    Song persisted;assert(persisted.decode(document,strlen(document)) && persisted.timing==Independent);
    assert(transport(34));tick(7001);
    for(unsigned n=0;n<11;++n){sound();tick(7002+n);}
    assert(!strcmp(liveLabels[0],"09 10") && !strcmp(liveLabels[1],"00 --"));
    assert(!strcmp(liveLabels[2],"00 30") && !strcmp(liveLabels[7],"09 --"));
    assert(!strcmp(topRow,"08") && silentCells && !strcmp(cursorLabel,"FOLLOW"));
    assert(input(OP1F_TURN,0,2));tick(7014);assert(!strcmp(topRow,"00"));
    assert(input(OP1F_TURN,1,16));tick(7015);
    assert(!strcmp(topRow,"10") && !strcmp(liveLabels[0],"09 10") && !strcmp(cursorLabel,"EDIT"));
    assert(input(OP1F_DOWN,54));tick(7016);assert(!strcmp(topRow,"00") && !strcmp(cursorLabel,"FOLLOW"));
    assert(transport(35));sound();tick(7017);assert(!liveLabels[0][0]);

    document[0]=0;suite_changed(OP1F_KEEP_TAPE,0,OP1F_KEPT_MADE);tick(7804);
    assert(song.cells[0][0]==Empty && queue[0]==Empty);
    strcpy(document,original);suite_changed(OP1F_KEEP_TAPE,0,OP1F_KEPT_LOADED);tick(7904);
    assert(song.cells[0][0]==11 && !readOnly);
    strcpy(document,"\"unknown version\"");suite_changed(OP1F_KEEP_TAPE,0,OP1F_KEPT_LOADED);tick(8004);
    assert(readOnly && strcmp(document,"\"unknown version\"")==0);
    assert(input(OP1F_DOWN_SHIFT,54));tick(8100);
    selected=0;
    assert(input(OP1F_DOWN,55)); // Loop.
    assert(input(OP1F_DOWN,54));tick(8101);sound();
    assert(requestedOwner()==Studio && heardDisplay()->sectionMask[0]==1);
    assert(input(OP1F_TURN,3,1));assert(input(OP1F_DOWN,54));tick(8102);
    for(int n=0;n<=LeadBlocks;++n){sound();tick(8102); }
    assert(heardDisplay()->sectionMask[0]==3);
    assert(withinDoubleTap(89) && !withinDoubleTap(90));
    for(unsigned n=0;n<90;++n){sound();tick(8102);}
    assert(input(OP1F_DOWN,54));tick(8102); // Outside the window: restart B.
    for(int n=0;n<=LeadBlocks;++n){sound();tick(8102);}
    assert(heardDisplay()->sectionMask[0]==3);
    assert(input(OP1F_DOWN,54));tick(8102);
    for(int n=0;n<=LeadBlocks;++n){sound();tick(8102);}
    assert(heardDisplay()->sectionMask[0]==1);
    assert(!input(OP1F_TURN,0,1));
    assert(input(OP1F_DOWN_SHIFT,56));tick(8103);
    assert(mode==Donkey && requestedOwner()==Studio);
    assert(transport(35) && requestedOwner()==Studio);
    assert(transport(35) && requestedOwner()==Stopped);
    assert(input(OP1F_DOWN_SHIFT,54));tick(8104);
    assert(input(OP1F_TURN,3,-1));assert(input(OP1F_DOWN,55)); // One-shot.
    assert(input(OP1F_DOWN,54));tick(8105);
    for(unsigned n=0;n<4;++n){sound();tick(8106+n);}
    assert(requestedOwner()==Stopped && sectionPark()==77);
    assert(!input(OP1F_TURN,0,-1) && sectionPark()==0);
    assert(input(OP1F_DOWN_SHIFT,57) && !opened);
    puts("Device callbacks passed with a simulated tape store: three pages, settled character animation, cached neon patterns without audio reads, tempo ruler, native loop gestures and marker states, recording trail and muted recording target, cursor start, automatic END, all three cue controls, independent cursors across pages, audible/silent cells and per-tape save/reload.");
}
int op1f_stage(const Op1fCard*,unsigned){return 1;}
namespace tape {
bool tapeWritableByRecorder(){return recording;}
bool readTapeWindow(unsigned t,unsigned first,Stereo* dst){
    ++tapeReads;
    for(unsigned i=0;i<SourceFrames;++i){int v=100+first+i+t;dst[i].left=v;dst[i].right=-v;}
    return true;
}
}
