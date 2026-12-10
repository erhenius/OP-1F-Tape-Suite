#include "../src/playheads.h"
#include <cassert>
#include <cstring>
#include <vector>
#include <iostream>
using namespace tape;
struct Audio {
    std::vector<unsigned> channel[Tracks];
    unsigned base;
    void span(unsigned t,unsigned dest,unsigned src,unsigned n) {
        for(unsigned i=0;i<n;++i) channel[t].at(base+dest+i)=src+i+1;
    }
    Audio():base(0){for(auto& channelData:channel)channelData.resize(80000);}
};
int main(){
    Sections sections={};
    for(unsigned i=0;i<8;++i){
        Clip clip={i*100,i*100+10};
        assert(sections.launch(0,i,clip,true,0));
    }
    Clip ninth={800,810},first={0,10};
    assert(!sections.launch(0,8,ninth,true,0));
    Audio sectionAudio;
    unsigned parked=0;
    sections.render(3,sectionAudio,parked);
    assert(sections.launch(0,0,first,false,0));
    assert(sections.voices[0].position==0 && sections.voices[1].position==103);
    sections.render(10,sectionAudio,parked);
    assert(parked==10 && sections.count()==7);
    assert(!sections.launch(0,8,ninth,true,1));
    assert(sections.launch(0,8,ninth,true,0));
    Catalog c={};
    for(int s=17;s>=0;--s)c.add(0,s*100,s*100+10);
    for(int i=0;i<Slots;++i)assert(c.get(0,i)->start==unsigned(i*100));
    c.add(8,0,6);c.add(1,8,2);c.add(1,12,LastFrame+1);assert(!c.get(1,0));
    assert(!c.get(0,15));assert(c.get(0,11)->start==1100);
    Song song,copy;song.clear();song.cells[127][7]=14;song.cells[2][8]=2;
    char data[Song::Encoded];song.encode(data);assert(copy.decode(data,strlen(data)));
    assert(memcmp(&song,&copy,sizeof(song))==0);
    char old[Song::OldSize];memcpy(old,data,2+Rows*Columns);
    old[1]='1';old[sizeof old-2]='"';old[sizeof old-1]=0;
    assert(copy.decode(old,strlen(old)) && copy.lastRow==127 && copy.cells[127][7]==14);
    song.firstRow=12;song.lastRow=127;song.timing=2;song.bars=64;song.loopTarget[127]=12;song.repeats[127]=15;
    song.encode(data);assert(copy.decode(data,strlen(data)));assert(memcmp(&song,&copy,sizeof(song))==0);
    data[2+8]='F';assert(!copy.decode(data,strlen(data)));
    assert(memcmp(&song,&copy,sizeof(song))==0);
    assert(!copy.decode(data,2));
    c.clear();c.add(0,1000,1300);c.add(1,2000,2800);c.add(2,3000,3500);
    Playheads p;p.stop();assert(p.start(Arranger));assert(!p.start(Studio));
    unsigned char row[]={0,0,Empty,Empty,Empty,Empty,Empty,Empty};
    Audio a;
    assert(p.enterRow(c,row,Longest,100,0));assert(p.rowRemaining==800);
    assert(p.launch(c,2,0));assert(!p.launch(c,0,0));
    for(unsigned size:{64u,297u,446u}){
        unsigned n=p.render(size,a);a.base+=n;
    }
    assert(a.base==800);
    for(unsigned i=0;i<800;++i){
        assert(a.channel[0][i]==1001+i%300);
        assert(a.channel[1][i]==2001+i);
        assert(a.channel[2][i]==3001+i%500);
    }
    row[2]=0;p.enterRow(c,row,Shortest,100,0);assert(p.rowRemaining==100);
    assert(p.lanes[2].source==SongClip && p.lanes[2].offset==0);
    row[2]=Empty;p.enterRow(c,row,Fixed,100,200);assert(p.lanes[2].source==Silent);
    p.stop();p.start(Arranger);
    p.enterRow(c,row,Fixed,100,200);assert(p.render(256,a)==200);
    row[0]=Empty;p.enterRow(c,row,Longest,100,0);
    assert(p.rowRemaining==600 && p.lanes[1].offset==200);
    row[1]=Empty;p.enterRow(c,row,Shortest,100,0);assert(p.rowRemaining==100);
    assert(p.render(446,a)==100);
    p.stop();p.start(Studio);assert(!p.launch(c,1,0));assert(p.render(1,a)==0);
    // Eight unrelated addresses, at every boundary offset in a 64-frame callback.
    c.clear();for(unsigned t=0;t<Tracks;++t)c.add(t,2000*t,2000*t+67+t);
    for(unsigned split=1;split<=64;++split){
        p.stop();p.start(Arranger);memset(row,0,sizeof row);
        p.enterRow(c,row,Fixed,64,split);a.base=0;assert(p.render(64,a)==split);
        p.enterRow(c,row,Fixed,64,64);a.base=split;assert(p.render(64-split,a)==64-split);
        for(unsigned t=0;t<Tracks;++t)for(unsigned i=0;i<64;++i)assert(a.channel[t][i]==2000*t+i+1);
    }
    std::cout<<"Clip order, song codec, eight source cursors, row lengths, ownership, takeover and all 64 block offsets passed.\n";
}
