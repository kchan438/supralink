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

// Only the three original one-byte fields have a SupraLink decoder.
// Preserve candidate payloads exactly as returned for comparison with a diagnostic reader.
inline void pumpReply(int row,const pump_test_result& r,char (&value)[40],char (&raw)[80]) {
    raw[0]=0;
    switch(r.status) {
    case PUMP_NRC: snprintf(value,sizeof value,"NRC %02X",(unsigned)r.nrc); return;
    case PUMP_TIMEOUT: snprintf(value,sizeof value,"TIMEOUT"); return;
    case PUMP_NO_REPLY: snprintf(value,sizeof value,"NO REPLY"); return;
    case PUMP_LINK_LOST: snprintf(value,sizeof value,"LINK LOST"); return;
    case PUMP_OK: break;
    default: snprintf(value,sizeof value,"WAIT"); return;
    }
    if(!r.length) { snprintf(value,sizeof value,"Empty payload"); return; }
    if(row<3 && r.length==1) {
        if(row<2) snprintf(value,sizeof value,"%u RPM",(unsigned)r.data[0]);
        else if(r.data[0]==255) snprintf(value,sizeof value,"Unavailable");
        else snprintf(value,sizeof value,"%.1f A",r.data[0]*0.5);
    } else if(r.length>sizeof r.data) {
        snprintf(value,sizeof value,"First %u of %u bytes",(unsigned)sizeof r.data,(unsigned)r.length);
    } else snprintf(value,sizeof value,"%u %s",(unsigned)r.length,r.length==1?"byte":"bytes");
    unsigned used=(unsigned)snprintf(raw,sizeof raw,"Raw");
    for(unsigned i=0;i<r.length && i<sizeof r.data;++i)
        used+=(unsigned)snprintf(raw+used,sizeof raw-used," %02X",(unsigned)r.data[i]);
}
}
#endif
