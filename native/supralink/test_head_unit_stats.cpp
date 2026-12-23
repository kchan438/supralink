// Head unit stats: option file, page list, the parsers of the QNX system page,
// interface list and route dump, the volume search, the page's texts and the
// HMI baseline. All inputs are built here byte by byte in the layouts
// stats_sampler.h reads on T24081I.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "head_unit_stats.h"

using namespace hustats;

static void writeBytes(const char* path,const void* bytes,size_t length) {
    FILE* file=fopen(path,"wb");
    assert(file && fwrite(bytes,1,length,file)==length);
    assert(fclose(file)==0);
}
static void put16(unsigned char* p,unsigned v) { p[0]=v&255; p[1]=(v>>8)&255; }
static void put32(unsigned char* p,unsigned v) { put16(p,v&0xffff); put16(p+2,v>>16); }
static void put64(unsigned char* p,uint64_t v) { put32(p,unsigned(v)); put32(p+4,unsigned(v>>32)); }

static void checkOption(const char* dir) {
    char path[256],temporary[256];
    snprintf(path,sizeof path,"%s/head-unit-stats",dir);
    snprintf(temporary,sizeof temporary,"%s/head-unit-stats.tmp",dir);
    assert(load(path)==0);                  // no file: off
    assert(save(path,temporary,1) && load(path)==1);
    struct stat st;
    assert(stat(path,&st)==0 && st.st_size==4 && stat(temporary,&st)!=0);
    assert(save(path,temporary,0) && load(path)==0);
    // A foreign value or a longer file is the default.
    const unsigned two=2;
    writeBytes(path,&two,sizeof two);
    assert(load(path)==0);
    const unsigned char five[5]={1,0,0,0,0};
    writeBytes(path,five,sizeof five);
    assert(load(path)==0);
    writeBytes(path,five,3);
    assert(load(path)==0);
    assert(!save(path,temporary,2));
    assert(unlink(path)==0);
}

// The page list (page_list.h): five dashboard pages, then MHD+ and Head unit stats.
static void checkPages() {
    using namespace pagelist;
    // hustats and dashboard.h name the same pages; the page list's own values decide here.
    const int MHD_PAGE=pagelist::MHD_PAGE, STATS_PAGE=pagelist::STATS_PAGE, MAX_TABS=pagelist::MAX_TABS;
    assert(MHD_PAGE==LAST_PAGE+1 && STATS_PAGE==MHD_PAGE+1 && MAX_TABS==STATS_PAGE+1);
    assert(int(hustats::STATS_PAGE)==STATS_PAGE && int(hustats::MAX_TABS)==MAX_TABS && int(::MHD_PAGE)==MHD_PAGE);
    const unsigned none=list(false,false), stats=list(false,true), mhd=list(true,false), both=list(true,true);
    assert(none==0 && stats==STATS && mhd==MHD && both==(STATS|MHD));
    assert(tabs(none)==LAST_PAGE+1 && tabs(stats)==LAST_PAGE+2 && tabs(mhd)==LAST_PAGE+2 && tabs(both)==LAST_PAGE+3);
    assert(last(none)==LAST_PAGE && last(stats)==STATS_PAGE && last(mhd)==MHD_PAGE && last(both)==STATS_PAGE);
    for(unsigned l=0;l<LISTS;++l)
        for(int page=0;page<=LAST_PAGE;++page) {
            assert(shown(page,l) && slot(page,l)==page && keep(page,l)==page);
        }
    assert(!shown(MHD_PAGE,none) && !shown(MHD_PAGE,stats) && shown(MHD_PAGE,mhd) && shown(MHD_PAGE,both));
    assert(!shown(STATS_PAGE,none) && shown(STATS_PAGE,stats) && !shown(STATS_PAGE,mhd) && shown(STATS_PAGE,both));
    assert(!shown(-1,both) && !shown(MAX_TABS,both));
    // Head unit stats takes the sixth tab without MHD+ and the seventh with it.
    assert(slot(STATS_PAGE,stats)==5 && slot(STATS_PAGE,both)==6 && slot(MHD_PAGE,mhd)==5 && slot(MHD_PAGE,both)==5);
    // Knob, touch and swipe step over a page the list does not hold.
    assert(step(LAST_PAGE,1,stats)==STATS_PAGE && step(STATS_PAGE,-1,stats)==LAST_PAGE);
    assert(step(LAST_PAGE,1,both)==MHD_PAGE && step(MHD_PAGE,1,both)==STATS_PAGE);
    assert(step(LAST_PAGE,1,none)==LAST_PAGE && step(MHD_PAGE,1,mhd)==MHD_PAGE && step(0,-1,both)==0);
    // A page leaving the list while selected gives way to the shown page before it.
    assert(keep(STATS_PAGE,none)==LAST_PAGE && keep(STATS_PAGE,mhd)==MHD_PAGE && keep(STATS_PAGE,stats)==STATS_PAGE);
    assert(keep(MHD_PAGE,stats)==LAST_PAGE && keep(MHD_PAGE,none)==LAST_PAGE && keep(MAX_TABS,none)==LAST_PAGE);
    current()=0;
    assert(!shown());
    current()=1;
    assert(shown());
    current()=0;
}

