#ifndef SUPRALINK_G_METER_SCREEN_H
#define SUPRALINK_G_METER_SCREEN_H

namespace topics {
namespace meter {
// Native raster coordinates of the approved 1.5 g rings. The fullscreen
// layer scales these to the 1280 by 480 panel with the rest of the page.
enum { CenterX=198, CenterY=200, RadiusX=125, RadiusY=127 };
inline int nearest(double n) { return int(n<0?n-.5:n+.5); }
struct Pixel { int x,y; };
inline Pixel project(double lat,double lon) {
    const double maximum=1.5;
    if(lat*lat+lon*lon>maximum*maximum) {
        // Normalize before taking the square root. Its argument is in [1,2],
        // so four Newton steps reach subpixel accuracy without a libm import.
        double ax=lat<0?-lat:lat, ay=lon<0?-lon:lon;
        double largest=ax>ay?ax:ay;
        lat/=largest; lon/=largest;
        double square=lat*lat+lon*lon, length=1;
        for(unsigned i=0;i<4;++i) length=(length+square/length)*.5;
        lat*=maximum/length; lon*=maximum/length;
    }
    Pixel pixel={CenterX+nearest(lat*RadiusX/maximum),CenterY+nearest(lon*RadiusY/maximum)};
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
inline void plot(Screen& screen,const gm::View& v) {
    for(unsigned i=1;i<v.trailCount && i<gm::TrailCapacity;++i) {
        const gm::Point& a=v.trail[i-1]; const gm::Point& b=v.trail[i];
        if(a.valid && b.valid)
            line(screen,project(a.lat,a.lon),project(b.lat,b.lon),2,Screen::ink(1,6+6*i/v.trailCount));
    }
    for(unsigned i=0;i<4;++i) {
        if(v.held[i].valid) {
            double g=v.held[i].value;
            Pixel tick=project(i==gm::Left?-g:i==gm::Right?g:0, i==gm::Brake?-g:i==gm::Accel?g:0);
            if(i==gm::Left || i==gm::Right) screen.rect(tick.x-1,tick.y-6,3,13,Screen::ink(5));
            else screen.rect(tick.x-6,tick.y-1,13,3,Screen::ink(5));
        }
        if(v.peak[i].valid) {
            Pixel p=project(v.peak[i].lat,v.peak[i].lon);
            Pixel corners[]={{p.x,p.y-7},{p.x+7,p.y},{p.x,p.y+7},{p.x-7,p.y}};
            for(int j=0;j<4;++j) line(screen,corners[j],corners[(j+1)%4],3,Screen::ink(3));
        }
    }
    if(v.lateral.valid && v.longitudinal.valid) {
        Pixel p=project(v.lateral.value,v.longitudinal.value);
        dot(screen,p,9,Screen::ink(5)); dot(screen,p,7,Screen::ink(1));
    }
}
enum Format { SignedG,HeldG,Pressure,EngineRPM };
inline void value(Screen& screen,int x,int baseline,int size,int width,const gm::Value& v,Format format,int band,bool stale=false) {
    char text[32];
    const bool bar=format==Pressure && screen.bar;   // metric oil pressure in bar
    const char* unit="g";
    if(format==Pressure) unit=bar?"bar":"PSI";
    if(format==EngineRPM) unit="RPM";
    if(!v.valid) snprintf(text,sizeof text,"--");
    else if(format==EngineRPM) {
        unsigned rpm=(unsigned)(v.value+.5);
        if(rpm>=1000) snprintf(text,sizeof text,"%u,%03u",rpm/1000,rpm%1000);
        else snprintf(text,sizeof text,"%u",rpm);
    } else number(text,sizeof text,bar?barFromPsi(v.value):v.value,format==Pressure && !bar?1:2,format==SignedG);
    const int unitSize=format==HeldG?18:21;
    const int reserved=unitSize*(format==Pressure || format==EngineRPM?2:1)+8;
    if(stale && v.valid) width-=screen.staleTag(x+width,baseline-18);
    int used=screen.label(x,baseline-size*59/64,size,v.valid?band:0,text,width-reserved);
    screen.label(x+used+5,baseline-unitSize*59/64,unitSize,0,unit,width-used-5);
}
}
inline void Screen::paintMeter(const gm::View& v) {
    meter::plot(*this,v);
    meter::value(*this,413,91,47,237,v.lateral,meter::SignedG,1);
    meter::value(*this,413,180,47,237,v.longitudinal,meter::SignedG,
                 v.longitudinal.value<0?4:v.longitudinal.value>0?2:5);
    for(unsigned i=0;i<4;++i)
        meter::value(*this,i%2?540:414,i<2?297:367,31,116,v.held[i],meter::HeldG,5);
    meter::value(*this,714,124,66,227,v.pressure,meter::Pressure,5,(staleChannels&BIT(PRESSURE))!=0);
    meter::value(*this,955,124,47,178,v.rpm,meter::EngineRPM,5,(staleChannels&BIT(::RPM))!=0);
    meter::value(*this,714,328,66,227,v.lastPressure,meter::Pressure,3);
    meter::value(*this,955,328,47,178,v.lastRpm,meter::EngineRPM,3);
    const double top=bar?BAR_SCALE_TOP_PSI:90;
    if(v.pressure.valid) rect(718,151,meter::nearest(412*scale(v.pressure.value,0,top)),7,ink(1));
    if(v.lastPressure.valid)
        rect(717+meter::nearest(412*scale(v.lastPressure.value,0,top)),144,3,21,ink(3));
    if(v.lastSide) label(873,348,18,0,v.lastSide<0?"Left":"Right",110);
}
}
#endif
