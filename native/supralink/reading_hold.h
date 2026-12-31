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
    uint64_t at[CHANNELS], freshUntil[CHANNELS], expires[CHANNELS], lastPacket, chain;
    double value[CHANNELS];
    unsigned page, visit, link, source, mostSlotMs;
    uint64_t lastUpdate;
    bool changingPage;
    // Measured time between two successful reads, per collector page and
    // channel (0 until known). It lasts across visits of a page on the same
    // link type: the page gets the same share of the link each time, and a
    // switch between HSFZ and MOST changes the timing completely.
    unsigned period[LAST_COLLECTOR_PAGE+1][CHANNELS], periodSource;

    unsigned freshnessPeriod(const scalar& r) const {
        // Rail reads can arrive in bursts. Keep the original freshness window
        // between successful reads; an explicit failure still marks the input stale.
        if(page==INTAKE_PAGE && (r.channel==RAIL_ACTUAL || r.channel==RAIL_TARGET))
            return source ? 1500 : 500;
        return source ? most_interval(page,&r) : page_interval(page,&r,0);
    }
    // Until two reads establish a channel's cadence, estimate its first
    // round from traffic on this link. Assume separate reads until measured.
    unsigned firstPeriod(const scalar& r) const {
        const unsigned asked=freshnessPeriod(r);
        if(!source) return asked;
        // RPM is the first Overview read. Allow its nominal three exchanges
        // before the adjacent replies can establish the actual slot cost.
        if(!mostSlotMs) return page==OVERVIEW_PAGE && r.channel==RPM ? 900 : asked;
        if(page!=OVERVIEW_PAGE) {
            // Estimate display deadlines only. No estimate is sent to the collector.
            if(page==INTAKE_PAGE && (r.channel==FUEL_FLOW || r.channel==INTAKE ||
               r.channel==OUTSIDE || r.channel==PRE_THROTTLE || r.channel==FUEL_TEMP))
                return 20*mostSlotMs>asked ? 20*mostSlotMs : asked;
            // A first cooling round can take 15 slots with separate reads.
            if(page==OIL_PAGE && (BIT(r.channel) & COOLING_BITS))
                return 15*mostSlotMs>asked ? 15*mostSlotMs : asked;
            // Trackday polls three temperatures alongside the RPM/pressure pair.
            if(page==TRACKDAY_PAGE && (BIT(r.channel) & TRACKDAY_TEMP_BITS))
                return 12*mostSlotMs>asked ? 12*mostSlotMs : asked;
            // Oil temperature shares startup with the cooling probes.
            return page==OIL_PAGE && r.channel==OIL && 10*mostSlotMs>asked ?
                   10*mostSlotMs : asked;
        }
        const unsigned round=MOST_OVERVIEW_TURNS;
        unsigned turns=5*round; // five temperatures sharing a turn
        if(r.channel==RPM) turns=MOST_RPM_TURNS;
        if(r.channel==BOOST || r.channel==PRESSURE || r.channel==AFR) turns=round;
        // A successful Overview group refreshes the trio together with
        // at most one intervening exchange. Reserve nine turns for singles.
        const uint64_t trio=BIT(RPM)|BIT(BOOST)|BIT(PRESSURE);
        if((lastUpdate & trio)==trio && (trio & BIT(r.channel))) turns=2;
        const unsigned estimate=turns*mostSlotMs;
        return estimate>asked ? estimate : asked;
    }
    static bool fast(unsigned ch) { return ch==RPM || ch==BOOST || ch==PRESSURE; }
    static unsigned expiry(const scalar& r,unsigned periodMs) {
        if(fast(r.channel)) return 2500;
        const unsigned ttl=3*(periodMs>r.interval ? periodMs : r.interval);
        return ttl<2500 ? 2500 : ttl;
    }
    unsigned expectedPeriod(const scalar& r) const {
        const unsigned learned=page<=LAST_COLLECTOR_PAGE ? period[page][r.channel] : 0;
        const unsigned initial=firstPeriod(r);
        // The first pair can be closer together than a full busy round.
        if(mostSlotMs && page==OVERVIEW_PAGE && (fast(r.channel) || r.channel==AFR) && initial>learned)
            return initial;
        return learned ? learned : initial;
    }
    // Fix both deadlines at receipt. Navigating or changing link speed
    // cannot make an old sample fresh again.
    void setDeadlines(const scalar& r,uint64_t now) {
        const unsigned asked=freshnessPeriod(r), measured=expectedPeriod(r);
        unsigned overdue=asked+asked/2<250 ? 250 : asked+asked/2;
        if(measured>asked) overdue=measured+measured/2+250;
        if(fast(r.channel)) {
            unsigned cap=1000; // shift lights must stop on stale RPM
            if(source && r.channel!=RPM) {
                // Leave at least 250 ms of STALE before hard expiry.
                const unsigned budget=MOST_OVERVIEW_TURNS*mostSlotMs+250;
                if(budget>cap) cap=budget<2250 ? budget : 2250;
            }
            if(overdue>cap) overdue=cap;
        }
        freshUntil[r.channel]=now+overdue;
        expires[r.channel]=now+expiry(r,measured>asked ? measured : asked);
    }
    // A first pair separated by a stalled pipe counts at most until the old
    // value would expire. Once learned, one late reply counts as two periods
    // at most. A run of slower replies can still raise the estimate.
    void learn(const scalar& r,uint64_t gap) {
        unsigned& p=period[page][r.channel];
        const unsigned ceiling=p ? 2*p : expiry(r,firstPeriod(r));
        if(gap<1) gap=1;
        if(gap>MaxPeriodMs) gap=MaxPeriodMs;
        if(gap>ceiling) gap=ceiling;
        p=p ? (unsigned)((3u*p+gap+2)/4) : (unsigned)gap;
    }

    void record(const snapshot& s,uint64_t attempts,bool learnPeriod) {
        for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
            const unsigned ch=channels[i].channel;
            const uint64_t bit=BIT(ch);
            if(!(attempts & bit)) continue;
            if(!(s.valid & bit)) {
                chain&=~bit;
                freshUntil[ch]=0;
                // A decoded pump feedback reply explicitly reports unavailable
                // current as FF. Only a lost or malformed reply holds old amps.
                if(ch==TURBO_PUMP_CURRENT && (attempts & s.valid & BIT(TURBO_PUMP_ACTUAL)))
                    at[ch]=0;
                continue;
            }
            if(learnPeriod && (chain & bit) && page<=LAST_COLLECTOR_PAGE) learn(channels[i],s.time-at[ch]);
            chain|=bit;
            setDeadlines(channels[i],s.time);
            // A change in the group rotation can outpace the learned period.
            // Allow its next scheduled reply before marking the group stale.
            // Failed reads still clear freshness above. Hard expiry is unchanged.
            if(source && page==IGNITION_PAGE && ch>=CYL1 && ch<=CYL6 &&
               s.ignition.time && s.ignition.hold) {
                const uint64_t due=s.ignition.time+s.ignition.hold/2;
                if(freshUntil[ch]<due) freshUntil[ch]=due;
            }
            at[ch]=s.time;
            value[ch]=s.value[ch];
        }
    }

