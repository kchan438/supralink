#ifndef SUPRALINK_FREE_NOTICE_H
#define SUPRALINK_FREE_NOTICE_H
#include "guest_io.h"
// The notice that SupraLink is free (artwork/page-9.png, notice_art.py)
// covers the dashboard pages in the first SHOWS head unit starts in which the
// owner opens the dashboard. A seller may close it while installing, so the
// buyer still sees it on the next starts. A tap or swipe on the page only
// closes it, so Got it never reaches the Overview targets below. Turning the
// controller onto another tab or choosing a footer tab closes it and selects
// that tab.
//
// free-notice in the plugin folder counts the starts that showed it to the
// owner: one 32-bit word, as Peak markers. The Windows installer carries it over on an
// update, so only a fresh install shows the notice again.
namespace freenotice {
enum { SHOWS=3 };
#if __STDC_HOSTED__
typedef FILE File;
#else
typedef void File;
#endif
inline unsigned load(const char* path) {
    File* f=fopen(path,"rb");
    if(!f) return 0;
    unsigned shown=0;
    char extra;
    const bool whole=fread(&shown,1,sizeof shown,f)==sizeof shown && !fread(&extra,1,1,f);
    fclose(f);
    // A damaged count shows the notice again rather than never.
    return whole && shown<=SHOWS?shown:0;
}
inline bool save(const char* path,const char* temporary,unsigned shown) {
    if(shown>SHOWS) return false;
    File* f=fopen(temporary,"wb");
    if(!f) return false;
    const bool written=fwrite(&shown,sizeof shown,1,f)==1;
    return fclose(f)==0 && written && rename(temporary,path)==0;
}
// due: when the dashboard first shows in a head unit start, also as the
// preview in My Vehicle, the notice is due while fewer than SHOWS starts have
// shown it. opened: the owner opened the dashboard with the notice on it, so
// this start counts, once. A start that only showed the preview does not.
struct Starts {
    bool checked, counted;
    Starts():checked(false),counted(false) {}
    bool due(const char* path) {
        if(checked) return false;
        checked=true;
        return load(path)<SHOWS;
    }
    void opened(const char* path,const char* temporary) {
        if(counted) return;
        counted=true;
        const unsigned shown=load(path);
        if(shown<SHOWS) save(path,temporary,shown+1);
    }
};
// Input within GRACE_MS after the dashboard appears or takes focus leaves the
// notice, so no event of the opening itself hides it before it can be read.
enum { GRACE_MS=800 };
}
#endif
