#ifndef SUPRALINK_DASHBOARD_H
#define SUPRALINK_DASHBOARD_H
#include <stdint.h>

/* Bump whenever the collector/plugin pipe record layout changes. */
#define SUPRALINK_SNAPSHOT_ABI "SupraLink snapshot ABI: 16"

enum channel { BOOST, RPM, PEDAL, BRAKE, AFR, INTAKE, OUTSIDE, OIL, COOLANT, TRANS,
               FL_P, FL_T, FR_P, FR_T, RL_P, RL_T, RR_P, RR_T,
               PRESSURE, RADIATOR, PUMP_TARGET, PUMP_ACTUAL, PUMP_AMPS, SPEED, MANIFOLD, CYL1, CYL2, CYL3, CYL4, CYL5, CYL6, IGN_OUTPUT, IGN_ACTUAL, IGN_TARGET, TURBO_PUMP_ACTUAL, TURBO_PUMP_CURRENT, TURBO_PUMP_TARGET, RADIATOR_FAN_REQUEST, PRE_THROTTLE, RAIL_ACTUAL, RAIL_TARGET, FUEL_TEMP, FUEL_FLOW, CHANNELS };
#define BIT(ch) ((uint64_t)1 << (ch))
#define WHEEL_BITS ((uint64_t)255 << FL_P)
enum { OVERVIEW_PAGE = 0, OIL_PAGE = 1, INTAKE_PAGE = 2, IGNITION_PAGE = 3,
       G_METER_PAGE = 4, TRACKDAY_PAGE = 5, LAST_PAGE = TRACKDAY_PAGE,
       LAST_COLLECTOR_PAGE = TRACKDAY_PAGE,
       /* Optional, after the dashboard pages (page_list.h). The plugin asks the
        * collector for the Overview set there: its engine speed gates Max Cooling. */
       MHD_PAGE = LAST_PAGE + 1 };
static inline int swipe_page(int page,int gesture,int tabs) {
    if(gesture!=0 && gesture!=2) return page;
    const int next=page+(gesture==0?1:-1);
    return next>=0 && next<tabs ? next : page;
}
/* The cooling half of Oil & Cooling. These values change slowly, so they
 * leave most of the link to engine speed and oil pressure (page_interval). */
#define COOLING_BITS (BIT(COOLANT)|BIT(RADIATOR)|BIT(TURBO_PUMP_ACTUAL)|BIT(TURBO_PUMP_CURRENT)|BIT(TURBO_PUMP_TARGET)|BIT(RADIATOR_FAN_REQUEST))
#define TRACKDAY_TEMP_BITS (BIT(OIL)|BIT(COOLANT)|BIT(TRANS))
static inline uint64_t page_channels(unsigned page) {
    switch(page) {
    case OVERVIEW_PAGE: return BIT(BOOST)|BIT(RPM)|BIT(AFR)|BIT(PRESSURE)|BIT(INTAKE)|
                   BIT(OUTSIDE)|BIT(OIL)|BIT(COOLANT)|BIT(TRANS)|WHEEL_BITS;
    case OIL_PAGE: return BIT(PRESSURE)|BIT(RPM)|BIT(OIL)|COOLING_BITS;
    case INTAKE_PAGE: return BIT(INTAKE)|BIT(OUTSIDE)|BIT(MANIFOLD)|BIT(BOOST)|BIT(RPM)|BIT(AFR)|
                              BIT(PRE_THROTTLE)|BIT(FUEL_TEMP)|BIT(FUEL_FLOW)|BIT(RAIL_ACTUAL)|BIT(RAIL_TARGET);
    case IGNITION_PAGE: return ((BIT(IGN_TARGET)<<1)-BIT(CYL1));
    case G_METER_PAGE: return BIT(RPM)|BIT(PRESSURE);
    case TRACKDAY_PAGE: return BIT(RPM)|BIT(PRESSURE)|TRACKDAY_TEMP_BITS;
    case MHD_PAGE: return BIT(RPM);
    default: return 0;
    }
}
/* Drive watch: the values behind the drive peaks and the warning markers of
 * pages that are not on screen. The collector reads the ones the visible page
 * does not poll in spare turns. A MOST read takes about 300 ms, too slow for
 * boost peaks or comparable cylinder sweeps. RPM is read right after oil
 * pressure so the two give one pressure margin. */
