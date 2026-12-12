#include <assert.h>
#include <stdio.h>
#include "factory_tires.h"
#include "reading_hold.h"

static snapshot packet(uint64_t t,unsigned page=0,unsigned visit=0,unsigned link=1) {
    snapshot s=snapshot();
    s.time=t; s.page=page; s.page_generation=visit; s.link_generation=link;
    return s;
}

static void checkOil(unsigned page) {
    ReadingHold hold;
    factory_tires factory=factory_tires();
    snapshot raw=packet(1000,page),display;
    raw.updated=BIT(PRESSURE);
    put(&raw,PRESSURE,42.5);
    hold.observe(raw);
    // Rendering occurs even if the input pipe is silent.
    select_tire_source(&display,&raw,&factory,1000);
    assert(!hold.display(display,1000) && (display.valid&BIT(PRESSURE)));
    assert(display.value[PRESSURE]==42.5);
    select_tire_source(&display,&raw,&factory,1251);
    assert(hold.display(display,1251)==BIT(PRESSURE));
    assert((display.valid&BIT(PRESSURE)) && !(display.updated&BIT(PRESSURE)));
    // The global snapshot TTL can clear primary.valid while the scalar is still held.
    select_tire_source(&display,&raw,&factory,2801);
    assert(hold.display(display,2801)==BIT(PRESSURE) && display.value[PRESSURE]==42.5);
    assert(display.valid&BIT(PRESSURE));
    raw=packet(3500,page); raw.updated=BIT(PRESSURE); hold.observe(raw);
    display=raw;
    assert(hold.display(display,3500)==BIT(PRESSURE));
    assert(!(display.updated&BIT(PRESSURE)));
    display=raw;
    assert(!hold.display(display,3501) && !(display.valid&BIT(PRESSURE)));

    // Unrelated packets carrying a cached measurement (even a different value),
    // followed by a failed pressure read, may never revive the prior sample.
    raw=packet(4600,page); raw.updated=BIT(RPM);
    put(&raw,PRESSURE,99); put(&raw,RPM,800); hold.observe(raw);
    display=raw;
    assert(!hold.display(display,4600) && display.valid==BIT(RPM));
    raw=packet(4800,page); raw.updated=BIT(PRESSURE); hold.observe(raw);
    display=raw;
    hold.display(display,4800);
    assert(!(display.valid&BIT(PRESSURE)) && !(display.updated&BIT(PRESSURE)));

    raw=packet(4810,page); raw.updated=BIT(PRESSURE); put(&raw,PRESSURE,49); hold.observe(raw);
    display=raw;
    assert(!(hold.display(display,4810)&BIT(PRESSURE)) && display.value[PRESSURE]==49);
    raw=packet(4811,page); raw.updated=BIT(PRESSURE); hold.observe(raw);
    display=raw;
    assert((hold.display(display,4811)&BIT(PRESSURE)) && display.value[PRESSURE]==49);
    assert(!(display.updated&BIT(PRESSURE)));
}

static void lifecycle() {
    ReadingHold hold;
    snapshot s=packet(100);
    s.updated=BIT(PRESSURE); put(&s,PRESSURE,55); hold.observe(s);
    s=packet(101,0,0,2); s.updated=BIT(RPM); put(&s,RPM,800);
    put(&s,PRESSURE,55); hold.observe(s);
    assert(!hold.display(s,101) && s.valid==BIT(RPM));
    s=packet(102,0,0,2); s.updated=BIT(BOOST); put(&s,BOOST,2); hold.observe(s);
    s=packet(103,0,0,2); s.recent_tires=SNAPSHOT_DME_MOST; hold.observe(s);
    assert(!hold.display(s,103) && !s.valid);
    s=packet(104,0,0,2); s.recent_tires=SNAPSHOT_DME_MOST;
    s.updated=BIT(RPM); put(&s,RPM,980); hold.observe(s);
    s=packet(105,1,1,2); s.recent_tires=SNAPSHOT_DME_MOST;
    put(&s,RPM,980); hold.observe(s);
    assert(!hold.display(s,105) && !s.valid);
    s=packet(106,1,1,2); s.updated=BIT(PRESSURE); put(&s,PRESSURE,44); hold.observe(s);
    hold.clear();
    assert(!hold.display(s,106) && !s.valid && !s.updated);
}

