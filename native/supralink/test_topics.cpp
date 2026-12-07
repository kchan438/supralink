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
static void capture(const char* path,unsigned size,const topics::Screen& source=screen) {
    assert(size);
    FILE* f=fopen(path,"wb"); assert(f);
    assert(fwrite(source.png,1,size,f)==size); assert(!fclose(f));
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
// Compare the presented pixels with a compositor that has already settled on
// the requested page. A partially drawn or previous page is a different frame.
static bool check_selected_frame(topics::DashboardScreen& tabs,const snapshot& s,int page,uint64_t now) {
    static topics::Screen settled;
    settled.select(page,0);
    settled.render(s,true,1000);
    // The plugin selects the footer resource before painting the body.
    const unsigned footer=tabs.footerImage();
    const bool publish=tabs.render(s,true,now);
    assert(footer==52000u+page);
    assert(!memcmp(tabs.raw,settled.raw,sizeof tabs.raw));
    return publish;
}
static void check_rotary_frames() {
    static topics::DashboardScreen tabs;
    const snapshot s={};
    assert(check_selected_frame(tabs,s,0,940));

    // Intermediate pages are never inflated when several detents arrive before paint.
    unsigned before=pageInflations;
    tabs.select(1,950);
    tabs.select(2,951);
    tabs.select(3,952);
    tabs.select(2,953);
    assert(pageInflations==before);
    assert(tabs.render(s,true,953) && pageInflations==before+1);
    check_selected_frame(tabs,s,2,953);

    const int pages[]={1,2,3,4,5,4,3,2,1,0};
    for(unsigned i=0;i<sizeof pages/sizeof *pages;++i) {
        const uint64_t now=1000+i*20;
        tabs.select(pages[i],now);
        assert(check_selected_frame(tabs,s,pages[i],now)); // changed body must be published
        check_selected_frame(tabs,s,pages[i],now+8); // before the next detent
    }
    tabs.select(1,1300);
    tabs.select(0,1301);
    check_selected_frame(tabs,s,0,1301);
    check_selected_frame(tabs,s,0,1461);

    // A native footer press can jump directly between any two pages. Check
    // each pair in both directions, including the first frame after the press.
    uint64_t now=1500;
    for(int from=0;from<=LAST_PAGE;++from) {
        tabs.select(from,++now);
        check_selected_frame(tabs,s,from,now);
        tabs.select(from,++now);
        assert(!check_selected_frame(tabs,s,from,now)); // same tab, unchanged frame
        for(int to=from+1;to<=LAST_PAGE;++to) {
            tabs.select(to,++now);
            assert(check_selected_frame(tabs,s,to,now));
            tabs.select(from,++now);
            assert(check_selected_frame(tabs,s,from,now));
        }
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
static void check_metric_pressure() {
    static topics::Screen display;
    snapshot s={};
    put(&s,PRESSURE,29.0076); // 2.00 bar
    display.select(1,1000,topics::Immediate);
    assert(display.render(s,true,1000));
    const unsigned long imperial=display.lastHash;
    // At 2 bar the Oil value bar reaches the 1/3 tick (200 of 600 pixels).
    assert(display.next[170*topics::WIDTH+239]!=display.ink(1));
    display.bar=true;
    assert(display.render(s,true,1001));
    assert(display.next[170*topics::WIDTH+239]==display.ink(1));
    assert(display.next[170*topics::WIDTH+242]!=display.ink(1));
    // The printed scale is rasterized separately from live values.
    bool changedScale=false;
    for(int y=188;y<=210;++y)
        changedScale|=memcmp(display.next+y*topics::WIDTH+36,display.back+y*topics::WIDTH+36,612)!=0;
    assert(changedScale);
    display.bar=false;
    assert(display.render(s,true,1002) && display.lastHash==imperial);

    // Switching pressure units and temperature units are independent actions.
    display.select(3,1100,topics::Immediate);
    display.bar=true;
    put(&s,MANIFOLD,-0.0);
    assert(display.render(s,false,1100));
    const unsigned long negativeZero=display.lastHash;
    put(&s,MANIFOLD,0.0);
    display.force=true;
    display.render(s,false,1101);
    assert(display.lastHash==negativeZero);
}
static unsigned count_band(const topics::Screen& display,int x,int y,int w,int h,int band) {
    unsigned count=0;
    for(int j=y;j<y+h;++j) for(int i=x;i<x+w;++i) {
        const unsigned pixel=display.next[j*topics::WIDTH+i];
        if(pixel>=display.ink(band,1) && pixel<=display.ink(band)) ++count;
    }
    return count;
}
static void check_stale_pressure() {
    static topics::Screen display;
    snapshot s={};
    put(&s,PRESSURE,12); put(&s,::RPM,750); put(&s,OIL,87);
    display.select(1,1000,topics::Immediate);
    assert(display.render(s,true,1000));
    const unsigned long fresh=display.lastHash;
    const unsigned red=count_band(display,41,60,420,104,4);
    assert(red>200);
    display.staleChannels=BIT(PRESSURE);
    assert(display.render(s,true,1001));
    assert(count_band(display,41,60,600,104,3)>80);
    assert(count_band(display,41,60,420,104,4)==red); // low-pressure warning remains red
    assert(count_band(display,355,285,297,57,3)>80); // derived margin uses held pressure
    assert(!count_band(display,41,288,303,46,3)); // minimum computed from fresh RPM and temp
    capture("host-oil-stale.png",display.encode(),display);
    assert(!display.render(s,true,1002));
    display.staleChannels=0;
    s.valid&=~BIT(PRESSURE);
    assert(display.render(s,true,2000));
    assert(!count_band(display,41,60,600,104,3) && !count_band(display,41,60,420,104,4));
    put(&s,PRESSURE,12);
    assert(display.render(s,true,2200) && display.lastHash==fresh);

    gm::View view={};
    view.pressure.set(12); view.rpm.set(750);
    display.select(G_METER_PAGE,3000,topics::Immediate);
    assert(display.render(s,true,3000,&view));
    display.staleChannels=BIT(PRESSURE);
    assert(display.render(s,true,3001,&view));
    assert(count_band(display,714,63,237,76,3)>80);
    assert(!count_band(display,955,63,178,76,3));
    display.bar=true;
    assert(display.render(s,true,3002,&view));
    capture("host-g-meter-metric-stale.png",display.encode(),display);
    view.pressure.set(29.0076); view.lastPressure=view.pressure;
    assert(display.render(s,true,3003,&view));
    assert(display.next[151*topics::WIDTH+850]==display.ink(1));
    assert(display.next[144*topics::WIDTH+855]==display.ink(3));
    assert(display.next[151*topics::WIDTH+860]!=display.ink(1));
}
// With Bar colors set to Fill, bars show their track and the dim thermal zones
// without a reading. A reading fills the thermal bar in the colour of its zone,
// and a warning colours the bar like its number, with the limits the Home
// readouts use.
static void check_bars() {
    static topics::Screen display;
    const int w=topics::WIDTH, thermal=107*w, pressure=172*w;   // middle rows of both bars
    snapshot s={};
    barcolors::current()=barcolors::Fill;
    display.select(1,1000,topics::Immediate);
    assert(display.render(s,true,1000));
    assert(display.next[thermal+720]==display.ink(1,4) && display.next[thermal+900]==display.ink(2,4));
    assert(display.next[thermal+1120]==display.ink(4,4));
    assert(display.next[pressure+300]==topics::TRACK_INDEX);
    put(&s,OIL,105); put(&s,::RPM,3000); put(&s,PRESSURE,43);   // 4 psi above the minimum
    assert(display.render(s,true,1100));
    assert(display.next[thermal+720]==display.ink(2) && display.next[thermal+1120]==display.ink(4,4));
    assert(display.next[pressure+60]==display.ink(3));
    put(&s,OIL,130);
    assert(display.render(s,true,1200));
    assert(display.next[thermal+720]==display.ink(4));
    put(&s,PRESSURE,70);
    assert(display.render(s,true,1300));
    assert(display.next[pressure+60]==display.ink(1));
    assert(limits::oilPressure(21,false,0,5)==4 && limits::oilPressure(40,true,-.1,5)==4);
    assert(limits::oilPressure(40,true,4.9,5)==3 && limits::oilPressure(40,true,5,5)==5);
    assert(limits::intake(49.9,2)==2 && limits::intake(50,2)==3 && limits::intake(65.6,2)==4);
    assert(limits::outside(3,5)==1 && limits::outside(3.5,5)==5 && limits::outside(35,5)==3);
    barcolors::current()=barcolors::Default;
}
static unsigned count_index(const topics::Screen& display,int row,int x,int width,unsigned index) {
    unsigned count=0;
    for(int i=x;i<x+width;++i) count+=display.next[row*topics::WIDTH+i]==index;
    return count;
}
// All zones keeps the cold, normal and hot zones in full colour, also without
// a reading; Active zone lights only the zone of the value. In both a tick with
// a dark edge marks the value, and a warning colours only the number.
static void check_bar_colors() {
    static topics::Screen display;
    const int w=topics::WIDTH, thermal=107*w, pressure=172*w;
    snapshot s={};
    assert(barcolors::current()==barcolors::AllZones);   // the default
    display.select(1,1000,topics::Immediate);
    assert(display.render(s,true,1000));
    assert(display.next[thermal+720]==display.ink(1) && display.next[thermal+900]==display.ink(2));
    assert(display.next[thermal+1120]==display.ink(4));
    assert(!count_index(display,107,712,422,display.ink(5)));   // no tick without a reading
    put(&s,OIL,105); put(&s,::RPM,3000); put(&s,PRESSURE,43);   // 4 psi above the minimum
    assert(display.render(s,true,1100));
    assert(display.next[thermal+720]==display.ink(1) && display.next[thermal+1120]==display.ink(4));
    assert(count_index(display,107,712,422,display.ink(5))==3);
    assert(count_index(display,107,712,422,display.ink(0,1))==2);
    assert(display.next[pressure+60]==display.ink(1));           // the bar stays blue
    assert(count_band(display,41,60,600,104,3)>80);              // the number turns amber

    barcolors::current()=barcolors::ActiveZone;
    display.force=true;
    assert(display.render(s,true,1200));
    assert(display.next[thermal+720]==display.ink(1,4) && display.next[thermal+900]==display.ink(2));
    assert(display.next[thermal+1120]==display.ink(4,4));
    assert(count_index(display,107,712,422,display.ink(5))==3);
    assert(display.next[pressure+60]==display.ink(1));
    put(&s,OIL,130);
    assert(display.render(s,true,1300));
    assert(display.next[thermal+900]==display.ink(2,4) && display.next[thermal+1120]==display.ink(4));
    s.valid&=~BIT(OIL);
    assert(display.render(s,true,1400));
    assert(display.next[thermal+720]==display.ink(1,4) && display.next[thermal+1120]==display.ink(4,4));
    barcolors::current()=barcolors::Default;
}
// Options > Show STALE off hides the tag of held readings on the detail pages
// and the G-meter. Options > Colored values off draws the numbers white, while
// the bars keep their colours and, in Fill, a warning still colours the bar.
static void check_value_display() {
    static topics::Screen display;
    const int w=topics::WIDTH, thermal=107*w, pressure=172*w;
    snapshot s={};
    put(&s,PRESSURE,12); put(&s,::RPM,750); put(&s,OIL,130);   // low pressure, hot oil
    display.staleChannels=BIT(PRESSURE);
    display.select(1,1000,topics::Immediate);
    assert(display.render(s,true,1000));
    const unsigned red=count_band(display,41,60,420,104,4), hot=count_band(display,700,0,472,95,4);
    assert(count_band(display,41,60,600,104,3)>80 && red>200 && hot>100);

    valuedisplay::current()=valuedisplay::ColoredValues;           // Show STALE off
    assert(display.render(s,true,1100));                          // repaints without force
    assert(!count_band(display,41,60,600,104,3));
    assert(count_band(display,41,60,420,104,4)==red && count_band(display,700,0,472,95,4)==hot);

    valuedisplay::current()=valuedisplay::ShowStale;               // Colored values off
    display.force=true;
    assert(display.render(s,true,1200));
    assert(count_band(display,41,60,600,104,3)>80);               // STALE is back
    assert(!count_band(display,41,60,420,104,4) && !count_band(display,700,0,472,95,4));
    assert(count_band(display,41,60,420,104,5)>200);              // white numbers
    assert(display.next[thermal+1120]==display.ink(4));           // All zones: the hot zone stays red
    barcolors::current()=barcolors::Fill;
    display.force=true;
    assert(display.render(s,true,1300));
    assert(display.next[pressure+60]==display.ink(4));            // Fill: the low pressure bar stays red
    assert(!count_band(display,41,60,420,104,4));

    gm::View view={};
    view.pressure.set(12); view.rpm.set(750);
    display.select(G_METER_PAGE,2000,topics::Immediate);
    assert(display.render(s,true,2000,&view));
    assert(count_band(display,714,63,237,76,3)>80);
    valuedisplay::current()=valuedisplay::ColoredValues;
    display.force=true;
    assert(display.render(s,true,2001,&view));
    assert(!count_band(display,714,63,237,76,3));

    valuedisplay::current()=valuedisplay::Default;
    barcolors::current()=barcolors::Default;
}
// Held drive peaks repaint their page when they change, in the colour of their
// limit; footer markers show on every page, Home included, until cleared.
static snapshot reading(uint64_t t,unsigned ch,double value) {
    snapshot s={};
    s.time=t; s.updated=BIT(ch);
    put(&s,ch,value);
    return s;
}
// A held temperature peak never covers the STALE tag of the reading it
// belongs to: the amber tag looks the same with and without the peak.
static void check_peaks_clear_of_stale() {
    struct Case { int page; unsigned ch; double peak; } cases[]={
        {1,OIL,131},{2,COOLANT,120},{3,INTAKE,40}};
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];++i) {
        static topics::Screen display;
        drive::Watch watch;
        snapshot s={};
        put(&s,cases[i].ch,cases[i].peak-10);
        display.watch=0;
        display.staleChannels=BIT(cases[i].ch);
        display.select(cases[i].page,1000,topics::Immediate);
        assert(display.render(s,true,1000));
        const unsigned stale=count_band(display,0,0,topics::WIDTH,topics::HEIGHT-10,3);
        assert(stale>80);
        watch.observe(reading(1100,cases[i].ch,cases[i].peak));
        display.watch=&watch;
        display.force=true;
        assert(display.render(s,true,1100));
        assert(count_band(display,0,0,topics::WIDTH,topics::HEIGHT-10,3)==stale);
        display.watch=0;
    }
}
static void check_peaks_and_markers() {
    static topics::Screen display;
    drive::Watch watch;
    display.watch=&watch;
    const snapshot empty={};
    const int w=topics::WIDTH;
    display.select(1,1000,topics::Immediate);
    assert(display.render(empty,false,1000));
    assert(!count_band(display,900,150,240,34,4));
    assert(!display.render(empty,false,1001));
    watch.observe(reading(1100,OIL,131));
    assert(display.render(empty,false,1100));          // a new peak repaints
    assert(count_band(display,900,150,240,34,4)>40);   // red: above the oil limit
    assert(count_band(display,900,150,240,34,0)>40);   // grey name and unit
    assert(!display.render(empty,false,1101));
    watch.observe(reading(1200,OIL,120));               // lower value: same peak
    assert(!display.render(empty,false,1200));
    capture("host-peak-oil.png",display.encode(),display);

    const unsigned marker=(w*(topics::HEIGHT-3))+266+96*2+8+24;
    display.markers[2]=4;
    assert(display.render(empty,false,1300) && display.next[marker]==display.ink(4));
    assert(!display.render(empty,false,1301));
    display.select(0,1400,topics::Immediate);           // Home shows the markers too
    assert(display.render(empty,false,1400) && display.next[marker]==display.ink(4));
    display.markers[2]=0;
    assert(display.render(empty,false,1500) && display.next[marker]!=display.ink(4));

    // The most negative confirmed deviation per cylinder, on the Cylinders page.
    snapshot sweep={};
    sweep.time=2000; sweep.updated=63ull<<CYL1;
    const double deviation[6]={.2,-6.4,.1,0,.3,-.2};
    for(unsigned i=0;i<6;++i) put(&sweep,CYL1+i,10+deviation[i]);
    sweep.ignition.time=2000; sweep.ignition.median=10; sweep.ignition.comparable=63;
    for(unsigned i=0;i<6;++i) sweep.ignition.deviation[i]=deviation[i];
    display.select(4,2100,topics::Immediate);
    assert(display.render(empty,false,2100));
    const unsigned before=count_band(display,0,0,w,topics::HEIGHT-10,4);
    watch.observe(sweep);
    assert(display.render(empty,false,2200));
    assert(count_band(display,0,0,w,topics::HEIGHT-10,4)>before+20);
    // The worst cylinder of the drive in the timing card: red value, grey name.
    const topics::Slot* worst=display.slot(topics::WORST,topics::IGN_FIRE_ANGLE_CYL_1);
    assert(worst && count_band(display,worst->x+150,worst->y,worst->width-150,36,4)>40);
    assert(count_band(display,worst->x,worst->y+34,120,22,0)>40);
    capture("host-peak-ignition.png",display.encode(),display);
    watch.reset();
    assert(display.render(empty,false,2300));
    assert(count_band(display,0,0,w,topics::HEIGHT-10,4)==before);
    assert(!count_band(display,worst->x,worst->y+34,120,22,0));
}
// Options > Peak markers: a pointer at the drive peak of every bar, gone with
// the option off while the Max tags stay. Oil pressure marks the pressure of
// the lowest margin; the lower intake bar carries its pointer below.
static int peakColumn(const topics::Slot* s,double f) { return s->x+int(f*(s->width-3))+1; }
static bool pointerAbove(const topics::Screen& d,const topics::Slot* s,int cx) {
    const int w=topics::WIDTH, top=s->y-11;
    return d.next[top*w+cx-4]==d.ink(0) && d.next[top*w+cx+4]==d.ink(0) && d.next[(top+4)*w+cx]==d.ink(0) &&
           d.next[(top+4)*w+cx-1]!=d.ink(0);
}
static bool pointerBelow(const topics::Screen& d,const topics::Slot* s,int cx) {
    const int w=topics::WIDTH, tip=s->y+s->size+2;
    return d.next[tip*w+cx]==d.ink(0) && d.next[tip*w+cx-1]!=d.ink(0) &&
           d.next[(tip+4)*w+cx-4]==d.ink(0) && d.next[(tip+4)*w+cx+4]==d.ink(0);
}
static void check_peak_markers() {
    using topics::Slot;
    using topics::scale;
    static topics::Screen display;
    drive::Watch watch;
    display.watch=&watch;
    const snapshot empty={};
    watch.observe(reading(1000,OIL,100));
    snapshot pair=reading(1100,PRESSURE,42);
    pair.updated|=BIT(::RPM); put(&pair,::RPM,2000);
    watch.observe(pair);
    watch.observe(reading(1200,::RPM,6100));
    watch.observe(reading(1300,OUTSIDE,30));
    watch.observe(reading(1300,INTAKE,50));
    watch.observe(reading(1300,MANIFOLD,16));
    watch.observe(reading(1400,COOLANT,95));
    watch.observe(reading(1400,RADIATOR,85));
    watch.observe(reading(1400,PUMP_TARGET,150));
    watch.observe(reading(1400,PUMP_AMPS,15));
    watch.observe(reading(1400,SPEED,40));
    watch.observe(reading(1500,PUMP_ACTUAL,140));
    assert(watch.lowestMarginPressure()==42 && watch.has(drive::WORKLOAD_MAX));
    const double workload=cooling::workload(95,85,150,140,15,40);
    assert(watch.peak(drive::WORKLOAD_MAX)==workload);

    display.select(1,2000,topics::Immediate);
    assert(display.render(empty,false,2000));
    const Slot* pressure=display.slot(topics::BAR,topics::OIL_PRESSURE);
    const Slot* rpm=display.slot(topics::BAR,topics::RPM);
    const Slot* oil=display.slot(topics::THERMAL,topics::OIL_TEMP);
    assert(pressure && rpm && oil);
    const int oilAt=peakColumn(oil,topics::Screen::thermalFraction(100,topics::OIL_TEMP));
    assert(pointerAbove(display,pressure,peakColumn(pressure,scale(42,0,90))));
    assert(pointerAbove(display,rpm,peakColumn(rpm,scale(6100,0,7000))));
    assert(pointerAbove(display,oil,oilAt));
    capture("host-peak-markers-oil.png",display.encode(),display);
    display.bar=true;                                   // metric: the bar spans 0-6 bar
    assert(display.render(empty,false,2100));
    assert(pointerAbove(display,pressure,peakColumn(pressure,scale(42,0,topics::BAR_SCALE_TOP_PSI))));
    display.bar=false;

    display.select(2,2200,topics::Immediate);
    assert(display.render(empty,false,2200));
    const Slot* load=display.slot(topics::BAR,topics::COOLING_WORKLOAD_INDEX);
    const Slot* pump=display.slot(topics::BAR,topics::WATER_PUMP_ACTUAL);
    assert(load && pump);
    assert(pointerAbove(display,load,peakColumn(load,scale(workload,0,100))));
    assert(pointerAbove(display,pump,peakColumn(pump,scale(140,0,255))));

    display.select(3,2300,topics::Immediate);
    assert(display.render(empty,false,2300));
    const Slot* outside=display.slot(topics::BAR,topics::AMBIENT_TEMP);
    const Slot* intake=display.slot(topics::BAR,topics::INTAKE_TEMP);
    const Slot* boost=display.slot(topics::SIGNEDBAR,topics::INTAKE_MANIFOLD_PRESSURE);
    assert(outside && intake && boost);
    assert(pointerAbove(display,outside,peakColumn(outside,scale(topics::toF(30),-4,194))));
    assert(pointerBelow(display,intake,peakColumn(intake,scale(topics::toF(50),-4,194))));
    assert(pointerAbove(display,boost,peakColumn(boost,scale(16,-14.5,23.2))));
    capture("host-peak-markers-intake.png",display.encode(),display);

    peakmarkers::current()=0;
    display.force=true;
    assert(display.render(empty,false,2400));
    assert(!pointerAbove(display,outside,peakColumn(outside,scale(topics::toF(30),-4,194))));
    assert(!pointerBelow(display,intake,peakColumn(intake,scale(topics::toF(50),-4,194))));
    assert(!pointerAbove(display,boost,peakColumn(boost,scale(16,-14.5,23.2))));
    display.select(1,2500,topics::Immediate);
    assert(display.render(empty,false,2500));
    assert(!pointerAbove(display,pressure,peakColumn(pressure,scale(42,0,90))));
    assert(!pointerAbove(display,rpm,peakColumn(rpm,scale(6100,0,7000))));
    assert(!pointerAbove(display,oil,oilAt));
    assert(count_band(display,900,150,240,34,0)>40);   // the Max tag stays
    peakmarkers::current()=peakmarkers::Default;
}
// Cylinder table: the spread once all six compare, zones from the warning
// limits, held readings named in the Now column and in the timing card.
static void check_ignition_table() {
    static topics::Screen display;
    using topics::Slot;
    snapshot s={};
    s.time=3000;
    const double deviation[6]={.2,-6.4,.1,0,.3,-.2};
    for(unsigned i=0;i<6;++i) put(&s,CYL1+i,10+deviation[i]);
    put(&s,IGN_OUTPUT,10); put(&s,IGN_ACTUAL,10.5); put(&s,IGN_TARGET,12);
    s.ignition.time=3000; s.ignition.median=10; s.ignition.comparable=63;
    for(unsigned i=0;i<6;++i) s.ignition.deviation[i]=deviation[i];
    display.select(4,3000,topics::Immediate);
    assert(display.render(s,false,3000));
    const Slot* spread=display.slot(topics::SPREAD,topics::IGN_FIRE_ANGLE_CYL_1);
    const Slot* median=display.slot(topics::MEDIAN,topics::IGN_FIRE_ANGLE_CYL_1);
    assert(spread && median);
    assert(count_band(display,spread->x,spread->y,spread->width,36,5)>40);   // 6.7 degrees
    assert(count_band(display,median->x,median->y,median->width,36,5)>40);
    // Cylinder 2 retards past the critical limit: its bar fills red to the left.
    const Slot* bar1=display.slot(topics::ZONEBAR,topics::IGN_FIRE_ANGLE_CYL_1);
    const Slot* bar2=display.slot(topics::ZONEBAR,topics::IGN_FIRE_ANGLE_CYL_2);
    assert(bar1 && bar2);
    const int w=topics::WIDTH;
    assert(display.next[(bar2->y+7)*w+bar2->x+display.zoneX(*bar2,-5)]==display.ink(4));
    assert(display.next[(bar1->y+7)*w+bar1->x+display.zoneX(*bar1,-5)]==display.ink(3,4));
    // A wider critical limit moves the zones and widens the scale.
    assert(display.next[(bar1->y+7)*w+bar1->x+display.zoneX(*bar1,-7)]==display.ink(4,4));
    limits::current().knockCriticalDeg=8;
    display.force=true;
    assert(display.render(s,false,3010));
    assert(display.next[(bar1->y+7)*w+bar1->x+display.zoneX(*bar1,-7)]==display.ink(3,4));
    assert(display.next[(bar2->y+7)*w+bar2->x+display.zoneX(*bar2,-5)]==display.ink(3));
    limits::current()=limits::defaults();
    display.force=true;
    assert(display.render(s,false,3020));
    capture("host-ignition-table.png",display.encode(),display);

    // Without a confirmed cylinder 2 there is no spread.
    s.ignition.comparable=63&~2u;
    assert(display.render(s,false,3030));
    assert(!count_band(display,spread->x,spread->y,spread->width,36,5));
    assert(count_band(display,spread->x,spread->y,spread->width,36,0)>10);   // "--"
    assert(count_band(display,median->x,median->y,median->width,36,5)>40);

    // A held cylinder: STALE in its Now column, none beside its angle.
    const Slot* now2=display.slot(topics::DELTA,topics::IGN_FIRE_ANGLE_CYL_2);
    const Slot* angle2=display.slot(topics::VALUE,topics::IGN_FIRE_ANGLE_CYL_2);
    assert(now2 && angle2);
    display.staleChannels=BIT(CYL2);
    assert(display.render(s,false,3040));
    assert(count_band(display,now2->x,now2->y,now2->width,now2->size+6,3)>30);
    assert(!count_band(display,angle2->x,angle2->y,angle2->width,angle2->size+8,3));
    // A held DME angle names itself in place of the unit.
    const Slot* target=display.slot(topics::RIGHTVALUE,topics::IGN_TORQUE_TARGET_ANGLE);
    assert(target && !count_band(display,target->x,target->y,target->width,36,3));
    display.staleChannels=BIT(IGN_TARGET);
    assert(display.render(s,false,3050));
    assert(count_band(display,target->x,target->y,target->width,36,3)>30);
    assert(count_band(display,target->x,target->y,target->width,36,5)>40);
    display.staleChannels=0;
}
// The MHD+ page marks the last accepted value per group and a pending request,
// and repaints when the request state or engine speed changes.
static void check_mhd() {
    snapshot s={}; put(&s,::RPM,812);
    mhdui::View v=mhdui::idle();
    screen.select(MHD_PAGE,7000);
    screen.draw(s,true,7000,0,&v);
    capture("host-mhd-idle.png",screen.draw(s,true,7350,0,&v));
    assert(!screen.draw(s,true,7360,0,&v));
    const int w=topics::WIDTH;
    const topics::mhd::Box map3=topics::mhd::tiles[2], on=topics::mhd::tiles[4], flap=topics::mhd::tiles[5];
    assert(screen.next[(map3.y+8)*w+map3.x+8]!=screen.ink(2,4));

    mhdui::sending(v,2);
    assert(screen.draw(s,true,7400,0,&v));
    assert(screen.next[(map3.y+40)*w+map3.x+3]==screen.ink(3)); // pending: amber ring
    mhd_result r={{'M','H'},2,MHD_ACCEPTED,0,{0,0,0}};
    mhdui::apply(v,r);
    r.control=5; mhdui::apply(v,r);
    mhdui::sending(v,7);
    capture("host-mhd-active.png",screen.draw(s,true,7500,0,&v));
    assert(!screen.draw(s,true,7501,0,&v));
    assert(screen.next[(map3.y+8)*w+map3.x+8]==screen.ink(2,4)); // accepted: green fill
    assert(screen.next[(map3.y+40)*w+map3.x+3]==screen.ink(2));
    assert(screen.next[(on.y+8)*w+on.x+8]==screen.ink(2,4));
    assert(screen.next[(flap.y+40)*w+flap.x+3]==screen.ink(3));
    put(&s,::RPM,2400);
    assert(screen.draw(s,true,7600,0,&v));
    assert(!screen.draw(s,true,7601,0,&v));
}

int main() {
    check_metric_pressure();
    check_stale_pressure();
    check_bars();
    check_bar_colors();
    check_value_display();
    check_peaks_and_markers();
    check_peak_markers();
    check_peaks_clear_of_stale();
    check_ignition_table();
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
    check_mhd();
    check_interrupted_slide(s);
    check_rotary_frames();
    puts("PASS: five detail layouts, G-meter markers and data loss, MHD+ request states, pressure and cooling models, direct dashboard navigation and both slide directions");
}
