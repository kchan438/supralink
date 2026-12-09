#ifndef SUPRALINK_G_METER_SCREEN_H
#define SUPRALINK_G_METER_SCREEN_H

namespace topics {
namespace meter {
// Page geometry, shared with g_meter_art.py (test_g_meter_art.py compares them).
// Circle: the 1.5 g ring. G FORCES: one row per axis from RowTop, each with its
// value at NowX, a bar at BarX and the drive peak at PeakX. OIL IN CORNERS: the
// pressure row at OilTop, the engine speed in the title row at RpmX on the
// baseline RpmBase, and three facts from FactX on FactTop.
enum { CenterX=232, CenterY=214, Radius=146,
       RowTop=84, RowPitch=50, NowX=646, NowW=140,
       BarX=794, BarW=220, BarH=14, PeakX=1050, PeakW=88,
       OilTop=288, RpmX=1010, RpmBase=282,
       FactX=488, FactPitch=224, FactTop=356, FactW=200 };
// g at the outer ring and at both ends of the bars.
static const double Scale=1.5;
inline int nearest(double n) { return int(n<0?n-.5:n+.5); }
// The smallest integer at or above a non-negative n.
inline int above(double n) { const int i=int(n); return i<n?i+1:i; }
struct Pixel { int x,y; };
inline void place(double lat,double lon,double& x,double& y) {
    const double g=gm::length(lat,lon);
    if(g>Scale) { lat*=Scale/g; lon*=Scale/g; }
    x=CenterX+lat*Radius/Scale; y=CenterY+lon*Radius/Scale;
}
inline Pixel project(double lat,double lon) {
    double x,y;
    place(lat,lon,x,y);
    const Pixel pixel={nearest(x),nearest(y)};
    return pixel;
}
inline void line(Screen& screen,Pixel start,Pixel end,int thickness,int color) {
    int dx=end.x-start.x,dy=end.y-start.y;
    int ax=dx<0?-dx:dx,ay=dy<0?-dy:dy;
    int steps=ax>ay?ax:ay;
    for(int i=0;i<=steps;++i) {
        int x=start.x+(steps?i*dx/steps:0), y=start.y+(steps?i*dy/steps:0);
        screen.rect(x-thickness/2,y-thickness/2,thickness,thickness,color);
    }
}
inline void dot(Screen& screen,Pixel p,int radius,int color) {
    for(int i=-radius;i<=radius;++i) {
        int half=radius;
        while(i*i+half*half>radius*radius) --half;
        screen.rect(p.x-half,p.y+i,2*half+1,1,color);
    }
}
// The reach area: a polygon through the reach of every sector. Inside it the
// disc bands of the backplate take the area colour, so the rings, axes and
// their labels stay on top; a brighter outline follows the edge.
inline void area(Screen& screen,const float* reach) {
    double x[gm::Sectors],y[gm::Sectors];
    bool any=false;
    for(unsigned k=0;k<gm::Sectors;++k) {
        double dx,dy;
        gm::direction(k,dx,dy);
        const double g=reach[k];
        any=any || g>0;
        place(g*dx,g*dy,x[k],y[k]);
    }
    if(!any) return;
    const unsigned char fill=(unsigned char)Screen::ink(1,4);
    for(int row=CenterY-Radius;row<=CenterY+Radius;++row) {
        // Even-odd fill between the edge crossings at the pixel centres.
        const double centre=row+.5;
        double cross[gm::Sectors];
        unsigned n=0;
        for(unsigned k=0;k<gm::Sectors;++k) {
            const unsigned j=(k+1)%gm::Sectors;
            if((y[k]<=centre)!=(y[j]<=centre))
                cross[n++]=x[k]+(centre-y[k])*(x[j]-x[k])/(y[j]-y[k]);
        }
        for(unsigned i=1;i<n;++i)
            for(unsigned j=i;j && cross[j-1]>cross[j];--j) { const double t=cross[j]; cross[j]=cross[j-1]; cross[j-1]=t; }
        unsigned char* pixels=screen.next+row*WIDTH;
        for(unsigned i=0;i+1<n;i+=2)
            for(int column=above(cross[i]-.5);column<above(cross[i+1]-.5);++column) {
                unsigned char& p=pixels[column];
                if(p==METER_BAND_OUTER || p==METER_BAND_MIDDLE || p==METER_BAND_INNER) p=fill;
            }
    }
    for(unsigned k=0;k<gm::Sectors;++k) {
        const unsigned j=(k+1)%gm::Sectors;
        const Pixel a={nearest(x[k]),nearest(y[k])}, b={nearest(x[j]),nearest(y[j])};
        line(screen,a,b,2,Screen::ink(1,12));
    }
}
enum Format { SignedG,G,Pressure,EngineRPM };
// The text of a value; returns its unit.
inline const char* text(const Screen& screen,char* out,unsigned capacity,const gm::Value& v,Format format) {
    if(format==EngineRPM) {
        const unsigned rpm=(unsigned)(v.value+.5);
        if(!v.valid) snprintf(out,capacity,"--");
        else if(rpm>=1000) snprintf(out,capacity,"%u,%03u",rpm/1000,rpm%1000);
        else snprintf(out,capacity,"%u",rpm);
        return "RPM";
    }
    const bool bar=format==Pressure && screen.bar;   // metric oil pressure in bar
    if(!v.valid) snprintf(out,capacity,"--");
    else number(out,capacity,bar?barFromPsi(v.value):v.value,format==Pressure && !bar?1:2,format==SignedG);
    return format!=Pressure?"g":bar?"bar":"PSI";
}
// A value and its unit, or STALE in amber, on the baseline of its digits as in
// the rows of Oil & Cooling.
inline void value(Screen& screen,int x,int y,int size,int width,const gm::Value& v,Format format,int band,bool stale=false) {
    char digits[32];
    const char* unit=text(screen,digits,sizeof digits,v,format);
    stale=stale && v.valid;
    const char* tag=stale?"STALE":unit;
    const int room=width-8-screen.measure(tag,18), base=y+Screen::baseRow(size);
    const int fitted=Screen::fit(digits,size,room);
    const int used=screen.label(x,base-Screen::baseRow(fitted),fitted,v.valid?band:0,digits,room);
    screen.label(x+used+8,base-Screen::baseRow(18),18,stale?3:0,tag,width-used-8);
}
inline Slot axisBar(int y) {
    const Slot s={G_METER_PAGE,ROWBAR,0,BarX,y,BarW,BarH,-Scale,Scale};
    return s;
}
// A bar from 1.5 g one way to 1.5 g the other with zero in the middle: the
// live g fills from zero in the colour of its side, white ticks mark the g
// held for 1 s, pointers the drive extremes.
inline void signedBar(Screen& screen,int y,const gm::Value& now,const gm::Value* held,const gm::Value* extreme,
                      int lowBand,int highBand,const char* low,const char* high) {
    const Slot s=axisBar(y);
    const int zero=screen.rowX(s,.5);
    screen.pill(s.x,s.y,s.width,s.size,TRACK_INDEX);
    if(now.valid) {
        const int end=screen.rowX(s,scale(now.value,-Scale,Scale));
        const bool below=end<zero;
        screen.pill(s.x+(below?end:zero),s.y,below?zero-end:end-zero,s.size,Screen::ink(below?lowBand:highBand),below,!below);
    }
    screen.rect(s.x+zero-1,s.y-3,2,s.size+6,Screen::ink(0,12));
    for(int side=0;side<2;++side) {
        const double sign=side?1:-1;
        if(held[side].valid) screen.tick(s,scale(sign*held[side].value,-Scale,Scale),Screen::ink(5));
        if(extreme[side].valid && peakmarkers::shown()) screen.pointer(s,scale(sign*extreme[side].value,-Scale,Scale));
    }
    screen.scaleEnd(s,low,0,-1);
    screen.scaleEnd(s,"0",.5,0);
    screen.scaleEnd(s,high,1,1);
}
// A bar from zero: the live value in its colour, an amber tick, a pointer.
inline void plainBar(Screen& screen,int y,double top,const gm::Value& now,int band,
                     const gm::Value& marker,const gm::Value& peak,const char* end) {
    const Slot s={G_METER_PAGE,ROWBAR,0,BarX,y,BarW,BarH,0,top};
    screen.pill(s.x,s.y,s.width,s.size,TRACK_INDEX);
    if(now.valid) screen.pill(s.x,s.y,screen.rowX(s,scale(now.value,0,top)),s.size,Screen::ink(band));
    if(marker.valid) screen.tick(s,scale(marker.value,0,top),Screen::ink(3));
    if(peak.valid && peakmarkers::shown()) screen.pointer(s,scale(peak.value,0,top));
    screen.scaleEnd(s,"0",0,-1);
    screen.scaleEnd(s,end,1,1);
}
// Drive peaks of both sides of an axis, one above the other, each with the
// initial of its side.
inline void sidePeaks(Screen& screen,int y,const gm::Value* extreme,int lowBand,int highBand,const char* low,const char* high) {
    for(int side=0;side<2;++side) {
        const int top=y-6+20*side;
        if(peakmarkers::shown())
            for(int j=0;j<5;++j) screen.rect(PeakX+j,top+7+j,9-2*j,1,Screen::ink(0));
        char digits[32];
        text(screen,digits,sizeof digits,extreme[side],G);
        const int used=screen.label(PeakX+16,top,17,extreme[side].valid?(side?highBand:lowBand):0,digits,PeakW-16);
        screen.label(PeakX+16+used+5,top,17,0,side?high:low,PeakW-21-used);
    }
}
inline void peak(Screen& screen,int y,const gm::Value& v) {
    if(peakmarkers::shown())
        for(int j=0;j<5;++j) screen.rect(PeakX+j,y+12+j,9-2*j,1,Screen::ink(0));
    char digits[32];
    text(screen,digits,sizeof digits,v,G);
    screen.label(PeakX+16,y+2,22,v.valid?5:0,digits,PeakW-16);
}
}
inline void Screen::paintMeter(const gm::View& v) {
    using namespace meter;
    area(*this,v.reach);
    const bool live=v.lateral.valid && v.longitudinal.valid;
    if(live) {
        const Pixel p=project(v.lateral.value,v.longitudinal.value);
        dot(*this,p,10,ink(0,1)); dot(*this,p,8,ink(5));
    }
    // G FORCES
    const gm::Value lateralHeld[2]={v.held[gm::Left],v.held[gm::Right]};
    const gm::Value lateralExtreme[2]={v.extreme[gm::Left],v.extreme[gm::Right]};
    const gm::Value longHeld[2]={v.held[gm::Brake],v.held[gm::Accel]};
    const gm::Value longExtreme[2]={v.extreme[gm::Brake],v.extreme[gm::Accel]};
    int y=RowTop;
    meter::value(*this,NowX,y,26,NowW,v.lateral,SignedG,1);
    signedBar(*this,y+8,v.lateral,lateralHeld,lateralExtreme,1,1,"Left 1.5","1.5 Right");
    sidePeaks(*this,y,lateralExtreme,1,1,"L","R");
    y+=RowPitch;
    const int longBand=v.longitudinal.value<0?4:v.longitudinal.value>0?2:5;
    meter::value(*this,NowX,y,26,NowW,v.longitudinal,SignedG,longBand);
    signedBar(*this,y+8,v.longitudinal,longHeld,longExtreme,4,2,"Brake 1.5","1.5 Accel");
    sidePeaks(*this,y,longExtreme,4,2,"B","A");
    y+=RowPitch;
    gm::Value combined;
    combined.valid=live;
    combined.value=live?gm::length(v.lateral.value,v.longitudinal.value):0;
    meter::value(*this,NowX,y,26,NowW,combined,G,5);
    plainBar(*this,y+8,Scale,combined,0,gm::Value(),v.combined,"1.5 g");
    peak(*this,y,v.combined);
    // OIL IN CORNERS
    const uint64_t stale=shownStale();
    meter::value(*this,RpmX,RpmBase-baseRow(22),22,WIDTH-24-RpmX-12,v.rpm,EngineRPM,5,(stale&BIT(::RPM))!=0);
    meter::value(*this,NowX,OilTop,26,NowW,v.pressure,Pressure,5,(stale&BIT(PRESSURE))!=0);
    const double top=bar?BAR_SCALE_TOP_PSI:90;
    plainBar(*this,OilTop+8,top,v.pressure,1,v.lastPressure,gm::Value(),bar?"6 bar":"90 PSI");
    meter::value(*this,FactX,FactTop,26,FactW,v.lastPressure,Pressure,3);
    meter::value(*this,FactX+FactPitch,FactTop,26,FactW,v.lastRpm,EngineRPM,5);
    label(FactX+2*FactPitch,FactTop,26,v.lastSide?5:0,v.lastSide<0?"Left":v.lastSide>0?"Right":"--",FactW);
}
}
#endif