static void slowAndPartialTires() {
    ReadingHold hold;
    snapshot s=packet(1000);
    s.updated=BIT(OUTSIDE); put(&s,OUTSIDE,20); put(&s,FR_P,33); hold.observe(s);
    assert(!hold.display(s,3500) && s.valid==(BIT(OUTSIDE)|BIT(FR_P)));
    assert(hold.display(s,4100)==BIT(OUTSIDE));
    assert(hold.display(s,7000)==BIT(OUTSIDE) && s.value[OUTSIDE]==20);
    assert(!hold.display(s,7001) && s.valid==BIT(FR_P));
}

// Oil & Cooling polls the cooling values every 2 s, and every 8 s on MOST.
// They turn STALE after one and a half polls and expire after three.
static void slowCooling(bool most) {
    ReadingHold hold;
    const unsigned poll=most ? 8000 : 2000;
    snapshot s=packet(1000,OIL_PAGE);
    if(most) s.recent_tires=SNAPSHOT_DME_MOST;
    s.updated=BIT(COOLANT); put(&s,COOLANT,90); hold.observe(s);
    snapshot d=s;
    assert(!hold.display(d,1000+poll*3/2) && (d.valid&BIT(COOLANT)));
    d=s;
    assert(hold.display(d,1001+poll*3/2)==BIT(COOLANT) && d.value[COOLANT]==90);
    d=s;
    assert(hold.display(d,1000+poll*3)==BIT(COOLANT) && (d.valid&BIT(COOLANT)));
    d=s;
    assert(!hold.display(d,1001+poll*3) && !(d.valid&BIT(COOLANT)));
    // Overview polls coolant every second and keeps the 3 s expiry.
    s=packet(1000); s.updated=BIT(COOLANT); put(&s,COOLANT,90); hold.observe(s);
    d=s;
    assert(hold.display(d,4000)==BIT(COOLANT));
    d=s;
    assert(!hold.display(d,4001) && !(d.valid&BIT(COOLANT)));
}

static snapshot most(uint64_t t,unsigned page=OVERVIEW_PAGE,unsigned visit=0) {
    snapshot s=packet(t,page,visit);
    s.recent_tires=SNAPSHOT_DME_MOST;
    return s;
}

static void reply(ReadingHold& hold,snapshot s,unsigned ch,double v) {
    s.updated=BIT(ch); put(&s,ch,v); hold.observe(s);
}

static uint64_t staleAt(const ReadingHold& hold,const snapshot& s,uint64_t now,uint64_t* valid=0) {
    snapshot d=s;
    const uint64_t stale=hold.display(d,now);
    if(valid) *valid=d.valid;
    return stale;
}

// Over MOST the Overview asks for engine speed every 40 ms and gets it about
// every 400 ms. Once two reads give the period, the reading turns STALE only
// when it is half a period plus 250 ms late, and a late or failed reply
// cannot stretch that for long.
static void measuredEngineSpeed() {
    ReadingHold hold;
    reply(hold,most(1000),RPM,800);
    assert(staleAt(hold,most(1000),1251)==BIT(RPM));    // no period yet: as requested
    reply(hold,most(1400),RPM,900);
    assert(!staleAt(hold,most(1400),2250));
    assert(staleAt(hold,most(1400),2251)==BIT(RPM));
    uint64_t valid=0;
    staleAt(hold,most(1400),3900,&valid); assert(valid&BIT(RPM));
    staleAt(hold,most(1400),3901,&valid); assert(!(valid&BIT(RPM)));
    // A reply 10 s late counts as two periods: 400 -> 500 ms.
    reply(hold,most(11400),RPM,950);
    assert(!staleAt(hold,most(11400),12400));
    assert(staleAt(hold,most(11400),12401)==BIT(RPM));
    // A failed read starts a new pair, so 11400 -> 12200 is not a period.
    snapshot failedRead=most(11800); failedRead.updated=BIT(RPM); hold.observe(failedRead);
    assert(staleAt(hold,most(11800),11800)==BIT(RPM));
    reply(hold,most(12200),RPM,960);
    reply(hold,most(12600),RPM,970);                     // 500 and 400 -> 475 ms
    assert(!staleAt(hold,most(12600),13562));
    assert(staleAt(hold,most(12600),13563)==BIT(RPM));
}

