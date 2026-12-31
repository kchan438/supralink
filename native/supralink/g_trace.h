#ifndef SUPRALINK_G_TRACE_H
#define SUPRALINK_G_TRACE_H
#include <stdint.h>
#include "g_meter.h"
#include "trackday_values.h"

// Time-windowed G-meter trail, cardinal peaks, and area-slice decay helpers for
// the sandboxed Trackday view. Follows SupraLink's gm::Model sign convention:
//   lat < 0 => Left  (West),  lat > 0 => Right (East)
//   lon < 0 => Brake (North / UP toward BRK), lon > 0 => Accel (South / DOWN toward ACC)
// Does not compute or render the 72-sector peak-envelope reach polygon.
namespace trackday {

enum {
    G_MIN_SAMPLE_STEP_MS = 15,
    G_GAP_BREAK_MS = gm::GapMs, // 250 ms break splits consecutive trail segments
    G_STALE_AFTER_MS = 500,     // >500 ms without a fresh CDS parcel marks STALE
    G_EXPIRE_AFTER_MS = 2500,   // >2.5 s expires to NO DATA (matches fast scalars)
    G_MAX_TRAIL_SAMPLES = 512   // >12 s at 40 Hz after 15 ms coalescing
};

struct GSample {
    uint64_t time;
    double lat;
    double lon;
    double magnitude;
    bool gapBefore;
};

struct GViewPoint {
    double x;
    double y;
    double magnitude;
    double ageFrac;   // 0 at persistence cutoff -> 1 at newest sample
    double sliceFade; // ageFrac^1.8 decay for Area slice wedges
    bool gapBefore;
};

struct GSnapshot {
    StateBand band; // BandOperating when live, BandStale, or BandMissing
    double lat;
    double lon;
    double total;
    gm::Value cardinalPeak[4]; // gm::Left, gm::Right, gm::Brake, gm::Accel
    gm::Value combinedPeak;
    unsigned count;
    GSample trail[G_MAX_TRAIL_SAMPLES];
};

// Portable freestanding finite check (works on GCC/Clang and MSVC without <math.h>).
inline bool isFiniteDouble(double v) {
#ifdef _MSC_VER
    return v == v && (v - v) == 0.0;
#else
    return __builtin_isfinite(v);
#endif
}

// Freestanding Newton sqrt on [0, 1] for tail-decay shaping.
inline double unitSqrt(double x) {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    double r = 0.5 + 0.5 * x;
    for (unsigned i = 0; i < 5; ++i) r = 0.5 * (r + x / r);
    return r;
}

// Freestanding approximation to pow(ageFrac, 1.8) on [0, 1]:
// 0.8 * x^1.75 + 0.2 * x^2 matches pow(x, 1.8) within 0.0007 across [0, 1].
inline double powAge1p8(double ageFrac) {
    const double x = clampVal(ageFrac, 0.0, 1.0);
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    const double xSqrt = unitSqrt(x);
    const double x3_4 = unitSqrt(x * xSqrt); // x^(3/4)
    return 0.8 * (x * x3_4) + 0.2 * (x * x);
}

// Circular 1.5 g clamp so diagonal excursions stay on the outer ring and never
// collide with outside BRK / ACC / L / R or cardinal-peak labels.
inline void projectG(double lat, double lon, double cx, double cy, double radius, double& outX, double& outY) {
    const double mag = gm::length(lat, lon);
    if (mag > G_SCALE_RADIUS) {
        const double k = G_SCALE_RADIUS / mag;
        lat *= k;
        lon *= k;
    }
    outX = cx + lat * (radius / G_SCALE_RADIUS);
    outY = cy + lon * (radius / G_SCALE_RADIUS); // lon < 0 (Brake) projects UP (y < cy)
}

// Twice the signed triangle area |(a - c) x (b - c)| in pixel^2; skip wedges <= 2.0.
inline double sliceTriangleArea2(double cx, double cy, double ax, double ay, double bx, double by) {
    const double cross = (ax - cx) * (by - cy) - (ay - cy) * (bx - cx);
    return cross < 0.0 ? -cross : cross;
}

inline bool isNonDegenerateSlice(double cx, double cy, double ax, double ay, double bx, double by) {
    return sliceTriangleArea2(cx, cy, ax, ay, bx, by) > 2.0;
}

class GTrace {
    GSample ring[G_MAX_TRAIL_SAMPLES];
    unsigned head;
    unsigned count;
    uint64_t lastValidTime;
    double lastLat;
    double lastLon;
    bool haveSample;
    bool faulted;
    gm::Value peaks[4];
    gm::Value maxCombined;

