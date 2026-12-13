#ifndef SUPRALINK_IGNITION_SWEEP_H
#define SUPRALINK_IGNITION_SWEEP_H
#include "dashboard.h"

enum { IGNITION_SWEEP_MS=125, IGNITION_MAX_AGE_MS=250 };

struct ignition_sweep {
    uint64_t first;
    unsigned seen, candidates;
};

/* Returns 1 when this reading completed a comparison. Readings passed with one
 * timestamp come from one atomic grouped reply and have no skew between them. */
static inline int record_cylinder(struct ignition_sweep *sweep,struct snapshot *sample,
                                  unsigned channel,uint64_t now) {
    struct ignition_comparison *result=&sample->ignition;
    unsigned bit=1u<<(channel-CYL1);
    if(!(sample->valid & BIT(channel))) {
        sweep->seen=0;
        result->time=0;
        return 0;
    }
    if(!sweep->seen || (sweep->seen & bit) || now-sweep->first>IGNITION_SWEEP_MS) {
        sweep->first=now;
        sweep->seen=0;
    }
    sweep->seen|=bit;
    if(sweep->seen!=63) return 0;
    sweep->seen=0;

    double sorted[6];
    for(unsigned i=0;i<6;++i) {
        double angle=sample->value[CYL1+i];
        unsigned j=i;
        while(j && sorted[j-1]>angle) { sorted[j]=sorted[j-1]; --j; }
        sorted[j]=angle;
    }
    uint64_t elapsed=now-result->time;
    /* The previous comparison confirms a deviation while it is still current. */
    int previous_fresh=result->time && elapsed<=(result->hold ? result->hold : (uint32_t)IGNITION_MAX_AGE_MS);
    double median=(sorted[2]+sorted[3])*.5;
    double drift=0;
    if(previous_fresh && elapsed) {
        double shift=median-result->median;
        if(shift<0) shift=-shift;
        drift=shift*(unsigned)(now-sweep->first)/(unsigned)elapsed;
    }
    result->median=median;
    result->comparable=0;
    unsigned candidates=0;
    for(unsigned i=0;i<6;++i) {
        unsigned cylinder=1u<<i;
        double delta=sample->value[CYL1+i]-result->median;
        double previous=result->deviation[i];
        double magnitude=delta<0?-delta:delta;
        /* A common timing change can appear as an imbalance when replies span
         * time. Estimate that skew from the change between sweep medians. */
        if(magnitude<3) result->comparable|=cylinder;
        else if(magnitude>=3+drift) {
            candidates|=cylinder;
            if(previous_fresh && (sweep->candidates & cylinder) && (delta<0)==(previous<0))
                result->comparable|=cylinder;
        }
        result->deviation[i]=delta;
    }
    sweep->candidates=candidates;
    result->time=now;
    result->hold=0;
    return 1;
}

static inline uint64_t comparable_cylinders(const struct snapshot *s,uint64_t now) {
    const uint64_t hold=s->ignition.hold ? s->ignition.hold : (uint32_t)IGNITION_MAX_AGE_MS;
    return s->ignition.time && now>=s->ignition.time && now-s->ignition.time<=hold ?
           s->ignition.comparable : 0;
}
#endif
