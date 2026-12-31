// Generated from native/supralink/trackday_tokens.json by trackday_tokens.py.
// Do not edit by hand.
enum { MIN_FONT_PX = 19, MIN_CAP_HEIGHT_BODY_PX = 14, BAR_CORNER_RADIUS_PX = 0, SOLID_BAR_MIN_FILL_PX = 2, NORMAL_BORDER_PX = 2, ALERT_BORDER_PX = 4, DIGIT_HOLD_MS = 1000, ALERT_MIN_PERSIST_MS = 500 };
enum { DEFAULT_GAUGE_STYLE = 0, DEFAULT_G_LAYOUT = 0, DEFAULT_TRACER_STYLE = 3 };
static const bool HERO_DIGITS_ALWAYS_WHITE = true;
static const double ALERT_TEMP_CLEAR_DELTA_F = 5.0;
static const double ALERT_TEMP_CLEAR_DELTA_C = 2.77777778;
static const double ALERT_OILP_CLEAR_DELTA_PSI = 3.0;

static const unsigned RGB_BG = 0x03090du;
static const unsigned RGB_PANEL = 0x0b141au;
static const unsigned RGB_BADGE_BG = 0x111d23u;
static const unsigned RGB_BORDER = 0x4f6b78u;
static const unsigned RGB_TEXT = 0xedf4f7u;
static const unsigned RGB_WHITE = 0xf7fbfcu;
static const unsigned RGB_MUTED = 0xb4c5ccu;
static const unsigned RGB_TRACK = 0x1c333du;
static const unsigned RGB_MUTED_TRACK = 0x1b2930u;
static const unsigned RGB_RING_MAJOR = 0x9db4beu;
static const unsigned RGB_RING_MINOR = 0x5a7684u;
static const unsigned RGB_CROSSHAIR = 0x62818fu;
static const unsigned RGB_TICK_MINOR = 0x62818fu;
static const unsigned RGB_COLD = 0x37cafau;
static const unsigned RGB_OPERATING = 0x4ec496u;
static const unsigned RGB_WARN = 0xffbd4au;
static const unsigned RGB_CRITICAL = 0xff808cu;
static const unsigned RGB_STALE = 0xb4c5ccu;
static const unsigned RGB_IDLE = 0xb4c5ccu;
static const unsigned RGB_ZONE_COLD = 0x153b4eu;
static const unsigned RGB_ZONE_OPERATING = 0x143c2fu;
static const unsigned RGB_ZONE_WARN = 0x473413u;
static const unsigned RGB_ZONE_CRITICAL = 0x5c1d26u;
static const unsigned RGB_NEEDLE = 0xff7a29u;

static const double FLUID_COLD_C = 80.0;
static const double FLUID_COLD_F = 176.0;
static const double TEMP_SCALE_MIN_F = 100.0;
static const double TEMP_SCALE_MAX_F = 300.0;
static const double TEMP_SCALE_MIN_C = 40.0;
static const double TEMP_SCALE_MAX_C = 160.0;
enum { TEMP_SEGMENT_STEP_F = 5, TEMP_SEGMENTS = 40 };
static const double OIL_WARN_C = 125.0, OIL_CRITICAL_C = 135.0;
static const double OIL_WARN_F = 257.0, OIL_CRITICAL_F = 275.0;
static const double COOLANT_WARN_C = 115.0, COOLANT_CRITICAL_C = 120.0;
static const double COOLANT_WARN_F = 239.0, COOLANT_CRITICAL_F = 248.0;
static const double TRANS_WARN_C = 110.0, TRANS_CRITICAL_C = 120.0;
static const double TRANS_WARN_F = 230.0, TRANS_CRITICAL_F = 248.0;

static const double OIL_PRESSURE_STATIC_CRIT_PSI = 35.0;
static const double OIL_PRESSURE_STATIC_WARN_PSI = 45.0;
static const double OIL_PRESSURE_IDLE_GATE_RPM = 2000.0;
static const double OIL_PRESSURE_SCALE_MIN_PSI = 0.0;
static const double OIL_PRESSURE_SCALE_MAX_PSI = 100.0;
static const double OIL_PRESSURE_SCALE_MIN_BAR = 0.0;
static const double OIL_PRESSURE_SCALE_MAX_BAR = 7.0;
static const double OIL_PRESSURE_SEGMENT_STEP_PSI = 2.5;
enum { OIL_PRESSURE_SEGMENTS = 40 };

static const double G_NEUTRAL_MAX = 0.9;
static const double G_GREEN_REF = 1.0;
static const double G_SCALE_RADIUS = 1.5;
enum { G_PERSISTENCE_COUNT = 5, G_DEFAULT_PERSISTENCE_INDEX = 2 };
static const unsigned G_PERSISTENCE_MS[G_PERSISTENCE_COUNT] = {500u, 2000u, 5000u, 10000u, 12000u};
