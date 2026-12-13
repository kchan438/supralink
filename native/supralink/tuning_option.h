#ifndef SUPRALINK_TUNING_OPTION_H
#define SUPRALINK_TUNING_OPTION_H
#include "guest_io.h"
// The tuning page is for cars with an MHD, Bootmod3 or MG Flasher flash only.
// The Windows installer writes the owner's choice to tuning-suite in the plugin
// folder: one 32-bit word, 1 for MHD+ (mhd_view.h), 2 for Bootmod3
// (bm3_view.h) or 3 for MG Flasher (mg_view.h). Without the file, or with
// anything else in it, the page, its tab and its Options controls stay hidden
// and no request is sent.
namespace tuning {
enum Suite { None=0, Mhd=1, Bootmod3=2, MgFlasher=3 };
inline unsigned& setting() {
    static unsigned suite=None;
    return suite;
}
inline bool shown() { return setting()!=None; }
#if __STDC_HOSTED__
typedef FILE OptionFile;
#else
typedef void OptionFile;
#endif
inline unsigned load(const char* path) {
    OptionFile* f=fopen(path,"rb");
    if(!f) return None;
    unsigned suite=None;
    char extra;
    const bool whole=fread(&suite,1,sizeof suite,f)==sizeof suite && !fread(&extra,1,1,f);
    fclose(f);
    return whole && (suite==Mhd || suite==Bootmod3 || suite==MgFlasher)?suite:unsigned(None);
}
// A small text file in the plugin folder, such as the MG Flasher DME profile
// (mg_view.h): up to capacity bytes of it, or -1 without the file.
inline int readText(const char* path,char* text,unsigned capacity) {
    OptionFile* f=fopen(path,"rb");
    if(!f) return -1;
    const unsigned n=fread(text,1,capacity,f);
    fclose(f);
    return int(n);
}
inline bool writeText(const char* path,const char* temporary,const char* text) {
    OptionFile* f=fopen(temporary,"wb");
    if(!f) return false;
    unsigned n=0;
    while(text[n]) ++n;
    const bool written=fwrite(text,1,n,f)==n;
    return fclose(f)==0 && written && rename(temporary,path)==0;
}
}
namespace mhdui {
inline bool shown() { return tuning::setting()==tuning::Mhd; }
}
namespace bm3ui {
inline bool shown() { return tuning::setting()==tuning::Bootmod3; }
}
namespace mgui {
inline bool shown() { return tuning::setting()==tuning::MgFlasher; }
}
#endif
