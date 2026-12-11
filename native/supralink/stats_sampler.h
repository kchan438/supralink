#ifndef SUPRALINK_STATS_SAMPLER_H
#define SUPRALINK_STATS_SAMPLER_H
// The Head unit stats sampler: one thread of the HMI process, started while
// the page is on screen and stopped when it leaves. It reads only standard
// QNX interfaces, each checked on T24081I in the emulator:
//   CPU busy    idle time of the procnto idle threads, ClockId(1,1..cores)
//   workers     process CPU time, ClockId(pid,0), and /proc/<pid>/as size
//   HMI         CLOCK_PROCESS_CPUTIME_ID and /proc/<own pid>/as
//   memory      free bytes as the size of /proc, RAM from the system page
//   uptime      CLOCK_MONOTONIC, which starts at boot
//   storage     statvfs() on the app folder, mount by filesystem id
//   network     getifaddrs() and the route table via sysctl(NET_RT_DUMP)
//   ENET target the files and default the collector reads (installer_gateway.h)
// It sends no ECU request and starts no process. The dispatcher reads its
// latest sample through a sequence lock; nothing else is shared.
// Include after plugin.cpp declares clock_gettime, timespec32 and pthreads.
#include "head_unit_stats.h"
#include "app_identity.h"
#include "installer_gateway.h"
extern "C" {
int ClockId(int,int);
int stat(const char*,void*), statvfs(const char*,void*);
char *realpath(const char*,char*);
int getpid(void), usleep(unsigned);
int getifaddrs(hustats::InterfaceAddress**);
void freeifaddrs(hustats::InterfaceAddress*);
int sysctl(int*,unsigned,void*,__SIZE_TYPE__*,void*,__SIZE_TYPE__);
extern const unsigned char *_syspage_ptr;
}
namespace hustats {
enum { CLOCK_MONOTONIC=2, CLOCK_PROCESS_CPUTIME_ID=3, PROCNTO=1 };
inline bool nanoseconds(int clock,uint64_t& ns) {
    timespec32 t;
    if(clock==-1 || clock_gettime(clock,&t) || t.sec<0) return false;
    ns=uint64_t(unsigned(t.sec))*1000000000u+unsigned(t.nsec);
    return true;
}
inline unsigned onlineCpus() {
    uint64_t ram; unsigned cpus;
    return systemPage(_syspage_ptr,ram,cpus)?cpus:1;
}
// st_size of struct stat is a 64-bit word at offset 8.
inline bool fileSize(const char* path,uint64_t& size) {
    unsigned char st[256];
    if(stat(path,st)) return false;
    size=u64(st+8);
    return true;
}
// struct statvfs: f_bsize, f_frsize, then 64-bit f_blocks, f_bfree,
// f_bavail; f_fsid at 56 and f_basetype at 60.
struct Volume { uint64_t total, available; unsigned id; char type[NAME]; };
inline bool volume(const char* path,Volume& v) {
    unsigned char st[256];
    if(statvfs(path,st)) return false;
    const uint64_t unit=u32(st+4)?u32(st+4):u32(st);
    v.total=u64(st+8)*unit; v.available=u64(st+24)*unit; v.id=u32(st+56);
    copyName(v.type,NAME,reinterpret_cast<const char*>(st+60),NAME);
    return true;
}
inline bool volumeId(const char* path,unsigned& id) {
    Volume v;
    if(!volume(path,v)) return false;
    id=v.id;
    return true;
}
// The collector's ENET target (collector.c read_gateway and installer_host):
// SupraLink's own gateway-ip.txt, then the one iDriveDeck shares under ID5,
// then the installer default. Same reader, same parser.
inline bool readGateway(const char* path,unsigned char ip[4]) {
    File* f=fopen(path,"rb");
    if(!f) return false;
    char text[20];
    const unsigned count=fread(text,1,sizeof text,f);
    fclose(f);
    return count<sizeof text && parse_installer_gateway(text,count,ip);
}

class Sampler {
    struct Shared {
        unsigned sequence;          // odd while the thread writes sample
        Sample sample;
        int stop, done;
        int pids[2];                // collector, tire reader; -1 when not running
        // Owned by the thread.
        Sample next;
        uint64_t idle, at, cpu[WORKERS];
        int seen[WORKERS];
        unsigned cpus;
        char real[1024];
        unsigned char routes[16384];
    } shared;
    int thread;
    bool running;
    uint64_t retryAt;
    static void publish(Shared& s) {
        const unsigned start=__atomic_load_n(&s.sequence,__ATOMIC_RELAXED);
        __atomic_store_n(&s.sequence,start+1,__ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        s.next.serial=s.sample.serial+1;
        memcpy(&s.sample,&s.next,sizeof s.sample);
        __atomic_store_n(&s.sequence,start+2,__ATOMIC_RELEASE);
    }
    // id tells processes apart: a restarted worker starts its measure again.
    static void usage(Shared& s,unsigned w,int clock,const char* space,uint64_t elapsed,int id) {
        Usage& u=s.next.usage[w];
        uint64_t cpu;
        u.running=nanoseconds(clock,cpu);
        u.cpu=u.space=false;
        if(!u.running) { s.seen[w]=0; return; }
        if(s.seen[w]==id && elapsed && cpu>=s.cpu[w]) {
            u.cpu=true;
            u.cpuTenths=unsigned((cpu-s.cpu[w])*1000/(elapsed*s.cpus));
        }
        s.seen[w]=id; s.cpu[w]=cpu;
        u.space=fileSize(space,u.bytes);
    }
    static void collect(Shared& s) {
        Sample& n=s.next;
        uint64_t now;
        if(!nanoseconds(CLOCK_MONOTONIC,now)) return;
        n.time=now/1000000; n.uptime=n.time;
        n.valid=UPTIME;
        const uint64_t elapsed=s.at && now>s.at ? now-s.at : 0;
        // CPU busy: 1 - idle time / (elapsed time x cores).
        uint64_t idle=0, one;
        bool idleOk=true;
        for(unsigned c=1;c<=s.cpus && idleOk;++c) {
            idleOk=nanoseconds(ClockId(PROCNTO,int(c)),one);
            idle+=one;
        }
        if(idleOk && elapsed && s.idle && idle>=s.idle) {
            const uint64_t span=elapsed*s.cpus, quiet=idle-s.idle;
            n.cpuTenths=quiet>=span?0:unsigned((span-quiet)*1000/span);
            n.valid|=CPU;
        }
        s.idle=idleOk?idle:0;
        char path[32];
        for(unsigned w=0;w<HMI;++w) {
            const int pid=__atomic_load_n(&s.pids[w],__ATOMIC_ACQUIRE);
            if(pid<=0) { n.usage[w].running=false; s.seen[w]=0; continue; }
            snprintf(path,sizeof path,"/proc/%d/as",pid);
            usage(s,w,ClockId(pid,0),path,elapsed,pid);
        }
        snprintf(path,sizeof path,"/proc/%d/as",getpid());
        usage(s,HMI,CLOCK_PROCESS_CPUTIME_ID,path,elapsed,1);
        s.at=now;
        if(fileSize("/proc",n.memoryFree)) n.valid|=MEMORY_FREE;
        unsigned cpus;
        if(systemPage(_syspage_ptr,n.memoryTotal,cpus)) n.valid|=MEMORY_TOTAL;
        Volume v;
        if(s.real[0] && volume(s.real,v)) {
            n.diskTotal=v.total; n.diskAvailable=v.available; n.valid|=DISK;
            if(n.volume[0]) n.valid|=VOLUME;
        }
        InterfaceAddress* list=0;
        if(!getifaddrs(&list)) {
            collectAddresses(list,n);
            freeifaddrs(list);
        }
        // CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_DUMP, 0
        int name[]={4,17,0,2,1,0};
        __SIZE_TYPE__ size=0;
        if(!sysctl(name,6,0,&size,0,0) && size<=sizeof s.routes) {
            size=sizeof s.routes;
            if(!sysctl(name,6,s.routes,&size,0,0)) {
                Route r;
                n.defaultRoute=defaultRoute(s.routes,unsigned(size),r);
                if(n.defaultRoute) {
                    memcpy(n.gateway,r.gateway,4);
                    copyName(n.routeInterface,NAME,r.interfaceName,NAME);
                    if(!n.routeInterface[0]) snprintf(n.routeInterface,NAME,"#%u",r.index);
                }
                n.valid|=ROUTES;
            }
        }
    }
    // Once per start: the volume holding the app and the ENET target.
    static void prepare(Shared& s) {
        memset(&s.next,0,sizeof s.next);
        s.idle=s.at=0;
        for(unsigned w=0;w<WORKERS;++w) s.seen[w]=0;
        s.cpus=onlineCpus();
        if(!realpath(SUPRALINK_APP_DIR,s.real)) s.real[0]=0;
        Volume v;
        if(s.real[0] && mountPoint(s.real,volumeId,s.next.volume,sizeof s.next.volume) && volume(s.real,v))
            copyName(s.next.volumeType,NAME,v.type,NAME);
        static const char* const files[]={SUPRALINK_APP_DIR "gateway-ip.txt","/var/opt/hmi/data/ID5/gateway-ip.txt"};
        unsigned char ip[4];
        for(unsigned i=0;i<2 && !s.next.enetConfigured;++i)
            if(readGateway(files[i],ip)) { address(s.next.enet,sizeof s.next.enet,ip); s.next.enetConfigured=true; }
        if(!s.next.enetConfigured) snprintf(s.next.enet,sizeof s.next.enet,"%s",SUPRALINK_DEFAULT_GATEWAY);
    }
    static void* run(void* context) {
        Shared& s=*static_cast<Shared*>(context);
        prepare(s);
        for(unsigned round=0;!__atomic_load_n(&s.stop,__ATOMIC_ACQUIRE);++round) {
            collect(s);
            s.next.valid|=ENET;
            publish(s);
            // The first CPU figures after one second, then every two.
            for(unsigned i=0;i<(round?40u:20u) && !__atomic_load_n(&s.stop,__ATOMIC_ACQUIRE);++i) usleep(50000);
        }
        __atomic_store_n(&s.done,1,__ATOMIC_RELEASE);
        return 0;
    }
public:
    Sampler():thread(0),running(false),retryAt(0) {
        memset(&shared,0,sizeof shared);
        shared.pids[0]=shared.pids[1]=-1;
    }
    ~Sampler() { finalize(); }
    // Called on the dispatcher's poll: run while wanted, collect a finished thread.
    void service(bool want,int collector,int tires,uint64_t now) {
        __atomic_store_n(&shared.pids[COLLECTOR],collector,__ATOMIC_RELEASE);
        __atomic_store_n(&shared.pids[TIRES],tires,__ATOMIC_RELEASE);
        if(running && __atomic_load_n(&shared.done,__ATOMIC_ACQUIRE)) {
            pthread_join(thread,0); running=false;
        }
        if(running) {
            // A stop the thread has not seen yet is simply withdrawn.
            __atomic_store_n(&shared.stop,want?0:1,__ATOMIC_RELEASE);
            return;
        }
        if(!want || now<retryAt) return;
        __atomic_store_n(&shared.stop,0,__ATOMIC_RELAXED);
        __atomic_store_n(&shared.done,0,__ATOMIC_RELAXED);
        running=pthread_create(&thread,0,run,&shared)==0;
        if(!running) retryAt=now+2000;
    }
    // The latest sample if it is newer than serial.
    bool latest(Sample& out,unsigned& serial) {
        for(unsigned attempt=0;attempt<4;++attempt) {
            const unsigned before=__atomic_load_n(&shared.sequence,__ATOMIC_ACQUIRE);
            if(before&1) continue;
            if(shared.sample.serial==serial) return false;
            memcpy(&out,&shared.sample,sizeof out);
            __atomic_thread_fence(__ATOMIC_ACQUIRE);
            if(__atomic_load_n(&shared.sequence,__ATOMIC_RELAXED)==before) {
                serial=out.serial;
                return true;
            }
        }
        return false;
    }
    unsigned serial() const { return __atomic_load_n(&shared.sample.serial,__ATOMIC_RELAXED); }
    // Before the plugin goes: the thread leaves within one 50 ms pause.
    void finalize() {
        if(!running) return;
        __atomic_store_n(&shared.stop,1,__ATOMIC_RELEASE);
        for(unsigned i=0;i<200 && !__atomic_load_n(&shared.done,__ATOMIC_ACQUIRE);++i) usleep(10000);
        pthread_join(thread,0);
        running=false;
    }
};
}
#endif