// The Overview asks for the temperatures every second and gets them about
// every 3 s over MOST. Measured, they stay fresh for 4.75 s and are held for
// three periods instead of turning into "--" before the next reply.
static void measuredTemperatures() {
    ReadingHold hold;
    uint64_t valid=0;
    reply(hold,most(1000),OIL,95);
    staleAt(hold,most(1000),4001,&valid); assert(!(valid&BIT(OIL)));   // first read: as requested
    reply(hold,most(4000),OIL,96);
    assert(!staleAt(hold,most(4000),8750));
    assert(staleAt(hold,most(4000),8751)==BIT(OIL));
    staleAt(hold,most(4000),13000,&valid); assert(valid&BIT(OIL));
    staleAt(hold,most(4000),13001,&valid); assert(!(valid&BIT(OIL)));
    // The period lasts across visits of the page on the same link type.
    reply(hold,most(14000,OIL_PAGE,1),PRESSURE,45);
    reply(hold,most(15000,OVERVIEW_PAGE,2),OIL,97);
    assert(!staleAt(hold,most(15000,OVERVIEW_PAGE,2),19750));
    // HSFZ starts over with the requested period.
    snapshot hsfz=packet(20000,OVERVIEW_PAGE,3);
    reply(hold,hsfz,OIL,98);
    assert(staleAt(hold,hsfz,21501)==BIT(OIL));
}

static void delayedFirstTemperaturePair() {
    ReadingHold hold;
    reply(hold,most(1000),OIL,90);
    reply(hold,most(61000),OIL,95);   // first gap exceeds the unlearned 3 s expiry
    uint64_t valid=0;
    assert(staleAt(hold,most(61000),65750)==0);
    assert(staleAt(hold,most(61000),65751,&valid)==BIT(OIL) && (valid&BIT(OIL)));
    staleAt(hold,most(61000),70001,&valid);
    assert(!(valid&BIT(OIL)));

    // Repeated 6 s gaps still teach the link's sustained slower cadence.
    reply(hold,most(67000),OIL,96);
    reply(hold,most(73000),OIL,97);
    assert(staleAt(hold,most(73000),79000,&valid)==0 && (valid&BIT(OIL)));
}

static void reportedUnavailableCurrent() {
    ReadingHold hold;
    const uint64_t feedback=BIT(TURBO_PUMP_ACTUAL)|BIT(TURBO_PUMP_CURRENT);
    snapshot s=most(1000,OIL_PAGE);
    s.updated=feedback;
    put(&s,TURBO_PUMP_ACTUAL,24); put(&s,TURBO_PUMP_CURRENT,1.0);
    hold.observe(s);
    s=most(9000,OIL_PAGE);
    s.updated=feedback;
    hold.observe(s);   // entire feedback read failed: retain both with STALE
    snapshot d=s;
    assert(hold.display(d,9000)==feedback && (d.valid & feedback)==feedback);
    s=most(17000,OIL_PAGE);
    s.updated=feedback; put(&s,TURBO_PUMP_ACTUAL,0);  // valid reply, current byte FF
    hold.observe(s);
    d=s;
    assert(!(hold.display(d,17000)&feedback) && (d.valid & feedback)==BIT(TURBO_PUMP_ACTUAL));
    s=most(25000,OIL_PAGE);
    s.updated=feedback; put(&s,TURBO_PUMP_ACTUAL,0); put(&s,TURBO_PUMP_CURRENT,0);
    hold.observe(s);
    d=s;
    assert(!hold.display(d,25000) && (d.valid & feedback)==feedback && d.value[TURBO_PUMP_CURRENT]==0);
}

// Where the link keeps up with the request, nothing changes.
static void requestedPace() {
    ReadingHold hold;
    reply(hold,packet(1000),BOOST,1);
    reply(hold,packet(1040),BOOST,2);
    assert(!staleAt(hold,packet(1040),1290));
    assert(staleAt(hold,packet(1040),1291)==BIT(BOOST));
}