// A system page: header, address-space entries at pair 1, strings at pair 10.
static void checkSystemPage() {
    unsigned char page[512];
    memset(page,0,sizeof page);
    put16(page+2,sizeof page);
    put16(page+6,2);                       // two CPUs
    put16(page+8+4,100); put16(page+8+6,4*32);
    put16(page+8+40,300); put16(page+8+42,32);
    memcpy(page+300,"ram\0sysram\0memory\0",18);
    const struct { uint64_t start,end; unsigned name; } spaces[]={
        {0x80000000u,0xbfffffffu,0},       // ram, 1 GiB
        {0xc0000000u,0xffffffffu,0},       // ram, 1 GiB
        {0,0xfff,4},                        // sysram: not "ram"
        {0x1000,0x7fffffffu,11}};           // memory
    for(unsigned i=0;i<4;++i) {
        unsigned char* e=page+100+32*i;
        put64(e,spaces[i].start); put64(e+8,spaces[i].end); put16(e+18,spaces[i].name);
    }
    uint64_t ram=0; unsigned cpus=0;
    assert(systemPage(page,ram,cpus) && ram==uint64_t(2048)<<20 && cpus==2);
    assert(!systemPage(0,ram,cpus));
    unsigned char broken[512];
    memcpy(broken,page,sizeof page);
    put16(broken+6,0);                     // no CPU
    assert(!systemPage(broken,ram,cpus));
    memcpy(broken,page,sizeof page);
    put16(broken+8+42,300);                // strings past the page
    assert(!systemPage(broken,ram,cpus));
    memcpy(broken,page,sizeof page);
    put16(broken+8+6,4*32-1);              // a partial entry
    assert(!systemPage(broken,ram,cpus));
    memcpy(broken,page,sizeof page);
    for(unsigned i=0;i<4;++i) put16(broken+100+32*i+18,11);
    assert(!systemPage(broken,ram,cpus));   // no RAM named
}

// sockaddr_in as getifaddrs and the route dump return it.
static void inet(unsigned char* sa,unsigned a,unsigned b,unsigned c,unsigned d) {
    memset(sa,0,16);
    sa[0]=16; sa[1]=FAMILY_INET; sa[4]=a; sa[5]=b; sa[6]=c; sa[7]=d;
}
// A mask shortened to its last non-zero byte.
static void mask(unsigned char* sa,unsigned bits) {
    memset(sa,0,8);
    unsigned length=4;
    for(unsigned i=0;i<4 && bits;++i) {
        const unsigned n=bits>8?8:bits;
        sa[4+i]=(unsigned char)(0xff00>>n);
        bits-=n;
        length=5+i;
    }
    sa[0]=length;
}

