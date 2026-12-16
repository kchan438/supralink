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
    // The engine starts at 2000. Its first ten seconds give no margin.
    watch.observe(read(2000,RPM,3000));
    watch.observe(read(2100,PRESSURE,20));
    assert(!watch.has(drive::MARGIN_MIN));
    // A pressure read with engine speed from the same moment gives one margin.
    const uint64_t t=12000;
    watch.observe(read(t,OIL,100));
    watch.observe(read(t,PRESSURE,60));
    watch.observe(read(t+100,RPM,3000));
    const double floor=limits::oilPressureFloor(3000,100);
    assert(watch.has(drive::MARGIN_MIN) && watch.peak(drive::MARGIN_MIN)==60-floor);
    assert(watch.band(OIL_PAGE,t+100)==0);
    watch.observe(read(t+1000,RPM,3000));
    watch.observe(read(t+1100,PRESSURE,floor+2));
    assert(watch.peak(drive::MARGIN_MIN)==2 && watch.lowestMarginPressure()==floor+2);
    // Amber marks the tab only once it lasted a second.
    assert(watch.band(OIL_PAGE,t+1100)==0);
    watch.observe(read(t+2100,PRESSURE,floor+2));
    assert(watch.band(OIL_PAGE,t+2100)==3);
    // Pressure and engine speed too far apart are no pair.
    watch.observe(read(t+3000,PRESSURE,floor-6));
    assert(watch.peak(drive::MARGIN_MIN)==2);
    watch.observe(read(t+3300,RPM,3000));
    assert(watch.peak(drive::MARGIN_MIN)==-6 && watch.lowestMarginPressure()==floor-6);
    // Still low since t+1100: red at once, the hold has passed.
    assert(watch.band(OIL_PAGE,t+3300)==4);
    // One good reading ends the event; the next low one waits again.
    watch.observe(read(t+3400,PRESSURE,60));
    assert(watch.band(OIL_PAGE,t+3400)==0);
    watch.observe(read(t+3500,PRESSURE,floor-6));
    assert(watch.band(OIL_PAGE,t+3500)==0);
    watch.observe(read(t+4500,PRESSURE,floor-6));
    assert(watch.band(OIL_PAGE,t+4500)==4);
}

// A cold start: the engine flares to 2000 RPM while the pressure builds.
static void checkStart() {
    drive::Watch watch;
    bool blink=false;
    watch.observe(read(1000,OIL,20));
    watch.observe(read(1000,RPM,0));
    // 2.45 bar at 2000 RPM is below the calculated minimum, but within the
    // first ten seconds only the fixed 1.5 bar floor counts.
    for(uint64_t t=2000;t<=6000;t+=100) {
        watch.observe(read(t,RPM,t<4000?2000:1100));
        watch.observe(read(t+20,PRESSURE,2.45*14.5038));
        assert(watch.band(OIL_PAGE,t+20)==0);
    }
    assert(watch.marker(OIL_PAGE,6020,blink)==0 && !watch.redAlert(6020));
    // A short dip below 1.5 bar while the pressure builds does not mark the tab.
    watch.observe(read(6100,PRESSURE,15));
    watch.observe(read(6500,PRESSURE,15));
    watch.observe(read(6600,PRESSURE,2.45*14.5038));
    assert(watch.marker(OIL_PAGE,6600,blink)==0 && !watch.redAlert(6600));
    // A dip that lasts a second does, also during the start.
    for(uint64_t t=7000;t<=8100;t+=100) watch.observe(read(t,PRESSURE,15));
    assert(watch.band(OIL_PAGE,8100)==4 && watch.redAlert(8100));
    // Cold idle at the B58's normal 2.5 bar stays clear after the start.
    drive::Watch idle;
    idle.observe(read(1000,OIL,20));
    for(uint64_t t=2000;t<=20000;t+=100) {
        idle.observe(read(t,RPM,1200));
        idle.observe(read(t+20,PRESSURE,2.5*14.5038));
    }
    assert(idle.has(drive::MARGIN_MIN) && idle.marker(OIL_PAGE,20020,blink)==0);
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
    watch.seen(OIL_PAGE,3000);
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
    assert(watch.marker(G_METER_PAGE,5000,blink)==0);
}

