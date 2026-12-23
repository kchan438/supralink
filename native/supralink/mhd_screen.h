#ifndef SUPRALINK_MHD_SCREEN_H
#define SUPRALINK_MHD_SCREEN_H

// Dynamic parts of the MHD+ page. Cards, captions, tile outlines and notes are
// baked into artwork/page-5.png by mhd_art.py, which reads the tile boxes from
// here; resources.py places the touch targets on the same boxes.
namespace topics {
namespace mhd {
struct Box { short x, y, w, h; };
// mhdui tile order: map 1-4, Max Cooling on, exhaust flap open and closed.
static const Box tiles[mhdui::TILES]={
    {40,58,248,111},{304,58,248,111},{40,180,248,111},{304,180,248,111},
    {621,58,512,81},
    {621,257,248,81},{885,257,248,81},
};
static const char* const labels[mhdui::TILES]={"MAP 1","MAP 2","MAP 3","MAP 4","ON","OPEN","CLOSED"};
// The workers' lines run up to 55 characters: two lines when one does not fit.
enum { StatusX=41, StatusY=300, LineGap=28, StatusWidth=510, StateRight=1132, RpmY=22, FlapY=221 };
}

inline void Screen::statusLines(int x,int y,int band,const char* text,int available) {
    // The route caption already identifies the outage. Use the body for recovery.
    if(band==4 && tuningRoute==Unavailable) text="Check adapter power and ENET gateway.";
    if(measure(text,24)<=available) { label(x,y+6,24,band,text,available); return; }
    int length=0, split=-1;
    while(text[length]) ++length;
    for(int i=0;i<length;++i) {
        if(text[i]!=' ') continue;
        const int d=i>length/2?i-length/2:length/2-i, best=split>length/2?split-length/2:length/2-split;
        if(split<0 || d<best) split=i;
    }
    if(split<0 || split>=mhdui::TEXT) { label(x,y+6,24,band,text,available); return; }
    char first[mhdui::TEXT];
    for(int i=0;i<split;++i) first[i]=text[i];
    first[split]=0;
    label(x,y,22,band,first,available);
    label(x,y+mhd::LineGap,22,band,text+split+1,available);
}

inline void Screen::paintMhd(const snapshot& data,const mhdui::View& v) {
    using namespace mhd;
    char text[64];
    const unsigned pending=mhdui::pendingTile(v);
    for(unsigned i=0;i<mhdui::TILES;++i) {
        const Box& b=tiles[i];
        const bool on=mhdui::lit(v,i), sending=pending==i;
        // The setting the DME accepted is filled and ringed in green; a request
        // in flight is ringed in amber.
        if(on) rect(b.x+4,b.y+4,b.w-8,b.h-8,ink(2,4));
        if(on || sending) {
            const int edge=ink(sending?3:2);
            rect(b.x+2,b.y+2,b.w-4,3,edge); rect(b.x+2,b.y+b.h-5,b.w-4,3,edge);
            rect(b.x+2,b.y+2,3,b.h-4,edge); rect(b.x+b.w-5,b.y+2,3,b.h-4,edge);
        }
        const bool map=i<4;
        const int size=map?38:34, glyphHeight=80*size/64;
        const int width=measure(labels[i],size);
        int top=b.y+(b.h-glyphHeight)/2;
        if(map) top-=10;
        label(b.x+(b.w-width)/2,top,size,on||sending?5:0,labels[i],b.w-16);
        if(map && (on || sending)) {
            const char* tag=sending?"SENDING":"LAST ACCEPTED";
            const int tagWidth=measure(tag,18);
            label(b.x+(b.w-tagWidth)/2,top+glyphHeight+4,18,sending?3:2,tag,b.w-16);
        }
    }
    int band;
    const char* status=mhdui::status(v,band);
    statusLines(StatusX,StatusY,band,status,StatusWidth);

    // Live engine speed beside the Max Cooling caption: ON needs a running engine.
    // ::RPM is the snapshot channel; topics::RPM is a layout key.
    char value[24];
    const bool rpm=(data.valid & BIT(::RPM))!=0;
    if(rpm) number(value,sizeof value,data.value[::RPM],0);
    snprintf(text,sizeof text,"%s RPM",rpm?value:"--");
    int width=measure(text,22);
    label(StateRight-width,RpmY,22,rpm?5:0,text,width+20);
    // The last flap position the DME accepted, beside its caption.
    const char* flap=mhdui::flapState(v);
    if(*flap) {
        width=measure(flap,22);
        label(StateRight-width,FlapY,22,5,flap,width+20);
    }
}
}
#endif
