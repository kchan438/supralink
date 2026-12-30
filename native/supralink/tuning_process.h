#ifndef SUPRALINK_TUNING_PROCESS_H
#define SUPRALINK_TUNING_PROCESS_H
#include "worker_process.h"
#include "guest_io.h"

namespace tuning {
// One pipe, one child, no queued requests. The originating RHMI state
// owns the lease wait. A canceled write may already have reached the DME.
struct Process {
    int pid, input;
    unsigned source, used;
    uint64_t started;
    char line[512];
    bool canceled, most;
    Process():pid(-1),input(-1),source(0),used(0),started(0),canceled(false),most(false) {}
    bool busy() const { return input>=0 || pid>0; }
    void attach(int child,int fd,unsigned state,uint64_t now) {
        pid=child; input=fd; source=state; started=now; used=0; canceled=most=false;
    }
    void reap() {
        if(worker_process::finished(pid)) pid=-1;
    }
    void cancel(unsigned state) {
        if(input<0 || state!=source || canceled) return;
        reap();
        if(pid>0) kill(pid,15);
        canceled=true;
    }
    bool complete(uint64_t now) {
        reap();
        if(input<0) return false;
        bool ended=false;
        for(unsigned i=0;i<4 && used<sizeof line-1;++i) {
            pollfd f={input,1,0};
            if(poll(&f,1,0)<=0) break;
            const int n=read(input,line+used,sizeof line-1-used);
            if(n<=0) { ended=true; if(n<0) used=0; break; }
            used+=n;
            // The worker can deliver its route in fragments or alongside the result.
            if(!most && used>=5 && line[0]=='M' && line[1]=='O' && line[2]=='S' &&
               line[3]=='T' && line[4]=='\n') {
                most=true;
                used-=5;
                for(unsigned j=0;j<used;++j) line[j]=line[j+5];
            }
        }
        const bool timeout=!ended && now>=started && now-started>90000;
        if(!ended && !timeout && !canceled && used<sizeof line-1) return false;
        if(!ended) cancel(source);
        if(canceled) used=0;
        close(input); input=-1;
        while(used && (line[used-1]=='\n' || line[used-1]=='\r')) --used;
        line[used]=0;
        if(!used) snprintf(line,sizeof line,"%s",timeout?"Timed out. Result unknown.":"Result unknown. Check vehicle.");
        return true;
    }
};
}
#endif
