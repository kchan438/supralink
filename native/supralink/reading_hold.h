#ifndef SUPRALINK_READING_HOLD_H
#define SUPRALINK_READING_HOLD_H
#include "dashboard.h"

// A single failed read (MOST lease busy or a timeout in the shared diagnostic
// tunnel) makes the collector clear the channel's valid bit right away. The
// readout then dropped to "--" until the next successful read, e.g. in city
// driving while another app uses the tunnel at the same time.
// Here the last real reading stays valid for 3x the poll interval (like the
// collector TTL), but at least HoldMinMs: one lost MOST request blocks the
// collector for up to 2 s (MOST_WAIT_MIN_MS in diag_link.c), so two reads can
// be almost 2 s apart.
// Held channels are not reported as freshly read (updated bit cleared), so the
// G-meter does not invent samples.
struct ReadingHold {
    enum { HoldMinMs=2500 };
    uint64_t at[CHANNELS];      // time of the last real reading, 0 = nothing held
    double value[CHANNELS];
    void clear() {
        for(unsigned ch=0;ch<CHANNELS;++ch) { at[ch]=0; value[ch]=0; }
    }
    static unsigned ttl(const struct scalar& r) {
        const unsigned t=r.interval*3, floor=HoldMinMs;
        return t<floor?floor:t;
    }
    void apply(snapshot& s) {
        for(unsigned i=0;i<sizeof channels/sizeof channels[0];++i) {
            const unsigned ch=channels[i].channel;
            const uint64_t bit=BIT(ch);
            if(s.valid & bit) {
                // Valid but not re-read this time: do not extend the hold.
                if((s.updated & bit) || !at[ch] || s.value[ch]!=value[ch]) {
                    at[ch]=s.time; value[ch]=s.value[ch];
                }
            } else if(at[ch] && s.time>=at[ch] && s.time-at[ch]<=ttl(channels[i])) {
                s.valid|=bit; s.value[ch]=value[ch]; s.updated&=~bit;
            } else at[ch]=0;
        }
    }
};
#endif
