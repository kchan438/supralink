#ifndef SUPRALINK_BAR_COLORS_H
#define SUPRALINK_BAR_COLORS_H
#include "guest_io.h"

// Options > Color coding > Bar colors: how the temperature zone bars on Home and on the Oil
// and Coolant pages show a reading. The number beside a bar keeps its warning
// colour in every mode.
//   Fill        the bar fills to the value in the colour of the value's zone,
//               and the plain bars take the warning colour of their number
//   AllZones    the cold, normal and hot zones always show in full colour
//               and a tick marks the value, as in the original dashboard
//   ActiveZone  only the zone that holds the value lights up, with the tick
// The order matches the radio buttons in bar_menu.py.
namespace barcolors {
enum Mode { Fill, AllZones, ActiveZone, MODES };
const unsigned Default=AllZones;

inline unsigned& current() {
    static unsigned mode=Default;
    return mode;
}
// First of the 44 Home fluid bar frames of a mode (resources.py).
inline unsigned homeFrames(unsigned mode) {
    return mode==Fill?51400u:mode==ActiveZone?51500u:51450u;
}

// The setting is one 32-bit word in its own file.
#if __STDC_HOSTED__
typedef FILE File;
#else
typedef void File;
#endif
inline unsigned load(const char* path) {
    File* f=fopen(path,"rb");
    if(!f) return Default;
    unsigned mode=Default;
    char extra;
    const bool whole=fread(&mode,1,sizeof mode,f)==sizeof mode && !fread(&extra,1,1,f);
    fclose(f);
    return whole && mode<MODES?mode:Default;
}
inline bool save(const char* path,const char* temporary,unsigned mode) {
    if(mode>=MODES) return false;
    File* f=fopen(temporary,"wb");
    if(!f) return false;
    const bool written=fwrite(&mode,sizeof mode,1,f)==1;
    return fclose(f)==0 && written && rename(temporary,path)==0;
}
}
#endif
