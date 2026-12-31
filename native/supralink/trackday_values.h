#ifndef SUPRALINK_TRACKDAY_VALUES_H
#define SUPRALINK_TRACKDAY_VALUES_H
#include <stdint.h>
#include "guest_io.h"

// Sandboxed value classification, P20 hysteresis + 500 ms persistence filter,
// static Oil Pressure (<35 Crit / <45 Warn PSI) with <2,000 RPM muted-gray IDLE
// gate, G-meter coaching reference, and <=1 Hz alphanumeric digit cadence for
// the Trackday all-in-one view.
// Constants are generated from trackday_tokens.json into trackday_tokens.inc.
namespace trackday {

#include "trackday_tokens.inc"

// In-app iDrive Options > Display > Trackday configuration surface (4 radio submenus;
// major scale ticks and static <35 / <45 PSI Oil Pressure with <2,000 RPM IDLE gate
// are hardcoded always on).
enum GaugeStyle {
    SolidBar = 0,
    SegmentedBar = 1,
    ArcFill = 2,
    ArcChevron = 3,
    ArcNeedle = 4,
    WhiskerBar = 5,
    GAUGE_STYLES = 6
};
enum GLayout {
    CleanRings = 0,
    CardinalPeaks = 1,
    BarCross = 2,
    G_LAYOUTS = 3
};
enum TracerStyle {
    TracerLine = 0,
    TracerDots = 1,
    TracerRibbon = 2,
    TracerSlice = 3,
    TRACER_STYLES = 4
};
enum Persistence {
    Persist0p5s = 0,
    Persist2s = 1,
    Persist5s = 2,
    Persist10s = 3,
    Persist12s = 4,
    PERSISTENCE_MODES = G_PERSISTENCE_COUNT
};

struct Config {
    GaugeStyle gaugeStyle;
    GLayout gLayout;
    TracerStyle tracerStyle;
    Persistence persistence;
};

inline Config defaultConfig() {
    const Config c = {
        GaugeStyle(DEFAULT_GAUGE_STYLE),
        GLayout(DEFAULT_G_LAYOUT),
        TracerStyle(DEFAULT_TRACER_STYLE),
        Persistence(G_DEFAULT_PERSISTENCE_INDEX)
    };
    return c;
}

inline bool validConfig(const Config& c) {
    return unsigned(c.gaugeStyle) < unsigned(GAUGE_STYLES) &&
           unsigned(c.gLayout) < unsigned(G_LAYOUTS) &&
           unsigned(c.tracerStyle) < unsigned(TRACER_STYLES) &&
           unsigned(c.persistence) < unsigned(PERSISTENCE_MODES);
}

inline Config& currentConfig() {
    static Config cfg = defaultConfig();
    return cfg;
}

struct ConfigRecord {
    uint32_t signature;
    uint32_t packed;
};
static const uint32_t CONFIG_SIGNATURE = 0x32445453u; // "STD2"

inline uint32_t packConfig(const Config& c) {
    return (uint32_t(c.gaugeStyle) & 0xfu) |
           ((uint32_t(c.gLayout) & 0xfu) << 4) |
           ((uint32_t(c.tracerStyle) & 0xfu) << 8) |
           ((uint32_t(c.persistence) & 0xfu) << 12);
}

inline bool unpackConfig(uint32_t packed, Config& out) {
    if (packed & ~0xffffu) return false;
    const Config candidate = {
        GaugeStyle(packed & 0xfu),
        GLayout((packed >> 4) & 0xfu),
        TracerStyle((packed >> 8) & 0xfu),
        Persistence((packed >> 12) & 0xfu)
    };
    if (!validConfig(candidate)) return false;
    out = candidate;
    return true;
}

#if __STDC_HOSTED__
typedef FILE ConfigFile;
#else
typedef void ConfigFile;
#endif

inline Config loadConfig(const char* path) {
    ConfigFile* f = fopen(path, "rb");
    if (!f) return defaultConfig();
    ConfigRecord rec = {0, 0};
    char extra = 0;
    const bool whole = fread(&rec, 1, sizeof rec, f) == sizeof rec && !fread(&extra, 1, 1, f);
    fclose(f);
    Config out = defaultConfig();
    if (!whole || rec.signature != CONFIG_SIGNATURE || !unpackConfig(rec.packed, out))
        return defaultConfig();
    return out;
}

inline bool saveConfig(const char* path, const char* temporary, const Config& c) {
    if (!validConfig(c)) return false;
    ConfigFile* f = fopen(temporary, "wb");
    if (!f) return false;
    const ConfigRecord rec = {CONFIG_SIGNATURE, packConfig(c)};
    const bool written = fwrite(&rec, sizeof rec, 1, f) == 1;
    if (fclose(f) != 0 || !written) return false;
#ifdef _WIN32
    remove(path);
#endif
    return rename(temporary, path) == 0;
}

inline unsigned persistenceMs(Persistence p) {
    const unsigned idx = unsigned(p) < unsigned(G_PERSISTENCE_COUNT)
        ? unsigned(p)
        : unsigned(G_DEFAULT_PERSISTENCE_INDEX);
    return G_PERSISTENCE_MS[idx];
}

enum StateBand {
    BandMissing = 0,
    BandCold = 1,
    BandOperating = 2,
    BandWarn = 3,
    BandCritical = 4,
    BandStale = 5,
    BandIdle = 6 // Fresh sensor reading with alert evaluation paused (<2,000 RPM)
};

enum FluidKind {
    OilTemp = 0,
    CoolantTemp = 1,
    TransTemp = 2
};

// Alert priority order from alertPolicy.priorityOrder (single-slot shared cues only;
// never used to hide or demote simultaneous Critical cards on the 2x2 Trackday grid).
enum VitalSlot {
    VitalNone = -1,
    VitalOilPressure = 0,
    VitalCoolantTemp = 1,
    VitalOilTemp = 2,
    VitalTransTemp = 3
};

inline double clampVal(double x, double lo, double hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

inline double toFahrenheit(double celsius) {
    return celsius * 1.8 + 32.0;
}

inline double barFromPsi(double psi) {
    return psi / 14.5038;
}

inline bool isAlert(StateBand b) {
    return b == BandWarn || b == BandCritical;
}

inline bool isDegraded(StateBand b) {
    return b == BandMissing || b == BandStale;
}

inline bool isMutedGaugeState(StateBand b) {
    return b == BandStale || b == BandIdle;
}

inline const char* badgeText(StateBand b) {
    switch (b) {
    case BandMissing: return "NO DATA";
    case BandWarn: return "WARN";
    case BandCritical: return "CRIT";
    case BandStale: return "STALE";
    case BandIdle: return "IDLE";
    default: return "";
    }
}

inline unsigned badgeRgb(StateBand b) {
    switch (b) {
    case BandMissing:
    case BandStale: return RGB_STALE; // neutral #b4c5cc, never amber
    case BandIdle: return RGB_IDLE;   // neutral #b4c5cc muted IDLE badge
    case BandWarn: return RGB_WARN;
    case BandCritical: return RGB_CRITICAL;
    default: return 0u;
    }
}

// Hero digits stay crisp white (#edf4f7) across Cold/Operating/Warn/Critical AND
// BandIdle (the PSI reading itself is live and fresh!); only degraded readings
// (Stale / Missing) dim to muted (#b4c5cc).
inline unsigned heroTextRgb(StateBand b) {
    return isDegraded(b) ? RGB_MUTED : RGB_TEXT;
}

inline int cardBorderPx(StateBand b) {
    return isAlert(b) ? int(ALERT_BORDER_PX) : int(NORMAL_BORDER_PX);
}

inline unsigned cardBorderRgb(StateBand b) {
    if (b == BandWarn) return RGB_WARN;
    if (b == BandCritical) return RGB_CRITICAL;
    return RGB_BORDER;
}

inline unsigned barFillRgb(StateBand b) {
    switch (b) {
    case BandCold: return RGB_COLD;
    case BandOperating: return RGB_OPERATING;
    case BandWarn: return RGB_WARN;
    case BandCritical: return RGB_CRITICAL;
    case BandStale: return RGB_STALE;
    case BandIdle: return RGB_IDLE;
    default: return RGB_MUTED_TRACK;
    }
}

inline int barFillInkBand(StateBand b) {
    switch (b) {
    case BandCold: return 1;
    case BandOperating: return 2;
    case BandWarn: return 3;
    case BandCritical: return 4;
    case BandStale:
    case BandIdle: return 0; // muted #b4c5cc active element when STALE or IDLE-gated!
    default: return 0;
    }
}

// Exact nearest-slice segment count for segmented horizontal bars (40 slices across
// 100-300 F or 0-100 PSI => 5 F or 2.5 PSI per slice).
inline unsigned litSegmentCount(double valFrac, unsigned segCount) {
    if (segCount == 0) return 0u;
    const double clamped = clampVal(valFrac, 0.0, 1.0);
    return unsigned(clamped * double(segCount) + 0.5);
}

inline double fluidWarnC(FluidKind kind) {
    return kind == OilTemp ? OIL_WARN_C
         : kind == CoolantTemp ? COOLANT_WARN_C
         : TRANS_WARN_C;
}

inline double fluidCriticalC(FluidKind kind) {
    return kind == OilTemp ? OIL_CRITICAL_C
         : kind == CoolantTemp ? COOLANT_CRITICAL_C
         : TRANS_CRITICAL_C;
}

inline double fluidWarnF(FluidKind kind) {
    return kind == OilTemp ? OIL_WARN_F
         : kind == CoolantTemp ? COOLANT_WARN_F
         : TRANS_WARN_F;
}

inline double fluidCriticalF(FluidKind kind) {
    return kind == OilTemp ? OIL_CRITICAL_F
         : kind == CoolantTemp ? COOLANT_CRITICAL_F
         : TRANS_CRITICAL_F;
}

// Raw instantaneous fluid classification (inclusive >= Warn and >= Critical boundaries).
inline StateBand classifyFluid(FluidKind kind, double celsius, bool present, bool stale) {
    if (!present) return BandMissing;
    if (stale) return BandStale;
    if (celsius < FLUID_COLD_C) return BandCold;
    if (celsius >= fluidCriticalC(kind)) return BandCritical;
    if (celsius >= fluidWarnC(kind)) return BandWarn;
    return BandOperating;
}

// Uniform 100-300 F (or clean 40-160 C in metric mode) truncated track-range bar fraction in [0, 1].
inline double tempScaleFraction(double celsius, bool fahrenheit = true) {
    if (fahrenheit) {
        const double f = toFahrenheit(celsius);
        return clampVal((f - TEMP_SCALE_MIN_F) / (TEMP_SCALE_MAX_F - TEMP_SCALE_MIN_F), 0.0, 1.0);
    }
    return clampVal((celsius - TEMP_SCALE_MIN_C) / (TEMP_SCALE_MAX_C - TEMP_SCALE_MIN_C), 0.0, 1.0);
}

// Single static Oil Pressure path: Crit < 35 PSI, Warn < 45 PSI, IDLE-gated < 2,000 RPM.

struct OilPressureEval {
    StateBand band;
    double critFloorPsi;
    double warnFloorPsi;
    bool rpmAvailable;
    bool idleGated;
};

// Default balanced static Oil Pressure evaluation (trackday-hmi-guide@71b7200):
// - Static Crit < 35 PSI (2.4 bar), Static Warn < 45 PSI (3.1 bar) on 0-100 PSI (0-7 bar) scale
//   with zero sliding ticks.
// - When PSI is valid/fresh and live RPM < 2,000, pauses alert checking and returns BandIdle
//   (neutral card border, muted gray #b4c5cc active gauge element + IDLE badge, crisp white
//   hero digits, and "Alerts paused <2,000 RPM" caption).
// - If RPM is missing or stale while PSI is valid/fresh, does NOT falsely enter IDLE:
//   evaluates directly against static <35 / <45 PSI and sets rpmAvailable = false so the
//   caption notes RPM is unavailable.
inline OilPressureEval evaluateOilPressure(
    double psi, bool psiPresent, bool psiStale,
    double rpm, bool rpmPresent, bool rpmStale)
{
    OilPressureEval out;
    out.critFloorPsi = OIL_PRESSURE_STATIC_CRIT_PSI;
    out.warnFloorPsi = OIL_PRESSURE_STATIC_WARN_PSI;
    out.rpmAvailable = rpmPresent && !rpmStale;
    out.idleGated = false;

    if (!psiPresent) {
        out.band = BandMissing;
    } else if (psiStale) {
        out.band = BandStale;
    } else if (out.rpmAvailable && rpm < OIL_PRESSURE_IDLE_GATE_RPM) {
        out.idleGated = true;
        out.band = BandIdle;
    } else if (psi < out.critFloorPsi) {
        out.band = BandCritical;
    } else if (psi < out.warnFloorPsi) {
        out.band = BandWarn;
    } else {
        out.band = BandOperating;
    }
    return out;
}

// 0-100 PSI (or clean 0-7 bar in metric mode) linear scale fraction in [0, 1].
inline double pressureScaleFraction(double psi, bool metricBar = false) {
    if (metricBar) {
        const double b = barFromPsi(psi);
        return clampVal((b - OIL_PRESSURE_SCALE_MIN_BAR) / (OIL_PRESSURE_SCALE_MAX_BAR - OIL_PRESSURE_SCALE_MIN_BAR), 0.0, 1.0);
    }
    return clampVal(
        (psi - OIL_PRESSURE_SCALE_MIN_PSI) / (OIL_PRESSURE_SCALE_MAX_PSI - OIL_PRESSURE_SCALE_MIN_PSI),
        0.0, 1.0);
}

// Principle 20 (alertPolicy): 500 ms persistence + hysteresis clear deadband
// (5 F below high-temp thresholds; 3 PSI above static <35 / <45 PSI oil pressure floors).
// Missing, Stale, and <2,000 RPM BandIdle states take effect immediately (0 ms delay).
struct FluidAlertFilter {
    StateBand latched;
    uint64_t warnSinceMs;
    uint64_t critSinceMs;
    bool hasWarnTimer;
    bool hasCritTimer;

    FluidAlertFilter() : latched(BandMissing), warnSinceMs(0), critSinceMs(0),
                         hasWarnTimer(false), hasCritTimer(false) {}

    void reset() {
        latched = BandMissing;
        warnSinceMs = 0;
        critSinceMs = 0;
        hasWarnTimer = false;
        hasCritTimer = false;
    }

    StateBand update(FluidKind kind, double celsius, bool present, bool stale,
                     uint64_t nowMs, uint64_t* outNextConfirmMs = 0)
    {
        if (!present) {
            reset();
            return BandMissing;
        }
        if (stale) {
            hasWarnTimer = false;
            hasCritTimer = false;
            latched = BandStale;
            return BandStale;
        }

        const double tempF = toFahrenheit(celsius);
        const double warnC = fluidWarnC(kind);
        const double critC = fluidCriticalC(kind);
        const double warnClearF = fluidWarnF(kind) - ALERT_TEMP_CLEAR_DELTA_F + 1e-9;
        const double critClearF = fluidCriticalF(kind) - ALERT_TEMP_CLEAR_DELTA_F + 1e-9;
        const StateBand baseBand = (celsius < FLUID_COLD_C) ? BandCold : BandOperating;

        if (celsius >= warnC) {
            if (!hasWarnTimer || nowMs < warnSinceMs) {
                warnSinceMs = nowMs;
                hasWarnTimer = true;
            }
        } else {
            hasWarnTimer = false;
        }

        if (celsius >= critC) {
            if (!hasCritTimer || nowMs < critSinceMs) {
                critSinceMs = nowMs;
                hasCritTimer = true;
            }
        } else {
            hasCritTimer = false;
        }

        const bool warnPersisted = hasWarnTimer && (nowMs - warnSinceMs) >= uint64_t(ALERT_MIN_PERSIST_MS);
        const bool critPersisted = hasCritTimer && (nowMs - critSinceMs) >= uint64_t(ALERT_MIN_PERSIST_MS);

        if (latched == BandCritical) {
            if (tempF > critClearF) {
                latched = BandCritical;
            } else if (tempF > warnClearF) {
                latched = BandWarn;
            } else {
                latched = baseBand;
            }
        } else if (latched == BandWarn) {
            if (critPersisted) {
                latched = BandCritical;
            } else if (tempF > warnClearF) {
                latched = BandWarn;
            } else {
                latched = baseBand;
            }
        } else {
            if (critPersisted) {
                latched = BandCritical;
            } else if (warnPersisted) {
                latched = BandWarn;
            } else {
                latched = baseBand;
            }
        }

        if (outNextConfirmMs) {
            if (hasCritTimer && !critPersisted && latched != BandCritical) {
                const uint64_t due = critSinceMs + uint64_t(ALERT_MIN_PERSIST_MS);
                if (*outNextConfirmMs == 0 || due < *outNextConfirmMs) *outNextConfirmMs = due;
            }
            if (hasWarnTimer && !warnPersisted && latched != BandWarn && latched != BandCritical) {
                const uint64_t due = warnSinceMs + uint64_t(ALERT_MIN_PERSIST_MS);
                if (*outNextConfirmMs == 0 || due < *outNextConfirmMs) *outNextConfirmMs = due;
            }
        }
        return latched;
    }
};

struct OilPressureAlertFilter {
    StateBand latched;
    uint64_t warnSinceMs;
    uint64_t critSinceMs;
    bool hasWarnTimer;
    bool hasCritTimer;

    OilPressureAlertFilter() : latched(BandMissing), warnSinceMs(0), critSinceMs(0),
                               hasWarnTimer(false), hasCritTimer(false) {}

    void reset() {
        latched = BandMissing;
        warnSinceMs = 0;
        critSinceMs = 0;
        hasWarnTimer = false;
        hasCritTimer = false;
    }

    OilPressureEval update(
        double psi, bool psiPresent, bool psiStale,
        double rpm, bool rpmPresent, bool rpmStale,
        uint64_t nowMs, uint64_t* outNextConfirmMs = 0)
    {
        OilPressureEval ev = evaluateOilPressure(
            psi, psiPresent, psiStale, rpm, rpmPresent, rpmStale);

        if (!psiPresent) {
            reset();
            ev.band = BandMissing;
            return ev;
        }
        if (psiStale) {
            hasWarnTimer = false;
            hasCritTimer = false;
            latched = BandStale;
            ev.band = BandStale;
            return ev;
        }
        // Below 2,000 RPM (with valid/fresh RPM), immediately pause alert evaluation,
        // clear any latched Warn/Crit state & persistence timers, and enter BandIdle!
        if (ev.idleGated) {
            hasWarnTimer = false;
            hasCritTimer = false;
            latched = BandIdle;
            ev.band = BandIdle;
            return ev;
        }

        const double warnClearPsi = ev.warnFloorPsi + ALERT_OILP_CLEAR_DELTA_PSI - 1e-9;
        const double critClearPsi = ev.critFloorPsi + ALERT_OILP_CLEAR_DELTA_PSI - 1e-9;

        if (psi < ev.warnFloorPsi) {
            if (!hasWarnTimer || nowMs < warnSinceMs) {
                warnSinceMs = nowMs;
                hasWarnTimer = true;
            }
        } else {
            hasWarnTimer = false;
        }

        if (psi < ev.critFloorPsi) {
            if (!hasCritTimer || nowMs < critSinceMs) {
                critSinceMs = nowMs;
                hasCritTimer = true;
            }
        } else {
            hasCritTimer = false;
        }

        const bool warnPersisted = hasWarnTimer && (nowMs - warnSinceMs) >= uint64_t(ALERT_MIN_PERSIST_MS);
        const bool critPersisted = hasCritTimer && (nowMs - critSinceMs) >= uint64_t(ALERT_MIN_PERSIST_MS);

        if (latched == BandCritical) {
            if (psi < critClearPsi) {
                latched = BandCritical;
            } else if (psi < warnClearPsi) {
                latched = BandWarn;
            } else {
                latched = BandOperating;
            }
        } else if (latched == BandWarn) {
            if (critPersisted) {
                latched = BandCritical;
            } else if (psi < warnClearPsi) {
                latched = BandWarn;
            } else {
                latched = BandOperating;
            }
        } else {
            if (critPersisted) {
                latched = BandCritical;
            } else if (warnPersisted) {
                latched = BandWarn;
            } else {
                latched = BandOperating;
            }
        }

        if (outNextConfirmMs) {
            if (hasCritTimer && !critPersisted && latched != BandCritical) {
                const uint64_t due = critSinceMs + uint64_t(ALERT_MIN_PERSIST_MS);
                if (*outNextConfirmMs == 0 || due < *outNextConfirmMs) *outNextConfirmMs = due;
            }
            if (hasWarnTimer && !warnPersisted && latched != BandWarn && latched != BandCritical) {
                const uint64_t due = warnSinceMs + uint64_t(ALERT_MIN_PERSIST_MS);
                if (*outNextConfirmMs == 0 || due < *outNextConfirmMs) *outNextConfirmMs = due;
            }
        }
        ev.band = latched;
        return ev;
    }
};

// Single-slot tie-breaker (Principle 20: Critical > Warn, then
// OilPressure > CoolantTemp > OilTemp > TransTemp).
// Never use this to suppress a simultaneous Critical card on the 2x2 grid.
inline VitalSlot selectHighestPriorityAlert(
    StateBand oilPressureBand, StateBand coolantBand,
    StateBand oilTempBand, StateBand transTempBand,
    StateBand* outSeverity = 0)
{
    const StateBand bands[4] = {oilPressureBand, coolantBand, oilTempBand, transTempBand};
    for (int target = int(BandCritical); target >= int(BandWarn); --target) {
        for (int slot = 0; slot < 4; ++slot) {
            if (int(bands[slot]) == target) {
                if (outSeverity) *outSeverity = StateBand(target);
                return VitalSlot(slot);
            }
        }
    }
    if (outSeverity) *outSeverity = BandOperating;
    return VitalNone;
}

// Non-alert G-meter coaching color reference: neutral white ball / gray tracer <= 0.90 g,
// blending into green >= 1.00 g (avoids semantic collision with Cold #37cafa).
enum GCoachBand {
    GCoachMuted = 0,
    GCoachNeutral = 1,
    GCoachTransition = 2,
    GCoachGreen = 3
};

inline GCoachBand classifyGMagnitude(double magnitudeG, bool present, bool stale) {
    if (!present || stale) return GCoachMuted;
    if (magnitudeG <= G_NEUTRAL_MAX) return GCoachNeutral;
    if (magnitudeG >= G_GREEN_REF) return GCoachGreen;
    return GCoachTransition;
}

inline double gTransitionFraction(double magnitudeG) {
    return clampVal((magnitudeG - G_NEUTRAL_MAX) / (G_GREEN_REF - G_NEUTRAL_MAX), 0.0, 1.0);
}

// Prevent "-0.00g" jitter near zero (matches mockup fmtG deadband).
inline double cleanZeroG(double g) {
    return (g > -0.005 && g < 0.005) ? 0.0 : g;
}

// FAA HF-STD-001B §5.6.5.1.1 / Principle 13 & Principle 20: cap live alphanumeric
// digits (both hero vital readouts and bottom LAT/LONG/TOTAL G readouts) to <= 1 Hz
// during steady state while bypassing the hold immediately ONLY on a confirmed
// (post-persistence/hysteresis) state-band transition.
// Note: BandIdle is a live sensor state (unlike BandStale), so digits continue
// updating at <= 1 Hz while IDLE-gated and bypass immediately on IDLE <-> active transitions.
struct DigitHold {
    double shownValue;
    uint64_t latchedAtMs;
    StateBand latchedBand;
    bool hasValue;

    DigitHold() : shownValue(0.0), latchedAtMs(0), latchedBand(BandMissing), hasValue(false) {}

    void reset() {
        shownValue = 0.0;
        latchedAtMs = 0;
        latchedBand = BandMissing;
        hasValue = false;
    }

    double update(uint64_t nowMs, double liveValue, StateBand confirmedBand) {
        if (confirmedBand == BandMissing) {
            reset();
            return 0.0;
        }
        if (confirmedBand == BandStale) {
            if (!hasValue) {
                shownValue = liveValue;
                latchedAtMs = nowMs;
                hasValue = true;
            }
            latchedBand = BandStale;
            return shownValue;
        }
        const bool bandChanged = !hasValue || latchedBand != confirmedBand;
        const bool due = nowMs < latchedAtMs || (nowMs - latchedAtMs) >= uint64_t(DIGIT_HOLD_MS);
        if (bandChanged || due) {
            shownValue = liveValue;
            latchedAtMs = nowMs;
            latchedBand = confirmedBand;
            hasValue = true;
        }
        return shownValue;
    }
};

} // namespace trackday
#endif
