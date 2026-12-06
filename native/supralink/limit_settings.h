#ifndef SUPRALINK_LIMIT_SETTINGS_H
#define SUPRALINK_LIMIT_SETTINGS_H

#include "tire_settings.h"
#include "value_limits.h"

// Options > Warning limits: the editable part of limits::Settings, stored as
// whole tenths of degrees Celsius, PSI or crank-angle degrees.
namespace warnings {
enum Field { OilHot, CoolantHot, GearboxHot, IntakeCaution, IntakeCritical,
             OilReserve, KnockCaution, KnockCritical, FIELDS, NoField=FIELDS };
struct Spec { const char *name; int low, high; };
inline const Spec& spec(unsigned f) {
    static const Spec specs[FIELDS]={
        {"Oil hot above",1000,1500}, {"Coolant hot above",950,1300}, {"Gearbox hot above",900,1400},
        {"Intake caution from",300,800}, {"Intake critical above",400,1000},
        {"Margin caution below",0,150}, {"Ignition caution at",10,100}, {"Ignition critical at",20,150}};
    return specs[f<FIELDS?f:0];
}
inline int tenths(double v) { return int(v*10+(v<0?-.5:.5)); }
inline double *field(limits::Settings& s,unsigned f) {
    double *fields[FIELDS]={&s.oilHotC,&s.coolantHotC,&s.transHotC,&s.intakeCautionC,&s.intakeHotC,
                            &s.oilReservePsi,&s.knockCautionDeg,&s.knockCriticalDeg};
    return f<FIELDS?fields[f]:0;
}
inline int get(const limits::Settings& s,unsigned f) {
    return tenths(*field(const_cast<limits::Settings&>(s),f));
}
inline void set(limits::Settings& s,unsigned f,int value) { *field(s,f)=value/10.; }
inline bool temperature(unsigned f) { return f<=IntakeCritical; }

inline bool valid(const limits::Settings& s) {
    for(unsigned f=0;f<FIELDS;++f) {
        const int v=get(s,f);
        if(!(v>=spec(f).low && v<=spec(f).high)) return false;
    }
    return get(s,IntakeCaution)<get(s,IntakeCritical) && get(s,KnockCaution)<get(s,KnockCritical);
}

// One record of 32-bit words, validated as a whole before it is used.
struct RecordV1 {
    uint32_t signature;
    int32_t values[FIELDS];
};
static const uint32_t SignatureV1=0x31574c53; // "SLW1" in the little-endian file

inline limits::Settings decode(const char *bytes,unsigned count) {
    limits::Settings settings=limits::defaults();
    if(count!=sizeof(RecordV1)) return settings;
    RecordV1 record;
    memcpy(&record,bytes,sizeof record);
    if(record.signature!=SignatureV1) return settings;
    limits::Settings candidate=settings;
    for(unsigned f=0;f<FIELDS;++f) set(candidate,f,record.values[f]);
    return valid(candidate)?candidate:settings;
}

inline limits::Settings load(const char *path) {
    char bytes[64];
    int fd=open(path,0);
    if(fd<0) return limits::defaults();
    unsigned used=0;
    int n=0;
    while(used<sizeof bytes && (n=read(fd,bytes+used,sizeof bytes-used))>0) used+=unsigned(n);
    const bool ok=close(fd)==0 && n==0;
    return ok?decode(bytes,used):limits::defaults();
}

inline bool save(const char *path,const limits::Settings& settings) {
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

// Turn in display steps: one degree in the displayed temperature unit, half a
// PSI and half a degree of ignition angle. Caution stays below critical.
inline int turn(const limits::Settings& s,unsigned f,int from,int detents,bool fahrenheit) {
    int value=from;
    if(temperature(f) && fahrenheit) {
        const double degreesF=from/10.*1.8+32;
        const int whole=int(degreesF+(degreesF<0?-.5:.5))+detents;
        value=tenths((whole-32)/1.8);
    } else value+=detents*(temperature(f)?10:5);
    int low=spec(f).low, high=spec(f).high;
    if(f==IntakeCaution) high=get(s,IntakeCritical)-(fahrenheit?6:10);
    if(f==IntakeCritical) low=get(s,IntakeCaution)+(fahrenheit?6:10);
    if(f==KnockCaution) high=get(s,KnockCritical)-5;
    if(f==KnockCritical) low=get(s,KnockCaution)+5;
    return value<low?low:value>high?high:value;
}

// Native labels read single-byte text: no degree sign.
inline void describeValue(char *out,unsigned size,const limits::Settings& s,unsigned f,bool metric) {
    const double v=get(s,f)/10.;
    if(temperature(f)) snprintf(out,size,"%.0f %s",metric?v:v*1.8+32,metric?"C":"F");
    else if(f==OilReserve) {
        if(metric) snprintf(out,size,"%.2f bar",v/14.5038);
        else snprintf(out,size,"%.1f PSI",v);
    } else snprintf(out,size,"%.1f deg",v);
}
inline void describe(char *out,unsigned size,const limits::Settings& s,unsigned f,bool metric) {
    char value[24];
    describeValue(value,sizeof value,s,f,metric);
    snprintf(out,size,"%s %s",spec(f).name,value);
}

class Editor {
    unsigned active;
    int tentative;
public:
    Editor():active(NoField),tentative(0) {}
    void cancel() { active=NoField; }
    bool editing(unsigned f) const { return active==f; }
    bool rotate(const limits::Settings& s,unsigned f,int detents,bool fahrenheit) {
        if(f>=FIELDS) return false;
        if(!detents) return true;
        tentative=turn(s,f,active==f?tentative:get(s,f),detents,fahrenheit);
        active=f;
        return true;
    }
    limits::Settings preview(const limits::Settings& current) const {
        limits::Settings result=current;
        if(active<FIELDS) set(result,active,tentative);
        return result;
    }
    // A press saves the displayed value; a press without a turn changes nothing.
    bool confirm(const char *path,limits::Settings& current,unsigned f) {
        if(active!=f) return active==NoField;
        const limits::Settings candidate=preview(current);
        cancel();
        if(!save(path,candidate)) return false;
        current=candidate;
        return true;
    }
};
}
#endif
