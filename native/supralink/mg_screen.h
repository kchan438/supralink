#ifndef SUPRALINK_MG_SCREEN_H
#define SUPRALINK_MG_SCREEN_H

// Dynamic parts of the MG Flasher page. It uses the MHD+ tile boxes and status
// lines of mhd_screen.h, so all suites share the touch targets 320-326.
// Cards, captions, tile outlines and notes are baked into artwork/page-8.png
// by mg_art.py.
namespace topics {
namespace mg {
static const char* const labels[mgui::TILES]={"SLOT 1","SLOT 2","SLOT 3","SLOT 4","ON","OPEN","CLOSED"};
// The map card's own state, right-aligned on its caption row like the others.
enum { MapStateRight=551 };
}

inline void Screen::paintMg(const mgui::View& v) {
    using namespace mhd;
    // Older atlases include an ENET-only note in this row. Draw the current
    // route policy with the same font as the other runtime labels.
    rect(617,366,520,24,next[py(370)*width+px(610)]);
    label(621,369,17,0,"Custom Code 7.3 to 7.3.4. Experimental MOST.",512);
    // Cover the slot-0 shortcut on existing atlases.
    rect(35,364,525,26,next[py(370)*width+px(30)]);
    label(40,369,17,0,"Maps and burbles are read only. Use MG Flasher.",512);
    const unsigned pending=mgui::pendingTile(v);
    for(unsigned i=0;i<mgui::TILES;++i) {
        const Box& b=tiles[i];
        const bool on=mgui::lit(v,i), sending=pending==i;
        // The setting the worker read or verified is filled and ringed in
        // green; a request in flight is ringed in amber.
        if(on) rect(b.x+4,b.y+4,b.w-8,b.h-8,ink(2,4));
        if(on || sending) {
            const int edge=ink(sending?3:2);
            rect(b.x+2,b.y+2,b.w-4,3,edge); rect(b.x+2,b.y+b.h-5,b.w-4,3,edge);
            rect(b.x+2,b.y+2,3,b.h-4,edge); rect(b.x+b.w-5,b.y+2,3,b.h-4,edge);
        }
        const bool map=i<4;
        const int size=map?38:34, glyphHeight=80*size/64;
        const int width=measure(mg::labels[i],size);
        int top=b.y+(b.h-glyphHeight)/2;
        if(map) top-=10;
        label(b.x+(b.w-width)/2,top,size,on||sending?5:0,mg::labels[i],b.w-16);
        if(map) {
            const char* tag=on?"LAST READ":"READ ONLY";
            const int tagWidth=measure(tag,18);
            label(b.x+(b.w-tagWidth)/2,top+glyphHeight+4,18,on?2:0,tag,b.w-16);
        }
    }
    int band;
    const char* text=mgui::status(v,band);
    // The worker's lines run up to 63 characters: two lines when one does not fit.
    statusLines(StatusX,StatusY,band,text,StatusWidth);
    // Slot 0, Max Cooling and the flap as last read or verified, beside their captions.
    const char* states[3]={mgui::slotState(v),mgui::coolingState(v),mgui::flapState(v)};
    const int rights[3]={mg::MapStateRight,StateRight,StateRight}, rows[3]={RpmY,RpmY,FlapY};
    for(int j=0;j<3;++j) {
        if(!*states[j]) continue;
        const int width=measure(states[j],22);
        label(rights[j]-width,rows[j],22,5,states[j],width+20);
    }
}
}
#endif
