#include <assert.h>
#include <stdio.h>
#include "g_meter.h"

static gm::View at(gm::Model& m, uint64_t t) {
    gm::View v;
    m.view(t,v);
    return v;
}

static void axis(gm::Model& m,uint64_t t,double lat) {
    m.acceleration(t,true,lat,true,0);
}
static void group(gm::Model& m,uint64_t t,double psi,double rpm) {
    m.engine(t,true,true,rpm,true,true,psi);
}
static void pressure(gm::Model& m,uint64_t t,double psi) {
    m.engine(t,false,false,0,true,true,psi);
}
static void rpm(gm::Model& m,uint64_t t,bool valid,double n) {
    m.engine(t,true,valid,n,false,false,0);
}
static void records() {
    gm::Model m;
    m.acceleration(0,true,-.8,true,.5);
    for(unsigned t=100;t<=900;t+=100) m.acceleration(t,true,t==500?-1.3:-.8,true,.5);
    assert(!at(m,999).held[gm::Left].valid);
    m.acceleration(1000,true,-.8,true,.5);
    gm::View v=at(m,1000);
    assert(v.held[gm::Left].valid && v.held[gm::Left].value==.8);
    assert(v.held[gm::Accel].value==.5 && !v.held[gm::Right].valid);
    bool found=false;
    for(unsigned i=0;i<4;++i) if(v.peak[i].valid && v.peak[i].lat==-1.3 && v.peak[i].lon==.5) found=true;
    assert(found && v.trailCount>1);
    m.acceleration(1100,false,0,true,-.6);
    assert(!at(m,1100).lateral.valid && at(m,1100).longitudinal.value==-.6);
    for(unsigned t=1200;t<=2100;t+=100) m.acceleration(t,false,0,true,-.6);
    assert(at(m,2100).held[gm::Brake].value==.6);
    assert(!at(m,2351).longitudinal.valid && !at(m,2351).trailCount);
    m.interrupt();
    assert(at(m,2400).held[gm::Left].value==.8 && !at(m,2400).longitudinal.valid);
}

static void turnPair(unsigned rpmAge,bool available,double rpmAtMinimum) {
    gm::Model m;
    group(m,950,5,3300); // Outside the left turn.
    for(unsigned t=1000;t<=2200;t+=100) {
        axis(m,t,t==2200?.6:-.8); // Immediate reversal after 1.1 s.
        if(t==1500) {
            rpm(m,1500-rpmAge,available,rpmAtMinimum);
            pressure(m,t,0);
        } else if(t==1600) group(m,t,0,6200); // A tie cannot rewrite the RPM.
        else group(m,t,60,5500);
    }
    // The subsequent right turn has begun, but has not qualified.
    gm::View v=at(m,2500);
    assert(v.lastSide==-1 && v.lastPressure.valid && v.lastPressure.value==0);
    assert(v.lastRpm.valid==(rpmAge<=50 && available));
    if(v.lastRpm.valid) assert(v.lastRpm.value==rpmAtMinimum);
    m.interrupt();
    assert(at(m,2500).lastSide==-1 && !at(m,2500).pressure.valid);
}

static void delayedPressure() {
    gm::Model m;
    // Pressure arrives 200 ms after the corresponding lateral event, including
    // the dip at the last confirmed in-turn timestamp. A later dip is outside.
    for(unsigned t=1000;t<=2500;t+=50) {
        axis(m,t,t>=1100 && t<=2200?-.8:0);
        if(t>=1200) {
            const unsigned p=t-200;
            group(m,p,p==2200?38.1:p==2250?10:62.4,p==2200?4620:5850);
        }
        at(m,t);
    }
    gm::View v=at(m,2600);
    assert(v.lastSide==-1 && v.lastPressure.value==38.1 && v.lastRpm.value==4620);
    // Live values stay on screen until EngineLiveMs after the last reading
    // (no blinking when MOST polls slower than GapMs), then expire.
    assert(v.rpm.valid && v.pressure.valid && v.pressure.value==62.4 && v.rpm.value==5850);
    v=at(m,2300+gm::EngineLiveMs);
    assert(v.rpm.valid && v.pressure.valid);
    v=at(m,2300+gm::EngineLiveMs+1);
    assert(!v.rpm.valid && !v.pressure.valid);
}

