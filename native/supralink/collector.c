#define _POSIX_C_SOURCE 200809L
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include "dashboard.h"
#include "factory_tires.h"
#include "../src/diag_link.h"
#include "../src/gauge_core.h"
#include "guest_io.h"
#ifdef SUPRALINK_INSTALLER_GATEWAY
#include "installer_gateway.h"
#endif

#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
int run_factory_tires(int parent);

/* SupraLink's channel table contains read-only DIDs. Return zero for an
 * unavailable channel and -1 only when the transport must be reopened. */
static int query(struct diag_link *link, unsigned ecu, unsigned service, unsigned id, unsigned char result[64]) {
    unsigned size = service == 1 ? 2 : 3;
    const unsigned char request[] = {service, service == 1 ? id : id >> 8, id};
    const unsigned char prefix[] = {service + 0x40, request[1], request[2]};
    unsigned char reply[3 + 64];
    unsigned negative;
    int n = diag_link_request(link, ecu, request, size, prefix, size,
                              reply, size + 64, 650, &negative);
    if(n < 0) return n == -1 ? -1 : 0;
    unsigned payload = (unsigned)n - size;
    memcpy(result, reply + size, payload);
    return (int)payload;
}
/* Only the visible fast gauges use the short cadence. One aged background
 * request can always overtake a foreground turn, as in supra-can's ENET queue. */
static unsigned page_interval(unsigned page, const struct scalar *r) {
    unsigned ch=r->channel;
    if(page==0 && (ch==BOOST || ch==RPM)) return 50;
    if(page==1 && (ch==PRESSURE || ch==RPM)) return 50;
    if(page==3 && ch==MANIFOLD) return 50;
    if(page==4 && ch>=CYL1 && ch<=IGN_TARGET) return 100;
    return r->interval;
}

struct wheel_record {
    unsigned corner_bit, counter;
    uint64_t changed, received;
    double psi, celsius;
};