static void checkInterfaces() {
    unsigned char m[8];
    mask(m,24); assert(m[0]==7 && prefixLength(m)==24);
    mask(m,8); assert(m[0]==5 && prefixLength(m)==8);
    mask(m,16); assert(prefixLength(m)==16);
    mask(m,32); assert(m[0]==8 && prefixLength(m)==32);
    mask(m,0); m[0]=0; assert(prefixLength(m)==0);
    assert(prefixLength(0)==32);

    unsigned char addr[9][16], masks[9][8], link[16];
    memset(link,0,sizeof link); link[0]=16; link[1]=FAMILY_LINK;
    static char names[9][8]={"lo0","lo0","lo0","en5","en6","en7","en8","en9","en10"};
    InterfaceAddress list[10];
    memset(list,0,sizeof list);
    const struct { unsigned a,b,c,d,bits,flags; } rows[]={
        {127,0,0,1,8,0x8049},           // loopback: not shown
        {0,0,0,0,0,0x8049},             // the link-level entry (replaced below)
        {10,20,30,40,24,0x8049},        // an alias on lo0
        {169,254,21,10,16,IFF_UP},      // up, no carrier
        {192,168,0,2,24,0},             // down
        {10,0,0,1,8,0x8843},
        {10,0,0,2,8,0x8843},
        {10,0,0,3,8,0x8843},
        {10,0,0,4,8,0x8843}};
    for(unsigned i=0;i<9;++i) {
        inet(addr[i],rows[i].a,rows[i].b,rows[i].c,rows[i].d);
        mask(masks[i],rows[i].bits);
        list[i].name=names[i]; list[i].flags=rows[i].flags;
        list[i].addr=addr[i]; list[i].netmask=masks[i];
        list[i].next=&list[i+1];
    }
    list[1].addr=link;
    list[9].name=names[0];                  // no address at all
    Sample s;
    memset(&s,0,sizeof s);
    collectAddresses(list,s);
    assert(s.valid&INTERFACES);
    assert(s.addressCount==ADDRESSES && s.moreAddresses==3);
    assert(!strcmp(s.addresses[0].name,"lo0") && s.addresses[0].prefix==24 && s.addresses[0].ip[3]==40);
    assert(!strcmp(s.addresses[1].name,"en5") && s.addresses[1].prefix==16 && s.addresses[1].flags==IFF_UP);
    assert(!strcmp(s.addresses[2].name,"en6") && s.addresses[2].flags==0);
    // IP reassignment: the next sample starts over.
    list[2].next=0;
    collectAddresses(list,s);
    assert(s.addressCount==1 && s.moreAddresses==0);
    collectAddresses(0,s);
    assert(s.addressCount==0 && (s.valid&INTERFACES));
}

// One rt_msghdr record (76 bytes) and its sockaddrs, each rounded to 4 bytes.
struct Dump {
    unsigned char bytes[1024];
    unsigned size;
    Dump():size(0) { memset(bytes,0,sizeof bytes); }
    unsigned char* record(unsigned flags,unsigned addrs,unsigned version=RT_VERSION) {
        unsigned char* m=bytes+size;
        m[2]=version; m[3]=4; put16(m+4,1);
        put32(m+8,flags); put32(m+12,addrs);
        size+=RT_HEADER;
        return m;
    }
    void add(const unsigned char* sa,unsigned length) {
        if(length) memcpy(bytes+size,sa,length);
        size+=length?(length+3)&~3u:4;
    }
    void finish(unsigned char* m) { put16(m,unsigned(bytes+size-m)); }
};
static void linkName(unsigned char* sa,const char* name) {
    const unsigned n=strlen(name);
    memset(sa,0,20);
    sa[0]=8+n; sa[1]=FAMILY_LINK; sa[2]=1; sa[4]=0x18; sa[5]=n;
    memcpy(sa+8,name,n);
}