static inline uint64_t watch_channels(int on_most) {
    uint64_t watch=BIT(OIL)|BIT(COOLANT)|BIT(TRANS)|BIT(INTAKE)|BIT(RADIATOR)|BIT(PRESSURE)|BIT(RPM);
    if(!on_most) watch|=BIT(BOOST)|((BIT(CYL6)<<1)-BIT(CYL1));
    return watch;
}
static inline unsigned watch_interval(unsigned ch) {
    if(ch==BOOST) return 250;
    if(ch==PRESSURE) return 500;
    if(ch>=CYL1 && ch<=CYL6) return 1000;
    return 2000;
}
/* Besides a page number, the plugin sends these bytes on the control pipe
 * for pedal load and the local stats page over Ignition. */
enum { CONTROL_FULL_LOAD = 0x80, CONTROL_PART_LOAD = 0x81, CONTROL_IGNITION_STATS = 0x82, FULL_LOAD_SWEEP_MS = 250 };
/* Knock control pulls timing under load, so a background cylinder sweep at
 * full load runs every 250 ms instead of every second. A slow link keeps the
 * sweep below a fifth of its time and never slower than at part load. */
static inline unsigned watch_sweep_interval(int full_load,unsigned sweep_ms) {
    const unsigned normal=watch_interval(CYL1), fastest=FULL_LOAD_SWEEP_MS, spaced=5*sweep_ms;
    if(!full_load) return normal;
    return spaced<fastest ? fastest : spaced>normal ? normal : spaced;
}
/* Hidden comparisons retain the one-second watch target and 20% ceiling. */
static inline unsigned stats_ignition_interval(unsigned cost) {
    return 5*cost>watch_interval(CYL1) ? 5*cost : watch_interval(CYL1);
}
/* A zero hold selects IGNITION_MAX_AGE_MS for a serial comparison. */
struct ignition_comparison {
    uint64_t time;
    uint32_t comparable, hold;
    double median, deviation[6];
};
/* The Cooling probe keeps the bytes following the echoed DID. Length is the
 * received payload size even when only a prefix fits on the dashboard. */
enum pump_test_status { PUMP_WAITING, PUMP_OK, PUMP_NRC, PUMP_NO_REPLY, PUMP_LINK_LOST, PUMP_TIMEOUT };
enum cooling_probe { PROBE_PUMP_TARGET, PROBE_PUMP_ACTUAL, PROBE_PUMP_AMPS, PROBE_TURBO_FEEDBACK, PROBE_TURBO_TARGET, PROBE_FAN_REQUEST, COOLING_PROBES };
struct pump_test_result {
    unsigned char status, nrc, length, data[16];
};
enum { ENET_UNKNOWN, ENET_CONFIGURED, ENET_DEFAULT, ENET_DISCOVERED, ENET_MULTIPLE };
static inline const char *enet_source_name(unsigned source) {
    switch(source) {
    case ENET_DEFAULT: return "default";
    case ENET_CONFIGURED: return "configured";
    case ENET_DISCOVERED: return "discovered";
    default: return "unknown";
    }
}
struct enet_target { unsigned char ip[4], source; };
/* One event per packet. NONE carries no new context. START brackets the
 * following MOST comparisons. PAIRED qualifies only this cylinder group. */