    GSample& slot(unsigned i) {
        return ring[(head + i) % G_MAX_TRAIL_SAMPLES];
    }
    const GSample& slot(unsigned i) const {
        return ring[(head + i) % G_MAX_TRAIL_SAMPLES];
    }
    static void raisePeak(gm::Value& peak, double candidate) {
        if (candidate > 0.0 && (!peak.valid || candidate > peak.value))
            peak.set(candidate);
    }
    void evictOlderThan(uint64_t now, unsigned horizonMs) {
        while (count > 0) {
            const uint64_t t = slot(0).time;
            if (now >= t && (now - t) > uint64_t(horizonMs)) {
                head = (head + 1) % G_MAX_TRAIL_SAMPLES;
                --count;
            } else {
                break;
            }
        }
    }

public:
    GTrace() {
        resetAll();
    }

    void resetAll() {
        head = 0;
        count = 0;
        lastValidTime = 0;
        lastLat = 0.0;
        lastLon = 0.0;
        haveSample = false;
        faulted = false;
        resetPeaks();
    }

    void interrupt() {
        head = 0;
        count = 0;
        lastValidTime = 0;
        lastLat = 0.0;
        lastLon = 0.0;
        haveSample = false;
        faulted = false;
    }

    void resetPeaks() {
        for (unsigned i = 0; i < 4; ++i) peaks[i] = gm::Value();
        maxCombined = gm::Value();
    }

    void observe(uint64_t t, bool latValid, double lat, bool lonValid, double lon) {
        if (!latValid || !lonValid || !isFiniteDouble(lat) || !isFiniteDouble(lon)) {
            faulted = true;
            return;
        }
        if (haveSample && t < lastValidTime) {
            // Non-monotonic timestamp: restart live trail cleanly while preserving drive peaks.
            head = 0;
            count = 0;
            haveSample = false;
        }

        const bool gap = !haveSample || faulted || (t - lastValidTime) > uint64_t(G_GAP_BREAK_MS);
        const double mag = gm::length(lat, lon);

        raisePeak(peaks[gm::Left], -lat);
        raisePeak(peaks[gm::Right], lat);
        raisePeak(peaks[gm::Brake], -lon);
        raisePeak(peaks[gm::Accel], lon);
        raisePeak(maxCombined, mag);

        // Keep up to the max 12 s persistence horizon in storage so switching
        // Persistence in Options immediately reveals existing history.
        const unsigned maxHorizonMs = G_PERSISTENCE_MS[G_PERSISTENCE_COUNT - 1];
        evictOlderThan(t, maxHorizonMs);

        if (count > 0 && !gap && (t - slot(count - 1).time) < uint64_t(G_MIN_SAMPLE_STEP_MS)) {
            GSample& latest = slot(count - 1);
            latest.time = t;
            latest.lat = lat;
            latest.lon = lon;
            latest.magnitude = mag;
        } else {
            if (count == G_MAX_TRAIL_SAMPLES) {
                head = (head + 1) % G_MAX_TRAIL_SAMPLES;
                --count;
            }
            GSample& dst = slot(count++);
            dst.time = t;
            dst.lat = lat;
            dst.lon = lon;
            dst.magnitude = mag;
            dst.gapBefore = gap;
        }

        lastValidTime = t;
        lastLat = lat;
        lastLon = lon;
        haveSample = true;
        faulted = false;
    }

