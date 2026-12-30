// The MG Flasher page and menu state derived from the worker's output (mg_view.h).
#include <cstdio>
#include <cstring>
#include "mg_view.h"

static int failures;
static void expect(bool ok,const char* what) {
    if(!ok) { std::fprintf(stderr,"FAIL: %s\n",what); ++failures; }
}
static bool status(const mgui::View& v,const char* text,int band) {
    int got=-1;
    const char* out=mgui::status(v,got);
    if(std::strcmp(out,text) || got!=band) {
        std::fprintf(stderr,"  status \"%s\" band %d\n",out,got);
        return false;
    }
    return true;
}
static void run(mgui::View& v,unsigned group,unsigned value,const char* output) {
    mgui::sending(v,group,value);
    mgui::finish(v,output);
}

// Every message mg_flasher_worker.c prints whole, with a sample value and the
// status band the page shows (2 green, 3 amber, 4 red). test_mg_menu.py checks
// that this list and the describe() pieces cover the worker's strings.
struct Line { const char* format; unsigned a; int band; };
static const Line messages[]={
    {"Cannot read a valid current setting. No command sent.",0,3},
    {"Refresh timed out. Check connection.",0,3},
    {"Refresh interrupted. Check connection.",0,3},
    {"Active DID unconfirmed.",0,3},
    {"Setting did not verify.",0,3},
    {"Read timed out. No command sent.",0,3},
    {"Timed out. Result unknown.",0,3},
    {"Readback timed out. Result unknown.",0,3},
    {"MG Flasher request refused (NRC %02X).",0x31,3},
    {"No matching DME acknowledgement. Setting unconfirmed.",0,3},
    {"DME rejected the checksum.",0,3},
    {"DME rejected the identifier or value.",0,3},
    {"Select the DME generation for MG Custom Code 7.3–7.3.4 first.",0,3},
    {"This control is available on Gen 2 only.",0,3},
    {"Slot validity unavailable. No command sent.",0,3},
    {"Diagnostics busy. Try again.",0,3},
    {"HSFZ unavailable. Check gateway IP.",0,4},
    {"ENET and MOST unavailable.",0,4},
    {"Multiple gateways. No command sent.",0,4},
};
// The page shows the en dash as a hyphen (mgui::setText).
static void pageText(char* out,const char* in) {
    while(*in) {
        if(!std::strncmp(in,"\xe2\x80\x93",3)) { *out++='-'; in+=3; }
        else *out++=*in++;
    }
    *out=0;
}

