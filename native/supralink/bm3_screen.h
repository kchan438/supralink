#ifndef SUPRALINK_BM3_SCREEN_H
#define SUPRALINK_BM3_SCREEN_H

// Dynamic parts of the Bootmod3 page. It uses the MHD+ tile boxes and status
// lines of mhd_screen.h, so both suites share the touch targets 320-326.
// Cards, captions, tile outlines and notes are baked into artwork/page-7.png
// by bm3_art.py.
namespace topics {
namespace bm3 {
static const char* const labels[bm3ui::TILES]={"MAP 1","MAP 2","MAP 3","MAP 4","ON","OPEN","CLOSED"};
}

inline void Screen::paintBm3(const bm3ui::View& v) {
    using namespace mhd;
    const unsigned pending=bm3ui::pendingTile(v);
    for(unsigned i=0;i<bm3ui::TILES;++i) {
        const Box& b=tiles[i];
        const bool on=bm3ui::lit(v,i), sending=pending==i;
        // The setting the DME reports or accepted is filled and ringed in
        // green; a request in flight is ringed in amber.
        if(on) rect(b.x+4,b.y+4,b.w-8,b.h-8,ink(2,4));
        if(on || sending) {
            const int edge=ink(sending?3:2);
            rect(b.x+2,b.y+2,b.w-4,3,edge); rect(b.x+2,b.y+b.h-5,b.w-4,3,edge);
            rect(b.x+2,b.y+2,3,b.h-4,edge); rect(b.x+b.w-5,b.y+2,3,b.h-4,edge);
        }
        const bool map=i<4;
        const int size=map?38:34, glyphHeight=80*size/64;
        const int width=measure(bm3::labels[i],size);
        int top=b.y+(b.h-glyphHeight)/2;
        if(map) top-=10;
        label(b.x+(b.w-width)/2,top,size,on||sending?5:0,bm3::labels[i],b.w-16);
        if(map && (on || sending)) {
            // Bootmod3 reads the map back, so a lit map is the one the DME runs.
            const char* tag=sending?"SENDING":"ACTIVE";
            const int tagWidth=measure(tag,18);
            label(b.x+(b.w-tagWidth)/2,top+glyphHeight+4,18,sending?3:2,tag,b.w-16);
        }
    }
    int band;
    const char* text=bm3ui::status(v,band);
    // The worker's lines run up to 63 characters: two lines when one does not fit.
    statusLines(StatusX,StatusY,band,text,StatusWidth);
    // The last Active Sound and flap requests the DME accepted, beside their captions.
    const char* states[2]={bm3ui::soundState(v),bm3ui::flapState(v)};
    const int rows[2]={RpmY,FlapY};
    for(int j=0;j<2;++j) {
        if(!*states[j]) continue;
        const int width=measure(states[j],22);
        label(StateRight-width,rows[j],22,5,states[j],width+20);
    }
}
}
#endif
