#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "trackday_values.h"

using namespace trackday;

static bool near(double a, double b, double eps = 1e-6) {
    return fabs(a - b) <= eps;
}

static void checkConfigAndTokens() {
    const Config cfg = defaultConfig();
    assert(cfg.gaugeStyle == SolidBar);
    assert(cfg.gLayout == CleanRings);
    assert(cfg.tracerStyle == TracerSlice);
    assert(cfg.persistence == Persist5s);
    assert(validConfig(cfg));
    assert(persistenceMs(cfg.persistence) == 5000u);
    assert(persistenceMs(Persist0p5s) == 500u);
    assert(persistenceMs(Persist2s) == 2000u);
    assert(persistenceMs(Persist10s) == 10000u);
    assert(persistenceMs(Persist12s) == 12000u);
    assert(persistenceMs(Persistence(99)) == 5000u);

    // Pack/unpack and file persistence round-trip across all 6 gauge styles (incl. WhiskerBar).
    assert(GAUGE_STYLES == 6 && WhiskerBar == 5);
    for (unsigned g = 0; g < GAUGE_STYLES; ++g) {
        for (unsigned gl = 0; gl < G_LAYOUTS; ++gl) {
            for (unsigned tr = 0; tr < TRACER_STYLES; ++tr) {
                for (unsigned p = 0; p < PERSISTENCE_MODES; ++p) {
                    const Config c = {
                        GaugeStyle(g), GLayout(gl),
                        TracerStyle(tr), Persistence(p)
                    };
                    Config decoded = defaultConfig();
                    assert(unpackConfig(packConfig(c), decoded));
                    assert(decoded.gaugeStyle == c.gaugeStyle &&
                           decoded.gLayout == c.gLayout &&
                           decoded.tracerStyle == c.tracerStyle &&
                           decoded.persistence == c.persistence);
                }
            }
        }
    }
    Config invalid = cfg;
    invalid.gaugeStyle = GaugeStyle(GAUGE_STYLES);
    assert(!validConfig(invalid));
    assert(!unpackConfig(0x10000u, invalid));

    // File persistence round-trip and corrupt-file / older-signature fallback.
    const char* path = "trackday-config-test.bin";
    const char* tmp = "trackday-config-test.tmp";
    remove(path);
    remove(tmp);
    assert(loadConfig(path).gaugeStyle == SolidBar);
    const Config custom = {WhiskerBar, CardinalPeaks, TracerRibbon, Persist10s};
    assert(saveConfig(path, tmp, custom));
    const Config loaded = loadConfig(path);
    assert(loaded.gaugeStyle == WhiskerBar &&
           loaded.gLayout == CardinalPeaks && loaded.tracerStyle == TracerRibbon &&
           loaded.persistence == Persist10s);
    assert(!saveConfig(path, tmp, invalid));
    assert(loadConfig(path).gaugeStyle == WhiskerBar);
    FILE* bad = fopen(path, "wb");
    assert(bad && fwrite("bad", 1, 3, bad) == 3 && fclose(bad) == 0);
    assert(loadConfig(path).gaugeStyle == SolidBar);
    remove(path);
    remove(tmp);

    assert(MIN_FONT_PX == 19 && MIN_CAP_HEIGHT_BODY_PX == 14);
    assert(BAR_CORNER_RADIUS_PX == 0 && SOLID_BAR_MIN_FILL_PX == 2);
    assert(HERO_DIGITS_ALWAYS_WHITE);
    assert(NORMAL_BORDER_PX == 2 && ALERT_BORDER_PX == 4);
    assert(TEMP_SEGMENTS == 40 && OIL_PRESSURE_SEGMENTS == 40);
    assert(near(OIL_PRESSURE_SEGMENT_STEP_PSI, 2.5));
    assert(near(OIL_PRESSURE_STATIC_CRIT_PSI, 35.0));
    assert(near(OIL_PRESSURE_STATIC_WARN_PSI, 45.0));
    assert(near(OIL_PRESSURE_IDLE_GATE_RPM, 2000.0));
    assert(RGB_IDLE == 0xb4c5ccu && RGB_IDLE == RGB_MUTED);
    assert(ALERT_MIN_PERSIST_MS == 500);
    assert(near(ALERT_TEMP_CLEAR_DELTA_F, 5.0));
    assert(near(ALERT_OILP_CLEAR_DELTA_PSI, 3.0));
}

