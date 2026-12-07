#ifndef SUPRALINK_READING_HOLD_H
#define SUPRALINK_READING_HOLD_H
#include "factory_tires.h"

// Cache only completed, successful scalar reads. Rendering can run on an idle
// pipe, so both deadlines are absolute ages from that read on the collector's
// monotonic clock. The collector continues to own the raw sample used for stats.
//
// The deadlines follow the poll period each reading actually gets. A page asks
// for engine speed every 20-40 ms, but over MOST it arrives every 300-400 ms and
// a temperature every 3 s. Measured against the requested period, every reading
// would turn STALE (and the temperatures expire to "--") between two replies,
// and each flip repaints a whole page.
class ReadingHold {
    enum { MaxPeriodMs=60000 };
    uint64_t at[CHANNELS], failed, lastPacket, chain;
    double value[CHANNELS];
    unsigned page, visit, link, source;
    // Measured time between two successful reads, per collector page and
    // channel (0 until known). It lasts across visits of a page on the same
    // link type: the page gets the same share of the link each time, and a
    // switch between HSFZ and MOST changes the timing completely.
    unsigned period[LAST_PAGE+1][CHANNELS], periodSource;

    // One late reply (a tunnel timeout, a lease held by another worker) counts
    // as at most two periods, so it moves the estimate by a quarter period and
    // cannot hide STALE for long. A failed read starts a new pair.
    static void learn(unsigned& p,uint64_t gap) {
        if(gap<1) gap=1;
        if(gap>MaxPeriodMs) gap=MaxPeriodMs;
        if(p && gap>2u*p) gap=2u*p;
        p=p ? (unsigned)((3u*p+gap+2)/4) : (unsigned)gap;
    }

public:
    ReadingHold() : periodSource(0) {
        __builtin_memset(period,0,sizeof period);
        clear();
    }

    void clear() {
        __builtin_memset(at,0,sizeof at);
        failed=lastPacket=chain=0;
        page=visit=link=source=0;
    }

    void observe(const snapshot& s) {
        const unsigned nextSource=s.recent_tires & SNAPSHOT_DME_MOST;
        if(!s.time || (lastPacket && s.time<lastPacket)) return;
        if(nextSource!=periodSource) {
            __builtin_memset(period,0,sizeof period);
            periodSource=nextSource;
        }
        if(s.page!=page || s.page_generation!=visit || s.link_generation!=link || nextSource!=source) {
            clear();
            page=s.page; visit=s.page_generation; link=s.link_generation; source=nextSource;
        }
        lastPacket=s.time;
        const uint64_t attempts=s.updated & page_channels(page);
        failed=(failed & ~attempts) | (attempts & ~s.valid);
        for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
            const unsigned ch=channels[i].channel;
            const uint64_t bit=BIT(ch);
            if(!(attempts & bit)) continue;
            if(!(s.valid & bit)) { chain&=~bit; continue; }
            if((chain & bit) && page<=LAST_PAGE) learn(period[page][ch],s.time-at[ch]);
            chain|=bit;
            at[ch]=s.time;
            value[ch]=s.value[ch];
        }
    }

    // Apply after per-wheel source selection. Wheel eligibility and expiry are
    // owned by the diagnostic/factory selectors and are independent of this cache.
    uint64_t display(snapshot& out,uint64_t now) const {
        uint64_t stale=0;
        const bool same=page==out.page && visit==out.page_generation && link==out.link_generation;
        for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
            const scalar& r=channels[i];
            const unsigned ch=r.channel;
            const uint64_t bit=BIT(ch);
            // The poll period the collector uses for this page and link.
            const unsigned asked=page_interval(page,&r,0)*cooling_interval_scale(page,ch,source!=0);
            const unsigned measured=page<=LAST_PAGE ? period[page][ch] : 0;
            const unsigned interval=measured>asked ? measured : asked;
            // Allow half a poll period for scheduling, with 250 ms of jitter
            // for the fast group. One tunnel timeout can delay a reply for 2 s.
            // Where the link cannot keep up with the request, the measured
            // period sets the pace, and its gaps vary by up to 250 ms.
            unsigned overdue=asked+asked/2<250 ? 250 : asked+asked/2;
            if(measured>asked && measured+measured/2+250>overdue) overdue=measured+measured/2+250;
            // A reading polled less often than its own interval (the cooling
            // half of Oil & Cooling, or any reading over MOST) lasts three of its polls.
            const unsigned held=r.interval*3<2500 ? 2500 : r.interval*3;
            const unsigned expiry=interval*3>held ? interval*3 : held;
            if(!same || !at[ch] || now<at[ch] || now-at[ch]>expiry) {
                out.valid&=~bit;
                out.updated&=~bit;
                continue;
            }
            put(&out,ch,value[ch]);
            if((failed & bit) || now-at[ch]>overdue) stale|=bit;
            if((stale & bit) || at[ch]!=out.time) out.updated&=~bit;
        }
        return stale;
    }
};
#endif
