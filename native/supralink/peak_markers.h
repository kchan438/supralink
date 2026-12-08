#ifndef SUPRALINK_PEAK_MARKERS_H
#define SUPRALINK_PEAK_MARKERS_H
#include "guest_io.h"

// Options > Peak markers, on by default: a small pointer marks the drive peak
// on every bar, so a peak that passed while nobody looked stays visible until
// Options > Reset peak values. Off hides the pointers; the peak values and the
// "Max" tags stay.
namespace peakmarkers {
const unsigned Default=1;

inline unsigned& current() {
    static unsigned on=Default;
    return on;
}
inline bool shown() { return current()!=0; }

// The setting is one 32-bit word, 0 or 1, in its own file.
#if __STDC_HOSTED__
typedef FILE File;
#else
typedef void File;
#endif
inline unsigned load(const char* path) {
    File* f=fopen(path,"rb");
    if(!f) return Default;
    unsigned on=Default;
    char extra;
    const bool whole=fread(&on,1,sizeof on,f)==sizeof on && !fread(&extra,1,1,f);
    fclose(f);
    return whole && on<=1?on:Default;
}
inline bool save(const char* path,const char* temporary,unsigned on) {
    if(on>1) return false;
    File* f=fopen(temporary,"wb");
    if(!f) return false;
    const bool written=fwrite(&on,sizeof on,1,f)==1;
    return fclose(f)==0 && written && rename(temporary,path)==0;
}
}
#endif
