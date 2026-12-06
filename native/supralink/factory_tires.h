#ifndef SUPRALINK_FACTORY_TIRES_H
#define SUPRALINK_FACTORY_TIRES_H
#include "dashboard.h"

/* T24081I CPxyVehicle properties. The four measurements arrive in display
 * units, in front-left, front-right, rear-left, rear-right order. */
enum { TPM_STATUS=0xc01, TPM_PRESSURE=0xc02, TPM_TEMPERATURE=0xc09, TPM_UNITS=0xc1f };
enum { FACTORY_TTL_MS=3500, DIAGNOSTIC_TTL_MS=1800 };
/* The low four bits of snapshot.recent_tires are DSC change-counter flags.
 * Keep the pipe ABI compatible with tire-profile collectors and replays. */
#define SNAPSHOT_DME_MOST (1u << 8)

struct factory_tires {
    uint64_t status_at, units_at, read_at[2];
    unsigned pressure_unit, temperature_unit;
    uint16_t raw[2][4];
};

static inline int factory_fresh(uint64_t stamp,uint64_t now,unsigned ttl) {
    return stamp && stamp<=now && now-stamp<=ttl;
}

static inline void factory_report(struct factory_tires *f,unsigned id,unsigned op,
                                  const uint8_t *p,unsigned n,uint64_t now) {
    /* Other operations can include an echoed Get. Only Status or Error
     * belongs to this cache. Truncated Status and Error withdraw the value. */
    if(op!=0x0c && op!=0x0f) return;
    if(op==0x0f) n=0;
    if(id==TPM_STATUS) {
        int usable=0;
        if(n==5 && p[1]<=15 && p[3]!=255) {
            switch(p[2]&0xfc) {
            case 0x20: case 0xa0: case 0xa8: case 0xb0: case 0xb8: case 0xe0: usable=1;
            }
        }
        if(!usable || !factory_fresh(f->status_at,now,FACTORY_TTL_MS))
            f->read_at[0]=f->read_at[1]=0;
        f->status_at=usable?now:0;
    } else if(id==TPM_UNITS) {
        unsigned pressure=n==12?p[7]:0, temperature=n==12?p[3]:0;
        if(!factory_fresh(f->units_at,now,FACTORY_TTL_MS)) f->read_at[0]=f->read_at[1]=0;
        if(pressure!=f->pressure_unit) f->read_at[0]=0;
        if(temperature!=f->temperature_unit) f->read_at[1]=0;
        f->pressure_unit=pressure;
        f->temperature_unit=temperature;
        f->units_at=n==12?now:0;
    } else if(id==TPM_PRESSURE || id==TPM_TEMPERATURE) {
        unsigned k=id==TPM_TEMPERATURE;
        f->read_at[k]=n==8?now:0;
        if(n==8) for(unsigned i=0;i<4;i++)
            f->raw[k][i]=(uint16_t)((unsigned)p[2*i]*256+p[2*i+1]);
    }
}

static inline void factory_apply(struct snapshot *out,const struct factory_tires *f,uint64_t now) {
    if(!factory_fresh(f->status_at,now,FACTORY_TTL_MS) ||
       !factory_fresh(f->units_at,now,FACTORY_TTL_MS)) return;
    for(unsigned k=0;k<2;k++) {
        if(!factory_fresh(f->read_at[k],now,FACTORY_TTL_MS)) continue;
        for(unsigned i=0;i<4;i++) {
            unsigned channel=FL_P+2*i+k;
            if(out->valid & BIT(channel)) continue;
            unsigned raw=f->raw[k][i];
            if(raw>=0xfffe || (!k && raw==0xfffc)) continue;
            double v;
            if(k) {
                v=(double)raw-40;
                if(f->temperature_unit==2) v=(v-32)/1.8;
                else if(f->temperature_unit!=1) continue;
                if(v < -60 || v>200) continue;
            } else {
                v=raw/10.0;
                switch(f->pressure_unit) {
                case 1: v*=14.5037738; break; /* bar */
                case 2: v*=0.145037738; break; /* kPa */
                case 3: break;                  /* psi */
                default: continue;
                }
                if(v>100) continue;
            }
            put(out,channel,v);
        }
    }
}

static inline uint64_t hsfz_tire_fields(const struct snapshot *primary,uint64_t now) {
    if(primary->page || (primary->recent_tires & SNAPSHOT_DME_MOST) ||
       !factory_fresh(primary->time,now,DIAGNOSTIC_TTL_MS)) return 0;
    return primary->valid & WHEEL_BITS;
}
static inline void select_tire_source(struct snapshot *out,const struct snapshot *primary,
                                      const struct factory_tires *factory,uint64_t now) {
    *out=*primary;
    if(!factory_fresh(primary->time,now,DIAGNOSTIC_TTL_MS)) out->valid=0;
    uint64_t fields=hsfz_tire_fields(primary,now);
    out->valid=(out->valid & ~WHEEL_BITS) | fields;
    if(!fields) out->recent_tires=0;
    if(fields!=WHEEL_BITS) factory_apply(out,factory,now);
}
#endif
