#ifndef SUPRALINK_ENTRY_GAUGES_H
#define SUPRALINK_ENTRY_GAUGES_H
#include "../supralink/dashboard.h"

struct gauge {
    unsigned channel, precision;
    const char *unit;
    unsigned expiry;
};

static const struct gauge gauges[] = {
#define GAUGE(id, label, decimals, unit, expiry) {id, decimals, unit, expiry},
#include "gauges.def"
#undef GAUGE
};
enum { GAUGE_COUNT = sizeof gauges / sizeof gauges[0] };

/* A private pipe connects two processes built together. A zero timestamp
 * explicitly clears an individual reading, including on a negative reply. */
struct reading {
    uint64_t stamp;
    double value;
};
struct frame { struct reading samples[GAUGE_COUNT]; };
#endif
