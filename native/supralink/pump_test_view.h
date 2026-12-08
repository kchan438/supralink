#ifndef SUPRALINK_PUMP_TEST_VIEW_H
#define SUPRALINK_PUMP_TEST_VIEW_H
#include "factory_tires.h"

namespace topics {
inline bool pumpRepliesChanged(const snapshot& previous,const snapshot& current) {
    const unsigned char* a=reinterpret_cast<const unsigned char*>(previous.pump_test);
    const unsigned char* b=reinterpret_cast<const unsigned char*>(current.pump_test);
    for(unsigned i=0;i<sizeof current.pump_test;++i)
        if(a[i]!=b[i]) return true;
    return false;
}
enum PumpTransport { PumpOffline, PumpHsfz, PumpMost };
inline PumpTransport pumpTransport(const snapshot& s,unsigned visit,uint64_t now) {
    if(s.page!=2 || s.page_generation!=visit || !s.link_generation ||
       !factory_fresh(s.time,now,DIAGNOSTIC_TTL_MS)) return PumpOffline;
    return s.recent_tires & SNAPSHOT_DME_MOST ? PumpMost : PumpHsfz;
}

// Interpret only exact-width payloads. Keep the bytes visible for parked verification.
inline void pumpReply(int row,const pump_test_result& r,char (&value)[40],char (&raw)[80]) {
    snprintf(value,sizeof value,"--");
    raw[0]=0;
    switch(r.status) {
    case PUMP_NRC: snprintf(raw,sizeof raw,"NRC %02X",(unsigned)r.nrc); return;
    case PUMP_TIMEOUT: snprintf(raw,sizeof raw,"Timeout"); return;
    case PUMP_NO_REPLY: snprintf(raw,sizeof raw,"No reply"); return;
    case PUMP_LINK_LOST: snprintf(raw,sizeof raw,"Link lost"); return;
    case PUMP_OK: break;
    default: return;
    }
    unsigned used=(unsigned)snprintf(raw,sizeof raw,"Raw");
    for(unsigned i=0;i<r.length && i<sizeof r.data;++i)
        used+=(unsigned)snprintf(raw+used,sizeof raw-used," %02X",(unsigned)r.data[i]);
    const unsigned expected=row==PROBE_TURBO_FEEDBACK?13u:row==PROBE_TURBO_TARGET?1u:2u;
    if(r.length!=expected) {
        snprintf(value,sizeof value,"Unexpected length (%u)",(unsigned)r.length);
        return;
    }
    if(row==PROBE_TURBO_FEEDBACK) {
        char amps[12]="--";
        if(r.data[2]!=0xff) snprintf(amps,sizeof amps,"%.1f",r.data[2]/5.);
        snprintf(value,sizeof value,"%u RPM   %s A",(unsigned)r.data[5],amps);
    } else if(row==PROBE_TURBO_TARGET) {
        snprintf(value,sizeof value,"%u RPM",(unsigned)r.data[0]);
    } else {
        const int request=(int16_t)(256u*r.data[0]+r.data[1]);
        if(request>=0 && request<=10000)
            snprintf(value,sizeof value,"%.1f %%",request/100.);
    }
}
}
#endif
