#pragma once
// RGB565 lane bitmap. The display rebuilds it only on a tape edit, mute,
// change of scale or tempo, or when the playhead enters another page.
namespace monkey {
enum { Left=24, Width=448, Height=15, FirstLane=65, Pitch=20 };
static const unsigned short backdrop=OP1F_COLOUR(16,21,24);
static const unsigned short beatInk=OP1F_COLOUR(28,38,43),barInk=OP1F_COLOUR(43,60,66);
static const unsigned short palette[][8][3]={
#include "../art/clip-colours.inc"
};
// Eight rows of an 8x8 repeating motif. Each one bit darkens a neon pixel.
static const unsigned char motif[][8]={
    {0,0x02,0x04,0x08,0,0x20,0x40,0x80},
    {0,0x07,0,0,0,0x70,0,0},
    {0,0x06,0x04,0,0,0x60,0x40,0},
    {0,0,0x81,0x42,0,0x18,0,0},
    {0,0x06,0x0c,0,0,0x60,0xc0,0},
    {0,0x04,0x04,0,0,0x70,0,0}
};
struct View {
    unsigned bar,bars,pixelsPerBar,firstBar,start,end;
    View(unsigned pos,unsigned frames,unsigned level):
        bar(frames?frames:1),bars(1u<<level),pixelsPerBar(Width>>level){
        firstBar=quotient(pos,bar*bars)*bars;
        start=firstBar*bar;
        end=start+bar*bars;
    }
    unsigned pixelsFor(unsigned frames)const{
        // A whole six-minute clip at 448 pixels/bar overflows a 32-bit product.
        if(frames<=0xffffffffu/Width)return quotient(frames*pixelsPerBar,bar);
        unsigned whole=quotient(frames,bar);
        return whole*pixelsPerBar+quotient((frames-whole*bar)*pixelsPerBar,bar);
    }
    int x(unsigned pos)const{
        if(pos<=start)return 0;
        if(pos>=end)return Width;
        return pixelsFor(pos-start);
    }
};
struct LaneImage {
    unsigned bar,bars,start,count;
    bool muted;
    tape::Clip clips[tape::Slots];
    int labels[tape::Slots];
    unsigned short pixels[Width*Height];
    bool matches(const View& view,unsigned track,bool mute,const tape::Catalog& cat)const{
        if(bar!=view.bar || bars!=view.bars || start!=view.start || muted!=mute || count!=cat.count[track])return false;
        for(unsigned j=0;j<count;++j){
            const tape::Clip& c=cat.clips[track][j];
            if(c.start!=clips[j].start || c.stop!=clips[j].stop)return false;
        }
        return true;
    }
    void rebuild(const View& view,unsigned track,bool mute,const tape::Catalog& cat){
        bar=view.bar;bars=view.bars;start=view.start;muted=mute;count=cat.count[track];
        for(int x=0;x<Width;++x)pixels[x]=backdrop;
        for(unsigned beat=0;beat<bars*4;++beat)pixels[beat*(view.pixelsPerBar/4)]=(beat&3)?beatInk:barInk;
        for(int y=1;y<Height;++y)
            for(int x=0;x<Width;++x)pixels[y*Width+x]=pixels[x];
        for(unsigned j=0;j<count;++j){
            const tape::Clip& clip=cat.clips[track][j];
            clips[j]=clip;labels[j]=-1;
            if(clip.stop<=start || clip.start>=view.end)continue;
            int left=view.x(clip.start),right=view.x(clip.stop);
            // Both the hue ramp and motif use the clip's own coordinates.
            // Cropping a long clip at the viewport edge preserves its pattern.
            unsigned offset=clip.start<start?view.pixelsFor(start-clip.start):0;
            unsigned whole=view.pixelsFor(clip.stop-clip.start);
            int width=right-left-(clip.stop<=view.end?1:0);
            if(width<1)width=1;
            if(width>=15)labels[j]=left;
            unsigned seed=clip.start^(clip.start>>8)^(track*617);
            const unsigned char* pattern=motif[seed%6];
            unsigned shade=muted?8:track;
            for(int band=0;band<8;++band){
                int a=(int)(whole*band/8)-(int)offset;
                int b=(int)(whole*(band+1)/8)-(int)offset;
                if(a<0)a=0;
                if(b>width || band==7)b=width;
                if(a>=b)continue;
                unsigned tone=(seed&8)?7-band:band;
                const unsigned short* colours=palette[shade][tone];
                for(int y=0;y<Height;++y){
                    unsigned mask=pattern[y&7];
                    unsigned short* dst=pixels+y*Width+left;
                    for(int x=a;x<b;++x){
                        bool mark=mask&(1u<<((offset+x+seed)&7));
                        if(width>=15 && x>=2 && x<15 && y>=2 && y<=12)mark=false;
                        dst[x]=y==0?colours[2]:colours[mark?1:0];
                    }
                }
            }
        }
    }
};
static LaneImage lanes[tape::Tracks];
struct Trail {
    int track,direction;
    unsigned anchor,last,ms;
    bool active;
    void observe(bool writing,int selected,unsigned pos,unsigned now){
        if(!writing || (unsigned)selected>=tape::Tracks){active=false;return;}
        int step=pos>last?1:pos<last?-1:0;
        unsigned distance=pos>last?pos-last:last-pos;
        unsigned elapsed=now-ms;
        // A loop wrap or a tape seek starts a new stroke. Ordinary reverse
        // recording still draws from the punch-in point towards the playhead.
        bool jump=elapsed<1000 && distance>2048+elapsed*400;
        if(!active || track!=selected || jump || (step && direction && step!=direction)){
            anchor=pos;direction=0;
        }else if(step)direction=step;
        track=selected;last=pos;ms=now;active=true;
    }
};
static Trail trail;
static void ruler(void* c,const View& view){
    for(unsigned i=0;i<=view.bars*4;++i){
        int x=Left+(view.pixelsPerBar/4)*i;
        bool downbeat=(i&3)==0;
        op1f_paint_line(c,x,downbeat?52:57,x,62,1,downbeat?0x9cd3:0x5b8f);
        if(downbeat && i<view.bars*4){
            unsigned n=view.firstBar+1+i/4;
            char s[12];unsigned at=sizeof(s)-1;s[at]=0;
            do{s[--at]='0'+n%10;n/=10;}while(n);
            if(at==sizeof(s)-2)s[--at]='0';
            op1f_paint_text(c,x+3,45,s+at,0xe77c,1);
        }
    }
    op1f_paint_line(c,Left,62,Left+Width,62,1,0x4acb);
}
// The stock tape controller owns both points, the loop switch and the wrap.
static const unsigned short loopInInk=OP1F_COLOUR(86,255,90),loopOutInk=OP1F_COLOUR(255,132,22),
    loopLineInk=OP1F_COLOUR(255,239,52),idleOutInk=OP1F_COLOUR(132,75,27),
    idleLineInk=OP1F_COLOUR(109,101,39);
static void loopDot(void* c,int x,unsigned short ink,bool filled){
    op1f_paint_box(c,x-1,52,3,5,ink);
    op1f_paint_box(c,x-2,53,5,3,ink);
    if(!filled)op1f_paint_box(c,x-1,53,3,3,backdrop);
}
static void loopRange(void* c,const View& view,const tape::TapeLoop& loop,bool shift){
    if(loop.in<0 || loop.out<loop.in || loop.out>tape::LastFrame)return;
    unsigned first=loop.in,last=loop.out,pageEnd=view.end;
    if(last<view.start || first>pageEnd)return;
    bool showRange=first!=last && !(loop.set && loop.rolling && !loop.engaged);
    bool inView=first>=view.start,outView=last<=pageEnd;
    int x1=Left+view.x(first),x2=Left+view.x(last);
    if(showRange){
        op1f_paint_line(c,x1,54,x2,54,1,loop.set?loopLineInk:idleLineInk);
        if(!loop.set && outView)loopDot(c,x2,idleOutInk,!shift);
    }
    if(inView)loopDot(c,x1,loopInInk,shift && !(loop.set && loop.rolling && !loop.engaged));
    if(showRange && loop.set && outView)loopDot(c,x2,loopOutInk,!shift);
}
static void drawTrail(void* c,const View& v,int y,int head,const tape::Catalog& cat){
    int origin=Left+v.x(trail.anchor);
    int left=origin<head?origin:head,right=origin>head?origin:head;
    static const unsigned short hot=OP1F_COLOUR(255,66,88);
    static unsigned short tile[Height][16];
    static bool ready;
    if(!ready){
        for(int row=0;row<Height;++row)for(int col=0;col<16;++col)
            tile[row][col]=(motif[0][row&7]&(1u<<(col&7)))?
                OP1F_COLOUR(202,40,65):OP1F_COLOUR(142,16,43);
        ready=true;
    }
    for(int x=left;x<=right;x+=16){
        int w=right-x+1;
        op1f_paint_block(c,x,y,w<16?w:16,Height,tile[0],16,-1);
    }
    op1f_paint_line(c,left,y,right,y,1,hot);
    op1f_paint_line(c,left,y+14,right,y+14,1,OP1F_COLOUR(200,31,56));
    int sign=origin>head?1:-1;
    for(int i=0;i<15 && i<=right-left;++i)
        op1f_paint_line(c,head+sign*i,y+1,head+sign*i,y+13,1,OP1F_COLOUR(255-7*i,100-4*i,118-4*i));
    if(right-left>=31){
        unsigned j=0;
        while(j<cat.count[trail.track] && cat.clips[trail.track][j].stop<=trail.anchor)++j;
        if(j<tape::Slots){
            char label[]={(char)('1'+trail.track),tape::digit(j),0};
            op1f_paint_text(c,left+3,y+4,label,0xffff,1);
        }
    }
}
}
