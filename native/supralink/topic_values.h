#ifndef SUPRALINK_TOPIC_VALUES_H
#define SUPRALINK_TOPIC_VALUES_H
#include "ignition_sweep.h"
#include "value_limits.h"
#include "cooling_workload.h"
namespace topics {
struct Reading {
    double value;
    bool ok,stale;
    Reading(double v=0,bool present=false,bool held=false):value(v),ok(present),stale(held) {}
};
inline double limit(double x,double lo,double hi) { return x<lo?lo:x>hi?hi:x; }
inline double scale(double x,double lo,double hi) { return limit((x-lo)/(hi-lo),0,1); }
inline bool temperature(int key) {
    return key==OIL_TEMP || key==COOLANT_TEMP_F || key==RADIATOR_OUTLET_TEMP || key==INTAKE_TEMP || key==AMBIENT_TEMP;
}
inline bool deltaTemp(int key) { return key==HEAT_SOAK_DELTA || key==COOLANT_RADIATOR_DELTA; }
inline double toF(double c) { return c*1.8+32; }
inline void number(char* text,unsigned capacity,double n,int decimals,bool sign=false) {
    snprintf(text,capacity,sign?"%+.*f":"%.*f",decimals,n);
    if(text[0]!='-') return;
    for(const char* p=text+1;*p;++p)
        if(*p!='0' && *p!='.') return;
    // Includes signed zero and values rounded to zero by the target's libc.
    if(sign) text[0]='+';
    else for(char* p=text;*p;++p) *p=p[1];
}
struct Values {
    Reading r[KEY_COUNT],median,deviation[6];
    Values(const snapshot& s,uint64_t comparable,uint64_t stale=0) {
        static const int channelsForKey[]={PRESSURE,-1,-1,OIL,::RPM,COOLANT,RADIATOR,-1,-1,
            PUMP_TARGET,PUMP_ACTUAL,PUMP_AMPS,INTAKE,OUTSIDE,-1,MANIFOLD,
            CYL1,CYL2,CYL3,CYL4,CYL5,CYL6,IGN_OUTPUT,IGN_ACTUAL,IGN_TARGET};
        for(int i=0;i<KEY_COUNT;++i) {
            int ch=channelsForKey[i];
            if(ch>=0 && (s.valid&BIT(ch))) r[i]=Reading(s.value[ch],true,(stale&BIT(ch))!=0);
        }
        if(r[RPM].ok && r[OIL_TEMP].ok && r[OIL_PRESSURE].ok) {
            r[OIL_PRESSURE_MIN]=Reading(limits::oilPressureFloor(r[RPM].value,r[OIL_TEMP].value),true,
                                        r[RPM].stale || r[OIL_TEMP].stale);
            r[OIL_PRESSURE_MARGIN]=Reading(r[OIL_PRESSURE].value-r[OIL_PRESSURE_MIN].value,true,
                                           r[OIL_PRESSURE].stale || r[OIL_PRESSURE_MIN].stale);
        }
        if(r[COOLANT_TEMP_F].ok && r[RADIATOR_OUTLET_TEMP].ok) {
            double engine=toF(r[COOLANT_TEMP_F].value),rad=toF(r[RADIATOR_OUTLET_TEMP].value);
            double delta=engine-rad;
            r[COOLANT_RADIATOR_DELTA]=Reading(delta/1.8,true,r[COOLANT_TEMP_F].stale || r[RADIATOR_OUTLET_TEMP].stale);
            if(r[WATER_PUMP_TARGET].ok && r[WATER_PUMP_ACTUAL].ok && r[WATER_PUMP_CURRENT].ok && (s.valid&BIT(SPEED)))
                r[COOLING_WORKLOAD_INDEX]=Reading(cooling::workload(r[COOLANT_TEMP_F].value,r[RADIATOR_OUTLET_TEMP].value,
                    r[WATER_PUMP_TARGET].value,r[WATER_PUMP_ACTUAL].value,r[WATER_PUMP_CURRENT].value,s.value[SPEED]),
                    true,(stale&page_channels(2))!=0);
        }
        if(r[INTAKE_TEMP].ok && r[AMBIENT_TEMP].ok)
            r[HEAT_SOAK_DELTA]=Reading(r[INTAKE_TEMP].value-r[AMBIENT_TEMP].value,true,r[INTAKE_TEMP].stale || r[AMBIENT_TEMP].stale);
        if(comparable) median=Reading(s.ignition.median,true);
        for(unsigned i=0;i<6;++i)
            if((comparable & (1u<<i)) && r[IGN_FIRE_ANGLE_CYL_1+i].ok)
                deviation[i]=Reading(s.ignition.deviation[i],true);
    }
};
}
#endif
