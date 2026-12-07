#include <assert.h>
#include <stdio.h>
#include "dashboard.h"
#include "drive_watch.h"

static snapshot read(uint64_t t,unsigned ch,double value,unsigned page=0) {
    snapshot s=snapshot();
    s.time=t; s.page=page; s.updated=BIT(ch);
    put(&s,ch,value);
    return s;
}

static void checkTemperaturePeaks() {
    drive::Watch watch;
    const unsigned start=watch.revision();
    assert(!watch.has(drive::OIL_MAX));
    watch.observe(read(1000,OIL,104));
    watch.observe(read(2000,OIL,131));
    watch.observe(read(3000,OIL,99));
    assert(watch.has(drive::OIL_MAX) && watch.peak(drive::OIL_MAX)==131);
    assert(watch.revision()!=start);
    // A failed read or a value carried from an earlier read is no reading.
    snapshot stale=read(4000,RPM,900);
    put(&stale,OIL,150);
    watch.observe(stale);
    snapshot failed=read(5000,OIL,160);
    failed.valid=0;
    watch.observe(failed);
    assert(watch.peak(drive::OIL_MAX)==131);
    watch.observe(read(6000,RADIATOR,95,2));
    watch.observe(read(6000,INTAKE,41,3));
    assert(watch.peak(drive::RADIATOR_MAX)==95 && watch.peak(drive::INTAKE_MAX)==41);
    watch.reset();
    assert(!watch.has(drive::OIL_MAX) && !watch.has(drive::INTAKE_MAX));
}

static void checkMargin() {
    drive::Watch watch;
    watch.observe(read(1000,OIL,100));
    // At rest the pressure is zero and the model does not apply.
    watch.observe(read(1100,RPM,0));
    watch.observe(read(1150,PRESSURE,0));
    assert(!watch.has(drive::MARGIN_MIN));
    assert(watch.band(OIL_PAGE,1200)==0);
    // A pressure read with engine speed from the same moment gives one margin.
    watch.observe(read(2000,PRESSURE,60));
    watch.observe(read(2100,RPM,3000));
    const double floor=limits::oilPressureFloor(3000,100);
    assert(watch.has(drive::MARGIN_MIN) && watch.peak(drive::MARGIN_MIN)==60-floor);
    assert(watch.band(OIL_PAGE,2100)==0);
    watch.observe(read(3000,RPM,3000));
    watch.observe(read(3100,PRESSURE,floor+2));
    assert(watch.peak(drive::MARGIN_MIN)==2 && watch.band(OIL_PAGE,3100)==3);
    assert(watch.lowestMarginPressure()==floor+2);
    // Pressure and engine speed too far apart are no pair.
    watch.observe(read(5000,PRESSURE,floor-6));
    assert(watch.peak(drive::MARGIN_MIN)==2);
    watch.observe(read(5300,RPM,3000));
    assert(watch.peak(drive::MARGIN_MIN)==-6 && watch.lowestMarginPressure()==floor-6);
    assert(watch.band(OIL_PAGE,5300)==4);
}

static void checkMarkers() {
    drive::Watch watch;
    bool blink=true;
    // Hot coolant marks Oil & Cooling.
    assert(watch.marker(OIL_PAGE,1000,blink)==0 && !blink);
    watch.observe(read(1000,COOLANT,121,1));
    assert(watch.band(OIL_PAGE,1000)==4 && watch.redAlert(1000));
    assert(watch.marker(OIL_PAGE,1000,blink)==4 && blink);
    // Back in range: a red marker keeps blinking, and Overview keeps its red
    // strip, until the tab is opened.
    watch.observe(read(3000,COOLANT,98,1));
    assert(watch.band(OIL_PAGE,3000)==0 && watch.redAlert(3000));
    assert(watch.marker(OIL_PAGE,3000,blink)==4 && blink);
    assert(watch.marker(OIL_PAGE,3000+60000,blink)==4 && blink && watch.redAlert(3000+60000));
    watch.seen(OIL_PAGE);
    assert(watch.marker(OIL_PAGE,3000,blink)==0 && !watch.redAlert(3000));
    // An old reading is no current warning, but it was latched.
    watch.observe(read(4000,INTAKE,60,1));
    assert(watch.band(INTAKE_PAGE,4000)==3);
    assert(watch.band(INTAKE_PAGE,4000+drive::expiry(INTAKE)+1)==0);
    // An amber marker stays steady and does not light the red strip.
    assert(watch.marker(INTAKE_PAGE,4000+drive::expiry(INTAKE)+1,blink)==3 && !blink);
    assert(!watch.redAlert(4000+drive::expiry(INTAKE)+1));
    // Cold fluids are no warning; gearbox heat marks Home.
    watch.observe(read(5000,OIL,30,2));
    assert(watch.band(OIL_PAGE,5000)==0);
    watch.observe(read(5000,TRANS,125,2));
    assert(watch.band(OVERVIEW_PAGE,5000)==4);
    // Tabs without limits have no marker.
    assert(watch.marker(G_METER_PAGE,5000,blink)==0 && watch.marker(MHD_PAGE,5000,blink)==0);
}