static void checkPaletteAndBadges() {
    // Stale, missing, and IDLE must always use neutral #b4c5cc, never warn amber.
    assert(RGB_STALE == 0xb4c5ccu && RGB_STALE == RGB_MUTED);
    assert(RGB_STALE != RGB_WARN);
    assert(!strcmp(badgeText(BandMissing), "NO DATA"));
    assert(!strcmp(badgeText(BandStale), "STALE"));
    assert(!strcmp(badgeText(BandIdle), "IDLE"));
    assert(!strcmp(badgeText(BandCold), ""));
    assert(!strcmp(badgeText(BandOperating), ""));
    assert(!strcmp(badgeText(BandWarn), "WARN"));
    assert(!strcmp(badgeText(BandCritical), "CRIT"));

    assert(badgeRgb(BandMissing) == RGB_STALE);
    assert(badgeRgb(BandStale) == RGB_STALE);
    assert(badgeRgb(BandIdle) == RGB_IDLE);
    assert(badgeRgb(BandWarn) == RGB_WARN);
    assert(badgeRgb(BandCritical) == RGB_CRITICAL);
    assert(badgeRgb(BandCold) == 0u && badgeRgb(BandOperating) == 0u);

    // Hero digits stay crisp white (#edf4f7) across Cold/Operating/Warn/Critical AND BandIdle
    // (fresh live PSI sample!), dimming to muted (#b4c5cc) ONLY on Stale or Missing.
    assert(heroTextRgb(BandCold) == RGB_TEXT);
    assert(heroTextRgb(BandOperating) == RGB_TEXT);
    assert(heroTextRgb(BandWarn) == RGB_TEXT);
    assert(heroTextRgb(BandCritical) == RGB_TEXT);
    assert(heroTextRgb(BandIdle) == RGB_TEXT);
    assert(heroTextRgb(BandStale) == RGB_MUTED);
    assert(heroTextRgb(BandMissing) == RGB_MUTED);
    assert(!isDegraded(BandIdle) && !isAlert(BandIdle) && isMutedGaugeState(BandIdle));
    assert(isDegraded(BandStale) && isMutedGaugeState(BandStale));

    // Card border stays neutral 2 px on BandIdle; escalates to 4 px only on Warn/Critical.
    assert(cardBorderPx(BandCold) == 2 && cardBorderRgb(BandCold) == RGB_BORDER);
    assert(cardBorderPx(BandOperating) == 2 && cardBorderRgb(BandOperating) == RGB_BORDER);
    assert(cardBorderPx(BandIdle) == 2 && cardBorderRgb(BandIdle) == RGB_BORDER);
    assert(cardBorderPx(BandStale) == 2 && cardBorderRgb(BandStale) == RGB_BORDER);
    assert(cardBorderPx(BandMissing) == 2 && cardBorderRgb(BandMissing) == RGB_BORDER);
    assert(cardBorderPx(BandWarn) == 4 && cardBorderRgb(BandWarn) == RGB_WARN);
    assert(cardBorderPx(BandCritical) == 4 && cardBorderRgb(BandCritical) == RGB_CRITICAL);

    // Active gauge element turns muted gray (ink band 0) on both BandStale and BandIdle.
    assert(barFillInkBand(BandCold) == 1);
    assert(barFillInkBand(BandOperating) == 2);
    assert(barFillInkBand(BandWarn) == 3);
    assert(barFillInkBand(BandCritical) == 4);
    assert(barFillInkBand(BandStale) == 0);
    assert(barFillInkBand(BandIdle) == 0);
    assert(barFillRgb(BandIdle) == RGB_IDLE);
}

