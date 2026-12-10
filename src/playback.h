#pragma once
#include "playheads.h"
namespace tape {
struct Stereo { int left,right; };
enum { BlockFrames=64, SourceFrames=2048, QueueBlocks=32, LeadBlocks=28 };
bool readTapeWindow(unsigned track,unsigned first,Stereo* dst);
bool tapeWritableByRecorder();
void requestPlay(Owner);
void requestStop();
void studioStopPress();
Owner requestedOwner();
bool stockRunning();
bool audioAvailable();
enum LaunchTime { Immediate,NextBar,LoopEnd };
bool launchSection(const Catalog&,unsigned track,unsigned slot,bool loop,bool stopOnly=false);
unsigned sectionPark();
unsigned audioClock();
void clearSectionPark();
unsigned barLength();
unsigned nextAudioBlock();
unsigned transportToken();
bool liveLaunch(const Catalog&,unsigned,unsigned,LaunchTime timing=Immediate,unsigned pressBlock=~0u);
void serviceAudio(const Catalog&,const Song&,const unsigned char*,unsigned firstRow,unsigned mute);
struct PlayDisplay {
    unsigned row,slots,parked; unsigned sectionTrack[Tracks],sectionCursor[Tracks]; unsigned sectionMask[Tracks];
    unsigned char rows[Tracks];
    unsigned elapsed[Tracks],length[Tracks]; // Valid for audible slots, in sample frames.
    unsigned slot(unsigned t)const{return (slots>>(4*t))&15;}
};
// Display thread only. Valid until the next call to serviceAudio.
const PlayDisplay* heardDisplay();
unsigned audioRow();
unsigned currentLiveSlot(unsigned track);
unsigned scheduledLiveSlot(unsigned track);
unsigned audioFaults();
unsigned outputUnderruns();
}
