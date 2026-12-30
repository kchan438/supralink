#ifndef SUPRALINK_BM3_VIEW_H
#define SUPRALINK_BM3_VIEW_H

// What the Bootmod3 page and Options > Bootmod3 controls show. The requests
// are those of iDriveDeck's Bootmod3 Suite (bootmod3_suite.cpp): one run of
// its worker (bootmod3_suite_worker.c, the collector's one-shot --bm3 mode)
// per request, whose single line of output the plugin shows as it is. Unlike
// MHD, Bootmod3 reports the active map: the worker reads it on explicit
// refresh and after each map request. Active Sound, the exhaust flap and the
// burble preset show the last request the DME accepted or verified in this
// session. Every field is 32-bit or text so the screen can hash the view.
// The includer declares snprintf (stdio on the host, the libc import on QNX).
namespace bm3ui {
enum { None=0xffu, TEXT=128 };
// The worker's modes, numbered as the original plugin's request functions.
enum Function { MAP=1, FLAP=2, SOUND=3, BURBLES=4, CURRENT_MAP=5 };
inline const char* mode(unsigned function) {
    return function==MAP?"--map":function==FLAP?"--flap":function==SOUND?"--sound":
           function==BURBLES?"--burbles":"--current-map";
}

// The requests of the original menus, in their order: map 1-4, exhaust flap
// OEM control, open and closed, Active Sound off and on, burbles off and
// aggression 4, 8 and 12.
enum { REQUESTS=13 };
struct Request { unsigned char function, value; };
static const Request requests[REQUESTS]={
    {MAP,1},{MAP,2},{MAP,3},{MAP,4},{FLAP,0},{FLAP,1},{FLAP,2},{SOUND,0},{SOUND,1},
    {BURBLES,0},{BURBLES,1},{BURBLES,2},{BURBLES,3}};
inline const char* name(unsigned request) {
    static const char* const names[REQUESTS]={
        "Map 1","Map 2","Map 3","Map 4","OEM control","Request open","Request closed","Off","On",
        "Off","Aggression 4","Aggression 8","Aggression 12"};
    return request<REQUESTS?names[request]:"";
}

struct View {
    unsigned map;        // 1-4 as the DME last reported it
    unsigned flap;       // last accepted: 0 OEM control, 1 open, 2 closed
    unsigned sound;      // last accepted: 0 off, 1 on
    unsigned burbles;    // last verified: 0 off, 1-3 for aggression 4, 8 and 12
    unsigned function, value;   // the request on the wire, function None when idle
    unsigned group;      // the request function the status text answers
    unsigned band;       // the topic screen's ink band for the status text
    char text[TEXT];
};

inline void setText(View& v,const char* text) {
    unsigned i=0;
    for(;text[i] && i+1<TEXT;++i) v.text[i]=text[i];
    for(;i<TEXT;++i) v.text[i]=0;
}
inline View idle() {
    View v;
    v.map=v.flap=v.sound=v.burbles=v.function=v.value=None;
    v.group=MAP; v.band=0;
    setText(v,"");
    return v;
}
inline bool busy(const View& v) { return v.function!=None; }
// The status function a request reports to: the current-map read belongs to the maps.
inline unsigned group(unsigned function) { return function==CURRENT_MAP?unsigned(MAP):function; }

// A request leaves: the original plugin's progress text.
inline void sending(View& v,unsigned function,unsigned value) {
    v.function=function; v.value=value; v.group=group(function); v.band=5;
    char text[32];
    if(function==MAP) snprintf(text,sizeof text,"Requesting map %u...",value);
    else if(function==CURRENT_MAP) snprintf(text,sizeof text,"Reading current map...");
    else snprintf(text,sizeof text,"Sending request...");
    setText(v,text);
}
// The worker could not start (the original plugin's message).
inline void notStarted(View& v,unsigned function) {
    v.function=None; v.group=group(function); v.band=3;
    setText(v,"Could not start map request");
}

namespace detail {
inline bool starts(const char* s,const char* prefix) {
    while(*prefix) if(*s++!=*prefix++) return false;
    return true;
}
inline bool same(const char* s,const char* text) {
    while(*text) if(*s++!=*text++) return false;
    return !*s;
}
// A decimal number at s, which then points past it; None without digits.
inline unsigned number(const char*& s) {
    if(*s<'0' || *s>'9') return None;
    unsigned n=0;
    while(*s>='0' && *s<='9' && n<1000) n=n*10+unsigned(*s++-'0');
    return n;
}
inline unsigned slot(unsigned n) { return n>=1 && n<=4?n:unsigned(None); }
// "<prefix><n>": n, with rest pointing past it; None otherwise.
inline unsigned numbered(const char* line,const char* prefix,const char*& rest) {
    if(!starts(line,prefix)) return None;
    rest=line;
    while(*prefix++) ++rest;
    return number(rest);
}
}

// The worker's line, without its line ending. Each case is a message of
// bootmod3_suite_worker.c; test_bm3_view.cpp checks that every one is known.
inline void finish(View& v,const char* line) {
    using namespace detail;
    const unsigned function=v.function, value=v.value;
    v.function=None; v.group=group(function);
    setText(v,*line?line:"No result received from the diagnostic worker.");
    const char *rest="", *burble="";
    const unsigned current=numbered(line,"Current map: ",rest);
    const unsigned requested=numbered(line,"Map ",rest);
    const unsigned preset=numbered(line,"Burble preset ",burble);
    if(same(line,"ENET and MOST unavailable.") || same(line,"HSFZ unavailable. Check gateway IP.") || starts(line,"Multiple gateways.")) {
        v.map=v.flap=v.sound=v.burbles=None;
        v.band=4;
    } else if(requested!=None && starts(rest," refused (NRC ")) {
        while(*rest && !starts(rest,"Current map: ")) ++rest;
        v.map=slot(numbered(rest,"Current map: ",rest));
        v.band=3;
    } else if(current!=None) {
        v.map=slot(current); v.band=2;
    } else if(requested!=None && same(rest," verified by DME readback.")) {
        v.map=slot(requested); v.band=2;
    } else if(requested!=None && starts(rest," change unconfirmed. Current map: ")) {
        rest+=34; v.map=slot(number(rest)); v.band=3;
    } else if(same(line,"Map change unconfirmed. Current map unavailable.") ||
              same(line,"Current map unavailable.") || starts(line,"Current map read refused (NRC ")) {
        v.map=None; v.band=3;
    } else if(same(line,"Exhaust flap request accepted by DME.")) {
        if(function==FLAP) v.flap=value;
        v.band=2;
    } else if(same(line,"Active Sound request accepted by DME.")) {
        if(function==SOUND) v.sound=value;
        v.band=2;
    } else if(same(line,"Burbles off, verified by DME readback.")) {
        v.burbles=0; v.band=2;
    } else if(preset!=None && same(burble," verified by DME readback.")) {
        v.burbles=preset==4?1u:preset==8?2u:preset==12?3u:unsigned(None); v.band=2;
    } else {
        if(function==CURRENT_MAP) v.map=None;
        if(!*line || starts(line,"Result unknown") || same(line,"Map result unknown.") || starts(line,"Timed out") || starts(line,"Readback timed out") ||
           starts(line,"Exhaust flap result unknown") || starts(line,"Active Sound result unknown") ||
           starts(line,"Burble write refused") || starts(line,"Burble request incomplete")) {
            if(function==MAP) v.map=None;
            if(function==SOUND) v.sound=None;
            if(function==FLAP) v.flap=None;
            if(function==BURBLES) v.burbles=None;
        }
        v.band=3;   // refused, unconfirmed, busy, or a CustomROM outside the profile list
    }
}

inline bool active(const View& v,unsigned request) {
    if(request>=REQUESTS) return false;
    const Request& r=requests[request];
    const unsigned current=r.function==MAP?v.map:r.function==FLAP?v.flap:r.function==SOUND?v.sound:v.burbles;
    return current==r.value;
}

// Touch tiles on the page, on the MHD+ tile boxes: map 1-4, Active Sound on,
// exhaust flap open and closed. Pressing a lit right-hand tile releases it:
// Active Sound off, or the flap back to OEM control. Burbles stay in Options.
enum { TILES=7 };
inline unsigned press(const View& v,unsigned tile) {
    switch(tile) {
    case 4: return v.sound==1?7:8;
    case 5: return v.flap==1?4:5;
    case 6: return v.flap==2?4:6;
    default: return tile<4?tile:unsigned(None);
    }
}
inline bool lit(const View& v,unsigned tile) {
    static const unsigned shown[TILES]={0,1,2,3,8,5,6};
    return tile<TILES && active(v,shown[tile]);
}
// The tile of the request on the wire; releasing the flap marks the held tile.
inline unsigned pendingTile(const View& v) {
    if(v.function==MAP) return v.value>=1 && v.value<=4?v.value-1:unsigned(None);
    if(v.function==SOUND) return 4;
    if(v.function==FLAP) {
        if(v.value==1 || (v.value==0 && v.flap==1)) return 5;
        if(v.value==2 || (v.value==0 && v.flap==2)) return 6;
    }
    return None;
}
inline const char* flapState(const View& v) {
    return v.flap==0?"OEM CONTROL":v.flap==1?"HELD OPEN":v.flap==2?"HELD CLOSED":"";
}
inline const char* soundState(const View& v) {
    return v.sound==0?"OFF":v.sound==1?"ON":"";
}
// The status line; an empty text before the first request.
inline const char* status(const View& v,int& band) {
    if(!v.text[0]) { band=0; return "Choose a map or setting"; }
    band=int(v.band);
    return v.text;
}
}
#endif
