#ifndef SUPRALINK_G_METER_H
#define SUPRALINK_G_METER_H
#include <stdint.h>

namespace gm {

enum Direction { Left, Right, Brake, Accel };
// Sectors: the reach area keeps the highest g in each 5 degree direction.
enum { GapMs=250, HoldMs=1000, PairMs=50, Sectors=72, QuarterSectors=Sectors/4 };

struct Value {
    bool valid;
    double value;
    void set(double n) { value=n; valid=true; }
};
struct Point {
    bool valid;
    double lat,lon;
    void set(double x,double y) { lat=x; lon=y; valid=true; }
};
struct View {
    Value lateral,longitudinal,pressure,rpm,lastPressure,lastRpm;
    int lastSide;
    // held: the 1 s sustained g per direction. extreme: the highest lateral
    // and longitudinal g of the drive, combined: the highest total g.
    Value held[4],extreme[4],combined;
    // The highest total g reached in each sector, 0 where none was. Sector k
    // spans k*5 to (k+1)*5 degrees from Right towards Accel.
    float reach[Sectors];
};

// The length of (x,y) without a libm import: Newton steps on the square of
// the vector scaled to its larger component, whose root lies in [1,1.42].
inline double length(double x,double y) {
    const double ax=x<0?-x:x, ay=y<0?-y:y, largest=ax>ay?ax:ay;
    if(!(largest>0)) return 0;
    const double u=ax/largest, v=ay/largest, square=u*u+v*v;
    double root=1.2;
    for(unsigned i=0;i<5;++i) root=(root+square/root)*.5;
    return largest*root;
}
// cos((j+.5)*5 degrees): the sector centres of one quarter turn. The sine is
// the same table read backwards.
static const double SectorCentre[QuarterSectors]={
    .99904822,.99144486,.97629601,.95371695,.92387953,.88701083,.84339145,.79335334,.73727734,
    .67559021,.60876143,.53729961,.46174861,.38268343,.30070580,.21643961,.13052619,.04361939};
// tan(j*5 degrees) for j=1..17: the sector edges of one quarter turn.
static const double SectorEdge[QuarterSectors-1]={
    .08748866,.17632698,.26794919,.36397023,.46630766,.57735027,.70020754,.83909963,1,
    1.19175359,1.42814801,1.73205081,2.14450692,2.74747742,3.73205081,5.67128182,11.4300523};
// The sector of a non-zero vector: turn it into the first quarter, then count
// the edges at or below its angle.
inline unsigned sector(double x,double y) {
    unsigned quarter=0;
    double u=x,v=y;
    if(u<=0 && v>0) { quarter=1; u=y; v=-x; }
    else if(u<0 && v<=0) { quarter=2; u=-x; v=-y; }
    else if(u>=0 && v<0) { quarter=3; u=-y; v=x; }
    unsigned j=0;
    while(j<QuarterSectors-1 && v>=u*SectorEdge[j]) ++j;
    return quarter*QuarterSectors+j;
}
// The unit vector through the centre of sector k.
inline void direction(unsigned k,double& x,double& y) {
    const unsigned j=k%QuarterSectors;
    const double c=SectorCentre[j], s=SectorCentre[QuarterSectors-1-j];
    switch((k/QuarterSectors)%4) {
    case 0: x=c; y=s; break;
    case 1: x=-s; y=c; break;
    case 2: x=-c; y=-s; break;
    default: x=s; y=-c; break;
    }
}

struct TimedValue {
    uint64_t time;
    Value reading;
    void update(uint64_t t,bool valid,double v) {
        time=t; reading.valid=valid; reading.value=valid?v:0;
    }
    bool fresh(uint64_t now,unsigned limit) const {
        return reading.valid && now>=time && now-time<=limit;
    }
};

// Keep the observation immediately before the window boundary when the input
// is irregular. One entry per distinct millisecond bounds the storage even
// when multiple deliveries have the same timestamp.
struct AxisHistory {
    struct Sample { uint64_t time; double low,high; };
    enum { Capacity=HoldMs+1 };
    Sample samples[Capacity];
    unsigned head,count;
    void clear() { head=0; count=0; }
    Sample& at(unsigned i) { return samples[(head+i)%Capacity]; }
    void observe(uint64_t t,double n,Value& negative,Value& positive) {
        if(count && t-at(count-1).time>GapMs) clear();
        while(count>1 && t-at(1).time>=HoldMs) {
            head=(head+1)%Capacity; --count;
        }
        if(count && at(count-1).time==t) {
            Sample& sample=at(count-1);
            if(n<sample.low) sample.low=n;
            if(n>sample.high) sample.high=n;
        } else {
            Sample& sample=at(count++);
            sample.time=t; sample.low=sample.high=n;
        }
        if(t-at(0).time<HoldMs) return;
        double low=at(0).low,high=at(0).high;
        for(unsigned i=1;i<count;++i) {
            const Sample& s=at(i);
            if(s.low<low) low=s.low;
            if(s.high>high) high=s.high;
        }
        if(low>0 && (!positive.valid || low>positive.value)) positive.set(low);
        if(high<0 && (!negative.valid || -high>negative.value)) negative.set(-high);
    }
};

struct Model {
private:
    struct Event {
        uint64_t time,rpmTime;
        double value,rpm;
        bool axis,valid,hasRpm;
    };
    struct Coverage {
        uint64_t lastTime;
        bool broken;
        Value lowest,paired;
    };
    struct Turn {
        int side;
        uint64_t start,lastIn;
        bool qualified;
        Coverage running,confirmed;
    } turn;
    float reach[Sectors];
    Value held[4],extreme[4],combined,lastPressure,lastRpm;
    // The last valid sample, for sweeping the sectors between it and the next.
    Point previous;
    uint64_t previousTime;
    int lastSide;
    TimedValue lat,lon,psi,rpm;
    AxisHistory latHistory,lonHistory;

