#pragma once
namespace tape {
enum { Tracks=8, Slots=15, Rows=128, Columns=9, Empty=15, LastFrame=0xf23fa0 };
// Native tape loop positions are whole sample frames (OS 1.7.3).
struct TapeLoop { int in,out; bool set,engaged,rolling; };
TapeLoop readTapeLoop();
struct Clip { unsigned start,stop; };
struct Catalog {
    Clip clips[Tracks][Slots];
    unsigned count[Tracks];
    void clear() { for(unsigned t=0;t<Tracks;++t) count[t]=0; }
    void add(unsigned t,unsigned start,unsigned stop) {
        if(t>=Tracks || start>=stop || stop>LastFrame) return;
        unsigned n=count[t], i=0;
        while(i<n && clips[t][i].start<start) ++i;
        if(i==Slots || (i<n && clips[t][i].start==start)) return;
        if(n<Slots) ++count[t]; else --n;
        while(n>i){ clips[t][n]=clips[t][n-1]; --n; }
        clips[t][i].start=start; clips[t][i].stop=stop;
    }
    const Clip* get(unsigned t,unsigned s) const {
        return t<Tracks && s<count[t]?&clips[t][s]:0;
    }
};
inline int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
inline char digit(unsigned n){return "0123456789ABCDEF"[n&15];}
struct Song {
    unsigned char cells[Rows][Columns];
    unsigned char firstRow,lastRow,timing,bars;
    unsigned char loopTarget[Rows],repeats[Rows];
    enum { OldSize=Rows*Columns+4, Encoded=OldSize+7+3*Rows };
    void defaults(){
        firstRow=0;lastRow=Rows-1;timing=0;bars=1;
        for(unsigned r=0;r<Rows;++r){loopTarget[r]=0;repeats[r]=0;}
    }
    void clear(){
        defaults();
        for(unsigned r=0;r<Rows;++r)for(unsigned c=0;c<Columns;++c)cells[r][c]=c==Tracks?0:Empty;
    }
    void updateEnd(){
        firstRow=0;
        for(int r=Rows-1;r>=0;--r){
            bool used=repeats[r] || cells[r][Tracks];
            for(unsigned t=0;t<Tracks;++t)used|=cells[r][t]!=Empty;
            if(used){lastRow=r;return;}
        }
        lastRow=0;
    }
    static void putByte(char*& out,unsigned x){*out++=digit(x>>4);*out++=digit(x);}
    static int hex(char v){return v>='0'&&v<='9'?v-'0':v>='A'&&v<='F'?10+v-'A':-1;}
    static unsigned byte(const char* p){return (unsigned)hex(*p)*16+hex(p[1]);}
    void encode(char *out) const {
        *out++='"'; *out++='2';
        for(unsigned r=0;r<Rows;++r)for(unsigned c=0;c<Columns;++c)*out++=digit(cells[r][c]);
        putByte(out,firstRow);putByte(out,lastRow);*out++=digit(timing);putByte(out,bars);
        for(unsigned r=0;r<Rows;++r){putByte(out,loopTarget[r]);*out++=digit(repeats[r]);}
        *out++='"'; *out=0;
    }
    bool decode(const char *text,unsigned bytes){
        bool old=bytes==OldSize-1 && text[1]=='1';
        if(!old && (bytes!=Encoded-1 || text[1]!='2'))return false;
        if(text[0]!='"' || text[bytes-1]!='"')return false;
        for(unsigned i=2;i<bytes-1;++i)if(hex(text[i])<0)return false;
        for(unsigned r=0;r<Rows;++r)if(hex(text[2+r*Columns+Tracks])>2)return false;
        const char* meta=text+2+Rows*Columns;
        if(!old){
            if(byte(meta)>byte(meta+2) || byte(meta+2)>=Rows || hex(meta[4])>3 ||
               !byte(meta+5) || byte(meta+5)>64)return false;
            for(unsigned r=0;r<Rows;++r)if(byte(meta+7+3*r)>r)return false;
        }
        defaults();
        for(unsigned r=0;r<Rows;++r)for(unsigned c=0;c<Columns;++c)cells[r][c]=hex(text[2+r*Columns+c]);
        if(!old){
            firstRow=byte(meta);lastRow=byte(meta+2);timing=hex(meta[4]);bars=byte(meta+5);
            for(unsigned r=0;r<Rows;++r){loopTarget[r]=byte(meta+7+3*r);repeats[r]=hex(meta[9+3*r]);}
        }
        return true;
    }
};
}
