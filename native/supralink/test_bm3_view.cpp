// The Bootmod3 page and menu state derived from the worker's lines (bm3_view.h).
#include <cstdio>
#include <cstring>
#include "bm3_view.h"

static int failures;
static void expect(bool ok,const char* what) {
    if(!ok) { std::fprintf(stderr,"FAIL: %s\n",what); ++failures; }
}
static bool status(const bm3ui::View& v,const char* text,int band) {
    int got=-1;
    const char* out=bm3ui::status(v,got);
    if(std::strcmp(out,text) || got!=band) {
        std::fprintf(stderr,"  status \"%s\" band %d\n",out,got);
        return false;
    }
    return true;
}
static void run(bm3ui::View& v,unsigned function,unsigned value,const char* line) {
    bm3ui::sending(v,function,value);
    bm3ui::finish(v,line);
}

// Every line bootmod3_suite_worker.c prints, as its format string. test_bm3_menu.py
// checks that this list matches the worker; each entry gives sample values and
// the status band the page shows (2 green, 3 amber, 4 red).
struct Line { const char* format; unsigned a, b; int band; unsigned c; };
static const Line formats[]={
    {"Diagnostics busy. Try again.",0,0,3,0},
    {"Timed out. Result unknown.",0,0,3,0},
    {"Map result unknown.",0,0,3,0},
    {"CustomROM check timed out. No command sent.",0,0,3,0},
    {"Current map read timed out.",0,0,3,0},
    {"Readback timed out. Result unknown.",0,0,3,0},
    {"Map %u refused (NRC %02X).",2,0x31,3,0},
    {"Map %u refused (NRC %02X). Current map: %u.",2,0x31,3,1},
    {"Active Sound refused (NRC %02X).",0x31,0,3,0},
    {"Exhaust flap refused (NRC %02X).",0x31,0,3,0},
    {"Burble write refused (NRC %02X). Result unknown.",0x31,0,3,0},
    {"ENET and MOST unavailable.",0,0,4,0},
    {"HSFZ unavailable. Check gateway IP.",0,0,4,0},
    {"Multiple gateways. No command sent.",0,0,4,0},
    {"CustomROM identification refused (NRC %02X).",0x33,0,3,0},
    {"No Bootmod3 CustomROM identification reply.",0,0,3,0},
    {"This Bootmod3 CustomROM is outside the supported profile list.",0,0,3,0},
    {"Exhaust flap request accepted by DME.",0,0,2,0},
    {"Exhaust flap result unknown.",0,0,3,0},
    {"Active Sound request accepted by DME.",0,0,2,0},
    {"Active Sound result unknown.",0,0,3,0},
    {"Current map: %u",3,0,2,0},
    {"Current map read refused (NRC %02X).",0x31,0,3,0},
    {"Current map unavailable.",0,0,3,0},
    {"Map %u verified by DME readback.",2,0,2,0},
    {"Map %u change unconfirmed. Current map: %u.",2,1,3,0},
    {"Map change unconfirmed. Current map unavailable.",0,0,3,0},
    {"Burble preset unavailable for this ROM.",0,0,3,0},
    {"Burble request incomplete or unconfirmed.",0,0,3,0},
    {"Burble preset %u verified by DME readback.",8,0,2,0},
    {"Burbles off, verified by DME readback.",0,0,2,0},
};

