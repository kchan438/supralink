// The MHD+ page and menu state derived from the workers' lines (mhd_view.h).
#include <cstdio>
#include <cstring>
#include "mhd_view.h"

static int failures;
static void expect(bool ok,const char* what) {
    if(!ok) { std::fprintf(stderr,"FAIL: %s\n",what); ++failures; }
}
static bool status(const mhdui::View& v,const char* text,int band) {
    int got=-1;
    const char* out=mhdui::status(v,got);
    if(std::strcmp(out,text) || got!=band) {
        std::fprintf(stderr,"  status \"%s\" band %d\n",out,got);
        return false;
    }
    return true;
}
static void run(mhdui::View& v,unsigned function,unsigned value,const char* line) {
    mhdui::sending(v,function,value);
    mhdui::finish(v,line);
}

// Every line mhd_maps_worker.c and exhaust_flap_worker.c print, as its format
// string. test_mhd_menu.py checks that this list matches the workers; each
// entry gives sample values and the status band the page shows (2 green,
// 3 amber, 4 red).
struct Line { const char* format; const char* s; unsigned u, x; int band; };
static const Line formats[]={
    {"Diagnostics busy. Wait a moment and try again.",0,0,0,3},
    {"HSFZ unavailable. Check gateway IP.",0,0,0,4},
    {"ENET and MOST unavailable.",0,0,0,4},
    {"Multiple gateways. No command sent.",0,0,0,4},
    {"Start the engine first. Max Cooling ON needs live RPM.",0,0,0,3},
    {"Accepted by DME: %s","Max Cooling on",0,0,2},
    {"%s refused by DME (NRC %02X)","Max Cooling on",0,0x22,3},
    {"%s: result unknown","Max Cooling off",0,0,3},
    {"Accepted by DME: Map %u",0,3,0,2},
    {"Map %u refused by DME (NRC %02X)",0,3,0x31,3},
    {"Map result unknown. Check Current Map in MHD.",0,0,0,3},
    {"Confirmed: %s","Exhaust open",0,0,2},
    {"%s refused by DME (NRC %02X)","Exhaust closed",0,0x13,3},
    {"Timed out. Result unknown.",0,0,0,3},
};
// The formats use %s, %u and %02X; this expands them with the sample values.
static void expand(char* out,unsigned size,const Line& l) {
    unsigned n=0;
    for(const char* f=l.format;*f && n+1<size;++f) {
        char piece[16]="";
        const char* insert=0;
        if(!std::strncmp(f,"%s",2)) { insert=l.s; f+=1; }
        else if(!std::strncmp(f,"%u",2)) { std::snprintf(piece,sizeof piece,"%u",l.u); insert=piece; f+=1; }
        else if(!std::strncmp(f,"%02X",4)) { std::snprintf(piece,sizeof piece,"%02X",l.x); insert=piece; f+=3; }
        if(insert) { while(*insert && n+1<size) out[n++]=*insert++; }
        else out[n++]=*f;
    }
    out[n]=0;
}

