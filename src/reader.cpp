#include "playback.h"
namespace tape {
// OS 1.7.3 and 8 tracks v14. Keep each slot pointer only for the copy.
struct Slot {
    unsigned char valid,stale,pending,pad;
    unsigned short dirty;
    short logical;
    unsigned short index,pad2;
    int position;
    const Stereo* data;
    Slot* next; Slot* previous;
};
static_assert(sizeof(Slot)==28,"8 tracks slot layout");
#ifdef READER_TEST
static int currentTape();
static int currentSnapshot();
static const volatile unsigned short* trackMap(int,unsigned);
static volatile Slot* findSlot(unsigned);
static int rangeRead(unsigned,unsigned,unsigned,void*);
#else
static int currentTape(){return ((int(*)())0x8fc219a8u)();}
static int currentSnapshot(){return *(const volatile int*)0x848cff90u;}
static const volatile unsigned short* trackMap(int snapshot,unsigned track){
    return (const volatile unsigned short*)(0x84c68d88u+22160u*snapshot+1938u*track);
}
static volatile Slot* findSlot(unsigned logical){
    return ((volatile Slot*(*)(int))0x8fc21280u)(logical);
}
static int rangeRead(unsigned track,unsigned offset,unsigned bytes,void* out){
    typedef int (*Read)(unsigned,unsigned,unsigned,void*);
    return ((Read)0x8fc21bacu)(track,offset,bytes,out);
}
bool tapeWritableByRecorder(){return *(volatile unsigned char*)0x848ce538u!=0;}
#endif
bool readTapeWindow(unsigned track,unsigned first,Stereo* dst){
    if(track>=Tracks || first>=LastFrame || (first&(SourceFrames-1)))return false;
    int tape=currentTape(),record=currentSnapshot();
    if(tape<0 || (unsigned)record>=8 || tapeWritableByRecorder())return false;
    unsigned logical=first>>14;
    volatile Slot* slot=findSlot(logical);
    if(track>=4){
        // The released 8 Tracks range reader owns the extended map and checks
        // actual cache capacity. Never index an extended slot from this pack.
        unsigned bit=1u<<track;
        if(slot && (slot->pending || (slot->dirty&bit)))return false;
        unsigned bytes=SourceFrames*sizeof(Stereo);
        if(rangeRead(track,first*sizeof(Stereo),bytes,dst)!=(int)bytes)return false;
        slot=findSlot(logical);
        return currentSnapshot()==record && currentTape()==tape && !tapeWritableByRecorder()
            && !(slot && (slot->pending || (slot->dirty&bit)));
    }
    const volatile unsigned short* map=trackMap(record,track);
    if(!map)return false;
    unsigned physical=map[logical];
    bool resident=slot && slot->valid && !slot->stale && slot->logical==(int)logical && slot->data;
    if(resident && (physical!=0xffff || (slot->dirty&(1u<<track)))){
        const volatile Stereo* src=slot->data+(track<<14)+(first&16383);
        for(unsigned i=0;i<SourceFrames;++i){dst[i].left=src[i].left;dst[i].right=src[i].right;}
        if(slot!=findSlot(logical) || !slot->valid || slot->stale || slot->logical!=(int)logical)return false;
    }else if(physical==0xffff){
        for(unsigned i=0;i<SourceFrames;++i)dst[i].left=dst[i].right=0;
    }else{
        // This is the v14 entry shared by the recorder and the track exporter.
        // Its extension branch checks protected chunks against their saved sums.
        if(slot && (slot->pending || (slot->dirty&(1u<<track))))return false;
        unsigned bytes=SourceFrames*sizeof(Stereo);
        if(rangeRead(track,first*sizeof(Stereo),bytes,dst)!=(int)bytes)return false;
    }
    return currentSnapshot()==record && currentTape()==tape && !tapeWritableByRecorder() && map[logical]==physical;
}
}
