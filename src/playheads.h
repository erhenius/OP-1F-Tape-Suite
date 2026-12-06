#pragma once
#include "song.h"
namespace tape {
enum Owner { Stopped, Studio, Arranger, Launcher };
enum Duration { Shortest, Longest, Fixed, Independent };
enum Source { Silent, SongClip, LiveClip };
struct Lane {
    Source source;
    unsigned slot,start,stop,offset;
    void silence(){source=Silent;slot=Empty;start=stop=offset=0;}
    void bind(Source next,unsigned label,const Clip& clip){
        if(source!=next || slot!=label || start!=clip.start || stop!=clip.stop)offset=0;
        source=next;slot=label;start=clip.start;stop=clip.stop;
    }
};
// A sample reader supplies already-prepared stereo windows. The scheduler emits
// contiguous source ranges and never reads storage, allocates, or mixes audio.
struct Playheads {
    Owner owner;
    Lane lanes[Tracks];
    unsigned rowRemaining;
    void stop(){
        owner=Stopped;rowRemaining=0;
        for(unsigned t=0;t<Tracks;++t)lanes[t].silence();
    }
    bool start(Owner who){
        if(owner!=Stopped || who==Stopped)return false;
        owner=who;return true;
    }
    bool launch(const Catalog& c,unsigned t,unsigned slot){
        const Clip* clip=c.get(t,slot);
        if(!clip || (owner!=Launcher && owner!=Arranger))return false;
        Lane& l=lanes[t];
        if(owner==Arranger && l.source==SongClip)return false;
        l.silence();l.bind(LiveClip,slot,*clip);return true;
    }
    bool enterRow(const Catalog& c,const unsigned char* slots,Duration policy,unsigned barFrames,unsigned fixedFrames){
        if(owner!=Arranger || !barFrames || (policy==Fixed && !fixedFrames))return false;
        unsigned shortest=LastFrame,longest=0;
        for(unsigned t=0;t<Tracks;++t){
            Lane& l=lanes[t];
            const Clip* clip=c.get(t,slots[t]);
            if(!clip){
                if(l.source==SongClip)l.silence();
                continue;
            }
            l.bind(SongClip,slots[t],*clip);
            unsigned left=l.stop-l.start-l.offset;
            if(left<shortest)shortest=left;
            if(left>longest)longest=left;
        }
        rowRemaining=!longest?barFrames:policy==Fixed?fixedFrames:policy==Longest?longest:shortest;
        return true;
    }
    template<class Sink> unsigned render(unsigned requested,Sink& sink){
        if(owner!=Arranger && owner!=Launcher)return 0;
        unsigned frames=owner==Arranger && requested>rowRemaining?rowRemaining:requested;
        for(unsigned t=0;t<Tracks;++t){
            Lane& l=lanes[t];
            if(l.source==Silent)continue;
            unsigned dest=0;
            while(dest<frames){
                unsigned run=l.stop-l.start-l.offset;
                if(run>frames-dest)run=frames-dest;
                sink.span(t,dest,l.start+l.offset,run);
                dest+=run;l.offset+=run;
                if(l.offset==l.stop-l.start)l.offset=0;
            }
        }
        if(owner==Arranger)rowRemaining-=frames;
        return frames;
    }
};
}