int main() {
    using namespace mhdui;
    View v=idle();
    expect(status(v,"Choose a map or setting",0),"idle status");
    expect(!busy(v) && v.map==None && pendingTile(v)==None,"idle view");
    for(unsigned t=0;t<TILES;++t) expect(!lit(v,t),"nothing lit at first");
    for(unsigned i=0;i<REQUESTS;++i) expect(!active(v,i),"nothing active before the first reply");

    // Each worker line is shown as it is with its band; the request is over afterwards.
    for(unsigned i=0;i<sizeof formats/sizeof formats[0];++i) {
        char line[TEXT];
        expand(line,sizeof line,formats[i]);
        View w=idle();
        run(w,MAP,2,line);
        if(!status(w,line,formats[i].band) || busy(w)) {
            std::fprintf(stderr,"FAIL: line \"%s\"\n",line);
            ++failures;
        }
    }

    // Maps: the original plugin's progress text, then the accepted map.
    sending(v,MAP,3);
    expect(status(v,"Requesting map 3...",5) && busy(v) && pendingTile(v)==2,"map request on the wire");
    expect(!active(v,2),"a request is not active until accepted");
    finish(v,"Accepted by DME: Map 3");
    expect(v.map==3 && lit(v,2) && !lit(v,0) && active(v,2) && !busy(v),"map 3 accepted");
    expect(dismissed(v),"an accepted map is cleared after 3.5 s");
    clear(v);
    expect(status(v,"Choose a map or setting",0) && lit(v,2),"cleared status keeps the tile");
    run(v,MAP,2,"Map 2 refused by DME (NRC 31)");
    expect(v.map==3 && !dismissed(v),"a refused map keeps map 3");
    run(v,MAP,1,"Map result unknown. Check Current Map in MHD.");
    expect(v.map==None,"an unknown result invalidates map 3");
    run(v,MAP,1,"Accepted by DME: Map 7");
    expect(v.map==None,"a slot outside 1-4 is no map");
    clear(v);
    sending(v,MAP,4);
    clear(v);
    expect(status(v,"Requesting map 4...",5),"a pending request is not cleared");
    finish(v,"ENET and MOST unavailable.");
    expect(v.map==None && status(v,"ENET and MOST unavailable.",4),"no gateway");

    // Max Cooling: the request clears the shown state until its reply, as in the original.
    expect(press(v,4)==5,"cooling tile switches on");
    run(v,COOLING,1,"Accepted by DME: Max Cooling on");
    expect(v.cooling==1 && lit(v,4) && active(v,5) && press(v,4)==4 && !dismissed(v),"cooling on");
    sending(v,COOLING,0);
    expect(v.cooling==None && !lit(v,4) && pendingTile(v)==4 && status(v,"Sending request...",5),"cooling off on the wire");
    finish(v,"Max Cooling off: no matching DME reply");
    expect(v.cooling==None && press(v,4)==5,"an unanswered cooling request leaves no state");
    run(v,COOLING,1,"Start the engine first. Max Cooling ON needs live RPM.");
    expect(v.cooling==None && v.band==3,"engine off");
    run(v,COOLING,0,"Accepted by DME: Max Cooling off");
    expect(v.cooling==0 && active(v,4) && !lit(v,4),"cooling off");

    // Exhaust flap: open, release to auto, closed.
    expect(press(v,5)==7 && press(v,6)==8 && !*flapState(v),"flap tiles request open and closed");
    sending(v,FLAP,1);
    expect(pendingTile(v)==5 && status(v,"Sending request...",5),"flap request on the wire");
    finish(v,"Confirmed: Exhaust open");
    expect(v.flap==1 && lit(v,5) && !lit(v,6) && !std::strcmp(flapState(v),"HELD OPEN") && dismissed(v),"flap held open");
    expect(press(v,5)==6 && press(v,6)==8,"a held tile releases the flap");
    sending(v,FLAP,0);
    expect(pendingTile(v)==5 && v.flap==1,"release marks the held tile and keeps the state");
    finish(v,"Confirmed: Exhaust auto");
    expect(v.flap==0 && !lit(v,5) && !std::strcmp(flapState(v),"AUTO") && active(v,6),"flap back to auto");
    run(v,FLAP,2,"Exhaust closed refused by DME (NRC 22)");
    expect(v.flap==0,"a refused flap request changes nothing");
    run(v,FLAP,2,"Confirmed: Exhaust closed");
    expect(v.flap==2 && lit(v,6) && press(v,6)==6 && press(v,5)==7 && pendingTile(v)==None,"flap held closed");
    sending(v,FLAP,0);
    expect(pendingTile(v)==6,"release marks the closed tile");
    finish(v,"Exhaust auto: result unknown");
    expect(v.flap==None && v.map==None && v.cooling==0,"other states stay");

    // No output, and a worker that could not start.
    run(v,MAP,1,"");
    expect(status(v,"No result received from the diagnostic worker.",3),"no output");
    sending(v,FLAP,1);
    notStarted(v);
    expect(!busy(v) && status(v,"Could not start map request",3),"worker launch failed");

    // The request table: the original menu's order and the workers' arguments.
    expect(REQUESTS==9 && requests[0].function==MAP && requests[0].value==1 && requests[3].value==4,"maps");
    expect(requests[4].function==COOLING && requests[4].value==0 && requests[5].value==1,"cooling");
    expect(requests[6].function==FLAP && requests[6].value==0 && requests[8].value==2,"flap");
    expect(!std::strcmp(mode(MAP),"--mhd-maps") && !std::strcmp(mode(COOLING),"--mhd-maps") &&
           !std::strcmp(mode(FLAP),"--exhaust-flap"),"worker modes");
    expect(!std::strcmp(option(MAP),"--map") && !std::strcmp(option(COOLING),"--cooling") &&
           !std::strcmp(option(FLAP),"--flap"),"worker options");
    expect(!std::strcmp(name(0),"Map 1") && !std::strcmp(name(8),"Exhaust flap closed") && !*name(9),"names");
    expect(press(v,7)==None,"no eighth tile");

    // A long line stays terminated.
    char longLine[300];
    std::memset(longLine,'a',sizeof longLine-1); longLine[sizeof longLine-1]=0;
    run(v,MAP,1,longLine);
    expect(std::strlen(v.text)==TEXT-1,"long line truncated");

    if(failures) return 1;
    std::puts("PASS: MHD+ view: worker lines, maps, Max Cooling, exhaust flap, status clearing, failures");
    return 0;
}