    // Two independently ordered streams share a monotonic clock. Only the
    // turn association waits for a late stream; live gauges never wait here.
    enum { EventCapacity=2*(GapMs+1) };
    Event events[EventCapacity];
    unsigned eventHead,eventCount;
    bool haveG,haveEngine,processed;
    uint64_t engineTime,processedTime;

    Event& event(unsigned i) { return events[(eventHead+i)%EventCapacity]; }
    void finishTurn() {
        if(turn.qualified) {
            lastSide=turn.side;
            const Coverage& c=turn.confirmed;
            bool covered=c.lowest.valid && !c.broken && turn.lastIn-c.lastTime<=GapMs;
            lastPressure=covered?c.lowest:Value();
            lastRpm=covered?c.paired:Value();
        }
        turn=Turn();
    }
    void observeLat(const Event& e) {
        if(!e.valid || (turn.side && e.time-turn.lastIn>GapMs)) turn=Turn();
        if(!e.valid) return;
        const int side=e.value<0?-1:1;
        const double magnitude=e.value*side;
        if(turn.side && (side!=turn.side || magnitude<(turn.qualified?.20:.30))) finishTurn();
        if(!turn.side) {
            if(magnitude<.30) return;
            turn.side=side; turn.start=e.time; turn.running.lastTime=e.time;
        }
        turn.lastIn=e.time;
        if(e.time-turn.start>=HoldMs) turn.qualified=true;
        turn.confirmed=turn.running;
    }
    void observePressure(const Event& e) {
        if(!turn.side || !e.valid) return;
        Coverage& c=turn.running;
        if(e.time-c.lastTime>GapMs) c.broken=true;
        c.lastTime=e.time;
        if(!c.lowest.valid || e.value<c.lowest.value) {
            c.lowest.set(e.value);
            c.paired=Value();
            if(e.hasRpm && e.rpmTime>=turn.start) c.paired.set(e.rpm);
        }
        // An oil reply at the lat observation belongs to the confirmed
        // interval. Later replies are tentative until another in-turn sample.
        if(e.time==turn.lastIn) turn.confirmed=c;
    }
    void flush(uint64_t now,bool all=false) {
        while(eventCount) {
            const Event& e=event(0);
            const bool bothAdvanced=haveG && haveEngine && lat.time>e.time && engineTime>e.time;
            if(!all && !bothAdvanced && !(now>e.time && now-e.time>GapMs)) break;
            if(e.axis) observeLat(e); else observePressure(e);
            processed=true; processedTime=e.time;
            eventHead=(eventHead+1)%EventCapacity; --eventCount;
        }
    }
    void queue(const Event& e) {
        if(processed && e.time<processedTime) { turn=Turn(); return; }
        if(eventCount==EventCapacity) {
            // The input exceeded two distinct events per millisecond for the
            // entire reorder horizon. Break the turn instead of losing a dip.
            eventHead=eventCount=0; turn=Turn();
        }
        unsigned i=eventCount;
        // At equal receipt times, establish entry/exit before assigning oil.
        while(i && (event(i-1).time>e.time ||
                (event(i-1).time==e.time && e.axis && !event(i-1).axis))) {
            event(i)=event(i-1); --i;
        }
        event(i)=e; ++eventCount;
        flush(e.time);
    }
    static void raise(Value& v,double n) { if(n>0 && (!v.valid || n>v.value)) v.set(n); }
    void extend(unsigned k,double g) { if(g>reach[k]) reach[k]=float(g); }
    // Between two samples the g moved along a line. Each sector the line
    // crosses on the way from p to q reaches the point where the line meets
    // the sector's centre ray, so a quick swing leaves no notch in the area.
    void sweep(const Point& p,double qx,double qy) {
        const unsigned from=sector(p.lat,p.lon), to=sector(qx,qy);
        const double ex=qx-p.lat, ey=qy-p.lon;
        const int step=p.lat*qy-p.lon*qx>0?1:Sectors-1;
        for(unsigned k=(from+step)%Sectors, n=0;k!=to && n<Sectors/2;k=(k+step)%Sectors, ++n) {
            double dx,dy;
            direction(k,dx,dy);
            const double denominator=dx*ey-dy*ex;
            if(denominator>-1e-9 && denominator<1e-9) continue;
            const double r=(p.lat*ey-p.lon*ex)/denominator, along=(p.lat*dy-p.lon*dx)/denominator;
            if(r>0 && along>=0 && along<=1) extend(k,r);
        }
    }
    void recordPoint(uint64_t t,double x,double y) {
        raise(extreme[Left],-x); raise(extreme[Right],x);
        raise(extreme[Brake],-y); raise(extreme[Accel],y);
        const double g=length(x,y);
        if(g>0) {
            raise(combined,g);
            extend(sector(x,y),g);
            if(previous.valid && t-previousTime<=GapMs && (previous.lat!=0 || previous.lon!=0))
                sweep(previous,x,y);
        }
        previous.set(x,y); previousTime=t;
    }

public:
    Model() { __builtin_memset(this,0,sizeof(*this)); }

