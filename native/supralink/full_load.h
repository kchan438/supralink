#ifndef SUPRALINK_FULL_LOAD_H
#define SUPRALINK_FULL_LOAD_H
#include <stdint.h>

// Full load from the accelerator position, which CDS delivers without a
// diagnostic read. It starts at 80 % and ends one second after the pedal
// drops below 70 %, so the sweeps right after a lift still see timing the DME
// pulled just before it. An unknown pedal (negative) counts as a lift.
class FullLoad {
    uint64_t since;
    bool full, lifting;
public:
    enum { ON_PERCENT=80, OFF_PERCENT=70, HOLD_MS=1000 };
    FullLoad():since(0),full(false),lifting(false) {}
    bool update(double percent,uint64_t now) {
        if(percent>=ON_PERCENT) { full=true; lifting=false; }
        else if(!full) {}
        else if(percent>=OFF_PERCENT) lifting=false;
        else if(!lifting) { lifting=true; since=now; }
        else if(now-since>=HOLD_MS) { full=false; lifting=false; }
        return full;
    }
    bool active() const { return full; }
};
#endif
