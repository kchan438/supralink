#ifndef SUPRALINK_SHIFT_POINTS_H
#define SUPRALINK_SHIFT_POINTS_H

#include <stdint.h>
#include "guest_io.h"
#if __STDC_HOSTED__
#include <stdlib.h>
#include <string.h>
#else
extern "C" {
int mkstemp(char*), fsync(int), unlink(const char*);
int snprintf(char*,unsigned,const char*,...);
void *memcpy(void*,const void*,__SIZE_TYPE__);
}
#endif

// Options > Shift lights > Shift points: the engine speed that lights the
// first of the twelve segments, the one from which all of them are red and
// the target from which they flash red. From the first to the second the
// strip fills evenly, green, then amber, then red.
namespace shiftpoints {
enum Field { Start, Red, Flash, FIELDS, NoField=FIELDS };
enum { Step=100, MinimumGap=500, Segments=12 };
struct Settings { int start, red, flash; };

inline Settings defaults() {
    Settings s;
    s.start=4500; s.red=6200; s.flash=6500;
    return s;
}
struct Spec { const char *name; int low, high; };
inline const Spec& spec(unsigned f) {
    static const Spec specs[FIELDS]={{"Lights from",2000,7000},{"Red from",2500,7500},{"Flash from",2500,7500}};
    return specs[f<FIELDS?f:0];
}
inline int get(const Settings& s,unsigned f) { return f==Flash?s.flash:f==Red?s.red:s.start; }
inline void set(Settings& s,unsigned f,int rpm) { (f==Flash?s.flash:f==Red?s.red:s.start)=rpm; }

inline bool valid(const Settings& s) {
    for(unsigned f=0;f<FIELDS;++f) {
        const int v=get(s,f);
        if(!(v>=spec(f).low && v<=spec(f).high) || v%Step) return false;
    }
    // The strip needs room to fill; red may last until the flash or not at all.
    return s.red-s.start>=MinimumGap && s.flash>=s.red;
}

// Frame of the Home strip (resources.py 51600 + frame): 0 dark, 1-12 lit
// segments, 13 all red, and 13 and 14 the two phases of the red flash.
inline int frame(const Settings& s,double rpm,uint64_t now) {
    if(rpm>=s.flash) return (now/250)%2 ? 13 : 14;
    if(rpm>=s.red) return 13;
    if(rpm<s.start) return 0;
    const int lit=1+int((rpm-s.start)*Segments/(s.red-s.start));
    return lit>Segments?Segments:lit;
}

// One record of 32-bit words, validated as a whole before it is used.
struct RecordV1 {
    uint32_t signature;
    int32_t values[FIELDS];
};
static const uint32_t SignatureV1=0x31535053; // "SPS1" in the little-endian file

inline Settings decode(const char *bytes,unsigned count) {
    const Settings fallback=defaults();
    if(count!=sizeof(RecordV1)) return fallback;
    RecordV1 record;
    memcpy(&record,bytes,sizeof record);
    if(record.signature!=SignatureV1) return fallback;
    Settings candidate=fallback;
    for(unsigned f=0;f<FIELDS;++f) set(candidate,f,record.values[f]);
    return valid(candidate)?candidate:fallback;
}

inline Settings load(const char *path) {
    char bytes[32];
    int fd=open(path,0);
    if(fd<0) return defaults();
    unsigned used=0;
    int n=0;
    while(used<sizeof bytes && (n=read(fd,bytes+used,sizeof bytes-used))>0) used+=unsigned(n);
    const bool ok=close(fd)==0 && n==0;
    return ok?decode(bytes,used):defaults();
}

inline bool save(const char *path,const Settings& settings) {
    if(!valid(settings)) return false;
    RecordV1 record;
    record.signature=SignatureV1;
    for(unsigned f=0;f<FIELDS;++f) record.values[f]=get(settings,f);
    char temporary[512];
    const int length=snprintf(temporary,sizeof temporary,"%s.XXXXXX",path);
    if(length<0 || unsigned(length)>=sizeof temporary) return false;
    const int fd=mkstemp(temporary);
    if(fd<0) return false;
    const char *bytes=reinterpret_cast<const char*>(&record);
    unsigned used=0;
    while(used<sizeof record) {
        const int n=write(fd,bytes+used,sizeof record-used);
        if(n<=0) break;
        used+=unsigned(n);
    }
    const bool flushed=used==sizeof record && fsync(fd)==0;
    if(close(fd)==0 && flushed && rename(temporary,path)==0) return true;
    unlink(temporary);
    return false;
}

// One detent is 100 RPM. Red stays at least 500 RPM above the start and at
// most at the flash; each point stops at its neighbours instead of moving them.
inline int turn(const Settings& s,unsigned f,int from,int detents) {
    const int value=from+detents*Step;
    int low=spec(f).low, high=spec(f).high;
    if(f==Start && high>s.red-MinimumGap) high=s.red-MinimumGap;
    if(f==Red && low<s.start+MinimumGap) low=s.start+MinimumGap;
    if(f==Red && high>s.flash) high=s.flash;
    if(f==Flash && low<s.red) low=s.red;
    return value<low?low:value>high?high:value;
}

inline void describeValue(char *out,unsigned size,const Settings& s,unsigned f) {
    const int rpm=get(s,f);
    snprintf(out,size,"%d,%03d RPM",rpm/1000,rpm%1000);
}
inline void describe(char *out,unsigned size,const Settings& s,unsigned f) {
    char value[24];
    describeValue(value,sizeof value,s,f);
    snprintf(out,size,"%s %s",spec(f).name,value);
}

class Editor {
    unsigned active;
    int tentative;
public:
    Editor():active(NoField),tentative(0) {}
    void cancel() { active=NoField; }
    bool editing(unsigned f) const { return active==f; }
    bool rotate(const Settings& s,unsigned f,int detents) {
        if(f>=FIELDS) return false;
        if(!detents) return true;
        tentative=turn(s,f,active==f?tentative:get(s,f),detents);
        active=f;
        return true;
    }
    Settings preview(const Settings& current) const {
        Settings result=current;
        if(active<FIELDS) set(result,active,tentative);
        return result;
    }
    // A press saves the displayed value; a press without a turn changes nothing.
    bool confirm(const char *path,Settings& current,unsigned f) {
        if(active!=f) return active==NoField;
        const Settings candidate=preview(current);
        cancel();
        if(!save(path,candidate)) return false;
        current=candidate;
        return true;
    }
};
}

#endif
