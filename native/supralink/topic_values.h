#ifndef SUPRALINK_TOPIC_VALUES_H
#define SUPRALINK_TOPIC_VALUES_H
namespace topics {
struct Reading {
    double value;
    bool ok;
    Reading(double v=0,bool fresh=false):value(v),ok(fresh) {}
};
inline double limit(double x,double lo,double hi) { return x<lo?lo:x>hi?hi:x; }
inline double scale(double x,double lo,double hi) { return limit((x-lo)/(hi-lo),0,1); }
inline bool temperature(int key) {
    return key==OIL_TEMP || key==COOLANT_TEMP_F || key==RADIATOR_OUTLET_TEMP || key==INTAKE_TEMP || key==AMBIENT_TEMP;
}
inline bool deltaTemp(int key) { return key==HEAT_SOAK_DELTA || key==COOLANT_RADIATOR_DELTA; }
inline double toF(double c) { return c*1.8+32; }
struct Values {
    Reading r[KEY_COUNT],median;
    Values(const snapshot& s) {
        static const int channelsForKey[]={PRESSURE,-1,-1,OIL,::RPM,COOLANT,RADIATOR,-1,-1,
            PUMP_TARGET,PUMP_ACTUAL,PUMP_AMPS,INTAKE,OUTSIDE,-1,MANIFOLD,
            CYL1,CYL2,CYL3,CYL4,CYL5,CYL6,IGN_OUTPUT,IGN_ACTUAL,IGN_TARGET};
        for(int i=0;i<KEY_COUNT;++i) {
            int ch=channelsForKey[i];
            if(ch>=0 && (s.valid&BIT(ch))) r[i]=Reading(s.value[ch],true);
        }
        if(r[RPM].ok && r[OIL_TEMP].ok && r[OIL_PRESSURE].ok) {
            double c=r[OIL_TEMP].value;
            double floor=18+limit(r[RPM].value,0,6500)*.007+(c>=120?-5:c>=110?-2:c<70?4:0);
            r[OIL_PRESSURE_MIN]=Reading(limit(floor,18,62),true);
            r[OIL_PRESSURE_MARGIN]=Reading(r[OIL_PRESSURE].value-r[OIL_PRESSURE_MIN].value,true);
        }
        if(r[COOLANT_TEMP_F].ok && r[RADIATOR_OUTLET_TEMP].ok) {
            double engine=toF(r[COOLANT_TEMP_F].value),rad=toF(r[RADIATOR_OUTLET_TEMP].value);
            double delta=engine-rad;
            r[COOLANT_RADIATOR_DELTA]=Reading(delta/1.8,true);
            if(r[WATER_PUMP_TARGET].ok && r[WATER_PUMP_ACTUAL].ok && r[WATER_PUMP_CURRENT].ok && (s.valid&BIT(SPEED))) {
                double target=r[WATER_PUMP_TARGET].value,actual=r[WATER_PUMP_ACTUAL].value;
                r[COOLING_WORKLOAD_INDEX]=Reading(scale(engine,200,235)*35+scale(rad,180,225)*20+
                    (1-scale(delta,8,35))*15+scale(target>actual?target:actual,90,220)*15+
                    scale(r[WATER_PUMP_CURRENT].value,10,35)*10+scale(engine,205,230)*(1-scale(s.value[SPEED],10,55))*5,true);
            }
        }
        if(r[INTAKE_TEMP].ok && r[AMBIENT_TEMP].ok)
            r[HEAT_SOAK_DELTA]=Reading(r[INTAKE_TEMP].value-r[AMBIENT_TEMP].value,true);
        double sorted[6]; unsigned n=0;
        for(int i=IGN_FIRE_ANGLE_CYL_1;i<=IGN_FIRE_ANGLE_CYL_6;++i) {
            if(!r[i].ok) continue;
            unsigned j=n++;
            while(j && sorted[j-1]>r[i].value) { sorted[j]=sorted[j-1]; --j; }
            sorted[j]=r[i].value;
        }
        if(n) median=Reading((sorted[n/2]+sorted[(n-1)/2])*.5,true);
    }
};
}
#endif