static void checkRoutes() {
    unsigned char dst[16],gateway[16],ifa[16],dl[20],net[8];
    Dump dump;
    // A host route, a network route through a gateway, a default route of
    // another version, then the default route as T24081I reports it.
    unsigned char* m=dump.record(RTF_UP|RTF_HOST,RTA_DST|RTA_GATEWAY);
    inet(dst,127,0,0,1); dump.add(dst,16);
    inet(gateway,127,0,0,1); dump.add(gateway,16);
    dump.finish(m);
    m=dump.record(RTF_UP|RTF_GATEWAY,RTA_DST|RTA_GATEWAY|RTA_NETMASK);
    inet(dst,10,0,0,0); dump.add(dst,16);
    inet(gateway,10,0,0,254); dump.add(gateway,16);
    mask(net,8); dump.add(net,net[0]);
    dump.finish(m);
    m=dump.record(RTF_UP|RTF_GATEWAY,RTA_DST|RTA_GATEWAY,2);
    inet(dst,0,0,0,0); dump.add(dst,16);
    inet(gateway,192,168,1,1); dump.add(gateway,16);
    dump.finish(m);
    const unsigned before=dump.size;
    m=dump.record(0x803,0x37);
    inet(dst,0,0,0,0); dump.add(dst,16);
    inet(gateway,169,254,21,3); dump.add(gateway,16);
    dump.add(0,0);                          // the empty mask: sa_len 0
    linkName(dl,"en5"); dump.add(dl,dl[0]);
    inet(ifa,169,254,21,10); dump.add(ifa,16);
    dump.finish(m);
    assert(dump.size-before==140);          // the length seen on T24081I
    Route r;
    assert(defaultRoute(dump.bytes,dump.size,r));
    assert(r.gateway[0]==169 && r.gateway[3]==3 && !strcmp(r.interfaceName,"en5") && r.index==1);
    // No default route: only the first three records.
    assert(!defaultRoute(dump.bytes,before,r));
    // A cut dump or a broken length stops the walk.
    assert(!defaultRoute(dump.bytes,dump.size-1,r));
    assert(!defaultRoute(dump.bytes,RT_HEADER-1,r));
    assert(!defaultRoute(dump.bytes,0,r));
    unsigned char copy[1024];
    memcpy(copy,dump.bytes,dump.size);
    put16(copy,RT_HEADER-1);
    assert(!defaultRoute(copy,dump.size,r));
    // A sockaddr running past its record ends that record.
    memcpy(copy,dump.bytes,dump.size);
    copy[before+RT_HEADER]=200;
    assert(!defaultRoute(copy,dump.size,r));
    // A readable destination and gateway cannot rescue a broken mask or
    // a truncated interface. Both would misidentify an incomplete route.
    memcpy(copy,dump.bytes,dump.size);
    copy[before+RT_HEADER+32]=200;
    assert(!defaultRoute(copy,dump.size,r));
    memcpy(copy,dump.bytes,dump.size);
    put16(copy+before,RT_HEADER+36);
    assert(!defaultRoute(copy,before+RT_HEADER+36,r));
    put16(copy+before,RT_HEADER+37);
    copy[before+RT_HEADER+36]=1;
    assert(!defaultRoute(copy,before+RT_HEADER+37,r));
    // Without the interface sockaddr the route has no interface name.
    Dump bare;
    m=bare.record(RTF_UP|RTF_GATEWAY,RTA_DST|RTA_GATEWAY);
    bare.add(dst,16); bare.add(gateway,16);
    bare.finish(m);
    assert(defaultRoute(bare.bytes,bare.size,r) && r.interfaceName[0]==0 && r.gateway[2]==21);
}

static const char* rootVolume="";
static bool fakeId(const char* path,unsigned& id) {
    if(!strcmp(path,"/")) { if(!*rootVolume) return false; id=7; return true; }
    if(!strcmp(path,"/fs")) return false;
    if(!strncmp(path,"/fs/sda0",8)) { id=7; return true; }
    if(!strncmp(path,"/var",4)) { id=9; return true; }
    return false;
}
static void checkVolume() {
    char out[48];
    const char* app="/fs/sda0/var/opt/hmi/data/ID5/Plugins/SupraLink";
    assert(mountPoint(app,fakeId,out,sizeof out) && !strcmp(out,"/fs/sda0"));
    assert(mountPoint("/fs/sda0/",fakeId,out,sizeof out) && !strcmp(out,"/fs/sda0"));
    assert(mountPoint("/var/x",fakeId,out,sizeof out) && !strcmp(out,"/var"));
    rootVolume="/";
    assert(mountPoint(app,fakeId,out,sizeof out) && !strcmp(out,"/"));
    rootVolume="";
    assert(!mountPoint("/nowhere",fakeId,out,sizeof out));
    assert(!mountPoint("relative/path",fakeId,out,sizeof out) && !mountPoint(0,fakeId,out,sizeof out));
    char tiny[5];
    assert(mountPoint(app,fakeId,tiny,sizeof tiny) && !strcmp(tiny,"/fs/"));
}

