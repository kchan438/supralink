/* Fixed-size commands on stdin, length-delimited replies on stdout. No shell or HSFZ commands. */
#define _POSIX_C_SOURCE 200809L
#include "diag_link.h"
#include "gauge_core.h"
#include "most/most_link.h"
#include "most/dsi_client.h"
#include <errno.h>
#include <stdio.h>
#include <unistd.h>

static int allowed(const unsigned char *key) {
    static const unsigned keys[] = {
#include "requests.inc"
    };
    unsigned id = key[0]*65536u + key[1]*256u + key[2];
    if (key[0]!=0x22 && (key[0]!=1 || key[1])) return 0;
    for (unsigned i=0; i<sizeof(keys)/sizeof(keys[0]); ++i)
        if (keys[i]==id) return 1;
    return 0;
}

static int serve(struct diag_link *link) {
    for (unsigned count=0; diag_running; ++count) {
        unsigned char key[3], frame[7+MOST_INNER_MAX];
        unsigned pos=0;
        diag_link_tick(link);
        while (pos<3) {
            ssize_t n=read(0,key+pos,3-pos);
            if (n<0 && errno==EINTR && diag_running) continue;
            if (n<=0) return n==0 && !pos ? 0 : 2;
            pos+=(unsigned)n;
        }
        if (!allowed(key) || count>=600 || !diag_running) return 2;
        if (key[0]==1) key[1]=key[2];
        size_t n=0;
        uint64_t start=bd_mono_ms();
        enum most_rc rc=most_request_wait(MOST_ECU_DME,key,key[0]==1?2:3,
                                         frame+7,MOST_INNER_MAX,&n,2000);
        unsigned ms=(unsigned)(bd_mono_ms()-start);
        if (rc!=MOST_REPLY) n=0;
        frame[0]=rc==MOST_REPLY ? 0 : rc==MOST_TIMEOUT ? 1 : rc==MOST_NOROUTE ? 2 : 3;
        frame[1]=n>>8; frame[2]=n;
        for (unsigned i=0; i<4; ++i) frame[3+i]=(unsigned char)(ms>>(24-8*i));
        for (pos=0; pos<7+n;) {
            ssize_t sent=write(1,frame+pos,7+n-pos);
            if (sent<=0) return 3;
            pos+=(unsigned)sent;
        }
        if (rc==MOST_CLOSED) return 4;
    }
    return 0;
}

int main(void) {
    struct diag_link link;
    struct diag_link_cfg cfg={NULL,0,DIAG_MOST,DIAG_ONESHOT,"slscan",0};
    most_log_level(MOST_LOG_W); /* Transport status and rejected sends, without raw DSI traffic. */
    diag_link_signals();
    diag_link_init(&link,&cfg);
    int result=1;
    if (!diag_link_reserve_oneshot(&link))
        fputs("Diagnostics busy. Close the dashboard and other diagnostic tools.\n",stderr);
    else if (diag_link_up(&link) && diag_link_on_most(&link))
        result=serve(&link);
    diag_link_close(&link);
    return result;
}
