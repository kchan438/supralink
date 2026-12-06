#include <assert.h>
#include <stdio.h>
#include "reading_hold.h"

static snapshot read(uint64_t t,unsigned ch,bool ok,double v) {
    snapshot s=snapshot();
    s.time=t; s.updated=BIT(ch);
    if(ok) put(&s,ch,v);
    return s;
}
static snapshot idle(uint64_t t) {
    snapshot s=snapshot();
    s.time=t;
    return s;
}

int main() {
    ReadingHold h; h.clear();
    // A successful read, then a failed one: the last value stays and is not reported as new.
    snapshot s=read(1000,PRESSURE,true,50.8); h.apply(s);
    assert((s.valid&BIT(PRESSURE)) && s.value[PRESSURE]==50.8);
    s=read(1300,PRESSURE,false,0); h.apply(s);
    assert((s.valid&BIT(PRESSURE)) && s.value[PRESSURE]==50.8 && !(s.updated&BIT(PRESSURE)));
    // The limit is HoldMinMs after the last real read (PRESSURE: 3x500 ms < 2500 ms),
    // which covers the 2 s stall caused by one lost MOST request.
    const uint64_t edge=1000+ReadingHold::HoldMinMs;
    s=idle(1000+2000+100); h.apply(s); assert(s.valid&BIT(PRESSURE));
    s=idle(edge); h.apply(s); assert(s.valid&BIT(PRESSURE));
    s=idle(edge+1); h.apply(s); assert(!(s.valid&BIT(PRESSURE)));
    s=idle(edge+2); h.apply(s); assert(!(s.valid&BIT(PRESSURE)));
    // A new read restarts the hold.
    s=read(5000,PRESSURE,true,49.0); h.apply(s);
    s=read(5200,PRESSURE,false,0); h.apply(s);
    assert(s.value[PRESSURE]==49.0 && (s.valid&BIT(PRESSURE)));

    // Valid but not re-read (other channels were read): the hold is not extended.
    h.clear();
    s=read(1000,RPM,true,800); h.apply(s);
    s=idle(3000); s.valid|=BIT(RPM); s.value[RPM]=800; h.apply(s);
    s=idle(1000+ReadingHold::HoldMinMs+1); h.apply(s); assert(!(s.valid&BIT(RPM)));

    // Slow channel: outside temperature every 2 s -> 6 s hold, as in the collector.
    h.clear();
    s=read(1000,OUTSIDE,true,22); h.apply(s);
    s=idle(7000); h.apply(s); assert((s.valid&BIT(OUTSIDE)) && s.value[OUTSIDE]==22);
    s=idle(7001); h.apply(s); assert(!(s.valid&BIT(OUTSIDE)));

    // After clear() (app hidden) nothing is revived.
    s=read(8000,AFR,true,14.7); h.apply(s);
    h.clear();
    s=idle(8100); h.apply(s); assert(!(s.valid&BIT(AFR)));

    // Tire channels are not in the table and stay untouched.
    s=idle(8200); h.apply(s); assert(!(s.valid&WHEEL_BITS));
    puts("PASS: reading hold keeps the last reading through failed reads until the collector TTL");
    return 0;
}