static void checkText() {
    char t[32];
    const uint64_t mb=uint64_t(1)<<20;
    bytes(t,sizeof t,0); assert(!strcmp(t,"0.0 MB"));
    bytes(t,sizeof t,mb*13/10); assert(!strcmp(t,"1.2 MB"));   // rounds down
    bytes(t,sizeof t,mb*13/10+4096); assert(!strcmp(t,"1.3 MB"));
    bytes(t,sizeof t,347*mb+400*1024); assert(!strcmp(t,"347 MB"));
    bytes(t,sizeof t,2048*mb); assert(!strcmp(t,"2048 MB"));
    bytes(t,sizeof t,10240*mb); assert(!strcmp(t,"10.0 GB"));
    duration(t,sizeof t,157000); assert(!strcmp(t,"2 min 37 s"));
    duration(t,sizeof t,3900000); assert(!strcmp(t,"1 h 05 min"));
    duration(t,sizeof t,(uint64_t(3)*24*60+4*60+5)*60000); assert(!strcmp(t,"3 d 4 h 05 min"));
    percent(t,sizeof t,675); assert(!strcmp(t,"67.5 %"));
    percent(t,sizeof t,0); assert(!strcmp(t,"0.0 %"));
    char odd[]="/fs/X_drive";
    printable(odd); assert(!strcmp(odd,"/fs/??drive"));
}

// Every character the page draws must have a glyph in the dashboard font.
static void assertDrawable(const char* s) {
    char copy[64];
    snprintf(copy,sizeof copy,"%s",s);
    printable(copy);
    assert(!strcmp(copy,s));
}
static void assertViewDrawable(const View& v) {
    const char* texts[]={v.status,v.cpu,v.memory,v.uptime,v.disk,v.volume,v.gpu,v.impact,
                         v.interfaces[0],v.interfaces[1],v.route,v.enet,v.link};
    for(unsigned i=0;i<sizeof texts/sizeof *texts;++i) assertDrawable(texts[i]);
    for(unsigned w=0;w<WORKERS;++w) { assertDrawable(v.cpuShare[w]); assertDrawable(v.space[w]); }
}

static Sample full() {
    Sample s;
    memset(&s,0,sizeof s);
    const uint64_t mb=uint64_t(1)<<20;
    s.valid=CPU|MEMORY_FREE|MEMORY_TOTAL|UPTIME|DISK|VOLUME|INTERFACES|ROUTES|ENET;
    s.cpuTenths=675;
    s.memoryTotal=2048*mb; s.memoryFree=1701*mb;
    s.uptime=157000;
    s.diskTotal=480*mb; s.diskAvailable=213*mb;
    strcpy(s.volume,"/fs/sda0"); strcpy(s.volumeType,"qnx4");
    s.addressCount=1;
    strcpy(s.addresses[0].name,"lo0");
    s.addresses[0].ip[0]=10; s.addresses[0].ip[1]=20; s.addresses[0].ip[2]=30; s.addresses[0].ip[3]=40;
    s.addresses[0].prefix=24; s.addresses[0].flags=IFF_UP|IFF_RUNNING;
    strcpy(s.enet,"169.254.21.3");
    s.usage[COLLECTOR].running=s.usage[COLLECTOR].cpu=s.usage[COLLECTOR].space=true;
    s.usage[COLLECTOR].cpuTenths=12; s.usage[COLLECTOR].bytes=mb*13/10+4096;
    s.usage[HMI].running=s.usage[HMI].cpu=s.usage[HMI].space=true;
    s.usage[HMI].cpuTenths=77; s.usage[HMI].bytes=238*mb;
    return s;
}
static Context context() {
    Context c;
    c.sampled=true; c.age=500; c.link=LINK_MOST; c.mode="Auto";
    c.baseline=true; c.baselineTenths=130; c.baselinePage="G Meter";
    return c;
}

