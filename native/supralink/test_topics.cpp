// Replay the same compositor as the QNX plugin and verify derived values and transitions.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dashboard.h"
#include "readout.h"
extern "C" int uncompress(unsigned char*,unsigned long*,const unsigned char*,unsigned long);
static unsigned pageInflations;
extern "C" int count_page_inflation(unsigned char *dst,unsigned long *length,
                                    const unsigned char *src,unsigned long size) {
    ++pageInflations;
    return uncompress(dst,length,src,size);
}
#define uncompress count_page_inflation
#include "topic_screen.h"
#undef uncompress

static topics::Screen screen;
static void check_slide(const snapshot& s,uint64_t start,bool forward) {
    // Halfway through the 320 ms ease-out, one quarter of the old page remains.
    assert(screen.draw(s,true,start+160));
    const int width=topics::WIDTH, edge=width/4;
    for(int y=0;y<topics::HEIGHT;++y) {
        const unsigned char *row=screen.raw+y*(width+1)+1;
        const unsigned char *old=screen.prior+y*width, *incoming=screen.next+y*width;
        if(forward) {
            assert(!memcmp(row,old,edge));
            assert(!memcmp(row+edge,incoming,width-edge));
        } else {
            assert(!memcmp(row,incoming+edge,width-edge));
            assert(!memcmp(row+width-edge,old+width-edge,edge));
        }
    }
}
static void capture(const char* path,unsigned size) {
    assert(size);
    FILE* f=fopen(path,"wb"); assert(f);
    assert(fwrite(screen.png,1,size,f)==size); assert(!fclose(f));
}
static void check_interrupted_slide(const snapshot& s) {
    static topics::Screen rapid;
    static unsigned char displayed[sizeof rapid.raw];
    rapid.select(1,1000);
    assert(rapid.render(s,true,1320));
    rapid.select(2,1500);
    assert(rapid.render(s,true,1550));
    memcpy(displayed,rapid.raw,sizeof displayed);
    rapid.select(3,1550);
    // A second selection starts from the mixed frame drawn for the first one.
    assert(!rapid.render(s,true,1549));
    assert(!rapid.render(s,true,1550));
    assert(!memcmp(displayed,rapid.raw,sizeof displayed));
    assert(rapid.render(s,true,1583));
    assert(memcmp(displayed,rapid.raw,sizeof displayed)!=0);
    assert(rapid.render(s,true,1870) && !rapid.direction);
}
static void check_rotary_frames(const snapshot& s) {
    static topics::Screen tabs;
    // Fast forward detents followed by a reversal before the dispatcher can paint.
    unsigned before=pageInflations;
    tabs.select(1,950,topics::Immediate);
    tabs.select(2,951,topics::Immediate);
    tabs.select(3,952,topics::Immediate);
    tabs.select(2,953,topics::Immediate);
    assert(tabs.page==2 && !tabs.direction && pageInflations==before);
    assert(tabs.render(s,true,954) && pageInflations==before+1);
    assert(!tabs.direction);
    const int pages[]={1,2,3,4,5,4,3,2,1,0};
    for(unsigned i=0;i<sizeof pages/sizeof *pages;++i) {
        // Consecutive detents can be dispatched before the next timer tick.
        tabs.select(pages[i],1000,topics::Immediate);
        assert(tabs.render(s,true,1000));
        for(int y=0;y<topics::HEIGHT;++y)
            assert(!memcmp(tabs.raw+y*(topics::WIDTH+1)+1,tabs.next+y*topics::WIDTH,topics::WIDTH));
    }
}
static void check_meter() {
    snapshot s={}; gm::View v={};
    v.lateral.set(.78); v.longitudinal.set(.46); v.rpm.set(5850); v.pressure.set(62.4);
    v.lastSide=-1; v.lastRpm.set(4620); v.lastPressure.set(38.1);
    v.peak[0].set(-1.10,-.64); v.peak[1].set(-1.11,.39);
    v.peak[2].set(.8,-.98); v.peak[3].set(1.13,.40);
    v.held[gm::Left].set(.99); v.held[gm::Right].set(1.02);
    v.held[gm::Brake].set(.92); v.held[gm::Accel].set(.30);
    v.trail[0].set(1.13,.40); v.trail[1].set(.78,.46); v.trailCount=2;
    screen.select(5,6000);
    assert(screen.page==5);
    screen.draw(s,true,6000,&v);
    capture("host-g-meter.png",screen.draw(s,true,6350,&v));
    assert(!screen.draw(s,true,6360,&v));
    // Center (198,200), 1.5 g outer ring. Forward acceleration appears below center.
    assert(screen.next[239*topics::WIDTH+263]==screen.ink(1));
    assert(screen.next[110*topics::WIDTH+264]==screen.ink(3));
    v.longitudinal.set(-.46);
    assert(screen.draw(s,true,6400,&v));
    assert(screen.next[161*topics::WIDTH+263]==screen.ink(1));
    v.lateral.valid=v.longitudinal.valid=v.pressure.valid=v.rpm.valid=false; v.trailCount=0;
    capture("host-g-meter-loss.png",screen.draw(s,true,6410,&v));
    assert(screen.next[161*topics::WIDTH+263]!=screen.ink(1));
    assert(screen.next[110*topics::WIDTH+264]==screen.ink(3));
    screen.select(4,6500); assert(screen.page==4 && screen.direction==-1);
}
static void check_common_timing_ramp() {
    snapshot s={};
    ignition_sweep sweep={};
    const unsigned offsets[]={0,8,23,42,61,90};
    for(unsigned pass=0;pass<2;++pass) {
        for(unsigned i=0;i<6;++i) {
            const uint64_t now=1000+pass*100+offsets[i];
            // Every cylinder follows the same timing curve at a given instant.
            put(&s,CYL1+i,15+.2*(now-1000));
            record_cylinder(&sweep,&s,CYL1+i,now);
        }
    }
    assert(s.ignition.time==1190 && s.ignition.deviation[0]<-6 && s.ignition.deviation[5]>6);
    topics::Values ramp(s,comparable_cylinders(&s,1190));
    assert(screen.color(ramp,topics::IGN_FIRE_ANGLE_CYL_1)==1);
    assert(screen.color(ramp,topics::IGN_FIRE_ANGLE_CYL_6)==1);

    // A common change between simultaneous sweeps creates no sampling skew.
    for(unsigned pass=0;pass<2;++pass) {
        const uint64_t now=1250+pass*100;
        for(unsigned i=0;i<6;++i) {
            put(&s,CYL1+i,20+20*pass+(i==5?10:0));
            record_cylinder(&sweep,&s,CYL1+i,now);
        }
        topics::Values simultaneous(s,comparable_cylinders(&s,now));
        assert(screen.color(simultaneous,topics::IGN_FIRE_ANGLE_CYL_6)==(pass==0?1:4));
    }
}
int main() {
    check_common_timing_ramp();
    snapshot s={};
    put(&s,PRESSURE,70); put(&s,::RPM,5977); put(&s,OIL,105);
    put(&s,COOLANT,(201.-32)/1.8); put(&s,RADIATOR,(186.-32)/1.8);
    put(&s,PUMP_TARGET,160); put(&s,PUMP_ACTUAL,156); put(&s,PUMP_AMPS,9.8); put(&s,SPEED,72);
    put(&s,INTAKE,(148.-32)/1.8); put(&s,OUTSIDE,(72.-32)/1.8); put(&s,MANIFOLD,14.2);
    for(int j=0;j<6;++j) put(&s,CYL1+j,10.2+.2*j);
    put(&s,IGN_OUTPUT,11.2); put(&s,IGN_ACTUAL,10.8); put(&s,IGN_TARGET,12.1);
    ignition_sweep sweep={};
    for(unsigned i=0;i<6;++i) record_cylinder(&sweep,&s,CYL1+i,1000+i*10);
    topics::Values v(s,comparable_cylinders(&s,1050));
    assert(fabs(v.r[topics::OIL_PRESSURE_MIN].value-59.839)<.0001);
    assert(fabs(v.r[topics::OIL_PRESSURE_MARGIN].value-10.161)<.0001);
    assert(fabs(v.r[topics::COOLANT_RADIATOR_DELTA].value*1.8-15)<.0001);
    assert(fabs(v.r[topics::HEAT_SOAK_DELTA].value*1.8-76)<.0001);
    assert(v.median.ok && fabs(v.median.value-10.7)<.0001);
    {
        snapshot step=s;
        for(unsigned i=0;i<6;++i) {
            put(&step,CYL1+i,24);
            record_cylinder(&sweep,&step,CYL1+i,1100+i*10);
            topics::Values readings(step,comparable_cylinders(&step,1100+i*10));
            assert(readings.r[topics::IGN_FIRE_ANGLE_CYL_1+i].value==24);
            assert(screen.color(readings,topics::IGN_FIRE_ANGLE_CYL_1+i)==1);
        }
        put(&step,CYL1,38);
        for(unsigned pass=0;pass<2;++pass) {
            for(unsigned i=0;i<6;++i)
                record_cylinder(&sweep,&step,CYL1+i,1200+pass*100+i*10);
            topics::Values readings(step,comparable_cylinders(&step,1250+pass*100));
            assert(screen.color(readings,topics::IGN_FIRE_ANGLE_CYL_1)==(pass==0?1:4));
        }
        assert(!comparable_cylinders(&step,1700));
        for(unsigned i=0;i<6;++i) record_cylinder(&sweep,&step,CYL1+i,2000+i*40);
        assert(!comparable_cylinders(&step,2200));
        step.valid&=~BIT(CYL1);
        record_cylinder(&sweep,&step,CYL1,2300);
        assert(!step.ignition.time);
    }
    double load=35./35 + 6./45*20 + (1.-7./27)*15 + 70./130*15;
    assert(fabs(v.r[topics::COOLING_WORKLOAD_INDEX].value-load)<.0001);
    for(int page=1;page<5;++page) {
        uint64_t now=1000*page;
        if(page==4)
            for(unsigned i=0;i<6;++i) record_cylinder(&sweep,&s,CYL1+i,now+100+i*10);
        screen.select(page,now);
        screen.draw(s,true,now); assert(screen.direction==1);
        char path[40]; snprintf(path,sizeof path,"host-slide-%d.png",page);
        capture(path,screen.draw(s,true,now+130));
        check_slide(s,now,true);
        snprintf(path,sizeof path,"host-page-%d.png",page);
        capture(path,screen.draw(s,true,now+350)); assert(screen.direction==0);
        if(page==1 || page==3 || page==4) {
            int channel=page==1?PRESSURE:page==3?MANIFOLD:CYL1;
            put(&s,channel,s.value[channel]+3);
            assert(screen.draw(s,true,now+351));
            assert(!screen.draw(s,true,now+352));
            if(page==4) {
                assert(screen.draw(s,true,now+401)); // unchanged angles, comparison expired
                assert(!screen.draw(s,true,now+402));
            }
        }
    }
    snapshot missing={};
    topics::Values stale(missing,0);
    assert(!stale.median.ok && !stale.r[topics::COOLING_WORKLOAD_INDEX].ok);
    capture("host-missing.png",screen.draw(missing,true,5000));
    screen.select(0,5100);
    screen.draw(s,true,5100); assert(screen.direction==-1);
    check_slide(s,5100,false);
    capture("host-home-overlay.png",screen.draw(s,true,5500));
    check_meter();
    check_interrupted_slide(s);
    check_rotary_frames(s);
    puts("PASS: five detail layouts, G-meter markers and data loss, pressure and cooling models, both slide directions");
}
