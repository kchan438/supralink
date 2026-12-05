#ifndef SUPRALINK_TOPIC_SCREEN_H
#define SUPRALINK_TOPIC_SCREEN_H
#include "g_meter.h"
extern "C" int uncompress(unsigned char*,unsigned long*,const unsigned char*,unsigned long);
extern "C" int snprintf(char*,__SIZE_TYPE__,const char*,...);
namespace topics {
enum { WIDTH=1172, HEIGHT=400, PIXELS=WIDTH*HEIGHT };
enum PageMotion { Slide, Immediate };
enum Operation { VALUE, BAR, THERMAL, STATUS, SCALE, SIGNEDBAR, DELTA };
struct Slot { int page,kind,key,x,y,width,size; double low,high; };
struct Glyph { unsigned offset,width; };
struct Backplate { const unsigned char* data; unsigned size; };
#include "topic_atlas.inc"
}
#include "topic_values.h"
namespace topics {
struct Screen {
    unsigned char back[PIXELS], next[PIXELS], prior[PIXELS], raw[PIXELS+HEIGHT], png[PIXELS+4096];
    int page, direction, backgroundPage;
    uint64_t began;
    snapshot painted;
    unsigned long lastHash, meterHash;
    bool hasFrame, force;
    Screen():page(0),direction(0),backgroundPage(0),began(0),painted(),lastHash(0),meterHash(0),hasFrame(false),force(true) {
        memset(next,0,PIXELS); memset(back,0,PIXELS);
    }
    void select(int target,uint64_t now,PageMotion motion=Slide) {
        if(target<0 || target>=int(sizeof art/sizeof art[0]) || target==page) return;
        direction=0;
        if(motion==Slide) {
            // Continue an interrupted slide from the last visible frame.
            if(hasFrame) {
                for(unsigned y=0;y<HEIGHT;++y)
                    memcpy(prior+y*WIDTH,raw+y*(WIDTH+1)+1,WIDTH);
            } else memcpy(prior,next,PIXELS);
            direction=target>page?1:-1;
        }
        page=target; began=now; force=true;
    }
    static unsigned ink(int band,int shade=16) { return 145+16*band+shade-1; }
    void rect(int x,int y,int w,int h,int color) {
        if(w<=0 || h<=0 || x<0 || y<0 || x+w>WIDTH || y+h>HEIGHT) return;
        for(int i=0;i<h;++i) memset(next+(y+i)*WIDTH+x,color,w);
    }
    static int glyph(char c) {
        for(int i=0;chars[i];++i) if(chars[i]==c) return i;
        return 0;
    }
    int label(int x,int y,int size,int band,const char* s,int available) {
        int advance=0;
        for(const char* p=s;*p;++p) advance+=font[glyph(*p)].width;
        if(advance*size>available*64) size=available*64/advance;
        if(size<1) return 0;
        int start=x;
        for(;*s;++s) {
            const Glyph& g=font[glyph(*s)];
            int w=(g.width*size+32)/64, h=80*size/64;
            if(x+w>WIDTH || y+h>HEIGHT) break;
            for(int j=0;j<h;++j) for(int i=0;i<w;++i) {
                unsigned sx=i*64/size;
                if(sx>=g.width) continue;
                unsigned alpha=fontMask[g.offset+(j*64/size)*g.width+sx];
                if(alpha>=12) next[(y+j)*WIDTH+x+i]=ink(band,(alpha+15)/16);
            }
            x+=w;
        }
        return x-start;
    }
    static int color(const Values& v,int k) {
        Reading a=v.r[k]; if(!a.ok) return 0;
        double n=a.value;
        if(k>=IGN_FIRE_ANGLE_CYL_1 && k<=IGN_FIRE_ANGLE_CYL_6) {
            Reading delta=v.deviation[k-IGN_FIRE_ANGLE_CYL_1];
            if(!delta.ok) return 1;
            double d=delta.value; if(d<0) d=-d;
            return d>=6?4:d>=3?3:1;
        }
        if(k==OIL_PRESSURE_MARGIN) return n<0?4:2;
        if((k==OIL_PRESSURE && n<21.8) || (k==OIL_TEMP && n>125) || (k==COOLANT_TEMP_F && n>115) ||
           (k==INTAKE_TEMP && toF(n)>150) || (k==RADIATOR_OUTLET_TEMP && toF(n)>220)) return 4;
        if(temperature(k) && k!=AMBIENT_TEMP) return 2;
        return 5;
    }
    void paint(const Slot& s,const Values& v,bool fahrenheit) {
        int k=s.key, c=color(v,k);
        const Reading a=v.r[k];
        double n=a.value;
        char text[40];
        if(s.kind==BAR || s.kind==SIGNEDBAR || s.kind==THERMAL) {
            if(!a.ok) return;
            double low=s.low,high=s.high;
            if(temperature(k)) n=toF(n);
            if(s.kind==THERMAL) {
                double f=n<low?.22*scale(n,86,low):n<=high?.22+.56*scale(n,low,high):.78+.22*scale(n,high,k==OIL_TEMP?302:280);
                rect(s.x+int(f*(s.width-2)),s.y-5,2,s.size+10,ink(5)); return;
            }
            double origin=s.kind==SIGNEDBAR?scale(0,low,high):0;
            int x1=int(origin*s.width),x2=int(scale(n,low,high)*s.width);
            int band=k==INTAKE_TEMP?2:(k>=IGN_FIRE_ANGLE_CYL_1 && k<=IGN_FIRE_ANGLE_CYL_6?c:1);
            rect(s.x+(x1<x2?x1:x2),s.y,x2>x1?x2-x1:x1-x2,s.size,ink(band));
            Reading marker;
            if(k==OIL_PRESSURE) marker=v.r[OIL_PRESSURE_MIN];
            if(k==WATER_PUMP_ACTUAL) marker=v.r[WATER_PUMP_TARGET];
            if(k>=IGN_FIRE_ANGLE_CYL_1 && k<=IGN_FIRE_ANGLE_CYL_6 &&
               v.deviation[k-IGN_FIRE_ANGLE_CYL_1].ok) marker=v.median;
            if(marker.ok) rect(s.x+int(scale(marker.value,low,high)*(s.width-2)),s.y-4,2,s.size+8,ink(3));
            return;
        }
        if(s.kind==STATUS) {
            label(s.x,s.y,s.size,0,!a.ok?"Awaiting readings":n<0?"Below minimum":"Above minimum",s.width); return;
        }
        if(s.kind==SCALE) {
            snprintf(text,sizeof text,"%.0f^%s",fahrenheit?s.low:(s.low-32)/1.8,s.low==194?(fahrenheit?"F":"C"):"");
            label(s.x,s.y,s.size,0,text,s.width); return;
        }
        if(s.kind==DELTA) {
            Reading delta=v.deviation[k-IGN_FIRE_ANGLE_CYL_1];
            if(delta.ok) snprintf(text,sizeof text,"~ %+.1f^",delta.value);
            else snprintf(text,sizeof text,"--");
            label(s.x,s.y,s.size,c,text,s.width); return;
        }
        const char* unit="";
        int decimals=0; bool sign=false;
        if(temperature(k) || deltaTemp(k)) {
            unit=fahrenheit?"^F":"^C"; if(fahrenheit) n=n*1.8+(deltaTemp(k)?0:32);
            sign=k==HEAT_SOAK_DELTA;
        } else if(k==RPM || k==WATER_PUMP_ACTUAL || k==WATER_PUMP_TARGET) unit="RPM";
        else if(k==WATER_PUMP_CURRENT) { unit="A"; decimals=1; }
        else if(k==COOLING_WORKLOAD_INDEX) unit="%";
        else if(k>=IGN_FIRE_ANGLE_CYL_1) { unit="^KW"; decimals=1; }
        else { unit="PSI"; decimals=1; sign=k==OIL_PRESSURE_MARGIN; }
        if(!a.ok) snprintf(text,sizeof text,"--");
        else snprintf(text,sizeof text,sign?"%+.*f":"%.*f",decimals,n);
        int used=label(s.x,s.y,s.size,c,text,s.width*76/100);
        int small=s.size/3; if(small<18) small=18;
        label(s.x+used+8,s.y+s.size*43/100,small,0,unit,s.width-used-8);
    }
    void paintMeter(const gm::View&);
    bool render(const snapshot& data,bool fahrenheit,uint64_t now,const gm::View* meter=0) {
        uint64_t relevant=data.valid & page_channels(page);
        bool changed=page && relevant!=(painted.valid & page_channels(page));
        for(unsigned ch=0;page && !changed && ch<CHANNELS;++ch)
            if((relevant & BIT(ch)) && data.value[ch]!=painted.value[ch]) changed=true;
        uint64_t comparable=page==4 ? comparable_cylinders(&data,now) : 0;
        if(page==4) {
            if(comparable!=painted.ignition.comparable ||
               (comparable && data.ignition.median!=painted.ignition.median)) changed=true;
            for(unsigned i=0;!changed && i<6;++i)
                if((comparable & (1u<<i)) && data.ignition.deviation[i]!=painted.ignition.deviation[i])
                    changed=true;
        }
        if(page==G_METER_PAGE) {
            unsigned long hash=meter?crc32(0,(const unsigned char*)meter,sizeof *meter):0;
            changed=hash!=meterHash;
            meterHash=hash;
        }
        if(!force && !direction && !changed) return false;
        if(backgroundPage!=page) {
            // Read the latest selected page once even if several detents arrived
            // between presentations.
            unsigned long size=PIXELS;
            if(!page || uncompress(back,&size,art[page].data,art[page].size)!=0 || size!=PIXELS)
                memset(back,0,PIXELS);
            backgroundPage=page;
        }
        if(force || changed) {
            memcpy(next,back,PIXELS);
            if(page==G_METER_PAGE) {
                static const gm::View missing={};
                paintMeter(meter?*meter:missing);
            } else if(page) {
                Values values(data,comparable);
                for(unsigned i=0;i<sizeof slots/sizeof slots[0];++i)
                    if(slots[i].page==page) paint(slots[i],values,fahrenheit);
            }
            painted=data;
            painted.ignition.comparable=comparable;
        }
        force=false;
        int dx=0;
        if(direction) {
            const uint64_t elapsed=now>=began?now-began:0;
            double t=elapsed>=320?1:double((unsigned)elapsed)/320.;
            dx=int(WIDTH*(1-t)*(1-t)+.5);
            if(!dx) direction=0;
        }
        for(int y=0;y<HEIGHT;++y) {
            unsigned char* dest=raw+y*(WIDTH+1);
            *dest++=0;
            const unsigned char* current=next+y*WIDTH;
            const unsigned char* old=prior+y*WIDTH;
            if(!dx) memcpy(dest,current,WIDTH);
            else if(direction>0) { memcpy(dest,old,dx); memcpy(dest+dx,current,WIDTH-dx); }
            else { memcpy(dest,current+dx,WIDTH-dx); memcpy(dest+WIDTH-dx,old+WIDTH-dx,dx); }
        }
        unsigned long hash=crc32(0,raw,sizeof raw);
        if(hasFrame && hash==lastHash) return false;
        hasFrame=true; lastHash=hash;
        return true;
    }
    unsigned encode() {
        unsigned char hdr[13]={0},alpha=0;
        readout::word(hdr,WIDTH); readout::word(hdr+4,HEIGHT); hdr[8]=8; hdr[9]=3;
        const unsigned char sig[]={137,80,78,71,13,10,26,10};
        memcpy(png,sig,8);
        unsigned char *p=readout::chunk(png+8,"IHDR",hdr,13);
        p=readout::chunk(p,"PLTE",palette,sizeof palette); p=readout::chunk(p,"tRNS",&alpha,1);
        unsigned long capacity=sizeof png-(p-png)-24;
        if(compress2(p+8,&capacity,raw,sizeof raw,1)) {
            hasFrame=false; force=true;
            return 0;
        }
        p=readout::chunk(p,"IDAT",p+8,capacity);
        return readout::chunk(p,"IEND",0,0)-png;
    }
    unsigned draw(const snapshot& data,bool fahrenheit,uint64_t now,const gm::View* meter=0) {
        return render(data,fahrenheit,now,meter)?encode():0;
    }
};
}
#include "g_meter_screen.h"
#endif
