/* Run the production scheduler with a deterministic clock and one successful
 * DME reply per request. Simulated time advances only at waits and exchanges. */
#define _POSIX_C_SOURCE 200809L
#define main collector_main
#define poll fixture_poll
#define write fixture_write
#define read fixture_read
#include "collector.c"
#undef main
#undef poll
#undef write
#undef read

#include <assert.h>

enum { START_MS=100000, RUN_MS=3600000 };
static uint64_t clock_ms=START_MS;
static unsigned reply_ms, switch_ms, next_page;
static int stream_frames, selected;
volatile sig_atomic_t diag_running=1;

uint64_t bd_mono_ms(void) { return clock_ms; }
int fixture_poll(struct pollfd *fds,nfds_t count,int timeout) {
    if(count && stream_frames && !selected && clock_ms-START_MS>=switch_ms) {
        fds->revents=POLLIN;
        return 1;
    }
    clock_ms+=timeout;
    return 0;
}
ssize_t fixture_read(int fd,void *data,size_t size) {
    assert(fd==0 && size==1 && !selected);
    *(unsigned char*)data=(unsigned char)next_page;
    selected=1;
    return 1;
}
ssize_t fixture_write(int fd,const void *data,size_t size) {
    const struct snapshot *s=data;
    assert(fd==1 && size==sizeof *s);
    if(stream_frames) {
        assert(fwrite(s,size,1,stdout)==1);
        if(clock_ms-START_MS>=switch_ms+30000) diag_running=0;
        return size;
    }
    printf("%llu %llu %llu\n",(unsigned long long)(s->time-START_MS),
           (unsigned long long)s->updated,(unsigned long long)s->valid);
    if(clock_ms-START_MS>=RUN_MS) diag_running=0;
    return size;
}
void diag_link_tick(struct diag_link *link) { (void)link; }
int diag_link_on_most(const struct diag_link *link) { return link->on_most; }
int diag_link_request(struct diag_link *link,unsigned ecu,const unsigned char *req,unsigned size,
                      const unsigned char *prefix,unsigned prefix_size,unsigned char *reply,
                      unsigned capacity,unsigned timeout,unsigned *negative) {
    (void)link; (void)timeout; *negative=0;
    assert(ecu==0x12 && size==3 && req[0]==0x22 && prefix_size==3);
    for(unsigned i=0;i<COUNT(channels);++i) {
        const struct scalar *r=&channels[i];
        if(r->id!=256u*req[1]+req[2]) continue;
        assert(capacity>=3+r->bytes);
        memcpy(reply,prefix,3);
        memset(reply+3,0,r->bytes);
        if(r->channel==AFR) reply[3]=0x10;
        if(r->channel==COOLANT) reply[3]=0x0e;
        clock_ms+=reply_ms;
        return 3+r->bytes;
    }
    abort();
}
void diag_link_init(struct diag_link *link,const struct diag_link_cfg *cfg) {
    (void)link; (void)cfg; abort();
}
int diag_link_try_most(struct diag_link *link) { (void)link; abort(); }
void diag_link_drop(struct diag_link *link) { (void)link; abort(); }
int diag_hsfz_exchange(int fd,unsigned ecu,const unsigned char *req,unsigned n,
                       const unsigned char *prefix,unsigned pn,unsigned char *reply,
                       unsigned cap,unsigned timeout,unsigned *negative) {
    (void)fd; (void)ecu; (void)req; (void)n; (void)prefix; (void)pn;
    (void)reply; (void)cap; (void)timeout; (void)negative; abort();
}

int main(int argc,char **argv) {
    if(argc!=3 && argc!=5) return 2;
    if(argc==5) {
        stream_frames=1;
        next_page=(unsigned)atoi(argv[3]);
        switch_ms=(unsigned)atoi(argv[4]);
    }
    struct page_subscription page={0};
    page.page=(unsigned)atoi(argv[1]);
    reply_ms=(unsigned)atoi(argv[2]);
    if(page.page>LAST_PAGE || !reply_ms) return 2;
    /* Write the visible channel definitions for the same code revision. */
    for(unsigned i=0;i<COUNT(channels);++i) {
        const struct scalar *r=&channels[i];
        if(!stream_frames && (page_channels(page.page)&BIT(r->channel)) && r->target==0x12)
            printf("D %u %04X %u\n",r->channel,r->id,page_interval(page.page,r,0)*
                   cooling_interval_scale(page.page,r->channel,1));
    }
    struct diag_link link={0};
    link.on_most=1;
    struct most_probe probe={0};
    unsigned disabled=0;
    uint64_t retry=0;
    return collect(&link,getppid(),&page,1,&disabled,&probe,&retry);
}
