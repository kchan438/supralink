#ifndef SUPRALINK_DRIVE_WATCH_H
#define SUPRALINK_DRIVE_WATCH_H
#include "ignition_sweep.h"
#include "value_limits.h"

// Drive peaks and the warning markers of the footer tabs. Every completed
// read counts, whichever page asked for it: the collector also reads the
// watched values of pages that are not on screen (dashboard.h), so a peak or a
// warning on another tab is kept for the rest of the drive. A drive lasts from
// the plugin start, normally the head unit start, until Options > Reset peaks.
namespace drive {
// Peak markers use successfully updated readings, including turbo pump speed and fan request.
enum Peak { OIL_MAX, COOLANT_MAX, TRANS_MAX, INTAKE_MAX, RADIATOR_MAX, MARGIN_MIN,
            RPM_MAX, OUTSIDE_MAX, MANIFOLD_MAX, PUMP_MAX, FAN_REQUEST_MAX, PRE_THROTTLE_MAX, FUEL_TEMP_MAX, FUEL_FLOW_MAX, PEAKS };
// Footer tabs with limits: Home (gearbox), Oil & Cooling, Intake, Cylinders.
enum { TABS=4 };
enum { RUNNING_RPM=500, PAIR_MS=400, ALERT_MS=3000 };
// Oil pressure marks a tab only once it stays low for PRESSURE_HOLD_MS. In the
// first START_GRACE_MS after the engine starts, the engine flares above idle
// while the pressure is still building, so only the fixed 1.5 bar floor counts.
enum { PRESSURE_HOLD_MS=1000, START_GRACE_MS=10000 };
// How long a reading stays current for the markers. On a busy link a watched
// temperature can be read only every few seconds.
inline unsigned expiry(unsigned ch) { return ch==PRESSURE || ch==RPM ? 3000 : 20000; }

class Watch {
    uint64_t at[CHANNELS], sweepAt, marginAt, engineSince, pressureSince;
    double value[CHANNELS], peakValue[PEAKS], retardValue[6], margin, marginPressure;
    struct Warnings {
        uint64_t red;
        bool amber;
        Warnings():red(0),amber(false) {}
        void add(unsigned ch,unsigned band) {
            if(band==4) red|=BIT(ch);
            if(band==3) amber=true;
        }
        unsigned worst(uint64_t viewed=0) const { return (red & ~viewed)?4:amber?3:0; }
    };
    Warnings sweepWarnings;
    uint64_t viewedRed[TABS];
    unsigned peakSet, retardSet, latched[TABS];
    unsigned revisionCount;

    bool current(unsigned ch,uint64_t now) const {
        return at[ch] && now>=at[ch] && now-at[ch]<=expiry(ch);
    }
    bool keep(Peak p,double v,bool lowest=false) {
        if((peakSet & (1u<<p)) && (lowest ? v>=peakValue[p] : v<=peakValue[p])) return false;
        peakValue[p]=v; peakSet|=1u<<p; ++revisionCount;
        return true;
    }
    void raise(Peak p,unsigned ch,uint64_t fresh) {
        if(fresh & BIT(ch)) keep(p,value[ch]);
    }
    bool running(uint64_t now) const { return current(RPM,now) && value[RPM]>=RUNNING_RPM; }
    bool settled(uint64_t now) const {
        return engineSince && now>=engineSince && now-engineSince>=START_GRACE_MS;
    }
    // The oil pressure band as read, before PRESSURE_HOLD_MS.
    unsigned pressureBand(uint64_t now) const {
        if(!current(PRESSURE,now) || !running(now)) return 0;
        const bool modelled=settled(now) && marginAt && now>=marginAt && now-marginAt<=expiry(PRESSURE);
        return limits::oilPressure(value[PRESSURE],modelled,margin,0);
    }
    static unsigned higher(unsigned a,unsigned b) { return a>b ? a : b; }

    Warnings warnings(unsigned tab,uint64_t now) const {
        const limits::Settings& lim=limits::current();
        Warnings result;
        switch(tab) {
        case OVERVIEW_PAGE:
            if(current(TRANS,now)) result.add(TRANS,limits::fluid(value[TRANS],lim.transHotC));
            break;
        case OIL_PAGE:
            if(current(OIL,now)) result.add(OIL,limits::fluid(value[OIL],lim.oilHotC));
            if(pressureSince && now>=pressureSince && now-pressureSince>=PRESSURE_HOLD_MS)
                result.add(PRESSURE,pressureBand(now));
            if(current(COOLANT,now)) result.add(COOLANT,limits::fluid(value[COOLANT],lim.coolantHotC));
            if(current(RADIATOR,now)) result.add(RADIATOR,limits::radiator(value[RADIATOR]));
            break;
        case INTAKE_PAGE:
            if(current(INTAKE,now)) result.add(INTAKE,limits::intake(value[INTAKE],0));
            break;
        case IGNITION_PAGE:
            if(sweepAt && now>=sweepAt && now-sweepAt<=ALERT_MS) return sweepWarnings;
            break;
        }
        return result;
    }

public:
    Watch():revisionCount(0) { reset(); }
    void reset() {
        __builtin_memset(at,0,sizeof at);
        __builtin_memset(value,0,sizeof value);
        __builtin_memset(latched,0,sizeof latched);
        sweepAt=marginAt=engineSince=pressureSince=0;
        peakSet=retardSet=0;
        sweepWarnings=Warnings();
        __builtin_memset(viewedRed,0,sizeof viewedRed);
        margin=marginPressure=0;
        ++revisionCount;
    }
    // Changes whenever a peak shown on a page changes.
    unsigned revision() const { return revisionCount; }