enum { IGN_LOAD_NONE, IGN_LOAD_OFF, IGN_LOAD_START, IGN_LOAD_PAIRED, IGN_LOAD_RESET=4 };
enum { IGN_LOAD_MS=600, IGN_LOAD_WINDOW_MAX=2*IGN_LOAD_MS };
static inline int ignition_loaded(unsigned rpm_raw,unsigned filling_raw) {
    /* B58 4807 is 0.5 rpm/count, 5813 is 0.75% relative filling/count.
     * Provisional thresholds until logged during a loaded drive. */
    return rpm_raw>=6000 && rpm_raw<=14000 && filling_raw>=80 && filling_raw<255;
}
struct snapshot {
    uint64_t time, valid;
    unsigned recent_tires, page;
    double value[CHANNELS];
    uint64_t brake_read, speed_read;
    struct ignition_comparison ignition;
    /* Completed attempts, including failed groups. Check valid for each
     * result. A page acknowledgement has no updates or valid values. */
    uint64_t updated;
    unsigned link_generation, page_generation;
    struct pump_test_result pump_test[COOLING_PROBES];
    /* The selected address belongs to this link generation. Fits the former tail padding. */
    struct enet_target enet;
    unsigned char ignition_load; /* Former tail padding. */
};
static inline void put(struct snapshot *s, unsigned ch, double value) {
    s->valid |= BIT(ch);
    s->value[ch] = value;
}
struct scalar { unsigned channel, target, service, id, bytes, interval; };
/* Fixed request intervals and priorities on every MOST connection. */
enum { COOLING_INTERVAL_MS = 2000, MANIFOLD_INTERVAL_MS = 33 };
enum { MOST_RPM_TURNS = 3, MOST_SCALAR_TURNS = 6, MOST_OVERVIEW_TURNS = 9 };
static inline unsigned page_interval(unsigned page, const struct scalar *r,int grouped) {
    unsigned ch=r->channel;
    if(page==OVERVIEW_PAGE && (ch==BOOST || ch==RPM || ch==PRESSURE)) return grouped ? 20 : 40;
    if((page==OIL_PAGE || page==G_METER_PAGE || page==TRACKDAY_PAGE) && ch==RPM) return 20;
    if((page==OIL_PAGE || page==G_METER_PAGE || page==TRACKDAY_PAGE) && ch==PRESSURE) return 50;
    if(page==OIL_PAGE && (COOLING_BITS & BIT(ch))) return COOLING_INTERVAL_MS;
    if(page==INTAKE_PAGE && ch==MANIFOLD) return MANIFOLD_INTERVAL_MS;
    if(page==IGNITION_PAGE && ch>=CYL1 && ch<=CYL6) return 20;
    if(page==IGNITION_PAGE && ch>=IGN_OUTPUT && ch<=IGN_TARGET) return 100;
    return r->interval;
}
/* The alternating Ignition groups bypass individual fallback targets. */
static inline unsigned most_interval(unsigned page,const struct scalar *r) {
    if(r->channel==BOOST || r->channel==RPM || r->channel==PRESSURE)
        return page==INTAKE_PAGE ? 50 : 20;
    if(r->channel==AFR || r->channel==RAIL_ACTUAL ||
       r->channel==RAIL_TARGET || r->channel==FUEL_FLOW) return 50;
    return page_interval(page,r,0);
}
/* supra-can origin/main 351aeee: config/pids.json, diagnostic_readings.json.
 * Keep temperatures in Celsius until the last display conversion. */
