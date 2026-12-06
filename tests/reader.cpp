#define READER_TEST
#include "../src/reader.cpp"
#include <assert.h>
#include <stdio.h>
namespace tape {
static unsigned trackCapacity=8;
static bool recording,evict,shortRead,changeTape,changeMap;
static int tapeNumber,snapshot;
static unsigned short map[969];
static Slot slot;
static Stereo payload[Tracks*16384],out[SourceFrames];
static bool cached;
static unsigned calls,found,expectedTrack,expectedFirst;
static int currentTape(){return tapeNumber;}
static int currentSnapshot(){return snapshot;}
bool tapeWritableByRecorder(){return recording;}
static const volatile unsigned short* trackMap(int index,unsigned track){
    assert(track<4 && index==snapshot && track==expectedTrack);return map;
}
static volatile Slot* findSlot(unsigned page){
    assert(page==expectedFirst>>14);++found;
    if(evict && found==2)return 0;
    return cached?&slot:0;
}
static int rangeRead(unsigned track,unsigned offset,unsigned size,void* dst){
    assert(track==expectedTrack && offset==expectedFirst*8 && size==SourceFrames*8 && dst==out);
    ++calls;
    if(track>=trackCapacity)return -1;
    Stereo* samples=(Stereo*)dst;
    unsigned offsetInSlot=(offset/sizeof(Stereo))&16383;
    for(unsigned i=0;i<SourceFrames;++i){
        if(map[expectedFirst>>14]==0xffff)samples[i].left=samples[i].right=0;
        else samples[i]=payload[(track<<14)+offsetInSlot+i];
    }
    if(changeTape)++tapeNumber;if(changeMap)++map[expectedFirst>>14];
    return shortRead?(int)size-8:(int)size;
}
static bool read(unsigned t,unsigned first){expectedTrack=t;expectedFirst=first;found=0;return readTapeWindow(t,first,out);}
}
int main(){
    using namespace tape;
    for(unsigned i=0;i<Tracks*16384;++i){payload[i].left=i;payload[i].right=-int(i)-1;}
    slot.data=payload;slot.valid=1;slot.logical=9;cached=true;
    const unsigned pos=(9u<<14)+7*SourceFrames;
    for(unsigned t=0;t<Tracks;++t){
        assert(read(t,pos));for(unsigned i=0;i<SourceFrames;++i){
            unsigned ix=(t<<14)+7*SourceFrames+i;
            assert(out[i].left==(int)ix && out[i].right==-int(ix)-1);
        }
    }
    assert(calls==4);
    map[9]=0xffff;assert(read(7,pos));assert(out[10].left==0 && out[2000].right==0);
    slot.dirty=128;assert(!read(7,pos));slot.dirty=0;
    slot.dirty=8;assert(read(3,pos));assert(out[10].left>0);slot.dirty=0;
    trackCapacity=4;assert(!read(4,pos));trackCapacity=8;
    map[9]=9;evict=true;assert(!read(3,pos));evict=false;
    cached=false;unsigned before=calls;assert(read(7,pos));assert(calls==before+1);
    shortRead=true;assert(!read(7,pos));shortRead=false;
    changeTape=true;assert(!read(0,pos));changeTape=false;
    changeMap=true;assert(!read(0,pos));changeMap=false;
    recording=true;assert(!read(0,pos));recording=false;
    assert(!read(8,pos) && !read(0,pos+1));
    puts("PASS native reader layout, all eight offsets, holes, dirty clips, eviction, short read, recording and tape/map invalidation.");
}
