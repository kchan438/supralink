#ifndef SUPRALINK_MHD_VIEW_H
#define SUPRALINK_MHD_VIEW_H
#include "mhd_control.h"

// What the MHD+ page and the Options radio indicators show. MHD cannot report
// the active map, so every "active" value is the last one the DME echoed in
// this session. All fields are 32-bit so the screen can hash the view.
namespace mhdui {
enum { None=0xffu };

struct View { unsigned map, cooling, flap, pending, control, status, nrc; };

inline View idle() {
    View v;
    v.map=v.cooling=v.flap=v.pending=v.control=v.status=None;
    v.nrc=0;
    return v;
}

// Tile, menu and message names, in mhd_controls order.
inline const char* name(unsigned control) {
    static const char* const names[MHD_CONTROLS]={
        "Map 1","Map 2","Map 3","Map 4","Max Cooling off","Max Cooling on",
        "Exhaust flap auto","Exhaust flap open","Exhaust flap closed"};
    return control<MHD_CONTROLS?names[control]:"Request";
}

inline void sending(View& v,unsigned control) {
    v.pending=control; v.control=None; v.status=None; v.nrc=0;
}

// A worker result. Only an echoed request changes the active value.
inline void apply(View& v,const mhd_result& r) {
    v.pending=None;
    v.control=r.control; v.status=r.status; v.nrc=r.nrc;
    if(r.status!=MHD_ACCEPTED || r.control>=MHD_CONTROLS) return;
    const mhd_control& c=mhd_controls[r.control];
    if(c.function==MHD_MAP) v.map=c.value;
    else if(c.function==MHD_COOLING) v.cooling=c.value;
    else v.flap=c.value;
}

// The worker ended, or timed out, without a complete record.
inline void lost(View& v) {
    v.control=v.pending; v.status=MHD_NO_REPLY; v.nrc=0; v.pending=None;
}

inline bool active(const View& v,unsigned control) {
    if(control>=MHD_CONTROLS) return false;
    const mhd_control& c=mhd_controls[control];
    const unsigned current=c.function==MHD_MAP?v.map:c.function==MHD_COOLING?v.cooling:v.flap;
    return current==c.value;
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
    static const unsigned controls[TILES]={0,1,2,3,5,7,8};
    return tile<TILES && active(v,controls[tile]);
}
// The tile a request belongs to; releasing the flap marks the held tile.
inline unsigned tile(const View& v,unsigned control) {
    if(control<4) return control;
    if(control==4 || control==5) return 4;
    if(control==7 || (control==6 && v.flap==1)) return 5;
    if(control==8 || (control==6 && v.flap==2)) return 6;
    return None;
}
inline const char* flapState(const View& v) {
    return v.flap==0?"AUTO":v.flap==1?"HELD OPEN":v.flap==2?"HELD CLOSED":"";
}

// The status line under the map tiles; band is the topic screen's ink band.
// The includer declares snprintf (stdio on the host, the libc import on QNX).
inline void status(const View& v,char* out,unsigned size,int& band) {
    band=5;
    if(v.pending!=None) { snprintf(out,size,"Sending %s",name(v.pending)); return; }
    switch(v.status) {
    case MHD_ACCEPTED: band=2; snprintf(out,size,"%s accepted by the DME",name(v.control)); return;
    case MHD_REFUSED: band=3; snprintf(out,size,"DME refused %s, code %02X",name(v.control),v.nrc); return;
    case MHD_NO_REPLY: band=3; snprintf(out,size,"No DME reply for %s",name(v.control)); return;
    case MHD_BUSY: band=3; snprintf(out,size,"Diagnostics busy, try again"); return;
    case MHD_NO_GATEWAY: band=4; snprintf(out,size,"No diagnostic connection"); return;
    case MHD_ENGINE_OFF: band=3; snprintf(out,size,"Start the engine for Max Cooling on"); return;
    case None: band=0; snprintf(out,size,"Choose a map or setting"); return;
    default: band=4; snprintf(out,size,"Request failed"); return;
    }
}
}
#endif
