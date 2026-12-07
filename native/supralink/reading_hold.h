#ifndef SUPRALINK_READING_HOLD_H
#define SUPRALINK_READING_HOLD_H
#include "factory_tires.h"

// Cache only completed, successful scalar reads. Rendering can run on an idle
// pipe, so both deadlines are absolute ages from that read on the collector's
// monotonic clock. The collector continues to own the raw sample used for stats.
class ReadingHold {
    uint64_t at[CHANNELS], failed, lastPacket;
    double value[CHANNELS];
    unsigned page, visit, link, source;

public:
    ReadingHold() { clear(); }

    void clear() {
        __builtin_memset(at,0,sizeof at);
        failed=lastPacket=0;
        page=visit=link=source=0;
    }

    void observe(const snapshot& s) {
        const unsigned nextSource=s.recent_tires & SNAPSHOT_DME_MOST;
        if(!s.time || (lastPacket && s.time<lastPacket)) return;
        if(s.page!=page || s.page_generation!=visit || s.link_generation!=link || nextSource!=source) {
            clear();
            page=s.page; visit=s.page_generation; link=s.link_generation; source=nextSource;
        }
        lastPacket=s.time;
        const uint64_t attempts=s.updated & page_channels(page);
        failed=(failed & ~attempts) | (attempts & ~s.valid);
        for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
            const unsigned ch=channels[i].channel;
            if((attempts & s.valid & BIT(ch))!=0) {
                at[ch]=s.time;
                value[ch]=s.value[ch];
            }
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
            const unsigned interval=page_interval(page,&r,0)*cooling_interval_scale(page,ch,source!=0);
            // Allow half a poll period for scheduling, with 250 ms of jitter
            // for the fast group. One tunnel timeout can delay a reply for 2 s.
            const unsigned overdue=interval+interval/2<250 ? 250 : interval+interval/2;
            // A reading polled less often than its own interval (the cooling
            // half of Oil & Cooling) lasts three of its polls.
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