    void observe(const snapshot& s) {
        const uint64_t fresh=s.valid & s.updated;
        if(!s.time) return;
        // An expired warning starts a new event even if its next sample is red again.
        for(unsigned tab=0;tab<TABS;++tab)
            if(viewedRed[tab]) viewedRed[tab]&=warnings(tab,s.time).red;
        for(unsigned ch=0;ch<CHANNELS;++ch)
            if(fresh & BIT(ch)) { at[ch]=s.time; value[ch]=s.value[ch]; }
        raise(OIL_MAX,OIL,fresh); raise(COOLANT_MAX,COOLANT,fresh); raise(TRANS_MAX,TRANS,fresh);
        raise(INTAKE_MAX,INTAKE,fresh); raise(RADIATOR_MAX,RADIATOR,fresh);
        raise(RPM_MAX,RPM,fresh); raise(OUTSIDE_MAX,OUTSIDE,fresh);
        raise(MANIFOLD_MAX,MANIFOLD,fresh); raise(PUMP_MAX,TURBO_PUMP_ACTUAL,fresh);
        raise(FAN_REQUEST_MAX,RADIATOR_FAN_REQUEST,fresh);
        raise(PRE_THROTTLE_MAX,PRE_THROTTLE,fresh);
        raise(FUEL_TEMP_MAX,FUEL_TEMP,fresh);
        raise(FUEL_FLOW_MAX,FUEL_FLOW,fresh);
        if(fresh & BIT(RPM)) {
            if(value[RPM]<RUNNING_RPM) engineSince=0;
            else if(!engineSince) engineSince=s.time;
        }
        // One margin from a pressure and an engine speed read together. The
        // model needs a running engine past its start; at rest the pressure is
        // simply zero.
        if((fresh & (BIT(PRESSURE)|BIT(RPM))) && current(PRESSURE,s.time) && running(s.time) &&
           settled(s.time) && current(OIL,s.time)) {
            const uint64_t apart=at[PRESSURE]>at[RPM] ? at[PRESSURE]-at[RPM] : at[RPM]-at[PRESSURE];
            if(apart<=PAIR_MS) {
                margin=value[PRESSURE]-limits::oilPressureFloor(value[RPM],value[OIL]);
                marginAt=s.time;
                if(keep(MARGIN_MIN,margin,true)) marginPressure=value[PRESSURE];
            }
        }
        // Each confirmed sweep once. Only comparable cylinders count, so a
        // deviation that one sweep alone reported is never kept.
        const ignition_comparison& g=s.ignition;
        if(g.time && g.time!=sweepAt && g.comparable && s.time>=g.time &&
           s.time-g.time<=IGNITION_MAX_AGE_MS) {
            sweepWarnings=Warnings();
            sweepAt=g.time;
            for(unsigned i=0;i<6;++i) {
                if(!(g.comparable & (1u<<i))) continue;
                const double d=g.deviation[i];
                if(!(retardSet & (1u<<i)) || d<retardValue[i]) {
                    retardValue[i]=d; retardSet|=1u<<i; ++revisionCount;
                }
                sweepWarnings.add(CYL1+i,limits::ignition(d));
            }
        }
        if(!pressureBand(s.time)) pressureSince=0;
        else if(!pressureSince) pressureSince=s.time;
        for(unsigned tab=0;tab<TABS;++tab) {
            const Warnings active=warnings(tab,s.time);
            viewedRed[tab]&=active.red;
            latched[tab]=higher(latched[tab],active.worst(viewedRed[tab]));
        }
    }

    unsigned band(unsigned tab,uint64_t now) const { return warnings(tab,now).worst(); }
    // Footer marker of a tab: the worst band since the tab was last on screen.
    // blink is set while the condition is still present, and for a red value
    // until the tab is opened: a short event such as one knocking cylinder
    // must not go unnoticed while the driver looks at the road.
    unsigned marker(unsigned tab,uint64_t now,bool& blink) const {
        const unsigned active=tab<TABS ? band(tab,now) : 0;
        blink=active!=0 || (tab<TABS && latched[tab]==4);
        return tab<TABS ? higher(active,latched[tab]) : 0;
    }
    // The visible tab shows its own values.
    void seen(unsigned tab,uint64_t now) {
        if(tab<TABS) {
            latched[tab]=0;
            viewedRed[tab]=warnings(tab,now).red;
        }
    }
    // Red on any tab, now or since that tab was last opened.
    bool redAlert(uint64_t now) const {
        for(unsigned tab=0;tab<TABS;++tab) if(band(tab,now)==4 || latched[tab]==4) return true;
        return false;
    }

    bool has(Peak p) const { return (peakSet & (1u<<p))!=0; }
    double peak(Peak p) const { return peakValue[p]; }
    // The oil pressure read with the lowest margin (MARGIN_MIN).
    double lowestMarginPressure() const { return marginPressure; }
    // Most negative comparable deviation from the sweep median per cylinder.
    bool hasRetard(unsigned cylinder) const { return cylinder<6 && (retardSet & (1u<<cylinder)); }
    double retard(unsigned cylinder) const { return retardValue[cylinder]; }
};
}
#endif