static const struct scalar channels[] = {
    {BOOST,0x12,0x22,0x4205,2,100}, {RPM,0x12,0x22,0x4807,2,100},
    {PEDAL,0x12,0x22,0x5545,2,200}, {INTAKE,0x12,0x22,0x580f,1,1000},
    {OUTSIDE,0x12,0x22,0x5512,1,2000}, {OIL,0x12,0x22,0x4402,2,1000},
    {COOLANT,0x12,0x22,0x4300,2,1000}, {TRANS,0x12,0x22,0x4650,1,1000},
    {BRAKE,0x29,0x22,0xdbf5,8,1000}, {AFR,0x12,0x22,0x5889,2,250},
    {PRESSURE,0x12,0x22,0x4436,2,500},
    {RADIATOR,0x12,0x22,0x5890,1,1000},
    {PUMP_TARGET,0x12,0x22,0x4306,1,1000},
    {PUMP_ACTUAL,0x12,0x22,0x58ea,1,1000},
    {PUMP_AMPS,0x12,0x22,0x58ed,1,1000},
    {SPEED,0x12,0x22,0x4ab1,2,1000},
    {MANIFOLD,0x12,0x22,0x4a2d,2,500},
    {CYL1,0x12,0x22,0x4a49,2,500},
    {CYL2,0x12,0x22,0x4a4a,2,500},
    {CYL3,0x12,0x22,0x4a4c,2,500},
    {CYL4,0x12,0x22,0x4a4d,2,500},
    {CYL5,0x12,0x22,0x4a4e,2,500},
    {CYL6,0x12,0x22,0x4a4f,2,500},
    {IGN_OUTPUT,0x12,0x22,0x5624,1,500},
    {IGN_ACTUAL,0x12,0x22,0x59fa,1,500},
    {IGN_TARGET,0x12,0x22,0x59fd,1,500},
    /* One feedback reply supplies both channels. Current is never scheduled independently. */
    {TURBO_PUMP_ACTUAL,0x12,0x22,0x40e6,13,2000},
    {TURBO_PUMP_CURRENT,0x12,0x22,0x40e6,13,2000},
    {TURBO_PUMP_TARGET,0x12,0x22,0x5910,1,2000},
    {RADIATOR_FAN_REQUEST,0x12,0x22,0x5593,2,2000},
    /* Definitions and widths also used by supra-can. These are read-only candidates
     * on the head-unit transports; a rejected or implausible read stays unavailable. */
    {PRE_THROTTLE,0x12,0x22,0x59d4,2,2000},
    {RAIL_ACTUAL,0x12,0x22,0x5658,2,250},
    {RAIL_TARGET,0x12,0x22,0x56c1,2,250},
    {FUEL_TEMP,0x12,0x22,0x4ad5,1,2500},
    {FUEL_FLOW,0x12,0x22,0x4521,2,1000}
};
static inline int scalar_value(const struct scalar *r,const unsigned char *d,unsigned n,double *v) {
    if(n!=r->bytes) return 0;
    unsigned raw=n==1?d[0]:256u*d[0]+d[1];
    switch(r->channel) {
    case TURBO_PUMP_ACTUAL: *v=d[5]; return 1;
    case TURBO_PUMP_CURRENT: *v=d[2]/5.; return d[2]!=0xff;
    case TURBO_PUMP_TARGET: *v=raw; return 1;
    case RADIATOR_FAN_REQUEST: *v=raw/100.; return raw<=10000;
    case PRESSURE: *v=raw*.0145038; return raw!=65535;
    case SPEED: *v=raw*.00621371; return raw!=65535;
    case PUMP_TARGET: case PUMP_ACTUAL: *v=raw; return 1;
    case PUMP_AMPS: *v=raw*.5; return raw!=255;
    case CYL1: case CYL2: case CYL3: case CYL4: case CYL5: case CYL6:
        *v=(int16_t)raw/10.; return raw!=65535;
    case IGN_OUTPUT: case IGN_ACTUAL: case IGN_TARGET: *v=(int8_t)raw*.75; return 1;
    case MANIFOLD: case BOOST: *v=(raw*20.0/256000.0-1.013)*14.5038; return raw!=65535;
    case RPM: *v=raw/2.0; return raw!=65535;
    case PEDAL: *v=raw*.025; return raw<=4000;
    case BRAKE: *v=(int16_t)raw*.01; return raw!=0x7fff && raw!=0x8000;
    case AFR: {
        double lambda=raw*16./65535.;
        *v=lambda*14.7; return lambda>=.5 && lambda<=2.;
    }
    // Test mapping from supra-can. Confirm the scale independently on the car.
    case FUEL_FLOW: *v=raw/10.; return raw<=2000;
    case PRE_THROTTLE: *v=raw*.0234375-273.15; return *v>=-48 && *v<=200;
    case RAIL_ACTUAL: case RAIL_TARGET:
        *v=raw*.002*145.038; return raw<=25000; /* 500 bar decoder ceiling */
    case OUTSIDE: *v=raw*.5-40; return raw!=255;
    case COOLANT: *v=raw*.1-273.14; return *v>=-48 && *v<=150;
    case OIL: *v=raw*.75-48; return *v<=200;
    case RADIATOR: case TRANS: case INTAKE: case FUEL_TEMP:
        *v=raw*.75-48; return *v>=-48 && *v<=200 && raw!=255;
    default: return 0;
    }
}
struct wheel_values {
    double psi,celsius;
    int has_pressure,has_temperature;
};
static inline int wheel(const unsigned char *d,unsigned n,struct wheel_values *values) {
    if(n!=24 || d[17]>1 || (d[18]!=0 && d[18]!=1 && d[18]!=3 && d[18]!=4)) return -1;
    unsigned corner=d[4]&15;
    if(d[4]>0xc3 || corner>=4) return -1;
    unsigned pressure=d[5]*256u+d[6];
    values->has_pressure=pressure>0 && pressure<=6000;
    values->has_temperature=d[7]<=200;
    if(values->has_pressure) values->psi=pressure*.0145037738;
    if(values->has_temperature) values->celsius=(int)d[7]-50;
    return values->has_pressure || values->has_temperature ? (int)corner : -1;
}
#endif