static void coverage() {
    gm::Model m;
    for(unsigned t=0;t<=1200;t+=100) {
        axis(m,t,t==1200?0:.5);
        if(t<300 || t>600) group(m,t,40,5000);
    }
    gm::View v=at(m,1600);
    assert(v.lastSide==1 && !v.lastPressure.valid && !v.lastRpm.valid);
    for(unsigned t=2000;t<=3200;t+=100) {
        if(t<2600 || t>2800) axis(m,t,t==3200?0:-.8);
        group(m,t,20,4900);
    }
    v=at(m,3500);
    assert(v.lastSide==1 && !v.held[gm::Left].valid);
    m.acceleration(4000,true,-1.2,true,.3);
    m.interrupt();
    for(unsigned t=4500;t<5300;t+=100) axis(m,t,-1.2);
    assert(!at(m,5300).held[gm::Left].valid);
}

static void exactBoundariesAndReversal() {
    gm::Model m;
    // A just-before-entry RPM is too early for this corner even though it
    // arrived within 50 ms of entry pressure. Nothing after the dip backfills it.
    rpm(m,995,true,6100);
    for(unsigned t=1000;t<=2000;t+=250) {
        axis(m,t,-.30);
        if(t==1000) pressure(m,t,35); else group(m,t,40,5500);
    }
    axis(m,2050,-.20); group(m,2050,50,5700);
    pressure(m,2070,10); // Last confirmed left sample was at 2050.
    axis(m,2100,.30); group(m,2100,47,4900);
    for(unsigned t=2200;t<=3100;t+=100) { axis(m,t,.30); group(m,t,44,4800); }
    const gm::View first=at(m,3100);
    assert(first.lastSide==-1 && first.lastPressure.value==35 && !first.lastRpm.valid);
    axis(m,3150,0);
    gm::View second=at(m,3401);
    assert(second.lastSide==1 && second.lastPressure.value==44 && second.lastRpm.value==4800);
}

static void interruptedAndUnqualified() {
    gm::Model m;
    for(unsigned t=0;t<=1200;t+=100) {
        m.acceleration(t,t!=1100,.7,true,.5);
        group(m,t,50,5200);
    }
    // Invalid lateral after qualifying is loss of turn evidence. It is not
    // an exit, even if oil pressure and longitudinal G continue arriving.
    axis(m,1250,0);
    assert(!at(m,1600).lastSide);
    for(unsigned t=2000;t<3000;t+=100) { axis(m,t,-.8); group(m,t,40,4400); }
    axis(m,3000,-.25);
    axis(m,3100,0);
    assert(!at(m,3500).lastSide);
}

static void denseAndIrregularWindows() {
    gm::Model m;
    for(unsigned t=0;t<2300;++t) {
        axis(m,t,t==0?.1:.7);
        group(m,t,60,5500);
        if(t==1000) assert(at(m,t).held[gm::Right].value==.1);
        if(t==1001) assert(at(m,t).held[gm::Right].value==.7);
    }
    axis(m,2300,0);
    assert(at(m,2600).lastPressure.value==60);
    m.interrupt();
    for(unsigned t=3000;t<4200;t+=107) axis(m,t,t<3107?-.1:-.9);
    assert(at(m,4200).held[gm::Left].value==.9);
    m.interrupt();
    axis(m,5000,0);
    axis(m,5251,-1.5);
    for(unsigned t=5350;t<=6150;t+=100) axis(m,t,-1.5);
    assert(at(m,6150).held[gm::Left].value==.9);
}

int main() {
    records();
    turnPair(50,true,4620);
    turnPair(51,true,4620);
    turnPair(0,false,4620);
    turnPair(0,true,0);
    delayedPressure();
    coverage();
    exactBoundariesAndReversal();
    interruptedAndUnqualified();
    denseAndIrregularWindows();
    puts("PASS: G records, turn pressure coverage, paired RPM, late arrivals and page lifecycle");
}
