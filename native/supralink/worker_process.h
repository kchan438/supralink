#ifndef SUPRALINK_WORKER_PROCESS_H
#define SUPRALINK_WORKER_PROCESS_H

#if __STDC_HOSTED__
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#else
extern "C" int kill(int,int),waitpid(int,int*,int);
extern "C" int* __get_errno_ptr(void);
#endif

namespace worker_process {
#if __STDC_HOSTED__
enum { NoHang=WNOHANG, NoChild=ECHILD, NoProcess=ESRCH };
inline int lastError() { return errno; }
#else
// QNX Neutrino libc ABI used by the freestanding dashboard build.
enum { NoHang=0x0040, NoChild=10, NoProcess=3 };
inline int lastError() { return *__get_errno_ptr(); }
#endif

inline bool finished(int pid) {
    if(pid<=0) return false;
    const int result=waitpid(pid,0,NoHang);
    if(result==pid) return true;
    // The hosting HMI can reap the process before the plugin gets its status.
    // Confirm the PID is gone before allowing a replacement worker.
    if(result<0 && lastError()==NoChild)
        return kill(pid,0)<0 && lastError()==NoProcess;
    return false;
}
}
#endif