static void checkViewedRedRecovery() {
    drive::Watch watch;
    bool blink=false;
    watch.observe(read(1000,COOLANT,121));
    watch.seen(OIL_PAGE,1000);
    watch.observe(read(1100,BOOST,4));       // unrelated update after leaving Oil
    watch.observe(read(1200,COOLANT,122));   // the same ongoing fault
    assert(watch.redAlert(1200) && watch.marker(OIL_PAGE,1200,blink)==4 && blink);
    watch.observe(read(1300,COOLANT,98));
    assert(!watch.redAlert(1300) && watch.marker(OIL_PAGE,1300,blink)==0);

    watch.observe(read(1400,COOLANT,121));   // a new excursion after recovery
    watch.observe(read(1500,COOLANT,98));
    assert(watch.redAlert(1500));
    watch.seen(OIL_PAGE,1500);

    watch.observe(read(1600,COOLANT,121));
    watch.seen(OIL_PAGE,1600);
    watch.observe(read(1700,OIL,135));       // another fault on the same page
    watch.observe(read(1800,OIL,98));
    watch.observe(read(1900,COOLANT,98));
    assert(watch.redAlert(1900));
    watch.seen(OIL_PAGE,1900);
    assert(!watch.redAlert(1900));

    watch.observe(read(2000,COOLANT,121));
    watch.seen(OIL_PAGE,2000);
    const uint64_t later=2000+drive::expiry(COOLANT)+1;
    assert(!watch.redAlert(later));
    watch.observe(read(later,COOLANT,121)); // a new fault after the previous reading expired
    watch.observe(read(later+100,COOLANT,98));
    assert(watch.redAlert(later+100));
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
    watch.seen(IGNITION_PAGE,2100+drive::ALERT_MS+1);
    assert(!watch.redAlert(2100+drive::ALERT_MS+1));
    // The most negative value stays for the drive.
    watch.observe(sweep(9000,63,calm));
    assert(watch.retard(1)==-6.4);
    // A different cylinder can start a new event even while the viewed one is still red.
    watch.observe(sweep(9100,63,knock));
    watch.seen(IGNITION_PAGE,9100);
    watch.observe(sweep(9200,63,knock));
    const double secondCylinder[6]={.2,-6.4,-6.1,0,.3,-.2};
    watch.observe(sweep(9300,63,secondCylinder));
    watch.observe(sweep(9400,63,calm));
    assert(watch.redAlert(9400));
    watch.seen(IGNITION_PAGE,9400);
    assert(!watch.redAlert(9400));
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
    watch.observe(read(2000,TURBO_PUMP_ACTUAL,0,OIL_PAGE));
    assert(watch.has(drive::PUMP_MAX) && watch.peak(drive::PUMP_MAX)==0);
    assert(!watch.has(drive::FAN_REQUEST_MAX));
    watch.observe(read(2100,RADIATOR_FAN_REQUEST,42.5,OIL_PAGE));
    watch.observe(read(2200,RADIATOR_FAN_REQUEST,24,OIL_PAGE));
    watch.observe(read(2300,TURBO_PUMP_ACTUAL,120,OIL_PAGE));
    assert(watch.peak(drive::FAN_REQUEST_MAX)==42.5);
    assert(watch.peak(drive::PUMP_MAX)==120);
    watch.reset();
    assert(!watch.has(drive::RPM_MAX) && !watch.has(drive::FAN_REQUEST_MAX) && !watch.has(drive::PUMP_MAX));
}

int main() {
    checkTemperaturePeaks();
    drive::Watch flow;
    assert(!flow.has(drive::FUEL_FLOW_MAX));
    flow.observe(read(100,FUEL_FLOW,0,INTAKE_PAGE));
    assert(flow.has(drive::FUEL_FLOW_MAX) && flow.peak(drive::FUEL_FLOW_MAX)==0);
    flow.observe(read(200,FUEL_FLOW,78.4,INTAKE_PAGE));
    flow.observe(read(300,FUEL_FLOW,6.2,INTAKE_PAGE));
    snapshot invalid=read(400,FUEL_FLOW,115,INTAKE_PAGE);
    invalid.valid=0;
    flow.observe(invalid);
    assert(flow.peak(drive::FUEL_FLOW_MAX)==78.4);
    flow.reset();
    assert(!flow.has(drive::FUEL_FLOW_MAX));
    snapshot carried=read(500,FUEL_FLOW,78.4,INTAKE_PAGE);
    carried.updated=0;
    flow.observe(carried);
    assert(!flow.has(drive::FUEL_FLOW_MAX));
    checkMargin();
    checkStart();
    checkMarkers();
    checkViewedRedRecovery();
    checkIgnition();
    checkBarPeaks();
    puts("PASS: drive peaks from every completed read, paired pressure margins, latched tab markers, confirmed ignition deviations and the bar peaks");
}