static void checkSegmentStepAndFillRounding() {
    // 40-slice 2.5 PSI oil pressure rounding across static <35 / <45 PSI thresholds:
    // - 35 PSI Crit boundary = exact 14 slices; 45 PSI Warn boundary = exact 18 slices (4 amber slices!)
    // - 25 PSI idle reading = exact 10 slices; 68 PSI = 27 slices.
    assert(litSegmentCount(pressureScaleFraction(0.0), OIL_PRESSURE_SEGMENTS) == 0u);
    assert(litSegmentCount(pressureScaleFraction(1.24), OIL_PRESSURE_SEGMENTS) == 0u);
    assert(litSegmentCount(pressureScaleFraction(1.25), OIL_PRESSURE_SEGMENTS) == 1u);
    assert(litSegmentCount(pressureScaleFraction(25.0), OIL_PRESSURE_SEGMENTS) == 10u);
    assert(litSegmentCount(pressureScaleFraction(35.0), OIL_PRESSURE_SEGMENTS) == 14u);
    assert(litSegmentCount(pressureScaleFraction(40.0), OIL_PRESSURE_SEGMENTS) == 16u);
    assert(litSegmentCount(pressureScaleFraction(45.0), OIL_PRESSURE_SEGMENTS) == 18u);
    assert(litSegmentCount(pressureScaleFraction(68.0), OIL_PRESSURE_SEGMENTS) == 27u);
    assert(litSegmentCount(pressureScaleFraction(100.0), OIL_PRESSURE_SEGMENTS) == 40u);
}

static void checkFluidThresholdsAndMetricScales() {
    assert(classifyFluid(OilTemp, 140.0, false, false) == BandMissing);
    assert(classifyFluid(OilTemp, 140.0, true, true) == BandStale);

    assert(classifyFluid(OilTemp, 79.99, true, false) == BandCold);
    assert(classifyFluid(OilTemp, 80.0, true, false) == BandOperating);
    assert(classifyFluid(CoolantTemp, 79.99, true, false) == BandCold);
    assert(classifyFluid(TransTemp, 79.99, true, false) == BandCold);

    assert(classifyFluid(OilTemp, 124.99, true, false) == BandOperating);
    assert(classifyFluid(OilTemp, 125.0, true, false) == BandWarn);
    assert(classifyFluid(OilTemp, 134.99, true, false) == BandWarn);
    assert(classifyFluid(OilTemp, 135.0, true, false) == BandCritical);

    assert(classifyFluid(CoolantTemp, 110.0, true, false) == BandOperating);
    assert(classifyFluid(CoolantTemp, 114.99, true, false) == BandOperating);
    assert(classifyFluid(CoolantTemp, 115.0, true, false) == BandWarn);
    assert(classifyFluid(CoolantTemp, 119.99, true, false) == BandWarn);
    assert(classifyFluid(CoolantTemp, 120.0, true, false) == BandCritical);

    assert(classifyFluid(TransTemp, 109.99, true, false) == BandOperating);
    assert(classifyFluid(TransTemp, 110.0, true, false) == BandWarn);
    assert(classifyFluid(TransTemp, 119.99, true, false) == BandWarn);
    assert(classifyFluid(TransTemp, 120.0, true, false) == BandCritical);

    // Uniform 100-300 F and native 40-160 C bar scale fractions.
    assert(near(tempScaleFraction((100.0 - 32.0) / 1.8, true), 0.0));
    assert(near(tempScaleFraction((200.0 - 32.0) / 1.8, true), 0.5));
    assert(near(tempScaleFraction((300.0 - 32.0) / 1.8, true), 1.0));
    assert(near(tempScaleFraction(40.0, false), 0.0));
    assert(near(tempScaleFraction(100.0, false), 0.5));
    assert(near(tempScaleFraction(160.0, false), 1.0));

    // Native 0-100 PSI and 0-7 bar pressure scale fractions.
    assert(near(pressureScaleFraction(50.0, false), 0.5));
    assert(near(pressureScaleFraction(3.5 * 14.5038, true), 0.5));
    assert(near(pressureScaleFraction(7.0 * 14.5038, true), 1.0));
}

