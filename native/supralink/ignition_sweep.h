#ifndef SUPRALINK_IGNITION_SWEEP_H
#define SUPRALINK_IGNITION_SWEEP_H
#include "dashboard.h"

enum { IGNITION_SWEEP_MS=125, IGNITION_MAX_AGE_MS=250 };

struct ignition_sweep {
    uint64_t first;
    unsigned seen;
};

static inline void record_cylinder(struct ignition_sweep *sweep,struct snapshot *sample,
                                   unsigned channel,uint64_t now) {
    struct ignition_comparison *result=&sample->ignition;
    unsigned bit=1u<<(channel-CYL1);
    if(!(sample->valid & BIT(channel))) {
        sweep->seen=0;
        result->time=0;
        return;
    }
    if(!sweep->seen || (sweep->seen & bit) || now-sweep->first>IGNITION_SWEEP_MS) {
        sweep->first=now;
        sweep->seen=0;
    }
    sweep->seen|=bit;
    if(sweep->seen!=63) return;
    sweep->seen=0;

    double sorted[6];
    for(unsigned i=0;i<6;++i) {
        double angle=sample->value[CYL1+i];
        unsigned j=i;
        while(j && sorted[j-1]>angle) { sorted[j]=sorted[j-1]; --j; }
        sorted[j]=angle;
    }
    int previous_fresh=result->time && now-result->time<=IGNITION_MAX_AGE_MS;
    result->median=(sorted[2]+sorted[3])*.5;
    result->comparable=0;
    for(unsigned i=0;i<6;++i) {
        double delta=sample->value[CYL1+i]-result->median;
        double previous=result->deviation[i];
        /* A common timing change can land in the middle of a sweep. Require
         * the same direction of outlier in a second sweep before coloring it. */
        if((delta>-3 && delta<3) || (previous_fresh &&
           ((delta>=3 && previous>=3) || (delta<=-3 && previous<=-3))))
            result->comparable|=1u<<i;
        result->deviation[i]=delta;
    }
    result->time=now;
}

static inline uint64_t comparable_cylinders(const struct snapshot *s,uint64_t now) {
    return s->ignition.time && now>=s->ignition.time && now-s->ignition.time<=IGNITION_MAX_AGE_MS ?
           s->ignition.comparable : 0;
}
#endif