static void checkRailPair() {
    ReadingHold hold;
    double delta=0;
    snapshot s=most(1000,INTAKE_PAGE);
    reply(hold,s,RAIL_ACTUAL,1450);
    s=most(1200,INTAKE_PAGE);
    reply(hold,s,RAIL_TARGET,1600);
    uint64_t stale=hold.display(s,1200);
    assert(hold.railDifference(s,stale,1200,delta) && delta==-150);
    s=most(2000,INTAKE_PAGE);
    reply(hold,s,RAIL_ACTUAL,1550);
    stale=hold.display(s,2000);
    assert(!stale && s.value[RAIL_ACTUAL]==1550);
    assert(hold.railDifference(s,stale,2000,delta) && delta==-150);
    s=most(2100,INTAKE_PAGE);
    reply(hold,s,RAIL_TARGET,1550);
    stale=hold.display(s,2100);
    assert(hold.railDifference(s,stale,2100,delta) && delta==0);

    // Both channels keep updating, but remain too far apart for a new pair.
    reply(hold,most(3000,INTAKE_PAGE),RAIL_ACTUAL,2000);
    reply(hold,most(3900,INTAKE_PAGE),RAIL_TARGET,2400);
    stale=hold.display(s,4500);
    assert(!stale && hold.railDifference(s,stale,4500,delta) && delta==0);
    stale=hold.display(s,4501);
    assert(!stale && !hold.railDifference(s,stale,4501,delta));

    s=most(4600,INTAKE_PAGE);
    reply(hold,s,RAIL_ACTUAL,2300);
    stale=hold.display(s,4600);
    assert(hold.railDifference(s,stale,4600,delta) && delta==-100);
    assert(!hold.railDifference(s,BIT(RAIL_TARGET),4600,delta));
    s=most(4650,INTAKE_PAGE);
    s.updated=BIT(RAIL_TARGET); // explicit failed read
    hold.observe(s);
    stale=hold.display(s,4650);
    assert(!hold.railDifference(s,stale,4650,delta));
    s=most(5500,INTAKE_PAGE);
    reply(hold,s,RAIL_TARGET,2350);
    stale=hold.display(s,5500);
    assert(!stale && !hold.railDifference(s,stale,5500,delta));
    reply(hold,s,RAIL_ACTUAL,2300);
    stale=hold.display(s,5500);
    assert(hold.railDifference(s,stale,5500,delta) && delta==-50);
    s=most(5600,INTAKE_PAGE,1);
    hold.observe(s);
    stale=hold.display(s,5600);
    assert(!hold.railDifference(s,stale,5600,delta));
}

static void railPollingGap() {
    ReadingHold railHold;
    double delta=0;
    for(unsigned t=1000;t<=2000;t+=250) {
        reply(railHold,most(t,INTAKE_PAGE),RAIL_ACTUAL,1450);
        reply(railHold,most(t+30,INTAKE_PAGE),RAIL_TARGET,1600);
    }
    snapshot rail=most(2030,INTAKE_PAGE);
    uint64_t stale=railHold.display(rail,2900);
    assert(railHold.railDifference(rail,stale,2900,delta) && delta==-150);
}

int main() {
    checkRailPair();
    railPollingGap();
    checkOil(0); checkOil(1);
    lifecycle();
    slowAndPartialTires();
    slowCooling(false); slowCooling(true);
    measuredEngineSpeed();
    // A stalled first pair must never make fast readings look live for seconds.
    for (unsigned i=0;i<3;++i) {
        const unsigned fast[]={RPM, BOOST, PRESSURE};
        ReadingHold h;
        reply(h,most(1000),fast[i],900);
        reply(h,most(11000),fast[i],950);
        uint64_t valid=0;
        assert(staleAt(h,most(11000),12001,&valid)&BIT(fast[i]));
        assert(valid&BIT(fast[i]));
        staleAt(h,most(11000),13501,&valid);
        assert(!(valid&BIT(fast[i])));
    }
    measuredTemperatures();
    delayedFirstTemperaturePair();
    requestedPace();
    reportedUnavailableCurrent();
    puts("PASS: per-reading fresh/stale/expiry, measured poll periods, slow cooling polls, failed reads, recovery and generation boundaries");
}