static void checkView() {
    View v,w;
    Sample s=full();
    Context c=context();
    // Equal inputs give equal bytes, whatever the view held before.
    memset(&v,0x5a,sizeof v); memset(&w,0xa5,sizeof w);
    build(s,c,v); build(s,c,w);
    assert(!memcmp(&v,&w,sizeof v));
    assert(!strcmp(v.status,"Every 2 s while open") && v.statusBand==0);
    assert(!strcmp(v.cpu,"67.5 %") && v.cpuBar==135 && v.cpuBand==1);
    assert(!strcmp(v.memory,"347 MB of 2048 MB") && v.memoryBar==34 && v.memoryBand==1);
    assert(!strcmp(v.uptime,"2 min 37 s"));
    assert(!strcmp(v.disk,"213 MB of 480 MB") && v.diskBar==111);
    assert(!strcmp(v.volume,"/fs/sda0, qnx4") && !strcmp(v.gpu,"Unavailable"));
    assert(!strcmp(v.cpuShare[COLLECTOR],"1.2 %") && !strcmp(v.space[COLLECTOR],"1.3 MB"));
    assert(!strcmp(v.cpuShare[TIRES],"Not running") && !v.space[TIRES][0]);
    assert(!strcmp(v.cpuShare[HMI],"7.7 %") && !strcmp(v.space[HMI],"238 MB"));
    assert(!strcmp(v.impact,"5.3 % on G Meter"));
    assert(!strcmp(v.interfaces[0],"lo0 10.20.30.40/24") && !v.interfaces[1][0]);
    assert(!strcmp(v.route,"None") && !strcmp(v.enet,"169.254.21.3, default"));
    assert(!strcmp(v.link,"MOST (Auto)"));
    assertViewDrawable(v);

    // Before the first sample.
    Context waiting=c;
    waiting.sampled=false; waiting.baseline=false; waiting.link=LINK_WAITING;
    build(s,waiting,v);
    assert(!strcmp(v.status,"Reading") && !strcmp(v.cpu,"--") && !strcmp(v.memory,"--"));
    assert(!strcmp(v.cpuShare[COLLECTOR],"--") && !strcmp(v.interfaces[0],"--") && !strcmp(v.route,"--"));
    assert(!strcmp(v.impact,"Open another page first") && !strcmp(v.link,"Waiting for data"));
    assert(v.cpuBar==NO_BAR && v.memoryBar==NO_BAR && v.diskBar==NO_BAR);
    assertViewDrawable(v);

    // A stale sample says so; the last figures stay.
    Context stale=c;
    stale.age=7400; stale.link=LINK_STOPPED;
    build(s,stale,v);
    assert(!strcmp(v.status,"No sample for 7 s") && v.statusBand==3 && !strcmp(v.cpu,"67.5 %"));
    assert(!strcmp(v.link,"Not running"));
    assertViewDrawable(v);

    // A missing reading leaves the other rows.
    Sample partial=s;
    partial.valid&=~(DISK|MEMORY_TOTAL|ROUTES|CPU);
    build(partial,c,v);
    assert(!strcmp(v.disk,"Unavailable") && v.diskBar==NO_BAR);
    assert(!strcmp(v.memory,"1701 MB free") && v.memoryBar==NO_BAR);
    assert(!strcmp(v.route,"Unavailable") && !strcmp(v.cpu,"Measuring"));
    assert(!strcmp(v.uptime,"2 min 37 s") && !strcmp(v.volume,"/fs/sda0, qnx4"));
    assertViewDrawable(v);

    // Busy, full, several interfaces, a default route, a configured target.
    Sample busy=s;
    busy.cpuTenths=1000; busy.memoryFree=100<<20; busy.diskAvailable=1<<20;
    busy.addressCount=4; busy.moreAddresses=1;
    for(unsigned i=1;i<4;++i) busy.addresses[i]=busy.addresses[0];
    strcpy(busy.addresses[1].name,"en5");
    busy.addresses[1].ip[0]=169; busy.addresses[1].ip[1]=254; busy.addresses[1].prefix=16;
    busy.addresses[1].flags=IFF_UP;
    busy.defaultRoute=true;
    busy.gateway[0]=169; busy.gateway[1]=254; busy.gateway[2]=21; busy.gateway[3]=3;
    strcpy(busy.routeInterface,"en5");
    strcpy(busy.enet,"192.168.1.40"); busy.enetConfigured=true;
    busy.usage[HMI].cpuTenths=200;
    busy.usage[COLLECTOR].cpu=false; busy.usage[COLLECTOR].space=false;
    Context enet=c;
    enet.link=LINK_ENET; enet.mode="ENET only";
    build(busy,enet,v);
    assert(v.cpuBar==200 && v.cpuBand==3 && v.memoryBand==3 && v.diskBand==3);
    assert(!strcmp(v.interfaces[1],"en5 169.254.30.40/16, no link (+3)"));
    assert(!strcmp(v.route,"169.254.21.3 via en5") && !strcmp(v.enet,"192.168.1.40, configured"));
    assert(!strcmp(v.link,"ENET (ENET only)"));
    // A settings edit is pending until the collector reconnects.
    enet_target connected={{169,254,21,3},ENET_DEFAULT};
    build(busy,enet,v,&connected);
    assert(!strcmp(v.enet,"169.254.21.3, default"));
    connected.ip[3]=99;
    connected.source=ENET_DISCOVERED;
    build(busy,enet,v,&connected);
    assert(!strcmp(v.enet,"169.254.21.99, discovered"));
    connected.source=ENET_CONFIGURED;
    build(busy,enet,v,&connected);
    assert(!strcmp(v.enet,"169.254.21.99, configured"));
    build(busy,c,v,&connected);
    assert(!strcmp(v.enet,"192.168.1.40, configured"));
    assert(!strcmp(v.impact,"0.0 % on G Meter"));          // the page costs more than the baseline
    assert(!strcmp(v.cpuShare[COLLECTOR],"Measuring") && !strcmp(v.space[COLLECTOR],"Unavailable"));
    assertViewDrawable(v);
    busy.addresses[1].flags=0;
    busy.routeInterface[0]=0;
    busy.addressCount=0; busy.moreAddresses=0;
    build(busy,enet,v);
    assert(!strcmp(v.interfaces[0],"No IPv4 address") && !v.interfaces[1][0]);
    assert(!strcmp(v.route,"169.254.21.3"));
    busy.addressCount=2;
    build(busy,enet,v);
    assert(!strcmp(v.interfaces[1],"en5 169.254.30.40/16, down"));
    // System names with characters outside the font.
    strcpy(busy.volume,"/fs/X_y");
    strcpy(busy.addresses[0].name,"wlan_0");
    build(busy,enet,v);
    assert(!strcmp(v.volume,"/fs/??y, qnx4") && !strncmp(v.interfaces[0],"wlan?0 ",7));
    assertViewDrawable(v);
}

