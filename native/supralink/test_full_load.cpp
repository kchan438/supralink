#include <assert.h>
#include <stdio.h>
#include "dashboard.h"
#include "full_load.h"

static void checkPedal() {
    FullLoad load;
    assert(!load.update(-1,0) && !load.update(79.9,100));
    assert(load.update(80,200));
    // Between the thresholds the state holds in either direction.
    assert(load.update(72,300) && load.update(75,400));
    // A lift ends full load one second after the pedal drops below 70 %.
    assert(load.update(60,1000) && load.update(10,1999));
    assert(!load.update(10,2000));
    // Back to full load within the hold restarts it.
    assert(load.update(95,3000) && load.update(50,3100) && load.update(85,3500));
    assert(load.update(50,3600) && load.update(50,4599) && !load.update(50,4600));
    // An unknown pedal counts as a lift.
    assert(load.update(100,5000) && load.update(-1,5100) && !load.update(-1,6100));
    assert(!load.update(75,6200));
}

static void checkInterval() {
    assert(watch_sweep_interval(0,0)==1000 && watch_sweep_interval(0,40)==1000);
    assert(watch_sweep_interval(1,0)==FULL_LOAD_SWEEP_MS && watch_sweep_interval(1,50)==250);
    // A slow sweep keeps to a fifth of the link and never slows down below part load.
    assert(watch_sweep_interval(1,80)==400 && watch_sweep_interval(1,300)==1000);
    const unsigned pages=G_METER_PAGE;
    assert(unsigned(CONTROL_FULL_LOAD)>pages && unsigned(CONTROL_PART_LOAD)>pages);
}

int main() {
    checkPedal();
    checkInterval();
    puts("PASS: full load from the pedal with hysteresis and hold; faster hidden cylinder sweeps");
    return 0;
}
