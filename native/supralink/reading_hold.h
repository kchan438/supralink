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
    enum { MaxPeriodMs=60000, RailPairSkewMs=750, RailPairLifetimeMs=2500 };
    uint64_t railPairOldest;
    double railDeltaPsi;
    uint64_t at[CHANNELS], failed, lastPacket, chain;
    double value[CHANNELS];
    unsigned page, visit, link, source;
    // Measured time between two successful reads, per collector page and
    // channel (0 until known). It lasts across visits of a page on the same
    // link type: the page gets the same share of the link each time, and a
    // switch between HSFZ and MOST changes the timing completely.
    unsigned period[LAST_PAGE+1][CHANNELS], periodSource;

    unsigned freshnessPeriod(const scalar& r) const {
        // Rail reads can arrive in bursts. Keep the original freshness window
        // between successful reads; an explicit failure still marks the input stale.
        if(page==INTAKE_PAGE && (r.channel==RAIL_ACTUAL || r.channel==RAIL_TARGET))
            return source ? 1500 : 500;
        return page_interval(page,&r,0)*transport_interval_scale(page,r.channel,source!=0);
    }
    static bool fast(unsigned ch) { return ch==RPM || ch==BOOST || ch==PRESSURE; }
    static unsigned expiry(const scalar& r,unsigned periodMs) {
        if(fast(r.channel)) return 2500;
        const unsigned ttl=3*(periodMs>r.interval ? periodMs : r.interval);
        return ttl<2500 ? 2500 : ttl;
    }
    // A first pair separated by a stalled pipe counts at most until the old
    // value would expire. Once learned, one late reply counts as two periods
    // at most. A run of slower replies can still raise the estimate.
    void learn(const scalar& r,uint64_t gap) {
        unsigned& p=period[page][r.channel];
        const unsigned ceiling=p ? 2*p : expiry(r,freshnessPeriod(r));
        if(gap<1) gap=1;
        if(gap>MaxPeriodMs) gap=MaxPeriodMs;
        if(gap>ceiling) gap=ceiling;
        p=p ? (unsigned)((3u*p+gap+2)/4) : (unsigned)gap;
    }

public:
    ReadingHold() : periodSource(0) {
        __builtin_memset(period,0,sizeof period);
        clear();
    }

    void clear() {
        __builtin_memset(at,0,sizeof at);
        failed=lastPacket=chain=railPairOldest=0;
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
            if(!(s.valid & bit)) {
                chain&=~bit;
                // A decoded pump feedback reply explicitly reports unavailable
                // current as FF. Only a lost or malformed reply holds old amps.
                if(ch==TURBO_PUMP_CURRENT && (attempts & s.valid & BIT(TURBO_PUMP_ACTUAL)))
                    at[ch]=0;
                continue;
            }
            if((chain & bit) && page<=LAST_PAGE) learn(channels[i],s.time-at[ch]);
            chain|=bit;
            at[ch]=s.time;
            value[ch]=s.value[ch];
        }
        const uint64_t rail=BIT(RAIL_ACTUAL)|BIT(RAIL_TARGET);
        if(!(attempts & rail)) return;
        if((chain & rail)!=rail) {
            railPairOldest=0;
            return;
        }
        // Keep a completed comparison while the next individual read is in flight.
        const uint64_t oldest=at[RAIL_ACTUAL]<at[RAIL_TARGET] ? at[RAIL_ACTUAL] : at[RAIL_TARGET];
        if(s.time-oldest<=RailPairSkewMs) {
            railPairOldest=oldest;
            railDeltaPsi=value[RAIL_ACTUAL]-value[RAIL_TARGET];
        }
    }

    bool railDifference(const snapshot& sample,uint64_t stale,uint64_t now,double& psi) const {
        const uint64_t rail=BIT(RAIL_ACTUAL)|BIT(RAIL_TARGET);
        if((sample.valid & ~stale & rail)!=rail || !railPairOldest ||
           now<railPairOldest || now-railPairOldest>RailPairLifetimeMs) return false;
        psi=railDeltaPsi;
        return true;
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
            // The minimum period used for freshness on this page and link.
            const unsigned asked=freshnessPeriod(r);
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
            // A delayed first pair must not prolong shift lights or oil/boost readings.
            if(fast(ch) && overdue>1000) overdue=1000;
            if(!same || !at[ch] || now<at[ch] || now-at[ch]>expiry(r,interval)) {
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