static void checkStaticOilPressureIdleGateAndMissingRpmFallback() {
    // 1. Live RPM >= 2,000: static Crit < 35 PSI, Warn < 45 PSI, Operating >= 45 PSI.
    OilPressureEval ok = evaluateOilPressure(68.0, true, false, 5800.0, true, false);
    assert(ok.rpmAvailable && !ok.idleGated);
    assert(near(ok.critFloorPsi, 35.0) && near(ok.warnFloorPsi, 45.0));
    assert(ok.band == BandOperating);

    OilPressureEval exact2k = evaluateOilPressure(40.0, true, false, 2000.0, true, false);
    assert(exact2k.rpmAvailable && !exact2k.idleGated && exact2k.band == BandWarn);

    OilPressureEval crit = evaluateOilPressure(32.0, true, false, 6500.0, true, false);
    assert(crit.rpmAvailable && !crit.idleGated && crit.band == BandCritical);

    // 2. Live RPM < 2,000 with fresh/valid PSI: pauses alerts and enters BandIdle
    //    regardless of whether PSI is 25 PSI (<35), 40 PSI (<45), or 55 PSI (>=45)!
    OilPressureEval hotIdle = evaluateOilPressure(25.0, true, false, 700.0, true, false);
    assert(hotIdle.rpmAvailable && hotIdle.idleGated && hotIdle.band == BandIdle);

    OilPressureEval highIdle = evaluateOilPressure(55.0, true, false, 1999.0, true, false);
    assert(highIdle.rpmAvailable && highIdle.idleGated && highIdle.band == BandIdle);

    // 3. Missing or Stale RPM while PSI is valid: must NOT falsely enter BandIdle!
    //    Evaluates directly against static <35 / <45 PSI with rpmAvailable = false.
    OilPressureEval noRpmCrit = evaluateOilPressure(25.0, true, false, 0.0, false, false);
    assert(!noRpmCrit.rpmAvailable && !noRpmCrit.idleGated && noRpmCrit.band == BandCritical);

    OilPressureEval noRpmWarn = evaluateOilPressure(40.0, true, false, 0.0, false, false);
    assert(!noRpmWarn.rpmAvailable && !noRpmWarn.idleGated && noRpmWarn.band == BandWarn);

    OilPressureEval staleRpmWarn = evaluateOilPressure(40.0, true, false, 700.0, true, true);
    assert(!staleRpmWarn.rpmAvailable && !staleRpmWarn.idleGated && staleRpmWarn.band == BandWarn);

    OilPressureEval noRpmOk = evaluateOilPressure(50.0, true, false, 0.0, false, false);
    assert(!noRpmOk.rpmAvailable && !noRpmOk.idleGated && noRpmOk.band == BandOperating);

    // 4. Stale or Missing PSI takes precedence over RPM idle gating!
    assert(evaluateOilPressure(25.0, false, false, 700.0, true, false).band == BandMissing);
    assert(evaluateOilPressure(25.0, true, true, 700.0, true, false).band == BandStale);
}