    void interrupt() {
        flush(0,true);
        turn=Turn(); haveEngine=haveG=processed=false;
        psi=TimedValue(); rpm=TimedValue(); lat=TimedValue(); lon=TimedValue();
        previous=Point(); latHistory.clear(); lonHistory.clear();
    }
    // A new drive: the reach area, the extremes and the sustained g start over.
    void resetPeaks() {
        __builtin_memset(reach,0,sizeof reach);
        for(unsigned i=0;i<4;++i) { held[i]=Value(); extreme[i]=Value(); }
        combined=Value(); previous=Point();
    }
    void acceleration(uint64_t t,bool xValid,double x,bool yValid,double y) {
        if(haveG && t<lat.time) return;
        haveG=true;
        xValid=xValid && __builtin_isfinite(x); yValid=yValid && __builtin_isfinite(y);
        lat.update(t,xValid,x); lon.update(t,yValid,y);
        if(xValid) latHistory.observe(t,x,held[Left],held[Right]); else latHistory.clear();
        if(yValid) lonHistory.observe(t,y,held[Brake],held[Accel]); else lonHistory.clear();
        if(xValid && yValid) recordPoint(t,x,y); else previous=Point();
        Event e={t,0,x,0,true,xValid,false}; queue(e);
    }
    void engine(uint64_t t,bool rpmUpdated,bool rpmValid,double speed,
                bool pressureUpdated,bool pressureValid,double pressure) {
        if(haveEngine && t<engineTime) return;
        haveEngine=true; engineTime=t;
        if(rpmUpdated) rpm.update(t,rpmValid && __builtin_isfinite(speed) && speed>=0,speed);
        if(pressureUpdated) {
            psi.update(t,pressureValid && __builtin_isfinite(pressure) && pressure>=0,pressure);
            Event e={t,rpm.time,pressure,rpm.reading.value,false,psi.reading.valid,rpm.fresh(t,PairMs)};
            queue(e);
        } else flush(t);
    }
    void view(uint64_t now,View& out) {
        flush(now);
        __builtin_memset(&out,0,sizeof(out));
        if(lat.fresh(now,GapMs)) out.lateral=lat.reading;
        if(lon.fresh(now,GapMs)) out.longitudinal=lon.reading;
        if(psi.fresh(now,GapMs)) out.pressure=psi.reading;
        if(rpm.fresh(now,GapMs)) out.rpm=rpm.reading;
        out.lastSide=lastSide; out.lastPressure=lastPressure; out.lastRpm=lastRpm;
        for(unsigned i=0;i<4;++i) { out.held[i]=held[i]; out.extreme[i]=extreme[i]; }
        out.combined=combined;
        __builtin_memcpy(out.reach,reach,sizeof reach);
    }
};
}
#endif