public:
    ReadingHold() : periodSource(0) {
        __builtin_memset(period,0,sizeof period);
        clear();
    }

    void clear() {
        __builtin_memset(at,0,sizeof at);
        lastPacket=chain=railPairOldest=0;
        page=visit=link=source=0;
        changingPage=false;
        mostSlotMs=0; lastUpdate=0;
    }

    void selectPage(unsigned next,uint64_t now) {
        // Reuse only readings still displayable on the outgoing page. Keep
        // their receipt timestamps and start a new cadence estimate chain.
        const uint64_t shared=page_channels(page) & page_channels(next);
        for(unsigned ch=0;ch<CHANNELS;++ch)
            if(!(shared & BIT(ch)) || (at[ch] && now>expires[ch])) at[ch]=0;
        chain=0;
        railPairOldest=0;
        page=next;
        changingPage=true;
    }

    // A request already in flight can finish before the collector processes
    // the selection. Update only shared scalars, never peaks or comparisons.
    void observeOutgoing(const snapshot& s) {
        if(!changingPage || !s.time || s.time<lastPacket || s.page_generation<visit) return;
        if(s.link_generation!=link || (s.recent_tires&SNAPSHOT_DME_MOST)!=source) {
            clear();
            return;
        }
        lastPacket=s.time;
        lastUpdate=0;
        record(s,s.updated & page_channels(s.page) & page_channels(page),false);
        chain=0;
    }

    void observe(const snapshot& s) {
        const unsigned nextSource=s.recent_tires & SNAPSHOT_DME_MOST;
        if(!s.time || (lastPacket && s.time<lastPacket)) return;
        if(nextSource!=periodSource) {
            __builtin_memset(period,0,sizeof period);
            periodSource=nextSource;
        }
        if(s.link_generation!=link || nextSource!=source) {
            clear();
            link=s.link_generation; source=nextSource;
        }
        // Adjacent, distinct successful reads reveal the cost of a MOST
        // turn. Ignore long interruptions and repeated reads of one DID.
        const uint64_t gap=s.time-lastPacket;
        if(source && lastUpdate && s.updated!=lastUpdate &&
           (s.updated&s.valid) && gap && gap<=400)
            mostSlotMs=mostSlotMs ? (3*mostSlotMs+(unsigned)gap+2)/4 : (unsigned)gap;
        lastUpdate=s.updated&s.valid;
        if(page!=s.page || visit!=s.page_generation) selectPage(s.page,s.time);
        changingPage=false;
        visit=s.page_generation;
        lastPacket=s.time;
        const uint64_t attempts=s.updated & page_channels(page);
        record(s,attempts,true);
        // A watch read can occupy the summary slot, followed by RPM and
        // then the delayed summary. Use the remaining comparison lifetime
        // only on that path. Never revive a failed or expired group.
        if(source && page==IGNITION_PAGE && s.ignition.time && s.ignition.hold &&
           (s.updated & watch_channels(1))) {
            const uint64_t end=s.ignition.time+s.ignition.hold;
            for(unsigned ch=CYL1;ch<=CYL6;++ch)
                // The snapshot timestamp is taken after group receipt.
                if(at[ch]>=s.ignition.time && s.time<=freshUntil[ch] && freshUntil[ch]<end)
                    freshUntil[ch]=end;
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
        const bool same=link==out.link_generation &&
                        (changingPage || (page==out.page && visit==out.page_generation));
        if(changingPage) {
            out.updated=0;
            out.ignition.time=0;
        }
        for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
            const scalar& r=channels[i];
            const unsigned ch=r.channel;
            const uint64_t bit=BIT(ch);
            if(!same || !at[ch] || now<at[ch] || now>expires[ch]) {
                out.valid&=~bit;
                out.updated&=~bit;
                continue;
            }
            put(&out,ch,value[ch]);
            if(now>freshUntil[ch]) stale|=bit;
            if((stale & bit) || at[ch]!=out.time) out.updated&=~bit;
        }
        return stale;
    }
};
#endif
