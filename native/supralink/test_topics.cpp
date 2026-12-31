// Replay the same compositor as the QNX plugin and verify derived values and transitions.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dashboard.h"
#include "factory_tires.h"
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

    const int pages[]={OIL_PAGE,INTAKE_PAGE,IGNITION_PAGE,G_METER_PAGE,IGNITION_PAGE,INTAKE_PAGE,OIL_PAGE,OVERVIEW_PAGE};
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
// Measure the circle labels in the settled frame shared by standard and
// fullscreen. The native build consumes topic_atlas.inc, not the source PNG.
static int meter_label_width(int x0,int x1) {
    int first=x1, last=x0-1;
    for(int y=topics::meter::CenterY-12;y<=topics::meter::CenterY+12;++y) {
        const unsigned char* row=screen.raw+y*(topics::WIDTH+1)+1;
        for(int x=x0;x<x1;++x) if(row[x]!=row[x0]) {
            if(x<first) first=x;
            if(x>last) last=x;
        }
    }
    assert(first<=last);
    return last-first+1;
}
static void check_meter_scale(const topics::Screen& display,int row,const char* low,const char* middle,const char* high) {
    using namespace topics::meter;
    const int bottom=row+8+BarH, width=topics::WIDTH;
    // Five quarter marks below the track, separate from the moving markers.
    for(int i=0;i<=4;++i) {
        const int x=BarX+((BarW-1)*i+2)/4;
        const int height=i==2?6:3;
        for(int j=0;j<height;++j)
            assert(display.next[(bottom+3+j)*width+x]==display.ink(0,11));
        assert(display.next[(bottom+3+height)*width+x]!=display.ink(0,11));
    }
    // Only the endpoints and midpoint have labels. Leave both quarter ticks blank.
    static topics::Screen expected;
    const int y=bottom+8;
    memcpy(expected.next+y*width,display.back+y*width,16*width);
    expected.label(BarX,y,13,0,low,width,12);
    expected.label(BarX+BarW/2-display.measure(middle,13)/2,y,13,0,middle,width,12);
    expected.label(BarX+BarW-display.measure(high,13),y,13,0,high,width,12);
    for(int j=1;j<16;++j)
        assert(!memcmp(display.next+(y+j)*width+BarX,expected.next+(y+j)*width+BarX,BarW));
}
static void check_meter() {
    using namespace topics::meter;
    snapshot s={}; gm::View v={};
    v.lateral.set(.42); v.longitudinal.set(-.31); v.rpm.set(3960); v.pressure.set(52.4);
    v.lastSide=-1; v.lastRpm.set(4850); v.lastPressure.set(38.6);
    v.held[gm::Left].set(.82); v.held[gm::Right].set(.79);
    v.held[gm::Brake].set(.71); v.held[gm::Accel].set(.36);
    v.extreme[gm::Left].set(.95); v.extreme[gm::Right].set(.88);
    v.extreme[gm::Brake].set(1.05); v.extreme[gm::Accel].set(.45); v.combined.set(1.08);
    // 0.6 g in every direction, 1.05 g around braking, 0.95 g left, 0.88 g right.
    for(unsigned k=0;k<gm::Sectors;++k)
        v.reach[k]=k>=50 && k<=58?1.05f:k>=33 && k<=39?.95f:k<=3 || k>=69?.88f:.6f;
    screen.select(G_METER_PAGE,6000);
    assert(screen.page==G_METER_PAGE);
    screen.draw(s,true,6000,&v);
    capture("host-g-meter.png",screen.draw(s,true,6350,&v));
    // RIGHT is wider than LEFT. The turn is opposite the outward force.
    const int leftWidth=meter_label_width(18,CenterX-Radius-4);
    const int rightWidth=meter_label_width(CenterX+Radius+4,446);
    assert(leftWidth>rightWidth);
    check_meter_scale(screen,OilTop,"0","45","90 PSI");
    check_meter_scale(screen,RowTop,"1.5","0","1.5");
    check_meter_scale(screen,RowTop+RowPitch,"1.5","0","1.5");
    check_meter_scale(screen,RowTop+2*RowPitch,"0","0.75","1.5 g");
    assert(!screen.draw(s,true,6360,&v));
    const int w=topics::WIDTH;
    const double c30=cos(30*M_PI/180), s30=sin(30*M_PI/180), c280=cos(280*M_PI/180), s280=sin(280*M_PI/180);
    // Inside the area the disc bands take the area colour; outside they stay.
    const Pixel in=project(.3*c30,.3*s30), out=project(1.2*c30,1.2*s30);
    const Pixel braking=project(.9*c280,.9*s280), beyond=project(1.2*c280,1.2*s280);
    assert(screen.next[in.y*w+in.x]==screen.ink(1,4) && screen.next[braking.y*w+braking.x]==screen.ink(1,4));
    assert(screen.next[out.y*w+out.x]==topics::METER_BAND_OUTER);
    assert(screen.next[beyond.y*w+beyond.x]==topics::METER_BAND_OUTER);
    // The live dot. Brake (negative longitudinal) is drawn above the centre.
    const Pixel live=project(.42,-.31);
    assert(live.y<CenterY && screen.next[live.y*w+live.x]==screen.ink(5));
    // Lateral fills right of zero in blue, longitudinal braking left of zero in red.
    const topics::Slot lat=axisBar(RowTop+8), lon=axisBar(RowTop+RowPitch+8);
    const int zero=screen.rowX(lat,.5);
    assert(screen.next[(lat.y+7)*w+lat.x+zero+10]==screen.ink(1));
    assert(screen.next[(lon.y+7)*w+lon.x+zero-10]==screen.ink(4));
    assert(screen.next[(lon.y+7)*w+lon.x+zero+10]==topics::TRACK_INDEX);
    v.longitudinal.set(.31);
    assert(screen.draw(s,true,6400,&v));
    assert(screen.next[(lon.y+7)*w+lon.x+zero+10]==screen.ink(2));
    // Without live values the dot goes; the area stays.
    v.lateral.valid=v.longitudinal.valid=v.pressure.valid=v.rpm.valid=false;
    capture("host-g-meter-loss.png",screen.draw(s,true,6410,&v));
    check_meter_scale(screen,OilTop,"0","45","90 PSI");
    assert(screen.next[live.y*w+live.x]==screen.ink(1,4));
    assert(screen.next[in.y*w+in.x]==screen.ink(1,4));
    // An empty area leaves the backplate's disc.
    for(unsigned k=0;k<gm::Sectors;++k) v.reach[k]=0;
    assert(screen.draw(s,true,6420,&v));
    assert(screen.next[in.y*w+in.x]==topics::METER_BAND_INNER);
    assert(screen.next[braking.y*w+braking.x]==topics::METER_BAND_MIDDLE);
    screen.select(IGNITION_PAGE,6500); assert(screen.page==IGNITION_PAGE && screen.direction==-1);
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
// A grouped MOST reply: six angles with one timestamp and the hold the
// collector gives it until its next group is due.
static void check_grouped_comparison_hold() {
    snapshot s={};
    ignition_sweep sweep={};
    for(unsigned i=0;i<6;++i) put(&s,CYL1+i,i==2?1.0:10.2+.2*i);
    int compared=0;
    for(unsigned i=0;i<6;++i) compared=record_cylinder(&sweep,&s,CYL1+i,5000);
    assert(compared && s.ignition.time==5000 && s.ignition.hold==0);
    // Without a confirming reply the outlier is not comparable yet.
    assert(s.ignition.comparable==(63u&~4u) && sweep.candidates==4u);
    s.ignition.hold=2000;
    assert(comparable_cylinders(&s,6900)==(63u&~4u) && !comparable_cylinders(&s,7001));
    // The next reply repeats it while the first is still current, however far
    // apart: a 250 ms window would have expired.
    for(unsigned i=0;i<6;++i) compared=record_cylinder(&sweep,&s,CYL1+i,6000);
    assert(compared && s.ignition.comparable==63u && s.ignition.hold==0);
    assert(s.ignition.deviation[2]<-9.5 && s.ignition.deviation[2]>-9.7);
    // A serial or HSFZ comparison keeps the 250 ms window.
    assert(comparable_cylinders(&s,6250) && !comparable_cylinders(&s,6251));
}
static void check_metric_pressure() {
    static topics::Screen display;
    snapshot s={};
    put(&s,PRESSURE,29.0076); // 2.00 bar
    display.select(OIL_PAGE,1000,topics::Immediate);
    assert(display.render(s,true,1000));
    const unsigned long imperial=display.lastHash;
    // At 2 bar the oil pressure bar fills a third of its 0-6 bar width.
    const topics::Slot* bar=display.slot(topics::ROWBAR,topics::OIL_PRESSURE);
    assert(bar);
    const int w=topics::WIDTH, middle=(bar->y+bar->size/2)*w+bar->x, third=(bar->width-1)/3;
    assert(display.next[middle+third-1]!=display.ink(1));
    // The scale ends below the bar are drawn with the live values.
    static unsigned char ends[16*topics::WIDTH];
    const int top=bar->y+bar->size+4;
    memcpy(ends,display.next+top*w,sizeof ends);
    display.bar=true;
    assert(display.render(s,true,1001));
    assert(display.next[middle+third-1]==display.ink(1));
    assert(display.next[middle+third+1]!=display.ink(1));
    assert(memcmp(ends,display.next+top*w,sizeof ends)!=0);   // 6 bar in place of 90 PSI
    display.bar=false;
    assert(display.render(s,true,1002) && display.lastHash==imperial);

    // Switching pressure units and temperature units are independent actions.
    display.select(INTAKE_PAGE,1100,topics::Immediate);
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
    display.select(OIL_PAGE,1000,topics::Immediate);
    assert(display.render(s,true,1000));
    const unsigned long fresh=display.lastHash;
    const topics::Slot* now=display.slot(topics::ROWVALUE,topics::OIL_PRESSURE);
    const topics::Slot* margin=display.slot(topics::ROWVALUE,topics::OIL_PRESSURE_MARGIN);
    const topics::Slot* minimum=display.slot(topics::VALUE,topics::OIL_PRESSURE_MIN);
    assert(now && margin && minimum);
    const int h=36;   // a row value with its unit
    const unsigned red=count_band(display,now->x,now->y,now->width,h,4);
    assert(red>100);
    display.staleChannels=BIT(PRESSURE);
    assert(display.render(s,true,1001));
    assert(count_band(display,now->x,now->y,now->width,h,3)>40);   // STALE in place of the unit
    assert(count_band(display,now->x,now->y,now->width,h,4)>100); // the narrower held value stays red
    assert(count_band(display,margin->x,margin->y,margin->width,h,3)>40); // derived margin uses held pressure
    assert(!count_band(display,minimum->x,minimum->y,minimum->width,h,3)); // minimum computed from fresh RPM and temp
    capture("host-oil-stale.png",display.encode(),display);
    assert(!display.render(s,true,1002));
    display.staleChannels=BIT(::RPM);
    assert(display.render(s,true,1003));
    // Lower facts have room for both the grey unit and amber hold tag.
    assert(count_band(display,minimum->x,minimum->y,minimum->width,h,0)>20);
    assert(count_band(display,minimum->x,minimum->y,minimum->width,h,3)>40);
    display.staleChannels=0;
    s.valid&=~BIT(PRESSURE);
    assert(display.render(s,true,2000));
    assert(!count_band(display,now->x,now->y,now->width,h,3) && !count_band(display,now->x,now->y,now->width,h,4));
    put(&s,PRESSURE,12);
    assert(display.render(s,true,2200) && display.lastHash==fresh);

    gm::View view={};
    view.pressure.set(12); view.rpm.set(750);
    display.select(G_METER_PAGE,3000,topics::Immediate);
    assert(display.render(s,true,3000,&view));
    display.staleChannels=BIT(PRESSURE);
    assert(display.render(s,true,3001,&view));
    {
        using namespace topics::meter;
        assert(count_band(display,NowX,OilTop,NowW,36,3)>40);      // STALE in place of PSI
        assert(!count_band(display,RpmX,RpmBase-22,126,30,3));     // the engine speed is fresh
        display.bar=true;
        assert(display.render(s,true,3002,&view));
        capture("host-g-meter-metric-stale.png",display.encode(),display);
        check_meter_scale(display,OilTop,"0","3","6 bar");
        view.pressure.set(29.0076); view.lastPressure=view.pressure;   // 2.00 bar
        assert(display.render(s,true,3003,&view));
        // At 2 bar the pressure fills a third of the 0-6 bar track; the last
        // turn minimum sets its amber tick there.
        const topics::Slot p={G_METER_PAGE,topics::ROWBAR,0,BarX,OilTop+8,BarW,BarH,0,topics::BAR_SCALE_TOP_PSI};
        const int third=display.rowX(p,1/3.), w=topics::WIDTH;
        assert(display.next[(p.y+7)*w+p.x+third-4]==display.ink(1));
        assert(display.next[(p.y+7)*w+p.x+third+4]==topics::TRACK_INDEX);
        assert(display.next[(p.y-2)*w+p.x+third]==display.ink(3));
    }
}
// The lowest row of a slot with a pixel in band, or -1.
static int lowest_band(const topics::Screen& display,const topics::Slot& s,int h,int band) {
    for(int j=s.y+h-1;j>=s.y;--j) for(int i=s.x;i<s.x+s.width;++i) {
        const unsigned pixel=display.next[j*topics::WIDTH+i];
        if(pixel>=display.ink(band,1) && pixel<=display.ink(band)) return j;
    }
    return -1;
}
// A row value of Oil & Cooling shares its baseline with the unit, or with the
// STALE tag in place of the unit.
static void check_row_baseline() {
    static topics::Screen display;
    snapshot s={};
    put(&s,::RPM,3000);
    display.select(OIL_PAGE,1000,topics::Immediate);
    assert(display.render(s,true,1000));
    const topics::Slot* rpm=display.slot(topics::ROWVALUE,topics::RPM);
    assert(rpm);
    const int base=lowest_band(display,*rpm,36,5);                 // the white number
    assert(base==rpm->y+23 && lowest_band(display,*rpm,36,0)==base);   // the grey unit
    display.staleChannels=BIT(::RPM);
    assert(display.render(s,true,1001));
    assert(lowest_band(display,*rpm,36,5)==base && lowest_band(display,*rpm,36,3)==base);   // amber STALE
}
// With Bar colors set to Fill, bars show their track and the dim thermal zones
// without a reading. A reading fills the thermal bar in the colour of its zone,
// and a warning colours the bar like its number, with the limits the Home
// readouts use.
// The oil temperature and oil pressure bars of Oil & Cooling: the middle row
// of each and points in the cold (0-22 %), normal and hot (78-100 %) zones.
struct OilBars {
    const topics::Slot *oil,*pressure,*value;
    int thermal,bar;
    enum { COLD=10, NORMAL=80, HOT=150 };
    explicit OilBars(const topics::Screen& d):
        oil(d.slot(topics::THERMAL,topics::OIL_TEMP)),pressure(d.slot(topics::ROWBAR,topics::OIL_PRESSURE)),
        value(d.slot(topics::ROWVALUE,topics::OIL_PRESSURE)),thermal(0),bar(0) {
        assert(oil && pressure && value && oil->width==162 && pressure->width==162);
        thermal=(oil->y+oil->size/2)*topics::WIDTH+oil->x;
        bar=(pressure->y+pressure->size/2)*topics::WIDTH+pressure->x;
    }
};
static void check_bars() {
    static topics::Screen display;
    snapshot s={};
    barcolors::current()=barcolors::Fill;
    display.select(OIL_PAGE,1000,topics::Immediate);
    const OilBars b(display);
    const int thermal=b.thermal, pressure=b.bar;
    assert(display.render(s,true,1000));
    assert(display.next[thermal+b.COLD]==display.ink(1,4) && display.next[thermal+b.NORMAL]==display.ink(2,4));
    assert(display.next[thermal+b.HOT]==display.ink(4,4));
    assert(display.next[pressure+100]==topics::TRACK_INDEX);
    put(&s,OIL,105); put(&s,::RPM,3000); put(&s,PRESSURE,43);   // 4 psi above the minimum
    assert(display.render(s,true,1100));
    assert(display.next[thermal+b.COLD]==display.ink(2) && display.next[thermal+b.HOT]==display.ink(4,4));
    assert(display.next[pressure+b.COLD]==display.ink(3));
    put(&s,OIL,130);
    assert(display.render(s,true,1200));
    assert(display.next[thermal+b.COLD]==display.ink(4));
    put(&s,PRESSURE,70);
    assert(display.render(s,true,1300));
    assert(display.next[pressure+b.COLD]==display.ink(1));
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
    snapshot s={};
    assert(barcolors::current()==barcolors::AllZones);   // the default
    display.select(OIL_PAGE,1000,topics::Immediate);
    const OilBars b(display);
    const int thermal=b.thermal, pressure=b.bar, row=b.oil->y+b.oil->size/2;
    const topics::Slot* v=b.value;
    assert(display.render(s,true,1000));
    assert(display.next[thermal+b.COLD]==display.ink(1) && display.next[thermal+b.NORMAL]==display.ink(2));
    assert(display.next[thermal+b.HOT]==display.ink(4));
    assert(!count_index(display,row,b.oil->x,b.oil->width,display.ink(5)));   // no tick without a reading
    put(&s,OIL,105); put(&s,::RPM,3000); put(&s,PRESSURE,43);   // 4 psi above the minimum
    assert(display.render(s,true,1100));
    assert(display.next[thermal+b.COLD]==display.ink(1) && display.next[thermal+b.HOT]==display.ink(4));
    assert(count_index(display,row,b.oil->x,b.oil->width,display.ink(5))==3);
    assert(count_index(display,row,b.oil->x,b.oil->width,display.ink(0,1))==2);
    assert(display.next[pressure+b.COLD]==display.ink(1));       // the bar stays blue
    assert(count_band(display,v->x,v->y,v->width,36,3)>80);      // the number turns amber

    barcolors::current()=barcolors::ActiveZone;
    display.force=true;
    assert(display.render(s,true,1200));
    assert(display.next[thermal+b.COLD]==display.ink(1,4) && display.next[thermal+b.NORMAL]==display.ink(2));
    assert(display.next[thermal+b.HOT]==display.ink(4,4));
    assert(count_index(display,row,b.oil->x,b.oil->width,display.ink(5))==3);
    assert(display.next[pressure+b.COLD]==display.ink(1));
    put(&s,OIL,130);
    assert(display.render(s,true,1300));
    assert(display.next[thermal+b.NORMAL]==display.ink(2,4) && display.next[thermal+b.HOT]==display.ink(4));
    s.valid&=~BIT(OIL);
    assert(display.render(s,true,1400));
    assert(display.next[thermal+b.COLD]==display.ink(1,4) && display.next[thermal+b.HOT]==display.ink(4,4));
    barcolors::current()=barcolors::Default;
}
// Options > Developers options > Show STALE off hides the tag of held readings on the detail pages
// and the G-meter. Options > Color coding > Colored values off draws the numbers white, while
// the bars keep their colours and, in Fill, a warning still colours the bar.
static void check_value_display() {
    static topics::Screen display;
    snapshot s={};
    put(&s,PRESSURE,12); put(&s,::RPM,750); put(&s,OIL,130);   // low pressure, hot oil
    display.staleChannels=BIT(PRESSURE);
    display.select(OIL_PAGE,1000,topics::Immediate);
    const OilBars b(display);
    const int thermal=b.thermal, pressure=b.bar;
    const topics::Slot *v=b.value, *t=display.slot(topics::ROWVALUE,topics::OIL_TEMP);
    assert(t);
    assert(display.render(s,true,1000));
    const unsigned red=count_band(display,v->x,v->y,v->width,36,4), hot=count_band(display,t->x,t->y,t->width,36,4);
    assert(count_band(display,v->x,v->y,v->width,36,3)>40 && red>100 && hot>100);

    valuedisplay::current()=valuedisplay::ColoredValues;           // Show STALE off
    assert(display.render(s,true,1100));                          // repaints without force
    assert(!count_band(display,v->x,v->y,v->width,36,3));
    assert(count_band(display,v->x,v->y,v->width,36,4)>100 && count_band(display,t->x,t->y,t->width,36,4)==hot);

    valuedisplay::current()=valuedisplay::ShowStale;               // Colored values off
    display.force=true;
    assert(display.render(s,true,1200));
    assert(count_band(display,v->x,v->y,v->width,36,3)>40);       // STALE is back
    assert(!count_band(display,v->x,v->y,v->width,36,4) && !count_band(display,t->x,t->y,t->width,36,4));
    assert(count_band(display,v->x,v->y,v->width,36,5)>100);      // white numbers
    assert(display.next[thermal+b.HOT]==display.ink(4));          // All zones: the hot zone stays red
    barcolors::current()=barcolors::Fill;
    display.force=true;
    assert(display.render(s,true,1300));
    assert(display.next[pressure+b.COLD]==display.ink(4));        // Fill: the low pressure bar stays red
    assert(!count_band(display,v->x,v->y,v->width,36,4));

    gm::View view={};
    view.pressure.set(12); view.rpm.set(750);
    display.select(G_METER_PAGE,2000,topics::Immediate);
    assert(display.render(s,true,2000,&view));
    using topics::meter::NowX; using topics::meter::OilTop; using topics::meter::NowW;
    assert(count_band(display,NowX,OilTop,NowW,36,3)>40);
    valuedisplay::current()=valuedisplay::ColoredValues;
    display.force=true;
    assert(display.render(s,true,2001,&view));
    assert(!count_band(display,NowX,OilTop,NowW,36,3));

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
        {OIL_PAGE,OIL,131},{OIL_PAGE,COOLANT,120},{INTAKE_PAGE,INTAKE,40}};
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
    display.select(OIL_PAGE,1000,topics::Immediate);
    assert(display.render(empty,false,1000));
    const topics::Slot* peak=display.slot(topics::DRIVEPEAK,topics::OIL_TEMP);
    assert(peak);
    const int px=peak->x, py=peak->y, pw=peak->width, ph=30;
    assert(!count_band(display,px,py,pw,ph,4));
    assert(count_band(display,px,py,pw,ph,0)>20);      // grey pointer and "--"
    assert(!display.render(empty,false,1001));
    watch.observe(reading(1100,OIL,131));
    assert(display.render(empty,false,1100));          // a new peak repaints
    assert(count_band(display,px,py,pw,ph,4)>40);      // red: above the oil limit
    assert(!display.render(empty,false,1101));
    watch.observe(reading(1200,OIL,120));               // lower value: same peak
    assert(!display.render(empty,false,1200));
    capture("host-peak-oil.png",display.encode(),display);

    const unsigned marker=(w*(topics::HEIGHT-3))+topics::Screen::FOOTER_LEFT+topics::Screen::BUTTON_PITCH*2+8+24;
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
    display.select(IGNITION_PAGE,2100,topics::Immediate);
    assert(display.render(empty,false,2100));
    const unsigned before=count_band(display,0,0,w,topics::HEIGHT-10,4);
    sweep.ignition_load=IGN_LOAD_PAIRED;
    watch.observe(sweep);
    assert(!watch.hasRetard(1));
    sweep.time=sweep.ignition.time=2120;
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
// The same opaque notice covers all pages, including the optional sixth tab.
static void check_free_notice() {
    static topics::DashboardScreen display;
    static unsigned char plate[topics::PIXELS];
    unsigned long size=topics::PIXELS;
    assert(uncompress(plate,&size,topics::noticeBackplate.data,topics::noticeBackplate.size)==0 && size==topics::PIXELS);
    assert(!memchr(plate,0,topics::PIXELS)); // Overview must not show through.
    display.markers[1]=4;
    const unsigned marker=topics::WIDTH*(topics::HEIGHT-3)+display.footerLeft()+topics::Screen::BUTTON_PITCH+8+24;
    snapshot data={};
    display.notice.visible=true;
    assert(display.render(data,false,1000) && !memcmp(display.next,plate,topics::PIXELS));
    capture("host-free-notice.png",display.encode(),display);
    assert(!display.render(data,false,1001));
    display.notice.visible=false;
    assert(display.render(data,false,1100) && display.next[marker]==display.ink(4) && !display.next[topics::WIDTH*200+600]);
    display.list=pagelist::STATS|pagelist::MHD;
    for(int page=1;page<display.tabs();++page) {
        display.select(page,1200);
        display.notice.visible=true;
        assert(display.render(data,false,1200) && !memcmp(display.next,plate,topics::PIXELS));
        assert(!display.render(reading(1250,::RPM,3000),true,1250));
        display.notice.visible=false;
        assert(display.render(data,false,1300) && memcmp(display.next,plate,topics::PIXELS));
    }
}

static void check_notice_starts() {
    const char path[]="free-notice-test", temporary[]="free-notice-test.tmp";
    remove(path);
    freenotice::Notice preview;
    preview.appear(path,temporary,false,100);
    assert(preview.visible && freenotice::load(path)==0);
    assert(!preview.tapOK(6,1,2000) && preview.visible); // a late preview echo cannot dismiss it
    preview.appear(path,temporary,false,3000);
    assert(preview.visible && freenotice::load(path)==0);
    for(unsigned start=1;start<=3;++start) {
        freenotice::Notice notice;
        notice.appear(path,temporary,start==2,100);
        assert(notice.visible && freenotice::load(path)==(start==2?start:start-1));
        notice.opened(path,temporary,1000);
        assert(!notice.tapOK(6,1,1799) && notice.visible);
        // Body, gauge and footer taps, both swipe directions and a short drag.
        for(unsigned action=0;action<=17;++action)
            if(action!=6) assert(!notice.tapOK(action,1,1800) && notice.visible);
        for(int gesture=0;gesture<=3;++gesture)
            if(gesture!=1) assert(!notice.tapOK(6,gesture,1800) && notice.visible);
        assert(notice.tapOK(6,1,1800) && !notice.visible);
        assert(!notice.tapOK(6,1,1801));
        notice.appear(path,temporary,true,2000);
        assert(!notice.visible && freenotice::load(path)==start);
    }
    freenotice::Notice later;
    later.appear(path,temporary,true,3000);
    assert(!later.visible && freenotice::load(path)==3);
    FILE* f=fopen(path,"wb");
    assert(f && fputs("x",f)>=0 && !fclose(f));
    assert(freenotice::load(path)==0);
    assert(!freenotice::save(path,temporary,4));
    remove(path);
}

// A short excursion that recovers behind the notice still needs to be seen.
static void check_covered_warning() {
    static topics::DashboardScreen display;
    drive::Watch watch;
    display.select(OIL_PAGE,1000);
    display.notice.visible=true;
    watch.observe(reading(1100,COOLANT,121));
    display.warningMarkers(watch,1100);
    watch.observe(reading(1200,COOLANT,98));
    display.warningMarkers(watch,1200);
    assert(watch.redAlert(1200));
    display.notice.visible=false;
    display.select(OVERVIEW_PAGE,1300);
    display.warningMarkers(watch,1300);
    assert(display.markers[OIL_PAGE]==4);
    display.select(OIL_PAGE,1400);
    display.warningMarkers(watch,1400);
    assert(!watch.redAlert(1400));
}

// Head unit stats, the optional sixth tab: the page paints the View the
// plugin builds from a sample and repaints only when that View changes. The
// six-tab footer and its markers follow the tab count.
static void check_stats_page() {
    static topics::DashboardScreen display;
    static hustats::View view;
    const snapshot empty={};
    hustats::Sample sample;
    memset(&sample,0,sizeof sample);
    sample.valid=hustats::CPU|hustats::MEMORY_FREE|hustats::MEMORY_TOTAL|hustats::UPTIME|hustats::DISK|
                 hustats::VOLUME|hustats::INTERFACES|hustats::ROUTES|hustats::ENET;
    sample.cpuTenths=400;
    sample.memoryTotal=2048ull<<20; sample.memoryFree=1700ull<<20;
    sample.uptime=754000;
    sample.diskTotal=480ull<<20; sample.diskAvailable=213ull<<20;
    strcpy(sample.volume,"/fs/sda0"); strcpy(sample.volumeType,"qnx4");
    sample.addressCount=1;
    strcpy(sample.addresses[0].name,"en5");
    const unsigned char ip[4]={169,254,21,10};
    memcpy(sample.addresses[0].ip,ip,4);
    sample.addresses[0].prefix=16; sample.addresses[0].flags=hustats::IFF_UP|hustats::IFF_RUNNING;
    strcpy(sample.enet,"169.254.21.3");
    sample.usage[hustats::COLLECTOR].running=sample.usage[hustats::COLLECTOR].cpu=sample.usage[hustats::COLLECTOR].space=true;
    sample.usage[hustats::COLLECTOR].cpuTenths=11; sample.usage[hustats::COLLECTOR].bytes=1363968;
    sample.usage[hustats::HMI].running=sample.usage[hustats::HMI].cpu=sample.usage[hustats::HMI].space=true;
    sample.usage[hustats::HMI].cpuTenths=86; sample.usage[hustats::HMI].bytes=238ull<<20;
    hustats::Context context;
    context.sampled=true; context.age=400; context.link=hustats::LINK_MOST; context.mode="Auto";
    context.baseline=true; context.baselineTenths=99; context.baselinePage="G Meter";
    hustats::build(sample,context,view);

    display.list=pagelist::STATS;
    display.stats=&view;
    display.select(hustats::STATS_PAGE,1000);
    assert(display.footerImage()==52016u);
    assert(display.render(empty,false,1000));
    assert(!display.render(empty,false,1001));          // same View: no new frame
    using namespace topics::statspage;
    // Values in the value columns, the CPU bar in the normal band.
    assert(count_band(display,ValueX,SystemTop,ValueW,RowPitch-6,0)>100);
    assert(count_band(display,CpuX,WorkerTop,CpuW,WorkerPitch-6,0)>40);
    assert(count_band(display,NetX,NetTop,NetW,NetPitch-6,0)>100);
    assert(count_band(display,BarX,SystemTop+6,BarW*2/10,BarH,1)>100);
    assert(!count_band(display,BarX,SystemTop+6,BarW,BarH,3));
    capture("host-stats.png",display.encode(),display);
    // A busy sample repaints with the bar in the warning band.
    sample.cpuTenths=950;
    hustats::build(sample,context,view);
    assert(display.render(empty,false,1100));
    assert(count_band(display,BarX,SystemTop+6,BarW,BarH,3)>BarW*BarH/2);

    // Footer markers sit above the six centred tabs.
    const int w=topics::WIDTH;
    assert(display.footerLeft()==topics::Screen::FOOTER_LEFT-topics::Screen::BUTTON_PITCH/2);
    const unsigned six=w*(topics::HEIGHT-3)+display.footerLeft()+topics::Screen::BUTTON_PITCH*2+8+24;
    display.markers[2]=4;
    assert(display.render(empty,false,1200) && display.next[six]==display.ink(4));
    // Turned off on the page: the plugin selects the page before it.
    display.list=0;
    display.select(pagelist::keep(hustats::STATS_PAGE,0),1300);
    assert(display.page==TRACKDAY_PAGE && display.footerImage()==52000u+TRACKDAY_PAGE);
    assert(display.render(empty,false,1300));
    const unsigned five=w*(topics::HEIGHT-3)+topics::Screen::FOOTER_LEFT+topics::Screen::BUTTON_PITCH*2+8+24;
    assert(display.next[five]==display.ink(4) && display.next[six]!=display.ink(4));
    // The tab count alone repaints the footer markers.
    display.list=pagelist::STATS;
    assert(display.render(empty,false,1400) && display.next[six]==display.ink(4));
    assert(display.footerImage()==52010u+TRACKDAY_PAGE);
    // With MHD+ the list holds eight tabs; Head unit stats moves to the eighth.
    display.list=pagelist::STATS|pagelist::MHD;
    display.select(hustats::STATS_PAGE,1500);
    assert(display.footerImage()==52037u);
    const unsigned seven=w*(topics::HEIGHT-3)+display.footerLeft()+topics::Screen::BUTTON_PITCH*2+8+24;
    assert(display.footerLeft()==topics::Screen::FOOTER_LEFT-topics::Screen::BUTTON_PITCH);
    assert(display.render(empty,false,1500) && display.next[seven]==display.ink(4) && display.next[six]!=display.ink(4));
}
// The MHD+ page: the DME-accepted map filled and ringed in green, a request in
// flight ringed in amber, engine speed beside Max Cooling, and its own footers.
static void checkMhdPage() {
    tuning::setting()=tuning::Mhd;
    static topics::DashboardScreen display;
    snapshot data={};
    mhdui::View view=mhdui::idle();
    display.list=pagelist::MHD;
    display.mhd=&view;
    display.select(pagelist::MHD_PAGE,1000);
    assert(display.footerImage()==52026u);
    display.list=pagelist::MHD|pagelist::STATS;
    assert(display.footerImage()==52036u);
    display.list=pagelist::MHD;
    assert(display.render(data,false,1000));
    assert(!display.render(data,false,1001));
    const topics::mhd::Box& map2=topics::mhd::tiles[1];
    const topics::mhd::Box& map3=topics::mhd::tiles[2];
    assert(!count_band(display,map2.x,map2.y,map2.w,map2.h,2) && !count_band(display,map2.x,map2.y,map2.w,map2.h,3));
    mhdui::sending(view,mhdui::MAP,3);
    assert(display.render(data,false,1100));
    assert(count_band(display,map3.x,map3.y,map3.w,map3.h,3)>100);   // amber ring while sending
    mhdui::finish(view,"Accepted by DME: Map 3");
    mhdui::sending(view,mhdui::MAP,2);
    assert(display.render(data,false,1200));
    assert(count_band(display,map3.x,map3.y,map3.w,map3.h,2)>1000);  // map 3 accepted: green
    assert(count_band(display,map2.x,map2.y,map2.w,map2.h,3)>100);   // map 2 on the wire: amber
    data.valid=BIT(RPM); data.value[RPM]=850;
    assert(display.render(data,false,1300));
    capture("host-mhd.png",display.encode(),display);
    display.tuningRoute=topics::Screen::Unavailable;
    display.force=true;
    assert(display.render(data,false,1310));
    assert(count_band(display,165,20,260,32,4)>40);
    assert(!display.render(data,false,1320));
    display.tuningRoute=topics::Screen::OnDemand;
    // The worker's line as it is: a long one wraps onto two lines under the tiles.
    mhdui::finish(view,"Start the engine first. Max Cooling ON needs live RPM.");
    assert(display.render(data,false,1400));
    assert(count_band(display,41,300,510,26,3)>50 && count_band(display,41,328,510,26,3)>50);
}
// The Bootmod3 page on the MHD+ tab: its own backplate and footer title, the
// map the DME reports in green, a request in flight in amber, the Active Sound
// and flap states, and a status line that wraps when it is long.
static void checkMgPage() {
    static topics::DashboardScreen display;
    snapshot data={};
    mgui::View view=mgui::idle();
    tuning::setting()=tuning::MgFlasher;
    display.list=pagelist::MHD;
    display.mg=&view;
    display.select(pagelist::MHD_PAGE,1000);
    assert(display.footerImage()==52042u);
    display.list=pagelist::MHD|pagelist::STATS;
    assert(display.footerImage()==52043u);
    display.select(1,1000);
    assert(display.footerImage()==52031u);
    display.select(pagelist::MHD_PAGE,1000);
    display.list=pagelist::MHD;
    assert(display.render(data,false,1000));
    assert(!display.render(data,false,1001));
    const topics::mhd::Box& slot2=topics::mhd::tiles[1];
    const topics::mhd::Box& slot3=topics::mhd::tiles[2];
    const topics::mhd::Box& closed=topics::mhd::tiles[6];
    assert(!count_band(display,slot2.x,slot2.y,slot2.w,slot2.h,2) && !count_band(display,slot2.x,slot2.y,slot2.w,slot2.h,3));
    mgui::sending(view,mgui::MAP,3);
    assert(display.render(data,false,1100));
    assert(count_band(display,slot3.x,slot3.y,slot3.w,slot3.h,3)>100);   // amber ring and tag while sending
    mgui::finish(view,"Verified: Map slot: 3");
    mgui::sending(view,mgui::EXHAUST,1);
    assert(display.render(data,false,1200));
    assert(count_band(display,slot3.x,slot3.y,slot3.w,slot3.h,2)>1000);  // slot 3 verified: green
    assert(count_band(display,closed.x,closed.y,closed.w,closed.h,3)>100);   // flap closed on the wire: amber
    mgui::finish(view,"Select the DME generation for MG Custom Code 7.3\xe2\x80\x93" "7.3.4 first.");
    assert(display.render(data,false,1300));
    // The long line wraps onto a second line below the first.
    assert(count_band(display,topics::mhd::StatusX,topics::mhd::StatusY+topics::mhd::LineGap,
                      topics::mhd::StatusWidth,26,3)>40);
    mgui::finish(view,"Map slot: 3\nMax Cooling: On\nExhaust flap: Closed");
    assert(display.render(data,false,1400));
    capture("host-mg.png",display.encode(),display);
    tuning::setting()=tuning::None;
}

static void checkBm3Page() {
    static topics::DashboardScreen display;
    snapshot data={};
    bm3ui::View view=bm3ui::idle();
    tuning::setting()=tuning::Bootmod3;
    display.list=pagelist::MHD;
    display.bm3=&view;
    display.select(pagelist::MHD_PAGE,1000);
    assert(display.footerImage()==52040u);
    display.list=pagelist::MHD|pagelist::STATS;
    assert(display.footerImage()==52041u);
    display.select(1,1000);
    assert(display.footerImage()==52031u);
    display.select(pagelist::MHD_PAGE,1000);
    display.list=pagelist::MHD;
    assert(display.render(data,false,1000));
    assert(!display.render(data,false,1001));
    const topics::mhd::Box& map2=topics::mhd::tiles[1];
    const topics::mhd::Box& map3=topics::mhd::tiles[2];
    const topics::mhd::Box& open=topics::mhd::tiles[5];
    assert(!count_band(display,map2.x,map2.y,map2.w,map2.h,2) && !count_band(display,map2.x,map2.y,map2.w,map2.h,3));
    bm3ui::sending(view,bm3ui::MAP,3);
    assert(display.render(data,false,1100));
    assert(count_band(display,map3.x,map3.y,map3.w,map3.h,3)>100);   // amber ring and tag while sending
    bm3ui::finish(view,"Map 3 verified by DME readback.");
    bm3ui::sending(view,bm3ui::FLAP,1);
    assert(display.render(data,false,1200));
    assert(count_band(display,map3.x,map3.y,map3.w,map3.h,2)>1000);  // map 3 reported: green
    assert(count_band(display,open.x,open.y,open.w,open.h,3)>100);   // flap open on the wire: amber
    bm3ui::finish(view,"This Bootmod3 CustomROM is outside the supported profile list.");
    assert(display.render(data,false,1300));
    // The long line wraps onto a second line below the first.
    assert(count_band(display,topics::mhd::StatusX,topics::mhd::StatusY+topics::mhd::LineGap,
                      topics::mhd::StatusWidth,26,3)>40);
    view.sound=1; view.flap=2;
    assert(display.render(data,false,1400));
    capture("host-bm3.png",display.encode(),display);
    // A locked tap is dashboard feedback, not a new result in Options.
    bm3ui::sending(view,bm3ui::CURRENT_MAP,0);
    bm3ui::finish(view,"Current map: 2");
    assert(display.render(data,false,1500));
    static unsigned char beforeLock[sizeof display.next];
    memcpy(beforeLock,display.next,sizeof beforeLock);
    display.showTileLockNotice(1600);
    assert(display.render(data,false,1600));
    assert(count_band(display,41,300,510,52,3)>40);
    assert(view.map==2 && !strcmp(view.text,"Current map: 2"));
    assert(!display.render(data,false,5099));
    assert(display.render(data,false,5100));
    assert(!memcmp(beforeLock,display.next,sizeof beforeLock));
    display.showTileLockNotice(5200);
    assert(display.render(data,false,5200));
    display.clearTileLockNotice();
    assert(display.render(data,false,5300));
    assert(!memcmp(beforeLock,display.next,sizeof beforeLock));
    // MHD+ again: the MHD+ backplate and painter, and its footer.
    tuning::setting()=tuning::Mhd;
    assert(display.footerImage()==52026u);
    tuning::setting()=tuning::None;
}
// Options > Peak markers: a pointer at the drive peak of every bar, gone with
// the option off while the drive peak values stay. Oil pressure marks the
// pressure of the lowest margin.
static int peakColumn(const topics::Slot* s,double f) { return s->x+int(f*(s->width-3))+1; }
static bool pointerAbove(const topics::Screen& d,const topics::Slot* s,int cx) {
    const int w=topics::WIDTH, top=s->y-11;
    return d.next[top*w+cx-4]==d.ink(0) && d.next[top*w+cx+4]==d.ink(0) && d.next[(top+4)*w+cx]==d.ink(0) &&
           d.next[(top+4)*w+cx-1]!=d.ink(0);
}
static void check_peak_markers() {
    using topics::Slot;
    using topics::scale;
    static topics::Screen display;
    drive::Watch watch;
    display.watch=&watch;
    const snapshot empty={};
    // The engine started ten seconds earlier, so its pressure margins count.
    watch.observe(reading(1000,::RPM,900));
    watch.observe(reading(11000,OIL,100));
    snapshot pair=reading(11100,PRESSURE,42);
    pair.updated|=BIT(::RPM); put(&pair,::RPM,2000);
    watch.observe(pair);
    watch.observe(reading(11200,::RPM,6100));
    watch.observe(reading(11300,OUTSIDE,30));
    watch.observe(reading(11300,INTAKE,50));
    watch.observe(reading(11300,MANIFOLD,16));
    watch.observe(reading(11400,COOLANT,95));
    watch.observe(reading(11400,RADIATOR,85));
    watch.observe(reading(11400,RADIATOR_FAN_REQUEST,24));
    watch.observe(reading(11500,TURBO_PUMP_ACTUAL,140));
    assert(watch.lowestMarginPressure()==42 && watch.has(drive::FAN_REQUEST_MAX));
    assert(watch.peak(drive::FAN_REQUEST_MAX)==24);

    display.select(OIL_PAGE,12000,topics::Immediate);
    assert(display.render(empty,false,12000));
    const Slot* pressure=display.slot(topics::ROWBAR,topics::OIL_PRESSURE);
    const Slot* margin=display.slot(topics::MARGINBAR,topics::OIL_PRESSURE_MARGIN);
    const Slot* rpm=display.slot(topics::ROWBAR,topics::RPM);
    const Slot* oil=display.slot(topics::THERMAL,topics::OIL_TEMP);
    const Slot* coolant=display.slot(topics::THERMAL,topics::COOLANT_TEMP_F);
    const Slot* radiator=display.slot(topics::THERMAL,topics::RADIATOR_OUTLET_TEMP);
    const Slot* fan=display.slot(topics::ROWBAR,topics::FAN_REQUEST_PERCENT);
    const Slot* pump=display.slot(topics::ROWBAR,topics::TURBO_PUMP_SPEED_RPM);
    const Slot* oilPeak=display.slot(topics::DRIVEPEAK,topics::OIL_TEMP);
    assert(pressure && margin && rpm && oil && coolant && radiator && fan && pump && oilPeak);
    const int columnPointer=(oilPeak->y+10)*topics::WIDTH+oilPeak->x+4;
    assert(display.next[columnPointer]==display.ink(0));
    const double lowest=watch.peak(drive::MARGIN_MIN);
    const int oilAt=peakColumn(oil,topics::Screen::thermalFraction(100,topics::OIL_TEMP));
    assert(pointerAbove(display,pressure,peakColumn(pressure,scale(42,0,90))));
    assert(pointerAbove(display,margin,peakColumn(margin,scale(lowest,-15,45))));
    assert(pointerAbove(display,rpm,peakColumn(rpm,scale(6100,0,7000))));
    assert(pointerAbove(display,oil,oilAt));
    assert(pointerAbove(display,coolant,peakColumn(coolant,topics::Screen::thermalFraction(95,topics::COOLANT_TEMP_F))));
    assert(pointerAbove(display,radiator,
                        peakColumn(radiator,topics::Screen::thermalFraction(85,topics::RADIATOR_OUTLET_TEMP))));
    assert(pointerAbove(display,fan,peakColumn(fan,scale(24,0,100))));
    assert(pointerAbove(display,pump,peakColumn(pump,scale(140,0,255))));
    capture("host-peak-markers-oil.png",display.encode(),display);
    display.bar=true;                                   // metric: 0-6 bar and -1 to +3 bar
    assert(display.render(empty,false,12100));
    assert(pointerAbove(display,pressure,peakColumn(pressure,scale(42,0,topics::BAR_SCALE_TOP_PSI))));
    assert(pointerAbove(display,margin,
                        peakColumn(margin,scale(lowest,topics::BAR_MARGIN_LOW_PSI,topics::BAR_MARGIN_HIGH_PSI))));
    display.bar=false;

    display.select(INTAKE_PAGE,12300,topics::Immediate);
    assert(display.render(empty,false,12300));
    const Slot* outside=display.slot(topics::INTAKE_FUEL_BAR,topics::AMBIENT_TEMP);
    const Slot* intake=display.slot(topics::INTAKE_FUEL_BAR,topics::INTAKE_TEMP);
    assert(outside && intake);
    const int outsidePeak=peakColumn(outside,display.intakeFuelPosition(*outside,30));
    const int intakePeak=peakColumn(intake,display.intakeFuelPosition(*intake,50));
    assert(pointerAbove(display,outside,outsidePeak));
    assert(pointerAbove(display,intake,intakePeak));
    capture("host-peak-markers-intake.png",display.encode(),display);

    peakmarkers::current()=0;
    display.force=true;
    assert(display.render(empty,false,12400));
    assert(!pointerAbove(display,outside,outsidePeak));
    assert(!pointerAbove(display,intake,intakePeak));
    display.select(OIL_PAGE,12500,topics::Immediate);
    assert(display.render(empty,false,12500));
    assert(!pointerAbove(display,pressure,peakColumn(pressure,scale(42,0,90))));
    assert(!pointerAbove(display,margin,peakColumn(margin,scale(lowest,-15,45))));
    assert(!pointerAbove(display,rpm,peakColumn(rpm,scale(6100,0,7000))));
    assert(!pointerAbove(display,oil,oilAt));
    assert(display.next[columnPointer]!=display.ink(0));
    assert(count_band(display,oilPeak->x,oilPeak->y,oilPeak->width,30,2)>40);   // the drive peak stays
    peakmarkers::current()=peakmarkers::Default;
    display.force=true;
    assert(display.render(empty,false,12600));
    assert(display.next[columnPointer]==display.ink(0));
}
// Compare the actual unit pixels independently of the changing value and its band.
static void check_unit_mask(topics::Screen& d,int x,int y,int w,int h,bool save) {
    unsigned count=0;
    for(int j=d.py(y);j<d.py(y+h);++j) for(int i=d.px(x);i<d.px(x+w);++i) {
        const int k=j*d.width+i;
        const unsigned char mask=d.next[k]>=d.ink(0,1) && d.next[k]<=d.ink(0)?d.next[k]:0;
        if(save) d.back[k]=mask;
        else assert(d.back[k]==mask);
        if(mask) ++count;
    }
    assert(count>4);
}

static void check_detail_units() {
    using namespace topics;
    static Screen d;
    const snapshot empty={};
    for(int bold=0;bold<2;++bold) for(int panel=0;panel<2;++panel) for(int metric=0;metric<2;++metric) {
        readout::setBold(bold!=0);
        d.bar=metric!=0;
        for(unsigned row=0;row<sizeof slots/sizeof slots[0];++row) {
            const Slot& s=slots[row];
            if((s.page!=OIL_PAGE && s.page!=INTAKE_PAGE) || (s.kind!=ROWVALUE && s.kind!=VALUE) || s.key==LAMBDA) continue;
            d.select(s.page,1000,Immediate);
            d.setPanel(panel!=0);
            // Bottom facts retain the unit while showing STALE. The unit
            // must occupy the same pixels throughout that transition.
            for(int i=0;i<(s.kind==VALUE?4:3);++i) {
                Values v(empty,0);
                v.r[s.key]=Reading(i==0?1:i==1?123.4:-12.4,true,i==3);
                memset(d.next,0,sizeof d.next);
                d.paint(s,v,!metric);
                check_unit_mask(d,s.x,s.y,s.width,s.size+6,!i);
            }
        }
        // A wide signed deviation must not squeeze or displace the degree sign.
        d.select(IGNITION_PAGE,1000,Immediate);
        d.setPanel(panel!=0);
        const Slot& delta=*d.slot(DELTA,IGN_FIRE_ANGLE_CYL_1);
        for(int i=0;i<2;++i) {
            Values v(empty,0);
            v.r[delta.key]=Reading(10,true);
            v.deviation[0]=Reading(i?-12.4:0.2,true);
            memset(d.next,0,sizeof d.next);
            d.paint(delta,v,true);
            const int right=d.px(delta.x+delta.width);
            const int top=d.py(delta.y),bottom=d.py(delta.y+delta.size);
            unsigned count=0;
            for(int y=top;y<bottom;++y) for(int x=right-8;x<right;++x) {
                const int k=y*d.width+x;
                // Ignore the warning color. Only the glyph coverage matters here.
                const unsigned char alpha=d.next[k]?1+(d.next[k]-145)%16:0;
                if(!i) d.back[k]=alpha;
                else assert(d.back[k]==alpha);
                if(alpha) ++count;
            }
            assert(count>5);
        }
        d.select(G_METER_PAGE,1000,Immediate);
        d.setPanel(panel!=0);
        using namespace meter;
        for(int i=0;i<2;++i) {
            gm::View v={};
            v.rpm.set(i?6800:900);
            v.pressure.set(i?90:1);
            v.lastRpm=v.rpm;
            v.lastPressure=v.pressure;
            v.lateral.set(i?-1.25:0.0);
            v.longitudinal.set(i?1.15:0.0);
            if(i) {
                v.extreme[gm::Left].set(1.25);
                v.extreme[gm::Right].set(0.92);
                v.extreme[gm::Brake].set(1.10);
                v.extreme[gm::Accel].set(0.85);
            }
            memset(d.next,0,sizeof d.next);
            d.paintMeter(v);
            for(int axis=0;axis<3;++axis)
                check_unit_mask(d,NowX,RowTop+axis*RowPitch,NowW,30,!i);
            // The direction labels stay put as missing peaks become available.
            for(int axis=0;axis<2;++axis)
                check_unit_mask(d,PeakX+PeakW-12,RowTop+axis*RowPitch-6,12,40,!i);
            check_unit_mask(d,NowX,OilTop,NowW,30,!i);
            check_unit_mask(d,RpmX,RpmBase-22,126,30,!i);
            check_unit_mask(d,FactX,FactTop,FactW,32,!i);
            check_unit_mask(d,FactX+FactPitch,FactTop,FactW,32,!i);
        }
    }
    readout::setBold(false);
}
static void check_crank_angle_units() {
    using namespace topics;
    static Screen display;
    display.select(IGNITION_PAGE,1000,Immediate);
    const snapshot empty={};
    const double readings[]={4.0,-4.0,10.7,-10.7,0.0,-99.9};
    for(int panel=0;panel<2;++panel) {
        display.setPanel(panel!=0);
        for(int key=IGN_FIRE_ANGLE_CYL_1;key<=IGN_FIRE_ANGLE_CYL_6;++key) {
            const Slot* angle=display.slot(VALUE,key);
            const Slot* bar=display.slot(ZONEBAR,key);
            const Slot* now=display.slot(DELTA,key);
            assert(angle && bar && now);
            const int leftGap=display.px(bar->x)-display.px(angle->x+angle->width);
            const int rightGap=display.px(now->x)-display.px(bar->x+bar->width);
            assert(leftGap==rightGap && leftGap==(panel?28:26));
        }
        for(int bold=0;bold<2;++bold) {
            readout::setBold(bold!=0);
            int checked=0;
            for(unsigned row=0;row<sizeof slots/sizeof slots[0];++row) {
                const Slot& s=slots[row];
                if(s.page!=IGNITION_PAGE || (s.kind!=VALUE && s.kind!=MEDIAN && s.kind!=RIGHTVALUE)) continue;
                ++checked;
                const int size=s.kind==VALUE?17:18;
                const int unit=s.x+s.width-display.measure("^CA",size);
                const int left=display.px(unit-8),right=display.px(s.x+s.width);
                const int top=display.py(s.y),bottom=display.py(s.y+s.size+3);
                // Reference mask includes the empty gap before the fixed unit.
                memset(display.next,0,sizeof display.next);
                assert(display.label(unit,s.y+display.baseRow(s.size)-display.baseRow(size),size,0,"^CA",s.x+s.width-unit)>0);
                memcpy(display.back,display.next,sizeof display.next);
                for(int i=-1;i<int(sizeof readings/sizeof readings[0]);++i) {
                    Values v(empty,0);
                    if(i>=0) v.median=v.r[s.key]=Reading(readings[i],true);
                    memset(display.next,0,sizeof display.next);
                    display.paint(s,v,true);
                    for(int y=top;y<bottom;++y)
                        assert(!memcmp(display.back+y*display.width+left,display.next+y*display.width+left,right-left));
                }
            }
            assert(checked==10);
        }
    }
    readout::setBold(false);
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
    display.select(IGNITION_PAGE,3000,topics::Immediate);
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
    drive::Watch recording;
    display.watch=&recording;
    snapshot load={};
    load.time=3020; load.page=IGNITION_PAGE;
    recording.observe(load);
    display.force=true;
    assert(display.render(s,false,3020));
    assert(display.next[(bar2->y+7)*w+bar2->x+display.zoneX(*bar2,-5)]!=display.ink(4));
    // A deviation confirmed at idle stays visible but subdued on tip-in.
    snapshot tip=s;
    tip.updated=63ull<<CYL1;
    tip.ignition_load=IGN_LOAD_OFF;
    recording.observe(tip);
    tip.ignition_load=IGN_LOAD_PAIRED;
    tip.time=tip.ignition.time=3020;
    recording.observe(tip);
    display.render(tip,false,3020);
    assert(display.trackingLoad && !recording.hasRetard(1));
    assert(display.next[(bar2->y+7)*w+bar2->x+display.zoneX(*bar2,-5)]!=display.ink(4));
    tip.time=tip.ignition.time=3021;
    recording.observe(tip);
    assert(display.render(tip,false,3021) && recording.hasRetard(1));
    assert(display.next[(bar2->y+7)*w+bar2->x+display.zoneX(*bar2,-5)]==display.ink(4));
    load.recent_tires=SNAPSHOT_DME_MOST;
    load.time=3021;
    recording.observe(load);
    display.force=true;
    display.render(s,false,3021); // Both transports start in LIVE ONLY.
    assert(display.filteringLoad && !display.trackingLoad);
    assert(display.painted.ignition.comparable==63);
    assert(display.next[(bar2->y+7)*w+bar2->x+display.zoneX(*bar2,-5)]!=display.ink(4));
    capture("host-ignition-live.png",display.encode(),display);
    load.time=3022; load.ignition_load=IGN_LOAD_START;
    recording.observe(load);
    display.render(s,false,3022);
    assert(!recording.tracking(3022));
    snapshot live=s;
    live.updated=63ull<<CYL1;
    live.recent_tires=SNAPSHOT_DME_MOST;
    live.time=live.ignition.time=3023;
    recording.observe(live);
    load.time=3024; recording.observe(load);
    assert(display.render(s,false,3024));
    assert(display.next[(bar2->y+7)*w+bar2->x+display.zoneX(*bar2,-5)]==display.ink(4));
    capture("host-ignition-load.png",display.encode(),display);
    const Slot* check=display.slot(topics::DELTA,topics::IGN_FIRE_ANGLE_CYL_2);
    assert(check);
    // The plugin selects the tire source after Drive Watch sees the packet.
    // That step can strip the transport flag before rendering.
    snapshot primary=s, shown={};
    primary.page=IGNITION_PAGE;
    primary.recent_tires=SNAPSHOT_DME_MOST;
    factory_tires tires={};
    select_tire_source(&shown,&primary,&tires,3251);
    // After a late summary the values are still held but the comparison expired.
    assert(display.render(shown,false,3251));
    assert(count_band(display,check->x,check->y,check->width,check->size+6,3)>30);
    capture("host-ignition-late.png",display.encode(),display);
    snapshot missing=shown;
    missing.valid&=~(63ull<<CYL1);
    assert(display.render(missing,false,5600));
    assert(count_band(display,check->x,check->y,check->width,check->size+6,0)>30);
    capture("host-ignition-no-data.png",display.encode(),display);
    display.watch=0;
    display.force=true;
    assert(display.render(s,false,3024));

    // Hard expiry can remove a cylinder without leaving a STALE flag.
    snapshot expired=s;
    expired.valid&=~BIT(CYL4);
    assert(display.render(expired,false,3025));
    assert(!display.painted.ignition.comparable);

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
static void check_intake_fuel() {
    using namespace topics;
    static Screen screen;
    drive::Watch watch;
    screen.watch=&watch;
    screen.select(INTAKE_PAGE,1000,Immediate);
    snapshot s={};
    assert(screen.render(s,true,1000));
    capture("host-intake-fuel-unavailable.png",screen.encode(),screen);
    s.time=1010;
    put(&s,::RPM,800);
    put(&s,INTAKE,30); put(&s,OUTSIDE,22.22); put(&s,MANIFOLD,0);
    put(&s,PRE_THROTTLE,43.33); put(&s,FUEL_TEMP,47.78);
    put(&s,RAIL_ACTUAL,1450); put(&s,RAIL_TARGET,1600);
    put(&s,AFR,14.7); put(&s,BOOST,16.8);
    s.updated=s.valid;
    watch.observe(s);
    screen.boostPeakPsi=16.8;
    screen.railDifference=Reading(-150,true);
    put(&s,FUEL_FLOW,78.4);
    s.updated=BIT(FUEL_FLOW);
    watch.observe(s);
    put(&s,FUEL_FLOW,12.3);
    watch.observe(s);
    screen.tankLitres=Reading(31.8,true);
    assert(screen.render(s,true,1020));
    const Slot* rail=screen.slot(INTAKE_FUEL_BAR,RAIL_PRESSURE);
    assert(rail);
    assert(screen.next[rail->y*WIDTH+rail->x+int((1600./3000)*(rail->width-3))]==screen.ink(3));
    const Slot* peak=screen.slot(INTAKE_FUEL_BAR,PEAK_FUEL_FLOW);
    assert(peak && peak->low==0 && peak->high==200);
    assert(screen.slot(ROWVALUE,PEAK_FUEL_FLOW) && screen.slot(VALUE,FUEL_REMAINING));
    const int peakRow=(peak->y+peak->size/2)*WIDTH+peak->x;
    // Bar follows the held 78.4 kg/h peak, even after flow has dropped to 12.3.
    assert(screen.next[peakRow+50]==screen.ink(1));
    assert(screen.next[peakRow+65]!=screen.ink(1));
    capture("host-intake-fuel.png",screen.encode(),screen);
    char text[24];
    assert(!strcmp(screen.valueText(text,sizeof text,screen.tankLitres,FUEL_REMAINING,true),"gal"));
    assert(!strcmp(text,"8.4"));
    assert(!strcmp(screen.valueText(text,sizeof text,Reading(78.4,true),PEAK_FUEL_FLOW,true),"lb/h"));
    assert(!strcmp(text,"172.8"));
    assert(Screen::glyph('/')!=0);
    assert(Screen::fit("",18,-1)==0);
    assert(screen.measure("1111",26)==screen.measure("8888",26));
    const int standardWidth=screen.measure("8888",26);
    assert(standardWidth>0 && standardWidth<84);
    readout::setBold(true);
    assert(screen.measure("1111",26)==screen.measure("8888",26));
    assert(screen.measure("8888",26)>=84);
    readout::setBold(false);
    screen.tankLitres=Reading();
    assert(screen.render(s,true,1020));
    assert(screen.next[peakRow+50]==screen.ink(1)); // tank loss leaves the peak intact
    screen.tankLitres=Reading(31.8,true);
    assert(screen.render(s,true,1020));
    screen.boostPeakPsi=0; // Overview peak reset with otherwise identical telemetry
    assert(screen.render(s,true,1020));
    assert(!screen.render(s,true,1020));
    screen.railDifference=Reading(-125,true);
    assert(screen.render(s,true,1021)); // a new matched difference alone repaints the footer
    screen.railDifference=Reading();
    assert(screen.render(s,true,1021)); // same values, but timestamps no longer pair
    screen.staleChannels=BIT(RAIL_TARGET);
    assert(screen.render(s,true,1022));
    assert(screen.next[rail->y*WIDTH+rail->x+int((1600./3000)*(rail->width-3))]!=screen.ink(3));
    screen.bar=true;
    assert(screen.render(s,false,1023));
    assert(!strcmp(screen.valueText(text,sizeof text,screen.tankLitres,FUEL_REMAINING,false),"L"));
    assert(!strcmp(text,"31.8"));
    assert(!strcmp(screen.valueText(text,sizeof text,Reading(78.4,true),PEAK_FUEL_FLOW,false),"kg/h"));
    assert(!strcmp(text,"78.4"));
    assert(screen.next[peakRow+50]==screen.ink(1));
    capture("host-fuel-metric.png",screen.encode(),screen);
    screen.staleChannels=0;
    put(&s,RAIL_ACTUAL,4300); put(&s,RAIL_TARGET,4500);
    assert(screen.render(s,true,1024));
    assert(screen.next[rail->y*WIDTH+rail->x+int((4500./6000)*(rail->width-3))]==screen.ink(3));
    const Slot* intake=screen.slot(INTAKE_FUEL_BAR,INTAKE_TEMP);
    const Slot* outside=screen.slot(INTAKE_FUEL_BAR,AMBIENT_TEMP);
    assert(intake && outside);
    const unsigned previous=barcolors::current();
    barcolors::current()=barcolors::Fill;
    put(&s,INTAKE,20); put(&s,OUTSIDE,20);
    assert(screen.render(s,true,1025));
    // Fill stops at the live value and takes the zone's color.
    const int intakeRow=(intake->y+intake->size/2)*WIDTH+intake->x;
    const int outsideRow=(outside->y+outside->size/2)*WIDTH+outside->x;
    assert(screen.next[intakeRow+50]==screen.ink(2,Screen::ZONE_SHADE));
    assert(screen.next[outsideRow+10]==screen.ink(2));
    barcolors::current()=barcolors::ActiveZone;
    put(&s,INTAKE,limits::current().intakeHotC);
    put(&s,OUTSIDE,limits::OUTSIDE_ICE_C);
    assert(screen.render(s,true,1026));
    assert(screen.next[outsideRow+10]==screen.ink(1));
    const double caution=limits::current().intakeCautionC;
    const double hot=limits::current().intakeHotC;
    const int amber=screen.rowX(*intake,screen.intakeFuelPosition(*intake,(caution+hot)/2));
    assert(screen.next[intakeRow+amber]==screen.ink(3));
    put(&s,FUEL_FLOW,200.0);
    s.updated=BIT(FUEL_FLOW);
    watch.observe(s);
    assert(screen.render(s,true,1027));
    assert(screen.next[peakRow+145]==screen.ink(1));
    capture("host-fuel-max.png",screen.encode(),screen);
    screen.bar=false;
    assert(screen.render(s,true,1027));
    assert(!strcmp(screen.valueText(text,sizeof text,Reading(200,true),PEAK_FUEL_FLOW,true),"lb/h"));
    assert(!strcmp(text,"440.9"));
    assert(screen.next[peakRow+145]==screen.ink(1));
    capture("host-fuel-max-us.png",screen.encode(),screen);
    watch.reset();
    assert(screen.render(s,true,1028));
    assert(screen.next[peakRow+50]!=screen.ink(1)); // reset cannot reuse a carried sample
    barcolors::current()=previous;

}

static void check_gateway_search() {
    static topics::Screen view;
    snapshot s={};
    s.time=100;
    s.link_generation=1;
    const enet_target configured={{192,168,57,42},ENET_CONFIGURED};
    s.enet=configured;
    view.connectionStatus(s,false);
    assert(!view.connectedGateway(100)); // A configured address and page ACK alone prove nothing.
    s.valid=s.updated=BIT(RPM);
    view.connectionStatus(s,false);
    assert(view.connectedGateway(100));
    assert(!memcmp(view.connectedGateway(100),configured.ip,4));
    // An unsuccessful read must neither erase a good partial sample nor renew its TTL.
    s.time=500;
    s.updated=BIT(BOOST);
    view.connectionStatus(s,false);
    assert(view.connectedGateway(1900) && !view.connectedGateway(1901));
    s.time=2000;
    s.valid=s.updated;
    view.connectionStatus(s,true);
    assert(view.connectedGateway(2000)); // Auto fell back to ENET.
    s.recent_tires=SNAPSHOT_DME_MOST;
    view.connectionStatus(s,true);
    assert(!view.connectedGateway(2000));
    s.recent_tires=0;
    s.enet.source=ENET_DISCOVERED;
    s.enet.ip[3]=43;
    view.connectionStatus(s,true);
    assert(view.connectedGateway(2000) && view.connectedGateway(2000)[3]==43);
    ++s.link_generation;
    s.valid=s.updated=0;
    view.connectionStatus(s,true);
    assert(!view.connectedGateway(2000));
    s.valid=s.updated=BIT(RPM);
    view.connectionStatus(s,false);
    s.recent_tires=SNAPSHOT_ENET_FAILED;
    view.connectionStatus(s,false);
    assert(!view.connectedGateway(2000));
    s.recent_tires=0;
    s.enet.source=ENET_UNKNOWN;
    view.connectionStatus(s,false);
    assert(!view.connectedGateway(2000));
    s.enet.source=ENET_DEFAULT;
    view.connectionStatus(s,false);
    assert(view.connectedGateway(2000));
    view.forgetGateway(); // Collector stopped. A new process can reuse a generation.
    assert(!view.connectedGateway(2000));
    view.connectionStatus(s,false);
    view.clearConnectionStatus(); // Changed connection mode.
    assert(!view.connectedGateway(2000));
}

static void check_enet_status() {
    static topics::Screen view;
    snapshot data={};
    assert(view.render(data,false,1));
    unsigned long clean=view.lastHash;
    snapshot failure={};
    failure.recent_tires=SNAPSHOT_ENET_FAILED;
    failure.enet.source=ENET_DEFAULT;
    failure.enet.ip[0]=169; failure.enet.ip[1]=254;
    failure.enet.ip[2]=21; failure.enet.ip[3]=3;
    view.connectionStatus(failure,false);
    assert(strstr(view.enetMessage(),"adapter") && strstr(view.enetMessage(),"automatically"));
    assert(view.render(data,false,2) && view.lastHash!=clean);
    assert(view.textRun(view.enetMessage(),16).count==int(strlen(view.enetMessage())));
    assert(!strstr(view.enetMessage(),"169.254") && !strstr(view.enetMessage(),".txt"));
    view.connectionStatus(failure,false);
    assert(!view.render(data,false,3));
    view.connectionStatus(failure,true);
    assert(view.render(data,false,4) && strstr(view.enetMessage(),"Vehicle data"));
    failure.recent_tires|=SNAPSHOT_ENET_AMBIGUOUS;
    view.connectionStatus(failure,true);
    assert(view.render(data,false,5) && strstr(view.enetMessage(),"Multiple") && !strstr(view.enetMessage(),".txt"));
    // A manual reply can replace a failed worker or seed a hidden one.
    // Finding the gateway, restarting and receiving an ACK cannot clear a warning.
    assert(view.useGatewayResult(true) && view.useGatewayResult(false));
    view.connectionStatus(data,true); // page ACK
    assert(!view.render(data,false,6));
    // One five-second window, even across retries, reason changes and page switches.
    for(unsigned t=502;t<5002;t+=500) {
        view.connectionStatus(failure,true);
        assert(!view.render(data,false,t));
    }
    assert(!view.render(data,false,5001));
    assert(view.render(data,false,5002) && view.lastHash==clean);
    assert(view.useGatewayResult(true));
    failure.recent_tires=SNAPSHOT_ENET_FAILED;
    view.connectionStatus(failure,true);
    assert(!view.render(data,false,6000));
    view.select(OIL_PAGE,6001,topics::Immediate);
    assert(view.render(data,false,6001));
    view.select(0,6002,topics::Immediate);
    assert(view.render(data,false,6002) && view.lastHash==clean);
    data.valid=data.updated=BIT(RPM);
    view.connectionStatus(data,true);
    view.render(data,false,6003);
    assert(!view.useGatewayResult(true));
    // A new outage waits behind the first-run notice and ends early on recovery.
    view.notice.visible=true;
    view.connectionStatus(failure,false);
    assert(view.render(data,false,6004));
    view.notice.visible=false;
    assert(view.render(data,false,16004) && view.lastHash!=clean);
    view.connectionStatus(data,false);
    assert(view.render(data,false,16005) && view.lastHash==clean);
    assert(!view.useGatewayResult(true) && view.useGatewayResult(false));
    view.connectionStatus(failure,true);
    assert(view.render(data,false,16006) && view.lastHash!=clean);
    view.clearConnectionStatus();  // explicit mode change
    assert(view.render(data,false,16007) && view.lastHash==clean);
    assert(!view.enetMessage()[0]);
    failure.recent_tires=SNAPSHOT_ENET_FAILED | SNAPSHOT_ENET_NO_DATA;
    view.connectionStatus(failure,false);
    assert(strstr(view.enetMessage(),"readings") && !strstr(view.enetMessage(),"power"));
    assert(view.useGatewayResult(true));
}

static void check_font_switch() {
    static topics::DashboardScreen screen;
    snapshot data={};
    put(&data,::RPM,5977);
    put(&data,PRESSURE,70);
    put(&data,INTAKE,30);
    put(&data,IGN_ACTUAL,10);
    gm::View meter={};
    meter.lateral.set(.42);
    meter.longitudinal.set(-.31);
    for(int panel=0;panel<2;++panel) {
        for(int page=OIL_PAGE;page<=G_METER_PAGE;++page) {
            screen.select(page,2000);
            screen.setPanel(panel!=0);
            unsigned long hashes[3];
            for(int i=0;i<3;++i) {
                readout::setBold(i==1);
                // Same invalidation as the Options handler, with unchanged data.
                screen.force=true;
                screen.hasFrame=false;
                assert(screen.render(data,true,2000,&meter));
                hashes[i]=screen.lastHash;
                assert(!screen.render(data,true,2000,&meter));
                assert((screen.width==1280)==bool(panel));
            }
            assert(hashes[0]==hashes[2] && hashes[0]!=hashes[1]);
        }
    }
    for(int page=pagelist::MHD_PAGE;page<=pagelist::STATS_PAGE;++page) {
        screen.select(page,2000);
        screen.setPanel(true);
        assert(screen.width==topics::WIDTH);
        assert(screen.render(data,true,2000));
        const unsigned long hash=screen.lastHash;
        readout::setBold(true);
        screen.force=true;
        screen.render(data,true,2000);
        assert(screen.lastHash==hash);
        readout::setBold(false);
    }
}

static void check_trackday_vitals() {
    using namespace topics::td;
    static topics::DashboardScreen tdScreen;
    trackday::currentConfig() = trackday::defaultConfig();
    assert(trackday::currentConfig().gaugeStyle == trackday::SolidBar);
    tdScreen.select(TRACKDAY_PAGE, 1000);
    assert(tdScreen.page == TRACKDAY_PAGE);
    assert(tdScreen.activePalette() == topics::trackdayPalette);

    // 1. Missing readings: NO DATA badges (neutral band 0, zero amber pixels in cards),
    //    flat rx=0 rectangular missing bar box (exact corner pixel is TD_BORDER),
    //    and opaque NO DATA center pill on G-meter (zero TD_CROSSHAIR strike-through pixels!).
    //    Grid layout: top row = Oil Pressure (col1) | Oil Temp (col2),
    //                 bottom row = Coolant Temp (col1) | Trans Temp (col2).
    snapshot s = {};
    assert(tdScreen.render(s, true, 1000));
    assert(count_band(tdScreen, VitalCol1X + 200, VitalRow1Y + 4, 140, 30, 0) > 20);
    assert(count_band(tdScreen, VitalCol1X + 200, VitalRow1Y + 4, 140, 30, 3) == 0);
    {
        const int bx = VitalCol2X + VitalBarDX, by = VitalRow1Y + VitalBarDY;
        assert(tdScreen.next[by * topics::WIDTH + bx] == topics::TD_BORDER);
        assert(tdScreen.next[by * topics::WIDTH + bx + VitalBarW - 1] == topics::TD_BORDER);
        assert(tdScreen.next[(by + VitalBarH - 1) * topics::WIDTH + bx] == topics::TD_BORDER);
        assert(tdScreen.next[(by + VitalBarH - 1) * topics::WIDTH + bx + VitalBarW - 1] == topics::TD_BORDER);
        for (int py = GCenterY - 9; py <= GCenterY + 9; ++py)
            for (int px = GCenterX - 42; px <= GCenterX + 42; ++px)
                assert(tdScreen.next[py * topics::WIDTH + px] != topics::TD_CROSSHAIR);
    }

    // 2. Fixed-right-anchor tabular numerals: 99 F vs 100 F leaves the ^F unit pixel-identical,
    //    and SolidBar enforces flat rx=0 corners + >= 2 px minimum visible fill sliver when frac > 0!
    put(&s, OIL, (100.4 - 32.0) / 1.8); // frac = 0.002 -> rounds < 2 px -> clamped to 2 px sliver!
    put(&s, COOLANT, 95.0);
    put(&s, TRANS, 92.0);
    put(&s, RPM, 3000.0);
    put(&s, PRESSURE, 68.0);
    assert(tdScreen.render(s, true, 1500));
    {
        const int bx = VitalCol2X + VitalBarDX, by = VitalRow1Y + VitalBarDY;
        assert(tdScreen.next[by * topics::WIDTH + bx] == tdScreen.ink(1, 16));
        assert(tdScreen.next[(by + VitalBarH - 1) * topics::WIDTH + bx] == tdScreen.ink(1, 16));
        assert(tdScreen.next[(by + VitalBarH / 2) * topics::WIDTH + bx + 1] == tdScreen.ink(1, 16));
        assert(tdScreen.next[(by + VitalBarH / 2) * topics::WIDTH + bx + 2] != tdScreen.ink(1, 16));
    }

    put(&s, OIL, (99.0 - 32.0) / 1.8);
    assert(tdScreen.render(s, true, 2500));
    unsigned char unit99[48 * 48];
    const int ux = VitalCol2X + 128 + 8, uy = VitalRow1Y + VitalHeroDY;
    for (int r = 0; r < 48; ++r)
        memcpy(unit99 + r * 48, tdScreen.next + (uy + r) * topics::WIDTH + ux, 48);

    put(&s, OIL, (100.0 - 32.0) / 1.8);
    assert(tdScreen.render(s, true, 3500));
    for (int r = 0; r < 48; ++r)
        assert(!memcmp(unit99 + r * 48, tdScreen.next + (uy + r) * topics::WIDTH + ux, 48));

    // 3. Uniform SegmentedBar coloring & 40 x 2.5 PSI steps against static <35 / <45 PSI:
    //    Healthy 68 PSI Oil Pressure (BandOperating) must light 27 uniform green slices
    //    (ink(2, 16)) with ZERO red (ink(4, 16)) or amber (ink(3, 16)) lit slices!
    {
        trackday::Config segCfg = trackday::defaultConfig();
        segCfg.gaugeStyle = trackday::SegmentedBar;
        trackday::currentConfig() = segCfg;
        put(&s, OIL, 108.0);
        put(&s, PRESSURE, 68.0);
        assert(tdScreen.render(s, true, 3600));
        const int opX = VitalCol1X + VitalBarDX, opY = VitalRow1Y + VitalBarDY + VitalBarH / 2;
        const int otX = VitalCol2X + VitalBarDX, otY = VitalRow1Y + VitalBarDY + VitalBarH / 2;
        unsigned opGreenSegs = 0, otGreenSegs = 0;
        for (unsigned seg = 0; seg < 40; ++seg) {
            const unsigned char opCol = tdScreen.next[opY * topics::WIDTH + opX + int(seg) * 8 + 5];
            const unsigned char otCol = tdScreen.next[otY * topics::WIDTH + otX + int(seg) * 8 + 5];
            if (seg < 27) {
                if (opCol != tdScreen.ink(4, 16) && opCol != tdScreen.ink(3, 16)) {
                    assert(opCol == tdScreen.ink(2, 16));
                    ++opGreenSegs;
                }
            } else {
                assert(opCol == topics::TD_ZONE_OPERATING);
            }
            if (otCol == tdScreen.ink(2, 16)) ++otGreenSegs;
            assert(otCol != tdScreen.ink(1, 16) || seg == 15);
        }
        assert(opGreenSegs >= 25 && otGreenSegs >= 24);
        trackday::currentConfig() = trackday::defaultConfig();
    }

    // 4. Principle 20 (500 ms persistence + hysteresis + static <35 / <45 PSI + simultaneous Critical cards):
    //    - At t=4000 (< 500 ms excursion): alerts are NOT yet latched; card borders stay neutral!
    //    - At t=4500 (+500 ms sustained): Oil Pressure Critical (32 PSI, top-left), Oil Warn (128 C, top-right),
    //      Coolant Critical (122 C, bottom-left), and Trans Warn (112 C, bottom-right) ALL latch,
    //      keeping BOTH Oil Pressure Critical and Coolant Critical borders simultaneously red!
    put(&s, OIL, 128.0);     // Oil Warn (>= 125 C = 257 F)
    put(&s, COOLANT, 122.0); // Coolant Critical (>= 120 C = 248 F)
    put(&s, TRANS, 112.0);   // Trans Warn (>= 110 C = 230 F)
    put(&s, RPM, 6680.0);
    put(&s, PRESSURE, 32.0); // Static Oil Pressure Critical (< 35 PSI at RPM >= 2,000)
    assert(tdScreen.render(s, true, 4000));
    assert(tdScreen.next[VitalRow1Y * topics::WIDTH + VitalCol1X + VitalW / 2] != tdScreen.ink(4, 16));
    assert(tdScreen.next[VitalRow1Y * topics::WIDTH + VitalCol2X + VitalW / 2] != tdScreen.ink(3, 16));
    assert(tdScreen.next[VitalRow2Y * topics::WIDTH + VitalCol1X + VitalW / 2] != tdScreen.ink(4, 16));

    // At +500 ms (t=4500), render() wakes on trackdayNextAlertMs and confirms all 4 alerts!
    assert(tdScreen.render(s, true, 4500));
    capture("host-trackday-vitals.png", tdScreen.encode(), tdScreen);
    assert(count_band(tdScreen, VitalCol1X + 14, VitalRow1Y + VitalHeroDY, 114, 44, 5) > 80);
    assert(count_band(tdScreen, VitalCol2X + 14, VitalRow1Y + VitalHeroDY, 114, 44, 5) > 100);
    assert(count_band(tdScreen, VitalCol1X + 14, VitalRow2Y + VitalHeroDY, 114, 44, 5) > 100);
    for (int py = 0; py < 4; ++py) {
        assert(tdScreen.next[(VitalRow1Y + py) * topics::WIDTH + VitalCol1X + VitalW / 2] == tdScreen.ink(4, 16));
        assert(tdScreen.next[(VitalRow1Y + py) * topics::WIDTH + VitalCol2X + VitalW / 2] == tdScreen.ink(3, 16));
        assert(tdScreen.next[(VitalRow2Y + py) * topics::WIDTH + VitalCol1X + VitalW / 2] == tdScreen.ink(4, 16));
        assert(tdScreen.next[(VitalRow2Y + py) * topics::WIDTH + VitalCol2X + VitalW / 2] == tdScreen.ink(3, 16));
    }

    // 5. Stale Oil Temp (top-right): neutral STALE badge (band 0, never amber!).
    tdScreen.staleChannels = BIT(OIL);
    assert(tdScreen.render(s, true, 4600));
    assert(count_band(tdScreen, VitalCol2X + 200, VitalRow1Y + 4, 140, 30, 3) == 0);
    assert(count_band(tdScreen, VitalCol2X + 200, VitalRow1Y + 4, 140, 30, 0) > 20);
    tdScreen.staleChannels = 0;

    // 6. <2,000 RPM IDLE gate across ALL 6 gauge styles (SolidBar, SegmentedBar, ArcFill,
    //    ArcChevron, ArcNeedle, WhiskerBar):
    //    - At 700 RPM & 25 PSI (<35 PSI): neutral card border (zero red/amber border!),
    //      muted gray (#b4c5cc = band 0) IDLE badge, muted gray active gauge element
    //      (zero green ink(2) or orange TD_NEEDLE active fill!), and CRISP WHITE hero digits (band 5)!
    {
        snapshot idleSnap = {};
        put(&idleSnap, OIL, 100.0);     // 212 F Operating
        put(&idleSnap, COOLANT, 94.0);  // 201 F Operating
        put(&idleSnap, TRANS, 91.0);    // 196 F Operating
        put(&idleSnap, RPM, 700.0);     // < 2,000 RPM -> IDLE gated!
        put(&idleSnap, PRESSURE, 25.0); // 25 PSI fresh live idle reading
        static trackday::GTrace idleTrace;
        idleTrace.resetAll();
        idleTrace.observe(4700, true, 0.0, true, 0.0);
        tdScreen.trackdayTrace = &idleTrace;

        for (unsigned gs = 0; gs < trackday::GAUGE_STYLES; ++gs) {
            trackday::Config ic = trackday::defaultConfig();
            ic.gaugeStyle = trackday::GaugeStyle(gs);
            trackday::currentConfig() = ic;
            assert(tdScreen.render(idleSnap, true, 4700 + gs * 20));
            // Card top border stays neutral (neither amber ink(3) nor red ink(4)).
            assert(tdScreen.next[VitalRow1Y * topics::WIDTH + VitalCol1X + VitalW / 2] != tdScreen.ink(3, 16));
            assert(tdScreen.next[VitalRow1Y * topics::WIDTH + VitalCol1X + VitalW / 2] != tdScreen.ink(4, 16));
            // Corner IDLE badge uses neutral muted band 0 (never amber/red).
            assert(count_band(tdScreen, VitalCol1X + 240, VitalRow1Y + 4, 100, 30, 0) > 15);
            assert(count_band(tdScreen, VitalCol1X + 240, VitalRow1Y + 4, 100, 30, 3) == 0);
            assert(count_band(tdScreen, VitalCol1X + 240, VitalRow1Y + 4, 100, 30, 4) == 0);
            // Hero digits ("25") remain crisp white (band 5) in both bar and arc layouts!
            assert(count_band(tdScreen, VitalCol1X + 14, VitalRow1Y + 30, 220, 90, 5) > 60);
            // Active gauge element is muted gray (ink(0, 16)):
            if (gs == unsigned(trackday::SolidBar) || gs == unsigned(trackday::SegmentedBar)) {
                const int opX = VitalCol1X + VitalBarDX + 4, opY = VitalRow1Y + VitalBarDY + VitalBarH / 2;
                assert(tdScreen.next[opY * topics::WIDTH + opX] == tdScreen.ink(0, 16));
            } else if (gs == unsigned(trackday::ArcNeedle)) {
                // Zero orange TD_NEEDLE pixels anywhere on the IDLE Oil Pressure card!
                for (int py = VitalRow1Y; py < VitalRow1Y + VitalH; ++py)
                    for (int px = VitalCol1X; px < VitalCol1X + VitalW; ++px)
                        assert(tdScreen.next[py * topics::WIDTH + px] != topics::TD_NEEDLE);
            } else if (gs == unsigned(trackday::WhiskerBar)) {
                // Downward chevron at 25% of 319 px (~80 px) is muted gray ink(0, 16), not white TD_WHITE!
                const int chevX = VitalCol1X + VitalBarDX + roundNearest(0.25 * (VitalBarW - 1));
                const int chevY = VitalRow1Y + VitalBarDY + VitalBarH / 2 - 4;
                assert(tdScreen.next[chevY * topics::WIDTH + chevX] == tdScreen.ink(0, 16));
                capture("host-trackday-idle.png", tdScreen.encode(), tdScreen);
            }
        }
        tdScreen.trackdayTrace = 0;
    }

    // 7. Missing RPM while PSI is valid (40 PSI < 45 Warn): must NOT enter IDLE;
    //    evaluates against static <35 / <45 PSI and confirms BandWarn after 500 ms!
    {
        trackday::currentConfig() = trackday::defaultConfig();
        snapshot noRpmSnap = s;
        noRpmSnap.valid &= ~BIT(RPM);
        put(&noRpmSnap, OIL, 100.0);
        put(&noRpmSnap, COOLANT, 95.0);
        put(&noRpmSnap, TRANS, 92.0);
        put(&noRpmSnap, PRESSURE, 55.0); // >= 48 PSI clears to Operating
        assert(tdScreen.render(noRpmSnap, true, 5100));
        assert(tdScreen.next[VitalRow1Y * topics::WIDTH + VitalCol1X + VitalW / 2] != tdScreen.ink(3, 16));
        put(&noRpmSnap, PRESSURE, 40.0); // 35 <= 40 < 45 -> static Warn (no RPM)
        assert(tdScreen.render(noRpmSnap, true, 5200));
        assert(tdScreen.next[VitalRow1Y * topics::WIDTH + VitalCol1X + VitalW / 2] != tdScreen.ink(3, 16));
        assert(tdScreen.render(noRpmSnap, true, 5700)); // +500 ms => confirms BandWarn!
        for (int py = 0; py < 4; ++py)
            assert(tdScreen.next[(VitalRow1Y + py) * topics::WIDTH + VitalCol1X + VitalW / 2] == tdScreen.ink(3, 16));
    }

    // 8. Exercise all 6 gauge styles in both Imperial (F / PSI) and clean Metric (40-160 C / 0-7 bar).
    for (unsigned gs = 0; gs < trackday::GAUGE_STYLES; ++gs) {
        for (unsigned met = 0; met < 2; ++met) {
            trackday::Config c = trackday::defaultConfig();
            c.gaugeStyle = trackday::GaugeStyle(gs);
            trackday::currentConfig() = c;
            tdScreen.bar = (met == 1);
            assert(tdScreen.render(s, met == 0, 6000 + gs * 100 + met * 10));
        }
    }

    // 9. Exercise G-meter panel: live Area slice + SolidBar (default), G-value <=1 Hz DigitHold,
    //    CardinalPeaks BRK row clearance below G-FORCE title, ArcNeedle zero hero-digit occlusion,
    //    sign-equalized LAT/LONG tabular width (+0.85g vs -0.85g), and neutral STALE badge.
    assert(tabularMeasure("+0.85g", 21) == tabularMeasure("-0.85g", 21));
    static trackday::GTrace trace;
    trace.resetAll();
    tdScreen.trackdayTrace = &trace;
    tdScreen.resetTrackdayState();
    for (unsigned k = 0; k <= 40; ++k) {
        const double angle = k * 0.06;
        trace.observe(7000 + k * 50, true, 0.95 * sin(angle), true, -1.08 * cos(angle));
    }
    put(&s, OIL, 108.0);
    put(&s, COOLANT, 96.0);
    put(&s, TRANS, 94.0);
    put(&s, RPM, 5800.0);
    put(&s, PRESSURE, 68.0);
    tdScreen.bar = false;
    trackday::currentConfig() = trackday::defaultConfig();
    assert(tdScreen.render(s, true, 9000));
    capture("host-trackday-operating.png", tdScreen.encode(), tdScreen);

    // G-value <=1 Hz DigitHold: a new 50 ms CDS sample moves the trail immediately,
    // while bottom LAT / LONG / TOTAL digits stay pixel-identical until +1000 ms!
    {
        unsigned char bottom9000[40 * GCardW];
        for (int r = 0; r < 40; ++r)
            memcpy(bottom9000 + r * GCardW, tdScreen.next + (GReadoutValY + r - 2) * topics::WIDTH + GCardX, GCardW);
        trace.observe(9050, true, -0.41, true, -0.73);
        assert(tdScreen.render(s, true, 9050));
        for (int r = 0; r < 40; ++r)
            assert(!memcmp(bottom9000 + r * GCardW, tdScreen.next + (GReadoutValY + r - 2) * topics::WIDTH + GCardX, GCardW));
        trace.observe(10000, true, -0.41, true, -0.73);
        assert(tdScreen.render(s, true, 10000));
        bool bottomChanged = false;
        for (int r = 0; r < 40 && !bottomChanged; ++r)
            if (memcmp(bottom9000 + r * GCardW, tdScreen.next + (GReadoutValY + r - 2) * topics::WIDTH + GCardX, GCardW) != 0)
                bottomChanged = true;
        assert(bottomChanged);
    }

    // Re-seed smooth cornering trail for variant screenshots.
    trace.resetAll();
    tdScreen.resetTrackdayState();
    for (unsigned k = 0; k <= 40; ++k) {
        const double angle = k * 0.06;
        trace.observe(11000 + k * 50, true, 0.95 * sin(angle), true, -1.08 * cos(angle));
    }
    assert(tdScreen.render(s, true, 13000));
    capture("host-trackday-operating.png", tdScreen.encode(), tdScreen);

    unsigned greenUpper = 0;
    for (int py = GCenterY - GRadius; py < GCenterY - 10; ++py)
        for (int px = GCenterX - GRadius; px <= GCenterX + GRadius; ++px)
            if (tdScreen.next[py * topics::WIDTH + px] >= topics::TD_RAMP_GREEN &&
                tdScreen.next[py * topics::WIDTH + px] < topics::TD_RAMP_GREEN + 16)
                ++greenUpper;
    assert(greenUpper > 80);

    for (unsigned gl = 0; gl < trackday::G_LAYOUTS; ++gl) {
        for (unsigned tr = 0; tr < trackday::TRACER_STYLES; ++tr) {
            trackday::Config c = trackday::defaultConfig();
            c.gLayout = trackday::GLayout(gl);
            c.tracerStyle = trackday::TracerStyle(tr);
            if (gl == trackday::CardinalPeaks && tr == trackday::TracerRibbon)
                c.gaugeStyle = trackday::SegmentedBar;
            trackday::currentConfig() = c;
            const bool rendered = tdScreen.render(s, true, 13010 + gl * 20 + tr);
            if (gl != trackday::BarCross) assert(rendered);
            else if (tr > 0) assert(!rendered);
            if (gl == trackday::CardinalPeaks && tr == trackday::TracerRibbon) {
                for (int px = GCenterX - 30; px <= GCenterX + 30; ++px)
                    assert(tdScreen.next[39 * topics::WIDTH + px] == topics::TD_PANEL);
                capture("host-trackday-cardinal.png", tdScreen.encode(), tdScreen);
            }
        }
    }
    {
        trackday::Config arcCfg = trackday::defaultConfig();
        arcCfg.gLayout = trackday::BarCross;
        arcCfg.gaugeStyle = trackday::ArcNeedle;
        trackday::currentConfig() = arcCfg;
        assert(tdScreen.render(s, true, 13150));
        const int cols[2] = {VitalCol1X, VitalCol2X};
        const int rows[2] = {VitalRow1Y, VitalRow2Y};
        for (int r = 0; r < 2; ++r) {
            for (int c = 0; c < 2; ++c) {
                const int cx = cols[c] + VitalW / 2;
                const int cy = rows[r] + 146;
                for (int py = cy - 47; py <= cy + 4; ++py)
                    for (int px = cx - 42; px <= cx + 42; ++px)
                        assert(tdScreen.next[py * topics::WIDTH + px] != topics::TD_NEEDLE);
            }
        }
        capture("host-trackday-cross-needle.png", tdScreen.encode(), tdScreen);
    }

    // Overdue G trace (>500 ms) shows neutral STALE badge (zero amber pixels in G-card header).
    trackday::currentConfig() = trackday::defaultConfig();
    assert(tdScreen.render(s, true, 13700));
    assert(count_band(tdScreen, GCardX + 300, GCardY + 4, 125, 30, 0) > 20);
    assert(count_band(tdScreen, GCardX + 300, GCardY + 4, 125, 30, 3) == 0);
}

int main() {
    check_trackday_vitals();
    check_font_switch();
    check_enet_status();
    check_gateway_search();
    check_metric_pressure();
    check_stale_pressure();
    check_row_baseline();
    check_bars();
    check_bar_colors();
    check_value_display();
    check_intake_fuel();
    check_peaks_and_markers();
    check_stats_page();
    check_free_notice();
    check_notice_starts();
    check_covered_warning();
    checkMhdPage();
    checkBm3Page();
    checkMgPage();
    check_peak_markers();
    check_peaks_clear_of_stale();
    check_detail_units();
    check_crank_angle_units();
    check_ignition_table();
    check_common_timing_ramp();
    check_grouped_comparison_hold();
    snapshot s={};
    put(&s,PRESSURE,70); put(&s,::RPM,5977); put(&s,OIL,105);
    put(&s,COOLANT,(201.-32)/1.8); put(&s,RADIATOR,(186.-32)/1.8);
    put(&s,TURBO_PUMP_TARGET,0); put(&s,TURBO_PUMP_ACTUAL,0); put(&s,RADIATOR_FAN_REQUEST,24);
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
    assert(v.r[topics::FAN_REQUEST_PERCENT].ok && v.r[topics::FAN_REQUEST_PERCENT].value==24);
    assert(v.r[topics::TURBO_PUMP_TARGET_RPM].ok && v.r[topics::TURBO_PUMP_TARGET_RPM].value==0);
    assert(v.r[topics::TURBO_PUMP_SPEED_RPM].ok && v.r[topics::TURBO_PUMP_SPEED_RPM].value==0);
    assert(!v.r[topics::TURBO_PUMP_CURRENT_AMPS].ok);
    char amps[24];
    assert(!strcmp(screen.valueText(amps,sizeof amps,v.r[topics::TURBO_PUMP_CURRENT_AMPS],
                                    topics::TURBO_PUMP_CURRENT_AMPS,true),"A") && !strcmp(amps,"--"));
    for(int page=OIL_PAGE;page<=IGNITION_PAGE;++page) {
        uint64_t now=1000*page;
        if(page==IGNITION_PAGE)
            for(unsigned i=0;i<6;++i) record_cylinder(&sweep,&s,CYL1+i,now+100+i*10);
        screen.select(page,now);
        screen.draw(s,true,now); assert(screen.direction==1);
        char path[40]; snprintf(path,sizeof path,"host-slide-%d.png",page);
        capture(path,screen.draw(s,true,now+130));
        check_slide(s,now,true);
        snprintf(path,sizeof path,"host-page-%d.png",page);
        capture(path,screen.draw(s,true,now+350)); assert(screen.direction==0);
        {
            if(page==OIL_PAGE) {
                const topics::Slot* fan=screen.slot(topics::ROWBAR,topics::FAN_REQUEST_PERCENT);
                assert(fan);
                const int middle=(fan->y+fan->size/2)*topics::WIDTH+fan->x;
                assert(screen.next[middle+screen.rowX(*fan,.80)]==topics::TRACK_INDEX);
                assert(screen.next[middle+screen.rowX(*fan,.90)]==screen.ink(3,topics::Screen::ZONE_SHADE));
                put(&s,RADIATOR_FAN_REQUEST,95);
                assert(screen.draw(s,true,now+351)); // fan-only updates repaint the row
                assert(screen.next[middle+screen.rowX(*fan,.80)]==screen.ink(1));
                assert(screen.next[middle+screen.rowX(*fan,.90)]==screen.ink(3));
                assert(screen.next[middle+screen.rowX(*fan,.98)]==screen.ink(3,topics::Screen::ZONE_SHADE));
                put(&s,RADIATOR_FAN_REQUEST,100);
                assert(screen.draw(s,true,now+352));
                assert(screen.next[middle+screen.rowX(*fan,.98)]==screen.ink(3));
            }
            int channel=page==OIL_PAGE?PRESSURE:page==INTAKE_PAGE?MANIFOLD:CYL1;
            put(&s,channel,s.value[channel]+3);
            assert(screen.draw(s,true,now+351));
            assert(!screen.draw(s,true,now+352));
            if(page==IGNITION_PAGE) {
                assert(screen.draw(s,true,now+401)); // unchanged angles, comparison expired
                assert(!screen.draw(s,true,now+402));
            }
        }
    }
    snapshot missing={};
    topics::Values stale(missing,0);
    assert(!stale.median.ok && !stale.r[topics::FAN_REQUEST_PERCENT].ok);
    capture("host-missing.png",screen.draw(missing,true,5000));
    screen.select(0,5100);
    screen.draw(s,true,5100); assert(screen.direction==-1);
    check_slide(s,5100,false);
    capture("host-home-overlay.png",screen.draw(s,true,5500));
    check_meter();
    check_interrupted_slide(s);
    check_rotary_frames();
    puts("PASS: three detail layouts, G-meter markers and data loss, pressure model and cooling activity, direct dashboard navigation and both slide directions");
}
