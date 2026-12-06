#include "song.h"
// Read-only layout shared by stock and 8 tracks v14 on OS 1.7.3.
// Upstream: 8 tracks/build_k_clips.cpp, record_at(), has_clip(), overlaps().
struct Record { int track,padding[4],start,stop; };
struct Store { Record records[512]; unsigned short present[32]; };
void readCatalog(tape::Catalog& out,const volatile Store* s){
    out.clear();
    if(!s)return;
    for(unsigned group=0;group<32;++group){
        unsigned bits=s->present[group];
        for(unsigned bit=0;bits;++bit,bits>>=1){
            if(!(bits&1))continue;
            const volatile Record& r=s->records[group*16+bit];
            out.add(r.track,r.start,r.stop);
        }
    }
}
#ifndef HOST_TEST
tape::TapeLoop tape::readTapeLoop(){
    const int mode=*(const volatile int*)0x11905a04u;
    TapeLoop range={*(const volatile int*)0x84c62220u,*(const volatile int*)0x84c62224u,
                    *(const volatile unsigned char*)0x11905a4du!=0,
                    *(const volatile unsigned char*)0x11905a4eu!=0,mode==1 || mode==2};
    return range;
}
int selectedTapeTrack(){return *(const volatile int*)0x11905a08u;}
int tapePosition64(){return *(volatile int*)0x11905a18u;}
bool trackUnmuted(int t){
    typedef int (*Unmuted)(int);
    return ((Unmuted)0x8d516884u)(t)!=0;
}
void refreshCatalog(tape::Catalog& out){
    const volatile Store* volatile* live=(const volatile Store* volatile*)0x8401ebe4u;
    const volatile Store* start=*live;
    readCatalog(out,start);
    if(start!=*live)out.clear();
}
#endif