    struct Signature {
        uint64_t lastValidTime;
        unsigned count;
        double lastLat, lastLon;
        bool haveSample, faulted;
        StateBand band;
        gm::Value peaks[4];
        gm::Value combined;
    };

    void signature(uint64_t now, bool showStale, Signature& out) const {
        out.lastValidTime = lastValidTime;
        out.count = count;
        out.lastLat = lastLat;
        out.lastLon = lastLon;
        out.haveSample = haveSample;
        out.faulted = faulted;
        if (!haveSample || now < lastValidTime || (now - lastValidTime) > uint64_t(G_EXPIRE_AFTER_MS))
            out.band = BandMissing;
        else if ((faulted || (now - lastValidTime) > uint64_t(G_STALE_AFTER_MS)) && showStale)
            out.band = BandStale;
        else
            out.band = BandOperating;
        for (unsigned i = 0; i < 4; ++i) out.peaks[i] = peaks[i];
        out.combined = maxCombined;
    }

    void snapshot(uint64_t now, Persistence p, bool showStale, GSnapshot& out) const {
        for (unsigned i = 0; i < 4; ++i) out.cardinalPeak[i] = peaks[i];
        out.combinedPeak = maxCombined;
        out.count = 0;

        if (!haveSample || now < lastValidTime || (now - lastValidTime) > uint64_t(G_EXPIRE_AFTER_MS)) {
            out.band = BandMissing;
            out.lat = 0.0;
            out.lon = 0.0;
            out.total = 0.0;
            return;
        }

        const bool overdue = faulted || (now - lastValidTime) > uint64_t(G_STALE_AFTER_MS);
        out.band = (overdue && showStale) ? BandStale : BandOperating;
        out.lat = lastLat;
        out.lon = lastLon;
        out.total = gm::length(lastLat, lastLon);

        const uint64_t windowMs = uint64_t(persistenceMs(p));
        // When stale, anchor the trail window to lastValidTime so the frozen
        // trace stays visible in muted gray until fresh data or hard expiry.
        const uint64_t refTime = overdue ? lastValidTime : now;
        for (unsigned i = 0; i < count; ++i) {
            const GSample& s = slot(i);
            if (refTime >= s.time && (refTime - s.time) <= windowMs) {
                GSample copied = s;
                if (out.count == 0) copied.gapBefore = true;
                out.trail[out.count++] = copied;
            }
        }
    }

    static unsigned projectTrail(
        const GSnapshot& snap, Persistence p,
        double cx, double cy, double radius,
        GViewPoint* outPoints, unsigned maxPoints)
    {
        if (snap.band == BandMissing || snap.count == 0 || maxPoints == 0) return 0;
        const double windowMs = double(persistenceMs(p));
        const uint64_t newestTime = snap.trail[snap.count - 1].time;
        const unsigned start = snap.count > maxPoints ? (snap.count - maxPoints) : 0;
        unsigned n = 0;
        for (unsigned i = start; i < snap.count; ++i) {
            const GSample& s = snap.trail[i];
            GViewPoint& pt = outPoints[n];
            projectG(s.lat, s.lon, cx, cy, radius, pt.x, pt.y);
            pt.magnitude = s.magnitude;
            const double ageMs = newestTime >= s.time ? double(newestTime - s.time) : 0.0;
            pt.ageFrac = windowMs > 0.0 ? clampVal(1.0 - ageMs / windowMs, 0.0, 1.0) : 1.0;
            pt.sliceFade = powAge1p8(pt.ageFrac);
            pt.gapBefore = (n == 0) ? true : s.gapBefore;
            ++n;
        }
        return n;
    }
};

} // namespace trackday
#endif
