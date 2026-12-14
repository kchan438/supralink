#ifndef SUPRALINK_HEAD_UNIT_STATS_H
#define SUPRALINK_HEAD_UNIT_STATS_H
#include "page_list.h"
#include "guest_io.h"
extern "C" {
int snprintf(char*,__SIZE_TYPE__,const char*,...);
void *memset(void*,int,__SIZE_TYPE__);
void *memcpy(void*,const void*,__SIZE_TYPE__);
}

// Options > Developers options > Show head unit stats, off by default,
// appends the Head unit stats page after every other dashboard page. Its
// readings come from standard QNX interfaces only (stats_sampler.h): no ECU
// request, no firmware library and no helper process. This header holds the
// option, the page list and the parsing and formatting, which the host tests
// cover.
namespace hustats {
const unsigned Default=0;
// The last page of the list when shown (page_list.h).
enum { STATS_PAGE=pagelist::STATS_PAGE, MAX_TABS=pagelist::MAX_TABS };
inline unsigned& current() {
    static unsigned on=Default;
    return on;
}
inline bool shown() { return current()!=0; }

// The setting is one 32-bit word, 0 or 1, in its own file (as Peak markers).
#if __STDC_HOSTED__
typedef FILE File;
#else
typedef void File;
#endif
inline unsigned load(const char* path) {
    File* f=fopen(path,"rb");
    if(!f) return Default;
    unsigned on=Default;
    char extra;
    const bool whole=fread(&on,1,sizeof on,f)==sizeof on && !fread(&extra,1,1,f);
    fclose(f);
    return whole && on<=1?on:Default;
}
inline bool save(const char* path,const char* temporary,unsigned on) {
    if(on>1) return false;
    File* f=fopen(temporary,"wb");
    if(!f) return false;
    const bool written=fwrite(&on,sizeof on,1,f)==1;
    return fclose(f)==0 && written && rename(temporary,path)==0;
}

// --- One sample -------------------------------------------------------------
enum { NAME=16, ADDRESSES=4 };
enum Worker { COLLECTOR, TIRES, HMI, WORKERS };
enum Field { CPU=1, MEMORY_FREE=2, MEMORY_TOTAL=4, UPTIME=8, DISK=16, VOLUME=32,
             INTERFACES=64, ROUTES=128, ENET=256 };
// flags are the interface flags: IFF_UP 1, IFF_RUNNING 0x40 (the link is up).
struct Address { char name[NAME]; unsigned char ip[4]; unsigned prefix, flags; };
enum { IFF_UP=1, IFF_RUNNING=0x40 };
// CPU in tenths of a percent of all online cores; bytes of address space.
struct Usage { bool running, cpu, space, cpuUnavailable; unsigned cpuTenths; uint64_t bytes; };
struct Sample {
    uint64_t time;            // monotonic ms
    unsigned valid;           // Field bits
    unsigned cpuTenths;       // CPU busy
    bool cpuUnavailable;
    uint64_t memoryTotal, memoryFree, uptime;
    uint64_t diskTotal, diskAvailable;
    char volume[40], volumeType[NAME];
    Address addresses[ADDRESSES];
    unsigned addressCount, moreAddresses;
    bool defaultRoute;
    unsigned char gateway[4];
    char routeInterface[NAME];
    char enet[16];
    bool enetConfigured;
    Usage usage[WORKERS];
};

struct CpuWindow {
    int seen;
    uint64_t previous;
    void observe(Usage& u,int id,bool readable,uint64_t cpu,uint64_t elapsed,unsigned cpus) {
        u.running=id>0;
        u.cpuUnavailable=!readable;
        u.cpu=false;
        if(!u.running || !readable) { seen=0; return; }
        if(seen==id && elapsed && cpus && cpu>=previous) {
            u.cpu=true;
            u.cpuTenths=unsigned((cpu-previous)*1000/(elapsed*cpus));
        }
        seen=id; previous=cpu;
    }
};

inline void measureIdle(Sample& n,uint64_t& previous,uint64_t elapsed,unsigned cpus,
                        bool (*readIdle)(unsigned,uint64_t&)) {
    n.valid&=~CPU;
    n.cpuUnavailable=false;
    uint64_t idle=0;
    for(unsigned c=1;c<=cpus;++c) {
        uint64_t one;
        if(!readIdle(c,one)) {
            n.cpuUnavailable=true;
            previous=0;
            return;
        }
        idle+=one;
    }
    if(cpus && elapsed && previous && idle>=previous) {
        const uint64_t span=elapsed*cpus, quiet=idle-previous;
        n.cpuTenths=quiet>=span?0:unsigned((span-quiet)*1000/span);
        n.valid|=CPU;
    }
    previous=idle;
}

// Neither side waits for a copy in progress. The HMI retries next poll and
// retains its last complete sample. The serial is separate so opening the
// page can read it without touching the buffer during a write.
struct SampleExchange {
    unsigned busy, published;
    Sample sample;
    bool tryLock() { return __atomic_exchange_n(&busy,1u,__ATOMIC_ACQUIRE)==0; }
    void unlock() { __atomic_store_n(&busy,0u,__ATOMIC_RELEASE); }
    unsigned serial() const { return __atomic_load_n(&published,__ATOMIC_ACQUIRE); }
    void publish(const Sample& next) {
        if(!tryLock()) return;
        memcpy(&sample,&next,sizeof sample);
        __atomic_store_n(&published,serial()+1,__ATOMIC_RELEASE);
        unlock();
    }
    bool latest(Sample& out,unsigned& last) {
        if(serial()==last || !tryLock()) return false;
        memcpy(&out,&sample,sizeof out);
        last=serial();
        unlock();
        return true;
    }
};

// The HMI's CPU use on another dashboard page, for the page's estimate of the
// dashboard's share. A window runs 2 s on one page. The first window after a
// page change holds the change itself and is not used; leaving the page, the
// dashboard or its focus ends the window (restart).
struct Baseline {
    int page, measuredPage;
    uint64_t since, cpuAt;
    unsigned tenths;
    bool settled;
    Baseline():page(-1),measuredPage(-1),since(0),cpuAt(0),tenths(0),settled(false) {}
    void restart() { page=-1; }
    // One clock read per window: the caller reads the HMI's CPU time only then.
    bool due(int current,uint64_t now) const { return page!=current || now-since>=2000; }
    void observe(int current,uint64_t now,uint64_t cpuNs,unsigned cpus) {   // now: monotonic ms
        const bool same=page==current;
        if(same && settled && now>since && cpuNs>=cpuAt && cpus) {
            tenths=unsigned((cpuNs-cpuAt)/((now-since)*1000*cpus));
            measuredPage=page;
        }
        settled=same;
        page=current; since=now; cpuAt=cpuNs;
    }
};

inline void copyName(char* to,unsigned size,const char* from,unsigned length) {
    unsigned n=0;
    for(;n+1<size && n<length && from[n];++n) to[n]=from[n];
    to[n]=0;
}
inline bool samePrefix(const char* a,const char* b,unsigned n) {
    for(unsigned i=0;i<n;++i) if(a[i]!=b[i]) return false;
    return true;
}
inline unsigned u16(const unsigned char* p) { return p[0]|unsigned(p[1])<<8; }
inline unsigned u32(const unsigned char* p) { return u16(p)|u16(p+2)<<16; }
inline uint64_t u64(const unsigned char* p) { return u32(p)|uint64_t(u32(p+4))<<32; }

// --- System page --------------------------------------------------------------
// QNX startup writes the system page: a header of (offset,size) pairs, the
// address-space list (32-byte entries: start, end, owner, name, attributes)
// at pair 1 and the string table at pair 10. The RAM is the sum of the
// entries named "ram"; on T24081I that matches pidin info.
inline bool systemPage(const unsigned char* page,uint64_t& ram,unsigned& cpus) {
    if(!page) return false;
    const unsigned total=u16(page+2);
    if(total<8+4*11) return false;
    cpus=u16(page+6);
    const unsigned spaces=u16(page+8+4), spacesSize=u16(page+8+4+2);
    const unsigned strings=u16(page+8+40), stringsSize=u16(page+8+40+2);
    if(!cpus || cpus>16 || spaces+spacesSize>total || strings+stringsSize>total || spacesSize%32) return false;
    ram=0;
    for(unsigned e=spaces;e<spaces+spacesSize;e+=32) {
        const unsigned name=u16(page+e+18);
        if(name+4>stringsSize) continue;
        const char* s=reinterpret_cast<const char*>(page+strings+name);
        if(samePrefix(s,"ram",4)) {
            const uint64_t start=u64(page+e), end=u64(page+e+8);
            if(end>start) ram+=end-start+1;
        }
    }
    return ram!=0;
}

// --- Interfaces -----------------------------------------------------------------
// struct ifaddrs from getifaddrs(), in the order libsocket declares it.
struct InterfaceAddress {
    InterfaceAddress* next;
    char* name;
    unsigned flags;
    unsigned char *addr, *netmask;
    void *dstaddr, *data;
};
enum { FAMILY_INET=2, FAMILY_LINK=18 };
// Masks come shortened to their last non-zero byte (sa_len 5 for /8).
inline unsigned prefixLength(const unsigned char* mask) {
    if(!mask) return 32;
    const unsigned length=mask[0];
    unsigned bits=0;
    for(unsigned i=4;i<8 && i<length;++i)
        for(unsigned b=0x80;b && (mask[i]&b);b>>=1) ++bits;
    return bits;
}
// IPv4 addresses outside 127/8, in interface order; the rest are counted.
inline void collectAddresses(const InterfaceAddress* list,Sample& s) {
    s.addressCount=s.moreAddresses=0;
    for(const InterfaceAddress* a=list;a;a=a->next) {
        if(!a->addr || !a->name || a->addr[0]<8 || a->addr[1]!=FAMILY_INET || a->addr[4]==127) continue;
        if(s.addressCount==ADDRESSES) { ++s.moreAddresses; continue; }
        Address& out=s.addresses[s.addressCount++];
        copyName(out.name,sizeof out.name,a->name,NAME);
        for(unsigned i=0;i<4;++i) out.ip[i]=a->addr[4+i];
        out.prefix=prefixLength(a->netmask);
        out.flags=a->flags;
    }
    s.valid|=INTERFACES;
}

// --- Routes ---------------------------------------------------------------------
// sysctl {CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_DUMP, 0} returns rt_msghdr
// records (76 bytes, version 3) each followed by the sockaddrs named in
// rtm_addrs, every one rounded up to 4 bytes. The default route has
// RTF_UP|RTF_GATEWAY, destination 0.0.0.0 and an empty or absent mask.
enum { RT_HEADER=76, RT_VERSION=3, RTF_UP=1, RTF_GATEWAY=2, RTF_HOST=4,
       RTA_DST=1, RTA_GATEWAY=2, RTA_NETMASK=4, RTA_IFP=16 };
struct Route { unsigned char gateway[4]; char interfaceName[NAME]; unsigned index; };
inline bool defaultRoute(const unsigned char* dump,unsigned size,Route& route) {
    for(unsigned at=0;at+RT_HEADER<=size;) {
        const unsigned char* m=dump+at;
        const unsigned length=u16(m);
        if(length<RT_HEADER || at+length>size) return false;
        at+=length;
        const unsigned flags=u32(m+8), present=u32(m+12);
        if(m[2]!=RT_VERSION || (flags&(RTF_UP|RTF_GATEWAY|RTF_HOST))!=(RTF_UP|RTF_GATEWAY)) continue;
        const unsigned char *dst=0,*gateway=0,*mask=0,*link=0;
        unsigned offset=RT_HEADER;
        for(unsigned bit=1;bit<=128;bit<<=1) {
            if(!(present&bit)) continue;
            if(offset>=length) return false;
            const unsigned char* sa=m+offset;
            const unsigned saLength=sa[0];
            const unsigned stride=saLength?((saLength+3)&~3u):4;
            if(stride>length-offset) return false;
            if(bit==RTA_DST) dst=sa;
            if(bit==RTA_GATEWAY) gateway=sa;
            if(bit==RTA_NETMASK) mask=sa;
            if(bit==RTA_IFP) link=sa;
            offset+=stride;
        }
        if(!dst || dst[0]<8 || dst[1]!=FAMILY_INET || u32(dst+4)) continue;
        if(mask && prefixLength(mask)) continue;
        if(!gateway || gateway[0]<8 || gateway[1]!=FAMILY_INET) continue;
        for(unsigned i=0;i<4;++i) route.gateway[i]=gateway[4+i];
        route.index=u16(m+4);
        route.interfaceName[0]=0;
        // sockaddr_dl: length, family, index, type, name length, then the name.
        if(link && link[0]>=8 && link[1]==FAMILY_LINK && 8u+link[5]<=link[0])
            copyName(route.interfaceName,NAME,reinterpret_cast<const char*>(link+8),link[5]);
        return true;
    }
    return false;
}

// --- Storage ----------------------------------------------------------------------
// The volume is the shortest prefix of the app's resolved path on the same
// filesystem; "/" and "/fs" report no filesystem of their own on T24081I.
typedef bool (*FilesystemId)(const char* path,unsigned& id);
inline bool mountPoint(const char* real,FilesystemId fsid,char* out,unsigned size) {
    unsigned id,other;
    if(!real || real[0]!='/' || !fsid(real,id)) return false;
    if(fsid("/",other) && other==id) { copyName(out,size,"/",1); return true; }
    char prefix[256];
    for(unsigned n=1;;++n) {
        while(real[n] && real[n]!='/') ++n;
        if(n>=sizeof prefix) break;
        for(unsigned i=0;i<n;++i) prefix[i]=real[i];
        prefix[n]=0;
        if(fsid(prefix,other) && other==id) { copyName(out,size,prefix,n); return true; }
        if(!real[n]) break;
    }
    copyName(out,size,real,size);
    return true;
}

// --- Text ---------------------------------------------------------------------------------
// The dashboard font has no glyph for some characters; show them as "?".
inline void printable(char* s) {
    static const char glyphs[]="0123456789-+.,% ABCDEFGHIKLMNOPQRSTUVWYabcdefghijklmnopqrstuvwxyz/:()?&#";
    for(;*s;++s) {
        bool known=false;
        for(const char* g=glyphs;*g;++g) if(*g==*s) { known=true; break; }
        if(!known) *s='?';
    }
}
inline void percent(char* out,unsigned size,unsigned tenths) {
    snprintf(out,size,"%u.%u %%",tenths/10,tenths%10);
}
// MB below 10 GB, one decimal below 10 MB; binary units as pidin and df use.
inline void bytes(char* out,unsigned size,uint64_t n) {
    const uint64_t mb=uint64_t(1)<<20;
    if(n<10*mb) snprintf(out,size,"%u.%u MB",unsigned(n/mb),unsigned(n%mb*10/mb));
    else if(n<uint64_t(10240)*mb) snprintf(out,size,"%u MB",unsigned((n+mb/2)/mb));
    else snprintf(out,size,"%u.%u GB",unsigned(n/(1024*mb)),unsigned(n%(1024*mb)*10/(1024*mb)));
}
inline void duration(char* out,unsigned size,uint64_t ms) {
    const unsigned minutes=unsigned(ms/60000), hours=minutes/60, days=hours/24;
    if(days) snprintf(out,size,"%u d %u h %02u min",days,hours%24,minutes%60);
    else if(hours) snprintf(out,size,"%u h %02u min",hours,minutes%60);
    else snprintf(out,size,"%u min %02u s",minutes,unsigned(ms/1000%60));
}
inline void address(char* out,unsigned size,const unsigned char ip[4]) {
    snprintf(out,size,"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);
}

// --- What the page shows -------------------------------------------------------------------
// Bars are 0-200 (half percent steps), NO_BAR hides one. The renderer draws
// exactly these bytes: equal views paint equal frames.
enum { NO_BAR=255 };
struct View {
    char status[40];
    char cpu[16], memory[40], uptime[32];
    char disk[40], volume[40+NAME+1], gpu[16];
    char cpuShare[WORKERS][16], space[WORKERS][16];
    char impact[40];
    char interfaces[2][72], route[48], enet[48], link[48];
    unsigned char cpuBar, memoryBar, diskBar;
    unsigned char statusBand, cpuBand, memoryBand, diskBand;
};
// What the plugin knows: the diagnostic link and the HMI's CPU use measured
// on the last dashboard page shown before this one.
enum Link { LINK_STOPPED, LINK_WAITING, LINK_MOST, LINK_ENET };
struct Context {
    bool sampled;             // a sample arrived since the page opened
    uint64_t age;             // ms since that sample
    Link link;
    const char* mode;         // Options > Developers options > Diagnostic connection
    bool baseline;
    unsigned baselineTenths;
    const char* baselinePage;
};
inline unsigned char bar(uint64_t part,uint64_t whole) {
    if(!whole || part>whole) return whole?200:NO_BAR;
    return (unsigned char)((part*200+whole/2)/whole);
}
inline void build(const Sample& s,const Context& c,View& v,const enet_target* connected=0) {
    memset(&v,0,sizeof v);
    v.cpuBar=v.memoryBar=v.diskBar=NO_BAR;
    const char* none="--";
    if(!c.sampled) snprintf(v.status,sizeof v.status,"Reading");
    else if(c.age>6000) { snprintf(v.status,sizeof v.status,"No sample for %u s",unsigned(c.age/1000)); v.statusBand=3; }
    else snprintf(v.status,sizeof v.status,"Every 2 s while open");
    const bool ok=c.sampled;
    if(ok && (s.valid&CPU)) {
        percent(v.cpu,sizeof v.cpu,s.cpuTenths);
        v.cpuBar=(unsigned char)(s.cpuTenths>1000?200:s.cpuTenths/5);
        v.cpuBand=s.cpuTenths>=900?3:1;
    } else snprintf(v.cpu,sizeof v.cpu,"%s",!ok?none:s.cpuUnavailable?"Unavailable":"Measuring");
    if(ok && (s.valid&MEMORY_FREE) && (s.valid&MEMORY_TOTAL) && s.memoryTotal>=s.memoryFree) {
        char used[16],total[16];
        bytes(used,sizeof used,s.memoryTotal-s.memoryFree); bytes(total,sizeof total,s.memoryTotal);
        snprintf(v.memory,sizeof v.memory,"%s of %s",used,total);
        v.memoryBar=bar(s.memoryTotal-s.memoryFree,s.memoryTotal);
        v.memoryBand=v.memoryBar>=180?3:1;
    } else if(ok && (s.valid&MEMORY_FREE)) {
        char free[16];
        bytes(free,sizeof free,s.memoryFree);
        snprintf(v.memory,sizeof v.memory,"%s free",free);
    } else snprintf(v.memory,sizeof v.memory,"%s",ok?"Unavailable":none);
    if(ok && (s.valid&UPTIME)) duration(v.uptime,sizeof v.uptime,s.uptime);
    else snprintf(v.uptime,sizeof v.uptime,"%s",none);
    if(ok && (s.valid&DISK)) {
        char available[16],total[16];
        bytes(available,sizeof available,s.diskAvailable); bytes(total,sizeof total,s.diskTotal);
        snprintf(v.disk,sizeof v.disk,"%s of %s",available,total);
        // The bar shows the used part, as Memory used does.
        v.diskBar=bar(s.diskTotal>=s.diskAvailable?s.diskTotal-s.diskAvailable:0,s.diskTotal);
        v.diskBand=v.diskBar>=190?3:1;
    } else snprintf(v.disk,sizeof v.disk,"%s",ok?"Unavailable":none);
    if(ok && (s.valid&VOLUME)) {
        if(s.volumeType[0]) snprintf(v.volume,sizeof v.volume,"%s, %s",s.volume,s.volumeType);
        else snprintf(v.volume,sizeof v.volume,"%s",s.volume);
    } else snprintf(v.volume,sizeof v.volume,"%s",ok?"Unavailable":none);
    snprintf(v.gpu,sizeof v.gpu,"Unavailable");
    for(unsigned w=0;w<WORKERS;++w) {
        const Usage& u=s.usage[w];
        if(!ok) { snprintf(v.cpuShare[w],sizeof v.cpuShare[w],"%s",none); continue; }
        if(!u.running) { snprintf(v.cpuShare[w],sizeof v.cpuShare[w],"Not running"); continue; }
        if(u.cpu) percent(v.cpuShare[w],sizeof v.cpuShare[w],u.cpuTenths);
        else snprintf(v.cpuShare[w],sizeof v.cpuShare[w],"%s",u.cpuUnavailable?"Unavailable":"Measuring");
        if(u.space) bytes(v.space[w],sizeof v.space[w],u.bytes);
        else snprintf(v.space[w],sizeof v.space[w],"Unavailable");
    }
    const Usage& hmi=s.usage[HMI];
    if(!c.baseline) snprintf(v.impact,sizeof v.impact,"Open another page first");
    else if(ok && hmi.running && hmi.cpu) {
        const unsigned diff=c.baselineTenths>hmi.cpuTenths?c.baselineTenths-hmi.cpuTenths:0;
        snprintf(v.impact,sizeof v.impact,"%u.%u %% on %s",diff/10,diff%10,c.baselinePage);
    } else snprintf(v.impact,sizeof v.impact,"%s",none);
    if(ok && (s.valid&INTERFACES)) {
        if(!s.addressCount) snprintf(v.interfaces[0],sizeof v.interfaces[0],"No IPv4 address");
        for(unsigned i=0;i<s.addressCount && i<2;++i) {
            const Address& a=s.addresses[i];
            char ip[16];
            address(ip,sizeof ip,a.ip);
            const unsigned more=i==1?s.addressCount-2+s.moreAddresses:0;
            const char* state=!(a.flags&IFF_UP)?", down":!(a.flags&IFF_RUNNING)?", no link":"";
            if(more) snprintf(v.interfaces[i],sizeof v.interfaces[i],"%s %s/%u%s (+%u)",a.name,ip,a.prefix,state,more);
            else snprintf(v.interfaces[i],sizeof v.interfaces[i],"%s %s/%u%s",a.name,ip,a.prefix,state);
        }
    } else snprintf(v.interfaces[0],sizeof v.interfaces[0],"%s",ok?"Unavailable":none);
    if(ok && (s.valid&ROUTES)) {
        if(s.defaultRoute) {
            char ip[16];
            address(ip,sizeof ip,s.gateway);
            if(s.routeInterface[0]) snprintf(v.route,sizeof v.route,"%s via %s",ip,s.routeInterface);
            else snprintf(v.route,sizeof v.route,"%s",ip);
        } else snprintf(v.route,sizeof v.route,"None");
    } else snprintf(v.route,sizeof v.route,"%s",ok?"Unavailable":none);
    // A settings change takes effect on the next ENET connection. Until
    // then show the live worker's address, without changing the fallback.
    if(ok && c.link==LINK_ENET && connected && connected->source!=ENET_UNKNOWN) {
        char ip[16];
        address(ip,sizeof ip,connected->ip);
        snprintf(v.enet,sizeof v.enet,"%s, %s",ip,connected->source==ENET_CONFIGURED?"configured":"default");
    } else if(ok && (s.valid&ENET))
        snprintf(v.enet,sizeof v.enet,"%s, %s",s.enet,s.enetConfigured?"configured":"default");
    else snprintf(v.enet,sizeof v.enet,"%s",none);
    static const char* const links[]={"Not running","Waiting for data","MOST","ENET"};
    if(c.link>=LINK_MOST) snprintf(v.link,sizeof v.link,"%s (%s)",links[c.link],c.mode);
    else snprintf(v.link,sizeof v.link,"%s",links[c.link]);
    char* texts[]={v.volume,v.interfaces[0],v.interfaces[1],v.route};
    for(unsigned i=0;i<sizeof texts/sizeof *texts;++i) printable(texts[i]);
}
}
#endif
