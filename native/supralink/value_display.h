#ifndef SUPRALINK_VALUE_DISPLAY_H
#define SUPRALINK_VALUE_DISPLAY_H
#include "guest_io.h"

// Options > Developers options > Show STALE and Options > Color coding > Colored values, both on by default.
//   ShowStale      a held reading carries the STALE tag until it expires
//   ColoredValues  readings with warning limits (value_limits.h) show their
//                  zone or warning colour; without it they are white
// Only the numbers change: bars, footer markers and the red strip still warn,
// and the tire values keep their own colours.
namespace valuedisplay {
enum { ShowStale=1u, ColoredValues=2u, ALL=ShowStale|ColoredValues };
const unsigned Default=ALL;

inline unsigned& current() {
    static unsigned flags=Default;
    return flags;
}
inline bool showStale() { return (current() & ShowStale)!=0; }
inline bool colored() { return (current() & ColoredValues)!=0; }
// The band a number is drawn in. 0 (grey, no reading) stays grey.
inline int band(int b) { return colored() || b==0 ? b : 5; }

// The setting is one 32-bit word in its own file.
#if __STDC_HOSTED__
typedef FILE File;
#else
typedef void File;
#endif
inline unsigned load(const char* path) {
    File* f=fopen(path,"rb");
    if(!f) return Default;
    unsigned flags=Default;
    char extra;
    const bool whole=fread(&flags,1,sizeof flags,f)==sizeof flags && !fread(&extra,1,1,f);
    fclose(f);
    return whole && flags<=ALL?flags:Default;
}
inline bool save(const char* path,const char* temporary,unsigned flags) {
    if(flags>ALL) return false;
    File* f=fopen(temporary,"wb");
    if(!f) return false;
    const bool written=fwrite(&flags,sizeof flags,1,f)==1;
    return fclose(f)==0 && written && rename(temporary,path)==0;
}
}
#endif
