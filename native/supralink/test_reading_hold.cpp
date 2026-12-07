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

int main() {
    checkOil(0); checkOil(1);
    lifecycle();
    slowAndPartialTires();
    slowCooling(false); slowCooling(true);
    puts("PASS: per-reading fresh/stale/expiry, slow cooling polls, failed reads, recovery and generation boundaries");
}
