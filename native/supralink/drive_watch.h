#ifndef SUPRALINK_DRIVE_WATCH_H
#define SUPRALINK_DRIVE_WATCH_H
#include "ignition_sweep.h"
#include "value_limits.h"
#include "cooling_workload.h"

// Drive peaks and the warning markers of the footer tabs. Every completed
// read counts, whichever page asked for it: the collector also reads the
// watched values of pages that are not on screen (dashboard.h), so a peak or a
// warning on another tab is kept for the rest of the drive. A drive lasts from
// the plugin start, normally the head unit start, until Options > Reset peaks.
namespace drive {
// The engine speed, outside air, manifold pressure, water pump and cooling
// workload peaks only mark their bars (Options > Peak markers). Water pump,
// workload and manifold pressure are read only while their page is open.
enum Peak { OIL_MAX, COOLANT_MAX, TRANS_MAX, INTAKE_MAX, RADIATOR_MAX, MARGIN_MIN,
            RPM_MAX, OUTSIDE_MAX, MANIFOLD_MAX, PUMP_MAX, WORKLOAD_MAX, PEAKS };
// Footer tabs with limits: Home (gearbox), Oil & Cooling, Intake, Cylinders.
enum { TABS=4 };
enum { RUNNING_RPM=500, PAIR_MS=400, ALERT_MS=3000 };
// How long a reading stays current for the markers. On a busy link a watched
// temperature can be read only every few seconds.
inline unsigned expiry(unsigned ch) { return ch==PRESSURE || ch==RPM ? 3000 : 20000; }

class Watch {
    uint64_t at[CHANNELS], sweepAt, marginAt;
    double value[CHANNELS], peakValue[PEAKS], retardValue[6], margin, marginPressure;
    unsigned peakSet, retardSet, sweepBand, latched[TABS];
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
    static unsigned hot(unsigned band) { return band==4 ? 4 : 0; }
    static unsigned higher(unsigned a,unsigned b) { return a>b ? a : b; }

public:
    Watch():revisionCount(0) { reset(); }
    void reset() {
        __builtin_memset(at,0,sizeof at);
        __builtin_memset(value,0,sizeof value);
        __builtin_memset(latched,0,sizeof latched);
        sweepAt=marginAt=0;
        peakSet=retardSet=0;
        sweepBand=0;
        margin=marginPressure=0;
        ++revisionCount;
    }
    // Changes whenever a peak shown on a page changes.
    unsigned revision() const { return revisionCount; }

    void observe(const snapshot& s) {
        const uint64_t fresh=s.valid & s.updated;
        if(!s.time) return;
        for(unsigned ch=0;ch<CHANNELS;++ch)
            if(fresh & BIT(ch)) { at[ch]=s.time; value[ch]=s.value[ch]; }
        raise(OIL_MAX,OIL,fresh); raise(COOLANT_MAX,COOLANT,fresh); raise(TRANS_MAX,TRANS,fresh);
        raise(INTAKE_MAX,INTAKE,fresh); raise(RADIATOR_MAX,RADIATOR,fresh);
        raise(RPM_MAX,RPM,fresh); raise(OUTSIDE_MAX,OUTSIDE,fresh);
        raise(MANIFOLD_MAX,MANIFOLD,fresh); raise(PUMP_MAX,PUMP_ACTUAL,fresh);
        // The workload needs the pump and road speed, which only the Oil &
        // Cooling page reads, together with current temperatures.
        static const unsigned coolingInputs[]={COOLANT,RADIATOR,PUMP_TARGET,PUMP_ACTUAL,PUMP_AMPS,SPEED};
        bool pumpRead=(fresh & (BIT(PUMP_TARGET)|BIT(PUMP_ACTUAL)|BIT(PUMP_AMPS)|BIT(SPEED)))!=0;
        for(unsigned i=0;pumpRead && i<6;++i) pumpRead=current(coolingInputs[i],s.time);
        if(pumpRead)
            keep(WORKLOAD_MAX,cooling::workload(value[COOLANT],value[RADIATOR],value[PUMP_TARGET],
                                                value[PUMP_ACTUAL],value[PUMP_AMPS],value[SPEED]));
        // One margin from a pressure and an engine speed read together. The
        // model needs a running engine; at rest the pressure is simply zero.
        if((fresh & (BIT(PRESSURE)|BIT(RPM))) && current(PRESSURE,s.time) && running(s.time) &&
           current(OIL,s.time)) {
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
            unsigned worst=0;
            sweepAt=g.time;
            for(unsigned i=0;i<6;++i) {
                if(!(g.comparable & (1u<<i))) continue;
                const double d=g.deviation[i];
                if(!(retardSet & (1u<<i)) || d<retardValue[i]) {
                    retardValue[i]=d; retardSet|=1u<<i; ++revisionCount;
                }
                const unsigned band=limits::ignition(d);
                if(band>=3) worst=higher(worst,band);
            }
            sweepBand=worst;
        }
        for(unsigned tab=0;tab<TABS;++tab) latched[tab]=higher(latched[tab],band(tab,s.time));
    }

    // Current warning of a tab: 0, 3 amber or 4 red. The outside temperature
    // only informs and cold fluids are no warning.
    unsigned band(unsigned tab,uint64_t now) const {
        const limits::Settings& lim=limits::current();
        unsigned b=0;
        switch(tab) {
        case 0:
            if(current(TRANS,now)) b=hot(limits::fluid(value[TRANS],lim.transHotC));
            break;
        case OIL_PAGE:
            if(current(OIL,now)) b=hot(limits::fluid(value[OIL],lim.oilHotC));
            if(current(PRESSURE,now) && running(now)) {
                const bool modelled=marginAt && now>=marginAt && now-marginAt<=expiry(PRESSURE);
                b=higher(b,limits::oilPressure(value[PRESSURE],modelled,margin,0));
            }
            if(current(COOLANT,now)) b=higher(b,hot(limits::fluid(value[COOLANT],lim.coolantHotC)));
            if(current(RADIATOR,now)) b=higher(b,hot(limits::radiator(value[RADIATOR])));
            break;
        case INTAKE_PAGE:
            if(current(INTAKE,now)) b=limits::intake(value[INTAKE],0);
            break;
        case IGNITION_PAGE:
            if(sweepAt && now>=sweepAt && now-sweepAt<=ALERT_MS) b=sweepBand;
            break;
        }
        return b;
    }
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
    void seen(unsigned tab) { if(tab<TABS) latched[tab]=0; }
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
