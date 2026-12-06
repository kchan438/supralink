#ifndef SUPRALINK_G_METER_H
#define SUPRALINK_G_METER_H
#include <stdint.h>

namespace gm {

enum Direction { Left, Right, Brake, Accel };
enum { GapMs=250, HoldMs=1000, PairMs=50, TrailMs=1800, TrailCapacity=32 };
// Live oil pressure/RPM readouts: over the MOST diagnostic tunnel both values only
// arrive about every 0.3 s (peaks above 1 s). With GapMs as the freshness limit the
// readout kept flipping between the value and "--" (blinking). The last value now
// stays up as long as the plugin bridges failed reads (ReadingHold, 2.5 s: one lost
// MOST request blocks the collector for up to 2 s). Turn association still uses
// GapMs.
enum { EngineLiveMs=2500 };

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
    Point peak[4],trail[TrailCapacity];
    unsigned trailCount;
    Value held[4];
};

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
    struct TrailSample { uint64_t time; Point point; };
    TrailSample trail[TrailCapacity];
    unsigned trailHead,trailCount;
    Point peaks[4];
    Value held[4],lastPressure,lastRpm;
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
    void recordPoint(uint64_t t,double x,double y) {
        const unsigned q=(x>=0?1u:0u)+(y>=0?2u:0u);
        Point& peak=peaks[q];
        if((x!=0 || y!=0) && (!peak.valid || x*x+y*y>peak.lat*peak.lat+peak.lon*peak.lon)) peak.set(x,y);
        if(trailCount==TrailCapacity) { trailHead=(trailHead+1)%TrailCapacity; --trailCount; }
        TrailSample& s=trail[(trailHead+trailCount++)%TrailCapacity];
        s.time=t; s.point.set(x,y);
    }

public:
    Model() { __builtin_memset(this,0,sizeof(*this)); }

    void interrupt() {
        flush(0,true);
        turn=Turn(); haveEngine=haveG=processed=false;
        psi=TimedValue(); rpm=TimedValue(); lat=TimedValue(); lon=TimedValue();
        trailHead=trailCount=0; latHistory.clear(); lonHistory.clear();
    }
    void acceleration(uint64_t t,bool xValid,double x,bool yValid,double y) {
        if(haveG && t<lat.time) return;
        if(haveG && t-lat.time>GapMs) trailCount=0;
        haveG=true;
        xValid=xValid && __builtin_isfinite(x); yValid=yValid && __builtin_isfinite(y);
        lat.update(t,xValid,x); lon.update(t,yValid,y);
        if(xValid) latHistory.observe(t,x,held[Left],held[Right]); else latHistory.clear();
        if(yValid) lonHistory.observe(t,y,held[Brake],held[Accel]); else lonHistory.clear();
        if(xValid && yValid) recordPoint(t,x,y); else trailCount=0;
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
        if(psi.fresh(now,EngineLiveMs)) out.pressure=psi.reading;
        if(rpm.fresh(now,EngineLiveMs)) out.rpm=rpm.reading;
        out.lastSide=lastSide; out.lastPressure=lastPressure; out.lastRpm=lastRpm;
        for(unsigned i=0;i<4;++i) { out.peak[i]=peaks[i]; out.held[i]=held[i]; }
        if(out.lateral.valid && out.longitudinal.valid) {
            for(unsigned i=0;i<trailCount;++i) {
                const TrailSample& s=trail[(trailHead+i)%TrailCapacity];
                if(now>=s.time && now-s.time<=TrailMs) out.trail[out.trailCount++]=s.point;
            }
        }
    }
};
}
#endif