// Failed CPU reads leave a known live worker's memory available. A new
// counter after a failure or PID change starts a fresh window.
static void checkCpuFailures() {
    Sample s=full();
    View v;
    const Context c=context();
    CpuWindow worker={};
    Usage& u=s.usage[COLLECTOR];
    worker.observe(u,42,true,500,1000,2);
    worker.observe(u,42,true,700,1000,2);
    assert(u.cpu && u.cpuTenths==100);
    worker.observe(u,42,false,0,1000,2);
    build(s,c,v);
    assert(!strcmp(v.cpuShare[COLLECTOR],"Unavailable"));
    assert(!strcmp(v.space[COLLECTOR],"1.3 MB"));
    worker.observe(u,42,true,1600,1000,2);
    build(s,c,v);
    assert(!strcmp(v.cpuShare[COLLECTOR],"Measuring"));
    worker.observe(u,43,true,1700,1000,2);
    assert(!u.cpu && u.running);
    worker.observe(u,-1,false,0,1000,2);
    build(s,c,v);
    assert(!strcmp(v.cpuShare[COLLECTOR],"Not running") && !v.space[COLLECTOR][0]);
}

static unsigned failedCore;
static uint64_t idleNs;
static bool idleClock(unsigned core,uint64_t& ns) {
    if(core==failedCore) return false;
    ns=idleNs;
    return true;
}
static void checkIdleFailures() {
    Sample s=full();
    View v;
    uint64_t previous=1000;
    failedCore=1;
    measureIdle(s,previous,1000,2,idleClock);
    build(s,context(),v);
    assert(!strcmp(v.cpu,"Unavailable") && previous==0);
    failedCore=0; idleNs=700;
    measureIdle(s,previous,1000,2,idleClock);
    build(s,context(),v);
    assert(!strcmp(v.cpu,"Measuring"));
    idleNs=1300;
    measureIdle(s,previous,1000,2,idleClock);
    assert((s.valid&CPU) && s.cpuTenths==400);
    failedCore=2;
    measureIdle(s,previous,1000,2,idleClock);
    assert(!(s.valid&CPU) && previous==0);
}