int main() {
    using namespace mgui;
    View v=idle();
    expect(status(v,"Refresh current settings in Options",0),"idle status");
    expect(!busy(v) && v.profile==None && pendingTile(v)==None,"idle view");
    for(unsigned g=0;g<GROUPS;++g) expect(v.setting[g]==None,"nothing known at first");
    for(unsigned t=0;t<TILES;++t) expect(!lit(v,t),"nothing lit at first");
    expect(!*slotState(v) && !*coolingState(v) && !*flapState(v),"no card states at first");

    // The original menu's requests: Refresh, then each group's choices.
    expect(COMMANDS==91 && REQUESTS==94,"91 commands and three profiles");
    expect(groupOf(0)==STATUS && valueOf(0)==0 && firstRequest(MAP)==1,"Refresh comes first");
    expect(groupOf(1)==MAP && valueOf(5)==4 && groupOf(6)==BURBLES && valueOf(11)==5,"slots 0-4, burbles 0-5");
    expect(groupOf(14)==ANTILAG && valueOf(14)==15 && valueOf(59)==60,"antilag 1,500-6,000 RPM");
    expect(request(ANTILAG,30)==29 && request(ANTILAG,14)==None && request(ANTILAG,61)==None,"antilag values");
    expect(groupOf(67)==ETHANOL_VALUE && valueOf(67)==0 && valueOf(79)==60 && valueOf(87)==100,"ethanol 0-100 % by 5");
    expect(request(ETHANOL_VALUE,60)==79 && request(ETHANOL_VALUE,7)==None,"ethanol steps");
    expect(groupOf(90)==RADIATOR && valueOf(90)==2 && groupOf(91)==None,"radiator last");
    expect(request(MAP,5)==None && request(GROUPS,0)==None,"no request beyond the menu");
    for(unsigned r=0;r<COMMANDS;++r) expect(request(groupOf(r),valueOf(r))==r,"request numbers round-trip");
    expect(!std::strcmp(mode(STATUS),"--status") && !std::strcmp(mode(MAP),"--map") &&
           !std::strcmp(mode(ETHANOL),"--ethanol-enable") && !std::strcmp(mode(ETHANOL_VALUE),"--ethanol-value") &&
           !std::strcmp(mode(RADIATOR),"--radiator"),"worker modes");

    // The original plugin's progress and failure texts.
    sending(v,STATUS,0);
    expect(busy(v) && status(v,"Reading Custom Code settings...",5),"refresh in progress");
    notStarted(v);
    expect(!busy(v) && status(v,"Could not start diagnostics",3),"worker did not start");
    run(v,MAP,2,"");
    expect(!busy(v) && status(v,"No result received from diagnostics",3),"no output");
    sending(v,COOLING,1);
    expect(status(v,"Sending live command...",5) && pendingTile(v)==4,"command in progress");

    // A gateway failure invalidates all toggles. Other map results leave cooling alone.
    for(unsigned i=0;i<sizeof messages/sizeof messages[0];++i) {
        char line[TEXT], shown[TEXT];
        std::snprintf(line,sizeof line,messages[i].format,messages[i].a);
        pageText(shown,line);
        View w=idle();
        w.setting[COOLING]=1;
        run(w,MAP,2,line);
        const unsigned cooling=messages[i].band==4?unsigned(None):1u;
        if(!status(w,shown,messages[i].band) || busy(w) || w.setting[COOLING]!=cooling) {
            std::fprintf(stderr,"FAIL: message \"%s\"\n",line);
            ++failures;
        }
    }

    // Refresh: one line per setting, as describe() writes them (Gen 2).
    v=idle();
    run(v,STATUS,0,"Map slot: 2\nBurbles: Level 1\nMax Cooling: Off\nAntilag RPM: 3000 RPM\n"
        "Exhaust flap: Open\nValet mode: Off\nEthanol override: On\nEthanol override value: 25.00%\n"
        "Radiator flap: OEM\nEthanol content: 30%\nAntilag counter: 12\nValet limits exceeded: 0\n"
        "Confirmation byte: 0x5A");
    expect(status(v,"Map slot: 2",2),"the page shows the first line");
    expect(v.setting[MAP]==2 && v.setting[BURBLES]==2 && v.setting[COOLING]==0 && v.setting[ANTILAG]==30 &&
           v.setting[EXHAUST]==2 && v.setting[VALET]==0 && v.setting[ETHANOL]==1 &&
           v.setting[ETHANOL_VALUE]==25 && v.setting[RADIATOR]==0,"every setting read");
    expect(lit(v,1) && !lit(v,0) && !lit(v,4) && lit(v,5) && !lit(v,6),"slot 2 and the open flap are lit");
    expect(active(v,request(ANTILAG,30)) && active(v,request(ETHANOL_VALUE,25)) && !active(v,request(ANTILAG,31)),
           "the read settings light their radios");
    expect(!active(v,0),"Refresh has no indicator");
    expect(!std::strcmp(coolingState(v),"OFF") && !std::strcmp(flapState(v),"OPEN") && !*slotState(v),"card states");

    // Unavailable readings and values between the menu's choices are unknown.
    run(v,STATUS,0,"Map slot: unavailable\nAntilag RPM: 1550 RPM\nEthanol override value: 60.50%\nMax Cooling: On");
    expect(status(v,"Map slot: unavailable",3),"an unreadable slot is amber");
    expect(v.setting[MAP]==None && v.setting[ANTILAG]==None && v.setting[ETHANOL_VALUE]==None &&
           v.setting[COOLING]==1 && v.setting[EXHAUST]==None,"missing refresh fields invalidated");

    // Refresh can light a tile. A tap, including on the lit tile, is read only.
    v=idle();
    run(v,STATUS,0,"Map slot: 3\nBurbles: Off");
    expect(lit(v,2) && active(v,request(BURBLES,5)),"refresh shows both slots");
    for(unsigned t=0;t<4;++t) expect(press(v,t)==None,"no map action");
    expect(readOnly(MAP) && readOnly(BURBLES),"block slot menus");
    for(unsigned g=0;g<GROUPS;++g)
        if(g!=MAP && g!=BURBLES) expect(!readOnly(g),"keep refresh and other controls");
    run(v,STATUS,0,"Map slot: 0");
    expect(!lit(v,2) && !std::strcmp(slotState(v),"SLOT 0"),"slot 0 shows beside the caption");

    // Max Cooling and the flap: the lit tile releases them.
    expect(press(v,4)==request(COOLING,1),"Max Cooling on");
    run(v,COOLING,1,"Verified: Max Cooling: On");
    expect(lit(v,4) && press(v,4)==request(COOLING,0) && !std::strcmp(coolingState(v),"ON"),"Max Cooling lit");
    expect(press(v,5)==request(EXHAUST,2) && press(v,6)==request(EXHAUST,1),"flap open and closed");
    run(v,EXHAUST,1,"Verified: Exhaust flap: Closed");
    expect(lit(v,6) && !lit(v,5) && press(v,6)==request(EXHAUST,0) && press(v,5)==request(EXHAUST,2),"flap closed");
    sending(v,EXHAUST,0);
    expect(pendingTile(v)==6,"OEM marks the held tile");
    finish(v,"Verified: Exhaust flap: OEM");
    expect(!lit(v,5) && !lit(v,6) && !std::strcmp(flapState(v),"OEM"),"flap back to OEM");

    // A command without a readback leaves its setting unknown; a rejection keeps it.
    run(v,COOLING,0,"DME rejected the checksum.");
    expect(v.setting[COOLING]==1,"rejected: unchanged");
    run(v,COOLING,0,"Setting did not verify.");
    expect(v.setting[COOLING]==None && !lit(v,4),"unverified: unknown");
    run(v,ANTILAG,40,"Verified: Antilag RPM: 4000 RPM");
    expect(v.setting[ANTILAG]==40 && active(v,request(ANTILAG,40)),"antilag verified");
    run(v,ETHANOL_VALUE,60,"Verified: Ethanol override value: 60.00%");
    expect(v.setting[ETHANOL_VALUE]==60 && v.setting[ETHANOL]==None,"the value is not the switch");
    run(v,STATUS,0,"Map slot: 2\nBurbles: Off");
    for(unsigned r=1;r<firstRequest(COOLING);++r) {
        expect(readOnly(groupOf(r)) && active(v,r)==(r==request(MAP,2) || r==request(BURBLES,5)),
               "read-only radio indicators reflect the last refresh");
    }
    run(v,VALET,1,"No matching DME acknowledgement. Setting unconfirmed.");
    expect(v.setting[VALET]==None,"unconfirmed: unknown");

    // The DME profile file and the original texts.
    expect(parseProfile("MGF73 GEN1\n",11)==0 && parseProfile("MGF73 GEN2\n",11)==1 &&
           parseProfile("disabled\n",9)==2,"the three profiles");
    expect(parseProfile("MGF73 GEN1",10)==None && parseProfile("MGF73 GEN1\nextra\n",17)==None &&
           parseProfile("MGF2 2 LE\n",10)==None,"anything else is no profile");
    for(unsigned p=0;p<PROFILES;++p)
        expect(parseProfile(profileText(p),unsigned(std::strlen(profileText(p))))==p,"profile texts round-trip");
    expect(!std::strcmp(profileSaved(1),"Gen 2 selected.") && !std::strcmp(profileSaved(None),"Could not save the DME profile."),
           "profile status texts");
    v.setting[MAP]=2;
    setProfile(v,1);
    expect(v.profile==1 && v.setting[MAP]==None && active(v,COMMANDS+1) && !active(v,COMMANDS),"Gen 2 chosen");
    v.setting[MAP]=2;
    setProfile(v,1);
    expect(v.setting[MAP]==2,"the same profile keeps what is known");

    run(v,MAP,3,"Readback timed out. Result unknown.");
    expect(v.setting[MAP]==None && !busy(v),"failed readback clears stale slot");
    v.setting[MAP]=2;
    run(v,EXHAUST,1,"ENET and MOST unavailable.");
    expect(v.setting[MAP]==None,"gateway loss invalidates other toggle directions");
    v.setting[MAP]=2;
    run(v,STATUS,0,"Refresh interrupted. Check connection.");
    expect(v.setting[MAP]==None,"failed refresh clears stale slot");

    v.setting[MAP]=3;
    run(v,STATUS,0,"Timed out. Result unknown.");
    expect(v.setting[MAP]==None,"watchdog invalidates stale slot");

    // Long output: only the first line, and never past the buffer.
    char longLine[300];
    std::memset(longLine,'x',sizeof longLine-1);
    longLine[sizeof longLine-1]=0;
    run(v,STATUS,0,longLine);
    expect(std::strlen(v.text)==TEXT-1,"truncated to the buffer");

    if(failures) { std::fprintf(stderr,"%d failure(s)\n",failures); return 1; }
    std::puts("PASS: MG Flasher view: worker output, settings read and verified, tiles, profile, failures");
    return 0;
}