static void checkP20HysteresisPersistenceAndIdleTransitions() {
    // 1. FluidAlertFilter + DigitHold: < 500 ms spike above 257 F (125 C) does NOT
    //    trigger BandWarn and does NOT break the 1 Hz DigitHold!
    FluidAlertFilter oilFilter;
    DigitHold oilHold;
    uint64_t nextDue = 0;

    StateBand b = oilFilter.update(OilTemp, 110.0, true, false, 1000, &nextDue);
    assert(b == BandOperating && nextDue == 0);
    assert(near(oilHold.update(1000, toFahrenheit(110.0), b), 230.0));

    nextDue = 0;
    b = oilFilter.update(OilTemp, 126.0, true, false, 1200, &nextDue);
    assert(b == BandOperating && nextDue == 1700);
    assert(near(oilHold.update(1200, toFahrenheit(126.0), b), 230.0));

    nextDue = 0;
    b = oilFilter.update(OilTemp, 124.0, true, false, 1600, &nextDue);
    assert(b == BandOperating && nextDue == 0);

    assert(near(oilHold.update(2000, 240.0, BandOperating), 240.0));
    oilFilter.reset();
    oilFilter.update(OilTemp, 115.0, true, false, 2000);
    b = oilFilter.update(OilTemp, 125.5, true, false, 2050);
    assert(b == BandOperating);
    assert(near(oilHold.update(2050, toFahrenheit(125.5), b), 240.0));

    b = oilFilter.update(OilTemp, 125.5, true, false, 2550); // +500 ms => confirmed BandWarn!
    assert(b == BandWarn);
    assert(near(oilHold.update(2550, toFahrenheit(125.5), b), toFahrenheit(125.5)));

    assert(oilFilter.update(OilTemp, (256.0 - 32.0) / 1.8, true, false, 2700) == BandWarn);
    assert(oilFilter.update(OilTemp, (252.5 - 32.0) / 1.8, true, false, 2900) == BandWarn);
    assert(oilFilter.update(OilTemp, (252.0 - 32.0) / 1.8, true, false, 3100) == BandOperating);

    // 2. OilPressureAlertFilter with static <35 Crit / <45 Warn PSI + 3 PSI clear delta
    //    + 500 ms persistence + <2,000 RPM BandIdle gate transitions:
    OilPressureAlertFilter opFilter;
    DigitHold opHold;
    assert(opFilter.update(60.0, true, false, 4500.0, true, false, 1000).band == BandOperating);

    // Brief 300 ms dip to 41 PSI (<45 Warn) at 4500 RPM does not latch Warn:
    assert(opFilter.update(41.0, true, false, 4500.0, true, false, 1100).band == BandOperating);
    assert(opFilter.update(41.0, true, false, 4500.0, true, false, 1599).band == BandOperating);
    // At +500 ms (1600 ms), Warn latches!
    assert(opFilter.update(41.0, true, false, 4500.0, true, false, 1600).band == BandWarn);
    // Boundary oscillation 45..47.9 PSI (< 45 + 3 = 48 PSI) stays latched in BandWarn:
    assert(opFilter.update(46.0, true, false, 4500.0, true, false, 1800).band == BandWarn);
    assert(opFilter.update(47.9, true, false, 4500.0, true, false, 1900).band == BandWarn);
    // Clears at >= 48.0 PSI:
    assert(opFilter.update(48.0, true, false, 4500.0, true, false, 2000).band == BandOperating);

    // Escalate to Critical (<35 PSI for >= 500 ms), verify 38.0 PSI clear threshold:
    assert(opFilter.update(32.0, true, false, 5000.0, true, false, 2100).band == BandOperating);
    assert(opFilter.update(32.0, true, false, 5000.0, true, false, 2600).band == BandCritical);
    assert(opFilter.update(37.5, true, false, 5000.0, true, false, 2700).band == BandCritical);
    assert(opFilter.update(38.5, true, false, 5000.0, true, false, 2800).band == BandWarn);

    // Dropping below 2,000 RPM (e.g. clutching in to pit idle at 750 RPM, 25 PSI)
    // immediately enters BandIdle (0 ms delay) and clears latched alerts!
    OilPressureEval idleEv = opFilter.update(25.0, true, false, 750.0, true, false, 2850);
    assert(idleEv.band == BandIdle && idleEv.idleGated);
    // While in BandIdle, DigitHold continues updating live PSI at <= 1 Hz (not frozen like STALE!):
    assert(near(opHold.update(2850, 25.0, idleEv.band), 25.0));
    assert(near(opHold.update(3200, 27.0, idleEv.band), 25.0));
    assert(near(opHold.update(3850, 27.0, idleEv.band), 27.0));

    // Revving back >= 2,000 RPM with healthy 55 PSI immediately transitions BandIdle -> BandOperating:
    OilPressureEval revOk = opFilter.update(55.0, true, false, 3200.0, true, false, 4000);
    assert(revOk.band == BandOperating && !revOk.idleGated);
    assert(near(opHold.update(4000, 55.0, revOk.band), 55.0)); // immediate band-transition update!

    // Revving >= 2,000 RPM while pressure stays low (32 PSI < 35) transitions BandIdle -> BandOperating
    // during the 500 ms persistence window, then latches BandCritical at +500 ms:
    assert(opFilter.update(24.0, true, false, 800.0, true, false, 4100).band == BandIdle);
    assert(opFilter.update(32.0, true, false, 3000.0, true, false, 4200).band == BandOperating);
    assert(opFilter.update(32.0, true, false, 3000.0, true, false, 4699).band == BandOperating);
    assert(opFilter.update(32.0, true, false, 3000.0, true, false, 4700).band == BandCritical);

    // 3. Single-slot priority tie-breaker: Critical > Warn, OilP > Coolant > OilT > TransT.
    StateBand sev = BandMissing;
    assert(selectHighestPriorityAlert(BandIdle, BandCritical, BandCritical, BandCritical, &sev) == VitalCoolantTemp && sev == BandCritical);
    assert(selectHighestPriorityAlert(BandCritical, BandCritical, BandCritical, BandCritical, &sev) == VitalOilPressure && sev == BandCritical);
}

