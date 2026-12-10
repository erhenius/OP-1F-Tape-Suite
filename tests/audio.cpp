// Runs the shipping producer, scheduler and audio callback using deterministic
// stereo tape windows. No generated tone is present in the device build.
#include "../src/playback.cpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>
const Op1fCard card={};
int op1f_stage(const Op1fCard*,unsigned index){assert(index==1);return 1;}
using namespace tape;
static bool inAudio=false;
static int failedTrack=-1;
static unsigned reads,interruptRead=~0u;
static int native;
static unsigned tempoPeriod=60211200;
static unsigned peak;
static unsigned cycles(){unsigned v;asm volatile("%0 = CYCLES;" : "=d"(v) : : "memory");return v;}
static int l[64],r[64];
static unsigned first[Tracks];
static void block(int baseline=0){
    for(int i=0;i<64;++i)l[i]=r[i]=baseline;
    Op1fBlock b={};b.bytes=36;b.frames=64;b.left=l;b.right=r;b.period=tempoPeriod;b.playing=native;
    inAudio=true;unsigned begin=cycles();suite_process(&b);unsigned elapsed=cycles()-begin;inAudio=false;
    if(elapsed>peak)peak=elapsed;
}
namespace tape {
bool tapeWritableByRecorder(){return false;}
bool readTapeWindow(unsigned track,unsigned from,Stereo* out){
    assert(!inAudio && !(from%SourceFrames));
    ++reads;
    if(reads==interruptRead)block();
    if((int)track==failedTrack)return false;
    for(unsigned i=0;i<SourceFrames;++i){
        out[i].left=(track+1)*10000+from+i;out[i].right=-out[i].left-17;
    }
    return true;
}
}
static Catalog c;
static Song song;
static unsigned char queue[Tracks];
static void pump(unsigned mute=0){serviceAudio(c,song,queue,song.firstRow,mute);}
static void start(Owner who){requestStop();block();pump();requestPlay(who);pump();}
static void expectSample(unsigned frame,unsigned mask,int bias){
    for(unsigned i=0;i<64;++i){
        int a=bias,b=bias;
        for(unsigned t=0;t<Tracks;++t)if(mask&(1u<<t)){
            const Clip& clip=c.clips[t][0];
            int value=(t+1)*10000+first[t]+(frame+i)%(clip.stop-clip.start);
            a+=value;b-=value+17;
        }
        assert(l[i]==a && r[i]==b);
    }
}
int main(){
    unsigned config;asm volatile("%0 = SYSCFG;" : "=d"(config));config|=2;
    asm volatile("SYSCFG = %0;" : : "d"(config) : "memory");
    song.clear();
    for(unsigned t=0;t<Tracks;++t){
        first[t]=t*32768+16327; // eight unrelated chunks, each begins near a chunk edge
        c.add(t,first[t],first[t]+4001+t*97);
        song.cells[0][t]=0;queue[t]=0;
    }
    block();start(Launcher);
    for(unsigned n=0;n<170;++n){
        if(n%11==0)pump();
        block(19);expectSample(64*n,255,19);
        const PlayDisplay* heard=heardDisplay();
        assert(heard);
        for(unsigned t=0;t<Tracks;++t){
            unsigned len=4001+t*97;
            assert(heard->slot(t)==0 && heard->length[t]==len);
            assert(heard->elapsed[t]==1+(n*64+63)%len);
        }
    }
    assert(reads>8 && !outputUnderruns());
    start(Launcher);
    unsigned before=outputUnderruns();
    for(unsigned n=0;n<LeadBlocks+3;++n)block(77);
    assert(!heardDisplay() && outputUnderruns()==before+3 && l[0]==77 && r[63]==77);
    pump();block(77);expectSample((LeadBlocks+3)*64,255,77);
    // Producer yields midway through a read. No stale or partially filled packet.
    interruptRead=reads+1;
    for(unsigned i=0;i<80;++i){pump();block();}
    assert(reads>=interruptRead);
    failedTrack=6;start(Launcher);block();expectSample(0,255^(1u<<6),0);assert(audioFaults());
    failedTrack=-1;
    requestStop();block(410);assert(l[17]==410 && r[31]==410);
    start(Launcher);native=1;block(57);assert(requestedOwner()==Stopped && l[3]==57);
    native=0;block();
    // A one-row marker with two additional repeats plays exactly three passes.
    c.clear();first[0]=400;c.add(0,400,410);
    song.clear();song.cells[0][0]=0;song.lastRow=0;song.repeats[0]=2;
    start(Arranger);block();
    for(int i=0;i<64;++i){
        int value=i<30?10400+i%10:0;assert(l[i]==value && r[i]==(i<30?-value-17:0));
    }
    block(21);assert(requestedOwner()==Stopped && l[0]==21);
    // Donkey joins a silent arrangement track and is preempted by a later row.
    c.clear();c.add(0,0,2048);c.add(1,5000,5140);c.add(1,7000,7160);
    song.clear();song.lastRow=1;song.cells[0][0]=0;song.cells[1][1]=1;
    start(Arranger);liveLaunch(c,1,0);
    for(unsigned n=0;n<35;++n){
        if(n%8==0)pump();
        block();
        if(n==19)assert(l[0]==10000+1216+25000+1216%140);
        if(n==32)assert(l[0]==27000); // row 1 starts exactly after 2048 frames
    }
    c.clear();first[0]=2047;c.add(0,2047,2049);unsigned priorReads=reads;
    start(Launcher);
    for(unsigned n=0;n<60;++n){pump();block();expectSample(n*64,1,0);}
    assert(reads==priorReads+2);
    pump();block(2147483640);assert(l[20]==2147483647);
    block(-2147483640);assert(r[20]==(-2147483647-1));
    // 1500 frames per bar; both boundaries land inside prepared 64-frame packets.
    // The press is just 92 frames ahead of the downbeat with 19 packets queued.
    tempoPeriod=500*2048;
    c.clear();song.clear();
    for(unsigned t=0;t<Tracks;++t)queue[t]=Empty;
    c.add(0,100,2031);c.add(0,4000,4700);
    c.add(1,8000,9537);c.add(1,11000,11900);
    c.add(2,15000,15800);
    queue[0]=queue[1]=0;
    start(Launcher);
    for(unsigned n=0;n<36;++n){
        pump();
        if(n==22){
            unsigned press=nextAudioBlock();
            assert(liveLaunch(c,0,1,NextBar,press));
            assert(liveLaunch(c,1,1,LoopEnd,press));
            assert(liveLaunch(c,2,0,LoopEnd,press)); // silent lane uses the bar
            pump();assert(scheduledLiveSlot(0)==1 && currentLiveSlot(0)==0);
        }
        block();
        const PlayDisplay* heard=heardDisplay();assert(heard);
        unsigned last=n*64+63;
        assert(heard->slot(0)==(last<1500?0:1) && heard->elapsed[0]==1+(last<1500?last:(last-1500)%700));
        assert(heard->slot(1)==(last<1537?0:1) && heard->elapsed[1]==1+(last<1537?last:(last-1537)%900));
        for(unsigned i=0;i<64;++i){
            unsigned f=64*n+i;
            int a=f<1500?10100+f%1931:14000+(f-1500)%700;
            int b=f<1537?28000+f%1537:31000+(f-1537)%900;
            int d=f<1500?0:45000+(f-1500)%800;
            assert(l[i]==a+b+d && r[i]==-a-b-d-(d?51:34));
        }
    }
    start(Launcher);pump();block();
    liveLaunch(c,0,1,NextBar);pump();
    liveLaunch(c,0,1,Immediate);pump();block();
    assert(l[0]==14000+28000+64);
    // A delayed display callback handles a pre-bar press just after the boundary.
    start(Launcher);
    for(int n=0;n<23;++n){pump();block();}
    unsigned pressed=nextAudioBlock();block();
    liveLaunch(c,0,1,NextBar,pressed);pump();block();assert(l[0]==14000+28000+1536);
    // T1 spans nine rows before T2 finishes its first. Check every stereo
    // sample and derive the expected display independently at the packet tail.
    c.clear();song.clear();song.timing=Independent;song.lastRow=11;
    c.add(0,100,177);c.add(1,2000,3057);c.add(2,4500,4587);
    for(unsigned row=0;row<12;++row){
        song.cells[row][0]=row==9?Empty:0;
        song.cells[row][1]=0;
    }
    start(Arranger);const PlayDisplay* view;
    assert(!heardDisplay()); // the producer has already rendered ahead
    for(unsigned n=0;n<38;++n){
        pump();block();
        for(unsigned i=0;i<64;++i){
            unsigned frame=n*64+i;
            bool quiet=frame>=693 && frame<2193;
            bool finished=frame>=2347;
            int a=quiet || finished?0:10100+(frame<693?frame:frame-2193)%77;
            int b=22000+frame%1057;
            assert(l[i]==a+b && r[i]==-a-b-(a?34:17));
        }
        unsigned f=n*64+63;
        unsigned drum=f<693?f/77:f<2193?9:f<2270?10:11;
        assert((view=heardDisplay()) && view->rows[0]==drum && view->rows[1]==f/1057);
        assert(view->slot(0)==((f>=693 && f<2193)||f>=2347?Empty:0));
        assert(view->slot(1)==0 && view->slot(7)==Empty);
        if(f<2347)assert(view->row==drum);
    }

    // Repeated rows advance separately, even across a counted jump, and an
    // unassigned lane stays free for Donkey. A failed/muted lane displays --.
    c.clear();song.clear();song.timing=Independent;song.lastRow=1;
    c.add(0,2,34);c.add(1,100,196);c.add(2,300,370);
    song.cells[0][0]=song.cells[1][0]=song.cells[0][1]=song.cells[1][1]=0;
    song.repeats[1]=1;start(Arranger);
    assert(liveLaunch(c,2,0));pump();block();
    assert((view=heardDisplay()) && view->rows[0]==1 && view->rows[1]==0 && view->slot(2)==0);
    for(unsigned n=1;n<6;++n){
        pump();block();unsigned f=n*64+63;
        assert((view=heardDisplay()) && view->rows[1]==((f/96)&1));
        assert(view->slot(0)==(f<128?0:Empty));
        for(unsigned i=0;i<64;++i){
            unsigned at=n*64+i;
            assert(l[i]==(int)((at<128?10002+at%32:0)+20100+at%96+30300+at%70));
        }
    }
    block();assert(requestedOwner()==Stopped && !heardDisplay());
    failedTrack=1;requestPlay(Arranger);pump(1u);block();
    assert((view=heardDisplay()) && view->slot(0)==Empty && view->slot(1)==Empty && !l[4]);
    failedTrack=-1;requestStop();block();

    c.clear();song.clear();song.lastRow=31;song.timing=Independent;
    for(unsigned t=0;t<Tracks;++t){
        c.add(t,200*t,200*t+64+17*t);
        for(unsigned row=0;row<32;++row)song.cells[row][t]=0;
    }
    start(Arranger);
    for(unsigned n=0;n<28;++n){
        pump();block();assert((view=heardDisplay()));
        for(unsigned t=0;t<Tracks;++t)
            assert(view->rows[t]==(64*n+63)/(64+17*t) && view->slot(t)==0);
    }
    puts("PASS eight independent audible cursors, counted jumps, clip-length and one-bar waits, DJ layering, muted/failed reads and end.");
    // A 30 Hz display can leave 23-24 audio callbacks between producer visits.
    c.clear();song.clear();
    for(unsigned t=0;t<Tracks;++t){first[t]=t*8192;c.add(t,first[t],first[t]+4096);queue[t]=0;}
    native=0;block();start(Launcher);
    for(unsigned n=0;n<192;++n){if(n%24==0)pump();block();expectSample(n*64,255,0);}
    assert(!outputUnderruns() && !audioFaults());
    requestStop();block();pump();
    c.clear();for(unsigned i=0;i<8;++i)c.add(0,i*8192,i*8192+4096);
    for(unsigned i=0;i<8;++i)assert(launchSection(c,0,i,true));
    for(unsigned n=0;n<192;++n){
        if(n%24==0)pump();
        block();
        for(unsigned j=0;j<64;++j)assert(l[j]==8*(10000+(n*64+j)%4096)+28*8192);
    }
    assert(!outputUnderruns() && !audioFaults());
    printf("Simulator peak audio callback ticks: %u\n",peak);
    puts("PASS stereo PCM, 8 discontiguous tracks, clip/chunk edges, producer interruption, missed deadlines, short reads, takeover, counted end, next-bar, per-track loop end, immediate override and late gestures.");
}