int main() {
    using namespace bm3ui;
    View v=idle();
    expect(status(v,"Choose a map or setting",0),"idle status");
    expect(!busy(v) && v.map==None && pendingTile(v)==None,"idle view");
    for(unsigned t=0;t<TILES;++t) expect(!lit(v,t),"nothing lit at first");

    // Each worker line gets its band; the request is over afterwards.
    for(unsigned i=0;i<sizeof formats/sizeof formats[0];++i) {
        char line[TEXT];
        std::snprintf(line,sizeof line,formats[i].format,formats[i].a,formats[i].b,formats[i].c);
        View w=idle();
        run(w,MAP,2,line);
        if(!status(w,line,formats[i].band) || busy(w)) {
            std::fprintf(stderr,"FAIL: line \"%s\"\n",line);
            ++failures;
        }
    }

    // The original plugin's progress texts.
    sending(v,MAP,2);
    expect(status(v,"Requesting map 2...",5) && busy(v) && pendingTile(v)==1,"map request on the wire");
    finish(v,"Map 2 verified by DME readback.");
    expect(v.map==2 && lit(v,1) && !lit(v,0) && active(v,1) && v.group==MAP,"verified map is active");
    sending(v,CURRENT_MAP,0);
    expect(status(v,"Reading current map...",5) && pendingTile(v)==None && v.group==MAP,"entry read");
    finish(v,"Current map: 4");
    expect(v.map==4 && lit(v,3),"read map is active");
    run(v,MAP,3,"Map 3 change unconfirmed. Current map: 1.");
    expect(v.map==1 && lit(v,0),"unconfirmed change shows the map the DME reports");
    run(v,MAP,3,"Map change unconfirmed. Current map unavailable.");
    expect(v.map==None,"unknown map after an unreadable change");
    run(v,CURRENT_MAP,0,"Current map: 2");
    run(v,CURRENT_MAP,0,"Current map read refused (NRC 31).");
    expect(v.map==None,"refused read clears the map");
    run(v,CURRENT_MAP,0,"Current map: 7");
    expect(v.map==None,"a slot outside 1-4 is no map");
    run(v,CURRENT_MAP,0,"Current map: 2");
    run(v,CURRENT_MAP,0,"HSFZ unavailable. Check gateway IP.");
    expect(v.map==None,"a lost link clears the reported map");
    run(v,MAP,2,"Map 2 refused (NRC 31). Current map: 1.");
    expect(v.map==1 && v.band==3,"refusal preserves readback");
    run(v,MAP,2,"Timed out. Result unknown.");
    expect(v.map==None && !busy(v),"unknown clears readback");

    run(v,CURRENT_MAP,0,"Current map: 3");
    run(v,MAP,1,"Map result unknown.");
    expect(v.map==None,"lost reply must clear earlier readback");

    // Exhaust flap: open, release to OEM control, closed.
    expect(press(v,5)==5 && press(v,6)==6,"flap tiles request open and closed");
    sending(v,FLAP,1);
    expect(pendingTile(v)==5 && status(v,"Sending request...",5) && v.group==FLAP,"flap request on the wire");
    finish(v,"Exhaust flap request accepted by DME.");
    expect(v.flap==1 && lit(v,5) && !lit(v,6) && !std::strcmp(flapState(v),"HELD OPEN"),"flap held open");
    expect(press(v,5)==4 && press(v,6)==6,"a held tile releases the flap");
    sending(v,FLAP,0);
    expect(pendingTile(v)==5,"release marks the held tile");
    finish(v,"Exhaust flap request accepted by DME.");
    expect(v.flap==0 && !lit(v,5) && !std::strcmp(flapState(v),"OEM CONTROL") && active(v,4),"flap back to OEM control");
    run(v,FLAP,2,"Exhaust flap result unknown.");
    expect(v.flap==None,"an unconfirmed flap request clears the state");
    run(v,FLAP,2,"Exhaust flap request accepted by DME.");
    expect(v.flap==2 && lit(v,6) && press(v,6)==4,"flap held closed");

    // Active Sound on and off; an answer for another request changes nothing.
    expect(press(v,4)==8 && soundState(v)[0]==0,"sound tile switches on");
    run(v,SOUND,1,"Active Sound request accepted by DME.");
    expect(v.sound==1 && lit(v,4) && press(v,4)==7 && v.group==SOUND,"Active Sound on");
    run(v,MAP,1,"Active Sound request accepted by DME.");
    expect(v.sound==1 && v.map==None,"a line for another request changes no state");
    run(v,SOUND,0,"Active Sound request accepted by DME.");
    expect(v.sound==0 && !lit(v,4) && active(v,7) && !std::strcmp(soundState(v),"OFF"),"Active Sound off");

    // Burbles: verified presets only.
    run(v,BURBLES,2,"Burble preset 8 verified by DME readback.");
    expect(v.burbles==2 && active(v,11) && v.group==BURBLES,"aggression 8");
    run(v,BURBLES,3,"Burble request incomplete or unconfirmed.");
    expect(v.burbles==None,"an unconfirmed preset clears the state");
    run(v,BURBLES,0,"Burbles off, verified by DME readback.");
    expect(v.burbles==0 && active(v,9),"burbles off");

    // No output, and a worker that could not start.
    run(v,MAP,1,"");
    expect(status(v,"No result received from the diagnostic worker.",3),"no output");
    sending(v,SOUND,1);
    notStarted(v,SOUND);
    expect(!busy(v) && status(v,"Could not start map request",3),"worker launch failed");

    // The request table: the original menus' order and the worker's modes.
    expect(REQUESTS==13 && requests[0].function==MAP && requests[0].value==1 && requests[3].value==4,"maps");
    expect(requests[4].function==FLAP && requests[4].value==0 && requests[6].value==2,"flap");
    expect(requests[7].function==SOUND && requests[7].value==0 && requests[8].value==1,"sound");
    expect(requests[9].function==BURBLES && requests[12].value==3,"burbles");
    expect(!std::strcmp(mode(MAP),"--map") && !std::strcmp(mode(FLAP),"--flap") && !std::strcmp(mode(SOUND),"--sound") &&
           !std::strcmp(mode(BURBLES),"--burbles") && !std::strcmp(mode(CURRENT_MAP),"--current-map"),"modes");
    expect(!std::strcmp(name(0),"Map 1") && !std::strcmp(name(12),"Aggression 12"),"names");

    // A long line stays terminated.
    char longLine[300];
    std::memset(longLine,'a',sizeof longLine-1); longLine[sizeof longLine-1]=0;
    run(v,MAP,1,longLine);
    expect(std::strlen(v.text)==TEXT-1,"long line truncated");

    if(failures) return 1;
    std::puts("PASS: Bootmod3 view: worker lines, map readback, flap, Active Sound, burbles, failures");
    return 0;
}