static snapshot sweep(uint64_t t,uint64_t comparable,const double deviation[6],unsigned page=1) {
    snapshot s=snapshot();
    s.time=t; s.page=page; s.updated=63ull<<CYL1;
    for(unsigned i=0;i<6;++i) put(&s,CYL1+i,10+deviation[i]);
    s.ignition.time=t; s.ignition.median=10; s.ignition.comparable=comparable;
    for(unsigned i=0;i<6;++i) s.ignition.deviation[i]=deviation[i];
    return s;
}

static void checkIgnition() {
    drive::Watch watch;
    const double calm[6]={.2,-.4,.1,0,.3,-.2};
    watch.observe(sweep(1000,63,calm));
    assert(watch.hasRetard(1) && watch.retard(1)==-.4 && watch.band(IGNITION_PAGE,1000)==0);
    // An unconfirmed large deviation (not comparable) is never kept.
    const double knock[6]={.2,-6.4,.1,0,.3,-.2};
    watch.observe(sweep(2000,63&~2u,knock));
    assert(watch.retard(1)==-.4);
    watch.observe(sweep(2100,63,knock));
    assert(watch.retard(1)==-6.4 && watch.band(IGNITION_PAGE,2100)==4);
    // Each sweep counts once; later snapshots repeat its comparison.
    snapshot repeat=sweep(2100,63,knock);
    repeat.time=2150;
    watch.observe(repeat);
    assert(watch.band(IGNITION_PAGE,2150)==4);
    assert(watch.band(IGNITION_PAGE,2100+drive::ALERT_MS+1)==0);
    // The knock is over, but the warning stays until Ignition is opened.
    bool blink;
    assert(watch.marker(IGNITION_PAGE,2100+drive::ALERT_MS+1,blink)==4 && blink);
    assert(watch.redAlert(2100+drive::ALERT_MS+1));
    watch.seen(IGNITION_PAGE);
    assert(!watch.redAlert(2100+drive::ALERT_MS+1));
    // The most negative value stays for the drive.
    watch.observe(sweep(9000,63,calm));
    assert(watch.retard(1)==-6.4);
    // An old comparison carried in a later snapshot is not a new sweep.
    snapshot old=sweep(9500,63,knock);
    old.ignition.time=9000-IGNITION_MAX_AGE_MS-1;
    watch.reset();
    watch.observe(old);
    assert(!watch.hasRetard(1));
}

// The peaks that only mark their bars (Options > Peak markers).
static void checkBarPeaks() {
    drive::Watch watch;
    watch.observe(read(1000,RPM,3200,1));
    watch.observe(read(1100,RPM,6400,1));
    watch.observe(read(1200,RPM,900,1));
    watch.observe(read(1300,OUTSIDE,21,3));
    watch.observe(read(1400,OUTSIDE,18,3));
    watch.observe(read(1500,MANIFOLD,-9.5,3));
    watch.observe(read(1600,MANIFOLD,17.2,3));
    watch.observe(read(1700,MANIFOLD,3,3));
    assert(watch.peak(drive::RPM_MAX)==6400 && watch.peak(drive::OUTSIDE_MAX)==21);
    assert(watch.peak(drive::MANIFOLD_MAX)==17.2);
    // The workload needs all six cooling readings of Oil & Cooling, the pump
    // or road speed among the fresh ones.
    watch.observe(read(2000,COOLANT,104,2));
    watch.observe(read(2000,RADIATOR,90,2));
    watch.observe(read(2100,PUMP_TARGET,180,2));
    watch.observe(read(2100,PUMP_ACTUAL,150,2));
    watch.observe(read(2100,PUMP_AMPS,22,2));
    assert(!watch.has(drive::WORKLOAD_MAX) && watch.peak(drive::PUMP_MAX)==150);
    watch.observe(read(2200,SPEED,30,2));
    const double first=cooling::workload(104,90,180,150,22,30);
    assert(watch.has(drive::WORKLOAD_MAX) && watch.peak(drive::WORKLOAD_MAX)==first);
    // Temperatures alone, while another page is open, add no workload.
    watch.observe(read(2300,COOLANT,118,1));
    assert(watch.peak(drive::WORKLOAD_MAX)==first);
    watch.observe(read(2400,PUMP_ACTUAL,120,2));
    const double hotter=cooling::workload(118,90,180,120,22,30);
    assert(hotter>first && watch.peak(drive::WORKLOAD_MAX)==hotter);
    assert(watch.peak(drive::PUMP_MAX)==150);
    // A pump reading older than its expiry is no input.
    watch.observe(read(2400+drive::expiry(PUMP_AMPS)+1,SPEED,0,2));
    assert(watch.peak(drive::WORKLOAD_MAX)==hotter);
    watch.reset();
    assert(!watch.has(drive::RPM_MAX) && !watch.has(drive::WORKLOAD_MAX) && !watch.has(drive::PUMP_MAX));
}

int main() {
    checkTemperaturePeaks();
    checkMargin();
    checkMarkers();
    checkIgnition();
    checkBarPeaks();
    puts("PASS: drive peaks from every completed read, paired pressure margins, latched tab markers, confirmed ignition deviations and the bar peaks");
}