static void update_wheels(struct snapshot *sample,const struct wheel_record records[4],uint64_t now) {
    unsigned seen=0;
    sample->valid &= ~WHEEL_BITS;
    sample->recent_tires=0;
    for(unsigned i=0;i<4;++i) {
        const struct wheel_record *r=records+i;
        if(!r->corner_bit || now-r->received>15000) continue;
        unsigned pos=0;
        while((1u<<pos)!=r->corner_bit) ++pos;
        unsigned channel=FL_P+2*pos;
        if(seen&r->corner_bit) {
            sample->valid &= ~(BIT(channel)|BIT(channel+1));
            sample->recent_tires &= ~r->corner_bit;
        } else {
            put(sample,channel,r->psi); put(sample,channel+1,r->celsius);
            if(r->changed && now-r->changed<15000) sample->recent_tires |= r->corner_bit;
        }
        seen |= r->corner_bit;
    }
}
static int collect(struct diag_link *link,int parent,unsigned *page) {
    struct snapshot sample={0};
    struct wheel_record records[4]={{0}};
    unsigned chassis_step=0;
    int matched=0;
    const int on_most=diag_link_on_most(link);
    int reported=0;
    uint64_t started=bd_mono_ms(), last[COUNT(channels)]={0}, chassis_due=started;
    uint64_t check_hsfz=started+30000;
    while(diag_running && getppid()==parent) {
        unsigned char data[64];
        uint64_t now=bd_mono_ms();
        diag_link_tick(link);
        if(on_most && now>=check_hsfz) {
            int restored=diag_link_restore_hsfz(link);
            if(restored) return restored;
            check_hsfz=bd_mono_ms()+30000;
        }
        struct pollfd control={0,POLLIN,0};
        if(poll(&control,1,0)>0 && (control.revents&POLLIN)) {
            unsigned char selected;
            if(read(0,&selected,1)==1 && selected<=4 && selected!=*page) {
                *page=selected;
                sample.valid=0;
                started=now;
                memset(last,0,sizeof last);
                memset(records,0,sizeof records);
                chassis_step=0;
                chassis_due=now;
            }
        }
        sample.page=*page;
        int selected=-1;
        const uint64_t wanted=page_channels(*page);
        int read_wheels=!on_most && *page==0;
        uint64_t earliest=read_wheels ? chassis_due : UINT64_MAX, best=0;
        unsigned chassis=read_wheels && now>=chassis_due;
        if(chassis) best=1+now-chassis_due;
        for(unsigned i=0;i<COUNT(channels);++i) {
            const struct scalar *r=channels+i;
            if(!(wanted & BIT(r->channel)) || (on_most && r->target!=0x12)) continue;
            unsigned interval=page_interval(*page,r);
            uint64_t due=last[i]?last[i]+interval:started;
            if(due<earliest) earliest=due;
            if(now<due) continue;
            uint64_t score=1+now-due+(interval<r->interval?75:0);
            if(score>best) { selected=(int)i; chassis=0; best=score; }
        }
        if(!best) {
            unsigned wait=(unsigned)(earliest-now);
            poll(NULL,0,wait<20?(int)wait:20);
            continue;
        }
        if(chassis) {
            int n=query(link,0x29,0x22,chassis_step?0xdc97+chassis_step:0xf150,data);
            if(n<0) return -1;
            if(!chassis_step) {
                matched=n==3 && data[0]==0x0f && data[1]==0x25 && data[2]==0x10;
                if(!matched) {
                    sample.valid &= ~BIT(BRAKE);
                    for(unsigned i=0;i<4;++i) records[i].corner_bit=0;
                }
            } else {
                struct wheel_record *r=records+chassis_step-1;
                int pos=wheel(data,n,&r->psi,&r->celsius);
                unsigned bit=pos<0?0:1u<<pos;
                if(!bit || bit!=r->corner_bit) r->changed=0;
                if(bit) {
                    unsigned counter=data[10]*256u+data[11];
                    unsigned delta=(counter-r->counter)&65535;
                    if(data[17] || data[18] || data[20] || data[22]==7 || data[22]==255 || delta>=32768)
                        r->changed=0;
                    else if(bit==r->corner_bit && delta) r->changed=now;
                    r->counter=counter; r->received=now;
                }
                r->corner_bit=bit;
            }
            chassis_step=matched?(chassis_step+1)%5:0;
            chassis_due=now+(matched?200:10000);
        } else {
            const struct scalar *r=channels+selected;
            sample.valid &= ~BIT(r->channel);
            int n=query(link,r->target,r->service,r->id,data);
            if(n<0) return -1;
            double v;
            if(scalar_value(r,data,n,&v)) {
                put(&sample,r->channel,v);
                if(r->channel==SPEED) sample.speed_read=bd_mono_ms();
            }
            last[selected]=now;
        }
        sample.time=bd_mono_ms();
        for(unsigned i=0;i<COUNT(channels);++i) {
            unsigned ttl=channels[i].interval*3;
            if(sample.time-last[i]>(ttl<1800?1800:ttl)) sample.valid &= ~BIT(channels[i].channel);
        }
        update_wheels(&sample,records,sample.time);
        if(on_most) sample.recent_tires |= SNAPSHOT_DME_MOST;
        if(write(1,&sample,sizeof sample)!=sizeof sample) return 0;
        if(!reported) { trace_event("SupraLink snapshot published\n"); reported=1; }
    }
    return 0;
}
#ifdef SUPRALINK_INSTALLER_GATEWAY
static const char *installer_host(char host[16]) {
    FILE *file=fopen("/var/opt/hmi/data/ID5/Plugins/BoostDeck/gateway-ip.txt","rb");
    if(!file) return NULL;
    char text[20];
    unsigned char ip[4];
    size_t count=fread(text,1,sizeof text,file);
    fclose(file);
    if(count==sizeof text || !parse_installer_gateway(text,(unsigned)count,ip)) return NULL;
    snprintf(host,16,"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);
    return host;
}
#endif

int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--build-info")) {
        fputs("SupraLink page-scoped collector v1\n",stderr);
        return 0;
    }
#ifdef SUPRALINK_EMULATOR
    setenv("SOCK","/idrive",1);
#endif
    int parent=getppid();
    if(argc==2 && !strcmp(argv[1],"--factory-tires")) return run_factory_tires(parent);
    trace_event("SupraLink collector started\n");
    struct diag_link_cfg cfg={NULL,6801,DIAG_AUTO_RECOVER,DIAG_LOOP,"supralink",0};
#if defined(SUPRALINK_INSTALLER_GATEWAY)
    char host[16];
#elif defined(VEHICLE_GATEWAY_BYTES)
    char host[16];
    const unsigned char ip[]={VEHICLE_GATEWAY_BYTES};
    snprintf(host,sizeof host,"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);
    cfg.host=host;
#else
    cfg.port=46801;
#ifdef SUPRALINK_EMULATOR
    cfg.host="160.48.199.253";
#else
    cfg.host="127.0.0.1";
#endif
#endif
    unsigned page=0;
    struct diag_link link;
    int status=0;
    diag_link_signals();
    diag_link_init(&link,&cfg);
    while(diag_running && getppid()==parent) {
#ifdef SUPRALINK_INSTALLER_GATEWAY
        if(!link.cfg.host) link.cfg.host=installer_host(host);
#endif
        if(diag_link_up(&link)) {
            trace_event("SupraLink telemetry connected\n");
            int result=collect(&link,parent,&page);
            if(result==0) break;
            if(result==1) continue; /* switched to a verified HSFZ socket */
            if(diag_link_lost(&link)) { status=1; break; }
            diag_link_drop(&link);
        }
        if(diag_running) poll(NULL,0,500);
    }
    diag_link_close(&link);
    return status;
}