static void checkSampleExchange() {
    SampleExchange exchange={};
    Sample input=full(), shown={};
    unsigned serial=0;
    assert(!exchange.latest(shown,serial));
    exchange.publish(input);
    assert(exchange.latest(shown,serial) && serial==1 && shown.cpuTenths==675);
    assert(!exchange.latest(shown,serial));
    input.cpuTenths=210;
    exchange.publish(input);
    // Simulate a preempted owner. Neither side waits or touches the sample.
    assert(exchange.tryLock());
    assert(!exchange.latest(shown,serial) && shown.cpuTenths==675 && serial==1);
    input.cpuTenths=999;
    exchange.publish(input);
    assert(exchange.serial()==2);
    exchange.unlock();
    assert(exchange.latest(shown,serial) && shown.cpuTenths==210 && serial==2);
}

static void checkBaseline() {
    Baseline b;
    const uint64_t ms=1000000;               // ns per ms
    assert(b.measuredPage<0 && b.due(0,0));
    b.observe(0,1000,0,1);
    assert(!b.due(0,2999) && b.due(0,3000) && b.due(4,1001));
    // The first window holds the page change and is not used.
    b.observe(0,3000,100*ms,1);
    assert(b.measuredPage<0);
    b.observe(0,5000,300*ms,1);              // 200 ms over 2 s on one core
    assert(b.measuredPage==0 && b.tenths==100);
    // Another page: again one window to settle, then two cores.
    b.observe(4,6000,400*ms,2);
    b.observe(4,8000,1400*ms,2);
    assert(b.measuredPage==0 && b.tenths==100);
    b.observe(4,10000,1800*ms,2);
    assert(b.measuredPage==4 && b.tenths==100);
    // Leaving the page (Head unit stats, Options, another app) ends the window.
    b.restart();
    assert(b.due(4,10001));
    b.observe(4,30000,9000*ms,2);
    b.observe(4,32000,9040*ms,2);
    assert(b.tenths==100);                   // settling: kept the last figure
    b.observe(4,34000,9080*ms,2);
    assert(b.measuredPage==4 && b.tenths==10);
    // A clock going back is ignored.
    b.observe(4,36000,1*ms,2);
    assert(b.tenths==10);
}

int main() {
    char dir[]="/tmp/supralink-head-unit-stats-XXXXXX";
    assert(mkdtemp(dir));
    checkOption(dir);
    checkPages();
    checkSystemPage();
    checkInterfaces();
    checkRoutes();
    checkVolume();
    checkText();
    checkView();
    checkCpuFailures();
    checkIdleFailures();
    checkSampleExchange();
    checkBaseline();
    assert(rmdir(dir)==0);                   // no staging file left behind
    puts("PASS: head unit stats persist the option, append the page last, parse the system page, interfaces and routes, find the volume and draw only known glyphs");
}
