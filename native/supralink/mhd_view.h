#ifndef SUPRALINK_MHD_VIEW_H
#define SUPRALINK_MHD_VIEW_H

// What the MHD+ page and Options > MHD+ controls show. The requests are those
// of iDriveDeck's MHD+ Suite (mhd_maps.cpp): one run of its workers per
// request, mhd_maps_worker.c for maps and Max Cooling and exhaust_flap_worker.c
// for the flap (the collector's one-shot --mhd-maps and --exhaust-flap modes),
// whose single line of output the plugin shows as it is. MHD cannot report
// the active map, so every "active" value is the last one the DME accepted in
// this session. Every field is 32-bit or text so the screen can hash the view.
// The includer declares snprintf (stdio on the host, the libc import on QNX).
namespace mhdui {
enum { None=0xffu, TEXT=128 };
// The original plugin's request functions.
enum Function { MAP=1, FLAP=2, COOLING=3 };
inline const char* mode(unsigned function) {
    return function==FLAP?"--exhaust-flap":"--mhd-maps";
}
inline const char* option(unsigned function) {
    return function==MAP?"--map":function==FLAP?"--flap":"--cooling";
}

// The requests of the original menu: map 1-4, Max Cooling off and on, exhaust
// flap auto, open and closed. Options > MHD+ controls lists them in this order.
enum { REQUESTS=9 };
struct Request { unsigned char function, value; };
static const Request requests[REQUESTS]={
    {MAP,1},{MAP,2},{MAP,3},{MAP,4},{COOLING,0},{COOLING,1},{FLAP,0},{FLAP,1},{FLAP,2}};
inline const char* name(unsigned request) {
    static const char* const names[REQUESTS]={
        "Map 1","Map 2","Map 3","Map 4","Max Cooling off","Max Cooling on",
        "Exhaust flap auto","Exhaust flap open","Exhaust flap closed"};
    return request<REQUESTS?names[request]:"";
}

struct View {
    unsigned map;        // 1-4, the last map the DME accepted
    unsigned cooling;    // the last Max Cooling reply: 0 off, 1 on
    unsigned flap;       // the last flap the DME confirmed: 0 auto, 1 open, 2 closed
    unsigned function, value;   // the request on the wire, function None when idle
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
    v.map=v.cooling=v.flap=v.function=v.value=None;
    v.band=0;
    setText(v,"");
    return v;
}
inline bool busy(const View& v) { return v.function!=None; }

// A request leaves: the original plugin's progress text. Like the original,
// a Max Cooling request clears the shown Max Cooling state until its reply.
inline void sending(View& v,unsigned function,unsigned value) {
    v.function=function; v.value=value; v.band=5;
    if(function==COOLING) v.cooling=None;
    char text[32];
    if(function==MAP) snprintf(text,sizeof text,"Requesting map %u...",value);
    else snprintf(text,sizeof text,"Sending request...");
    setText(v,text);
}
// The worker could not start (the original plugin's message).
inline void notStarted(View& v) {
    v.function=None; v.band=3;
    setText(v,"Could not start map request");
}

namespace detail {
inline bool same(const char* s,const char* text) {
    while(*text) if(*s++!=*text++) return false;
    return !*s;
}
inline bool starts(const char* s,const char* prefix) {
    while(*prefix) if(*s++!=*prefix++) return false;
    return true;
}
}

// The worker's line, without its line ending. test_mhd_view.cpp checks that
// every message of the two workers is known. Only the replies of the original
// plugin's tiles change a shown state.
inline void finish(View& v,const char* line) {
    using namespace detail;
    if(v.function==MAP && (!*line || starts(line,"Timed out") || starts(line,"Result unknown") ||
       starts(line,"Map result unknown"))) v.map=None;
    if(v.function==FLAP && (!*line || starts(line,"Timed out") || starts(line,"Result unknown") ||
       same(line,"Exhaust auto: result unknown") || same(line,"Exhaust closed: result unknown") ||
       same(line,"Exhaust open: result unknown"))) v.flap=None;
    v.function=None;
    setText(v,*line?line:"No result received from the diagnostic worker.");
    if(starts(line,"Accepted by DME: ") || starts(line,"Confirmed: ")) v.band=2;
    else if(same(line,"HSFZ unavailable. Check gateway IP.") || same(line,"ENET and MOST unavailable.") || starts(line,"Multiple gateways.")) v.band=4;
    else v.band=3;   // refused, no matching reply, busy, or the engine is off
    if(starts(line,"Accepted by DME: Map ") && line[21]>='1' && line[21]<='4' && !line[22])
        v.map=unsigned(line[21]-'0');
    else if(same(line,"Accepted by DME: Max Cooling on")) v.cooling=1;
    else if(same(line,"Accepted by DME: Max Cooling off")) v.cooling=0;
    else if(same(line,"Confirmed: Exhaust auto")) v.flap=0;
    else if(same(line,"Confirmed: Exhaust open")) v.flap=1;
    else if(same(line,"Confirmed: Exhaust closed")) v.flap=2;
}
// The original plugin clears the status 3.5 s after a confirmed flap or an
// accepted map; the tiles keep the result.
inline bool dismissed(const View& v) {
    return detail::starts(v.text,"Confirmed: ") || detail::starts(v.text,"Accepted by DME: Map ");
}
inline void clear(View& v) {
    if(!busy(v)) { v.band=0; setText(v,""); }
}

inline bool active(const View& v,unsigned request) {
    if(request>=REQUESTS) return false;
    const Request& r=requests[request];
    const unsigned current=r.function==MAP?v.map:r.function==COOLING?v.cooling:v.flap;
    return current==r.value;
}

// Touch tiles on the page: map 1-4, Max Cooling on, exhaust flap open and
// closed. ID6 handles only the first 60 components of a state, which leaves
// the dashboard room for seven. Pressing a lit right-hand tile releases it:
// Max Cooling off, or the flap back to auto. The Options menu keeps all nine
// requests.
enum { TILES=7 };
inline unsigned press(const View& v,unsigned tile) {
    switch(tile) {
    case 4: return v.cooling==1?4:5;
    case 5: return v.flap==1?6:7;
    case 6: return v.flap==2?6:8;
    default: return tile<4?tile:unsigned(None);
    }
}
inline bool lit(const View& v,unsigned tile) {
    static const unsigned shown[TILES]={0,1,2,3,5,7,8};
    return tile<TILES && active(v,shown[tile]);
}
// The tile of the request on the wire; releasing the flap marks the held tile.
inline unsigned pendingTile(const View& v) {
    if(v.function==MAP) return v.value>=1 && v.value<=4?v.value-1:unsigned(None);
    if(v.function==COOLING) return 4;
    if(v.function==FLAP) {
        if(v.value==1 || (v.value==0 && v.flap==1)) return 5;
        if(v.value==2 || (v.value==0 && v.flap==2)) return 6;
    }
    return None;
}
inline const char* flapState(const View& v) {
    return v.flap==0?"AUTO":v.flap==1?"HELD OPEN":v.flap==2?"HELD CLOSED":"";
}
// The status line; an empty text before the first request and once cleared.
inline const char* status(const View& v,int& band) {
    if(!v.text[0]) { band=0; return "Choose a map or setting"; }
    band=int(v.band);
    return v.text;
}
}
#endif
