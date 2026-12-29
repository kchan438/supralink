#ifndef SUPRALINK_ENTRY_DISPLAY_H
#define SUPRALINK_ENTRY_DISPLAY_H
#include "gauges.h"
#include "platform/cds_fallback.h"
#include <stdio.h>

inline bool fallbackSignal(unsigned channel, CdsFallback::Signal& signal) {
    switch (channel) {
    case RPM: signal=CdsFallback::RPM; return true;
    case OIL: signal=CdsFallback::OIL; return true;
    case COOLANT: signal=CdsFallback::COOLANT; return true;
    default: return false;
    }
}

typedef char Label[40];
inline void formatReading(Label& label, const gauge& g, const reading& input,
                          const CdsFallback& cds, uint64_t now) {
    double value=input.value;
    const bool fresh=input.stamp && now>=input.stamp && now-input.stamp<g.expiry;
    if (!fresh) {
        CdsFallback::Signal signal;
        if (!fallbackSignal(g.channel,signal) || !cds.get(signal,value)) {
            strcpy(label,"--");
            return;
        }
    }
    snprintf(label,sizeof label,"%.*f %s%s",int(g.precision),value,g.unit,fresh ? "" : " (CDS)");
}
#endif