static void checkGCoachingAndZeroClean() {
    assert(classifyGMagnitude(1.2, false, false) == GCoachMuted);
    assert(classifyGMagnitude(1.2, true, true) == GCoachMuted);
    assert(classifyGMagnitude(0.0, true, false) == GCoachNeutral);
    assert(classifyGMagnitude(0.90, true, false) == GCoachNeutral);
    assert(classifyGMagnitude(0.95, true, false) == GCoachTransition);
    assert(near(gTransitionFraction(0.95), 0.5));
    assert(classifyGMagnitude(1.00, true, false) == GCoachGreen);
    assert(classifyGMagnitude(1.45, true, false) == GCoachGreen);

    assert(cleanZeroG(-0.004) == 0.0 && cleanZeroG(0.004) == 0.0);
    assert(near(cleanZeroG(-0.01), -0.01) && near(cleanZeroG(0.01), 0.01));
}

static void checkDigitHoldCadenceAndGValues() {
    DigitHold hold;
    assert(!hold.hasValue);

    assert(near(hold.update(1000, 210.0, BandOperating), 210.0));
    assert(near(hold.update(1300, 212.0, BandOperating), 210.0));
    assert(near(hold.update(1999, 214.0, BandOperating), 210.0));
    assert(near(hold.update(2000, 215.0, BandOperating), 215.0));

    assert(near(hold.update(2150, 258.0, BandWarn), 258.0));
    assert(near(hold.update(2300, 260.0, BandWarn), 258.0));
    assert(near(hold.update(2400, 276.0, BandCritical), 276.0));

    assert(near(hold.update(2500, 276.0, BandStale), 276.0));
    assert(near(hold.update(2600, 240.0, BandOperating), 240.0));

    assert(near(hold.update(2700, 0.0, BandMissing), 0.0));
    assert(!hold.hasValue);

    DigitHold latHold;
    assert(near(latHold.update(5000, -0.82, BandOperating), -0.82));
    assert(near(latHold.update(5050, -0.94, BandOperating), -0.82));
    assert(near(latHold.update(5950, -1.04, BandOperating), -0.82));
    assert(near(latHold.update(6000, -1.05, BandOperating), -1.05));
}

int main() {
    checkConfigAndTokens();
    checkPaletteAndBadges();
    checkSegmentStepAndFillRounding();
    checkFluidThresholdsAndMetricScales();
    checkStaticOilPressureIdleGateAndMissingRpmFallback();
    checkP20HysteresisPersistenceAndIdleTransitions();
    checkGCoachingAndZeroClean();
    checkDigitHoldCadenceAndGValues();
    puts("PASS: Trackday tokens (71b7200), static <35/<45 PSI, <2,000 RPM IDLE gate, WhiskerBar config, P20 hysteresis, and <=1 Hz digit hold");
    return 0;
}
