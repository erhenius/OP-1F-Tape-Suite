#include "build_r4b_card.h"
struct Frame { int x,y,w,h,offset; };
static const Frame frames[]={
#include "../art/frames.inc"
};
extern "C" const unsigned char tape_art[] asm("tape_art");
static unsigned short pixels[63800];
static int cached=-1;
extern "C" const unsigned short posePixels[] asm("tape_poses");
static const Frame parts[]={
#include "../art/poses.inc"
};
static int lastPose[6];
static void setPose(const Frame& f,unsigned part,int pose){
    if(lastPose[part]==pose)return;
    lastPose[part]=pose;
    const Frame& p=parts[part];
    const unsigned short* src=posePixels+p.offset+pose*p.w*p.h;
    unsigned short* dst=pixels+(p.y-f.y)*f.w+p.x-f.x;
    for(int y=0;y<p.h;++y){
        for(int x=0;x<p.w;++x)dst[x]=*src++;
        dst+=f.w;
    }
}
void paintCharacter(void* canvas,unsigned mode,unsigned phase,unsigned ms,unsigned gesture,bool playing,int gaze){
    unsigned index=mode*5+phase;
    const Frame& f=frames[index];
    if((int)index!=cached){
        const unsigned char* src=tape_art+f.offset;
        int n=0,end=f.w*f.h;
        while(n<end){
            unsigned tag=*src++, count=1+(tag&127);
            if(count>(unsigned)(end-n))return;
            if(tag&128){
                unsigned short colour=src[0]|(src[1]<<8);src+=2;
                while(count--) pixels[n++]=colour;
            }else while(count--){pixels[n++]=src[0]|(src[1]<<8);src+=2;}
        }
        cached=index;
        for(unsigned i=0;i<6;++i)lastPose[i]=-1;
    }
    if(phase==4){
        unsigned step=ms>>7;
        if(mode==0){
            const unsigned bob[]={0,1,0,2};
            setPose(f,0,(gaze<0?3:0)+(playing?bob[step&3]:0));
        }else if(mode==1){
            setPose(f,1,playing?1+(step&7):0);
            setPose(f,2,gesture?1+((gesture-1)&1):0);
        }else{
            const unsigned leaf[]={0,1,0,2,2,0,3,0};
            setPose(f,3,leaf[step&7]);
            setPose(f,4,playing?step%6:0);
            setPose(f,5,gesture);
        }
    }
    int trim=mode==0 && phase==4?15:0; // Keep the eye strip clear of the page title.
    op1f_paint_block(canvas,f.x+trim,f.y,f.w-trim,f.h,pixels+trim,f.w,OP1F_COLOUR(16,21,24));
}
