#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "g_trace.h"

using namespace trackday;

static bool near(double a, double b, double eps = 1e-4) {
    return fabs(a - b) <= eps;
}

static void checkPowAgeAndProjection() {
    assert(near(powAge1p8(0.0), 0.0, 1e-6));
    assert(near(powAge1p8(1.0), 1.0, 1e-6));
    for (int i = 1; i < 100; ++i) {
        const double x = i / 100.0;
        assert(near(powAge1p8(x), pow(x, 1.8), 1e-3));
    }

    // SupraLink sign convention: lon < 0 (Brake) projects UP (y < cy),
    // lon > 0 (Accel) projects DOWN (y > cy), lat < 0 Left, lat > 0 Right.
    double x = 0.0, y = 0.0;
    projectG(0.0, -1.5, 220.0, 190.0, 108.0, x, y);
    assert(near(x, 220.0) && near(y, 82.0));

    projectG(0.0, 0.75, 220.0, 190.0, 108.0, x, y);
    assert(near(x, 220.0) && near(y, 244.0));

    projectG(-1.5, 0.0, 220.0, 190.0, 108.0, x, y);
    assert(near(x, 112.0) && near(y, 190.0));

    // Diagonal beyond 1.5 g clamps onto the 1.5 g circle, never escaping into corners.
    projectG(1.5, -1.5, 220.0, 190.0, 108.0, x, y);
    const double dist = hypot(x - 220.0, y - 190.0);
    assert(near(dist, 108.0, 1e-2));

    // Degenerate radial triangles (area2 <= 2) are filtered out.
    assert(!isNonDegenerateSlice(220.0, 190.0, 220.0, 140.0, 220.0, 110.0));
    assert(isNonDegenerateSlice(220.0, 190.0, 220.0, 140.0, 235.0, 140.0));
}

static void checkPersistenceWindowAndGaps() {
    GTrace trace;
    GSnapshot snap;
    trace.snapshot(1000, Persist5s, true, snap);
    assert(snap.band == BandMissing && snap.count == 0);

    // Feed 13 seconds of 50 ms samples (261 samples).
    for (unsigned i = 0; i <= 260; ++i) {
        const uint64_t t = 1000 + uint64_t(i) * 50;
        const double lat = 0.8 * sin(i * 0.05);
        const double lon = -0.6 * cos(i * 0.05);
        trace.observe(t, true, lat, true, lon);
    }
    const uint64_t latest = 1000 + 260 * 50; // 14000 ms

    // 0.5 s window keeps samples in [13500..14000] => 11 samples.
    trace.snapshot(latest, Persist0p5s, true, snap);
    assert(snap.band == BandOperating);
    assert(snap.count == 11);
    assert(snap.trail[0].time == 13500 && snap.trail[snap.count - 1].time == 14000);

    // Default 5 s window keeps samples in [9000..14000] => 101 samples.
    trace.snapshot(latest, Persist5s, true, snap);
    assert(snap.count == 101);
    assert(snap.trail[0].time == 9000 && snap.trail[snap.count - 1].time == 14000);

    // Max 12 s window keeps samples in [2000..14000] => 241 samples.
    trace.snapshot(latest, Persist12s, true, snap);
    assert(snap.count == 241);
    assert(snap.trail[0].time == 2000 && snap.trail[snap.count - 1].time == 14000);

    // Gap > 250 ms sets gapBefore on the post-gap sample.
    trace.observe(14400, true, 0.5, true, -0.9);
    trace.snapshot(14400, Persist2s, true, snap);
    assert(snap.trail[snap.count - 1].gapBefore);

    // Cardinal peaks match SupraLink sign convention (lon < 0 = Brake, lon > 0 = Accel).
    assert(snap.cardinalPeak[gm::Brake].valid && snap.cardinalPeak[gm::Brake].value >= 0.89);
    assert(snap.cardinalPeak[gm::Accel].valid && snap.cardinalPeak[gm::Accel].value > 0.5);
    assert(snap.cardinalPeak[gm::Left].valid && snap.cardinalPeak[gm::Right].valid);
    assert(snap.combinedPeak.valid && snap.combinedPeak.value >= 1.0);

    // Projecting trail populates monotonic ageFrac and sliceFade.
    GViewPoint pts[G_MAX_TRAIL_SAMPLES];
    const unsigned n = GTrace::projectTrail(snap, Persist2s, 220.0, 190.0, 108.0, pts, G_MAX_TRAIL_SAMPLES);
    assert(n == snap.count);
    assert(near(pts[n - 1].ageFrac, 1.0) && near(pts[n - 1].sliceFade, 1.0));
    assert(pts[0].ageFrac < pts[n - 1].ageFrac);
}

static void checkStaleExpiryAndReset() {
    GTrace trace;
    GSnapshot snap;

    trace.observe(1000, true, -1.05, true, -1.15);
    trace.snapshot(1200, Persist5s, true, snap);
    assert(snap.band == BandOperating);

    // Overdue (>500 ms) marks STALE when showStale is enabled, or Operating while held if disabled.
    trace.snapshot(1600, Persist5s, true, snap);
    assert(snap.band == BandStale && snap.count == 1);
    trace.snapshot(1600, Persist5s, false, snap);
    assert(snap.band == BandOperating && snap.count == 1);

    // Hard expiry (>2500 ms) clears live readout to NO DATA while preserving drive peaks.
    trace.snapshot(3600, Persist5s, true, snap);
    assert(snap.band == BandMissing && snap.count == 0);
    assert(snap.cardinalPeak[gm::Left].valid && near(snap.cardinalPeak[gm::Left].value, 1.05));
    assert(snap.cardinalPeak[gm::Brake].valid && near(snap.cardinalPeak[gm::Brake].value, 1.15));

    // resetPeaks clears cardinal & combined peaks; interrupt clears live state only.
    trace.observe(4000, true, 0.4, true, 0.3);
    trace.resetPeaks();
    trace.snapshot(4050, Persist5s, true, snap);
    assert(snap.band == BandOperating);
    assert(!snap.cardinalPeak[gm::Left].valid && !snap.combinedPeak.valid);

    trace.interrupt();
    trace.snapshot(4050, Persist5s, true, snap);
    assert(snap.band == BandMissing);
}

int main() {
    checkPowAgeAndProjection();
    checkPersistenceWindowAndGaps();
    checkStaleExpiryAndReset();
    puts("PASS: Trackday time-windowed G tracer, area-slice decay and SupraLink sign convention");
    return 0;
}
