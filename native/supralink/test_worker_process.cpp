#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include "worker_process.h"

static void checkWorker(void (*disposition)(int)) {
    assert(signal(SIGCHLD,disposition)!=SIG_ERR);
    int stop[2];
    assert(pipe(stop)==0);
    const int pid=fork();
    assert(pid>=0);
    if(!pid) {
        close(stop[1]);
        char command;
        _exit(read(stop[0],&command,1)==0 ? 0 : 1);
    }
    close(stop[0]);
    assert(!worker_process::finished(pid));
    close(stop[1]);
    for(unsigned attempt=0;attempt<200;++attempt) {
        if(worker_process::finished(pid)) return;
        usleep(10000);
    }
    assert(!"Terminated worker PID continued to block restart");
}

int main() {
    // A live process outside our child set gives ECHILD on waitpid.
    assert(!worker_process::finished(getpid()));
    checkWorker(SIG_DFL);
    checkWorker(SIG_IGN);
    puts("PASS: running, normally reaped and automatically reaped worker lifecycles");
}
