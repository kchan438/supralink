#define _POSIX_C_SOURCE 200809L
#include "gauges.h"
#include "platform/diag_link.h"
#include "platform/diagnostic_lease.h"
#include "gauge_core.h"
#include <poll.h>
#include <stdlib.h>

/* Restrict each read to the existing SupraLink DME telemetry table. */
static const struct scalar *signal_for(unsigned ch) {
    for (unsigned i=0; i<sizeof channels/sizeof channels[0]; ++i)
        if (channels[i].channel==ch && channels[i].target==0x12 && channels[i].service==0x22)
            return &channels[i];
    return NULL;
}

static int sample(struct diag_link *link, const struct scalar *s, struct reading *out) {
    const unsigned char request[]={0x22, s->id>>8, s->id};
    const unsigned char prefix[]={0x62, request[1], request[2]};
    unsigned char reply[16];
    unsigned negative;
    const uint64_t started=bd_mono_ms();
    int n=diag_link_request(link,s->target,request,3,prefix,3,reply,sizeof reply,650,&negative);
    out->stamp=0;
    if (n>=3 && scalar_value(s,reply+3,n-3,&out->value)) out->stamp=started;
    return n!=-1;
}

int main(int argc, char **argv) {
    struct diag_link_cfg cfg={NULL,6801,DIAG_LOOP};
#ifdef ENTRY_LOOPBACK_TEST
    if (argc!=2) return 2;
    cfg.host="127.0.0.1";
    cfg.port=atoi(argv[1]);
    if (!cfg.port || cfg.port>65535) return 2;
#else
    struct in_addr addr;
    if (argc!=2 || inet_pton(AF_INET,argv[1],&addr)!=1 ||
        !gateway_address_ok(ntohl(addr.s_addr))) return 2;
    cfg.host=argv[1];
#endif
    const struct scalar *signals[GAUGE_COUNT];
    for (unsigned i=0; i<GAUGE_COUNT; ++i) {
        signals[i]=signal_for(gauges[i].channel);
        if (!signals[i]) return 2;
    }
    const pid_t parent=getppid();
    struct diag_link link;
    struct frame frame={0};
    uint64_t due[GAUGE_COUNT]={0};
    unsigned next=0;
    diag_link_signals();
    diag_link_init(&link,&cfg);
    while (parent>1 && diag_running && getppid()==parent) {
        if (!diag_link_up(&link)) { poll(NULL,0,50); continue; }
        const uint64_t now=bd_mono_ms();
        if (diag_link_should_yield(&link,now)) continue;
        unsigned i=0;
        for (; i<GAUGE_COUNT && now<due[next]; ++i) next=(next+1)%GAUGE_COUNT;
        if (i==GAUGE_COUNT) { poll(NULL,0,10); continue; }
        const unsigned slot=next;
        next=(next+1)%GAUGE_COUNT;
        due[slot]=now+signals[slot]->interval;
        if (!sample(&link,signals[slot],&frame.samples[slot])) {
            diag_link_drop(&link);
            memset(&frame,0,sizeof frame);
        }
        if (write(STDOUT_FILENO,&frame,sizeof frame)!=sizeof frame) break;
    }
    diag_link_close(&link);
    return 0;
}
