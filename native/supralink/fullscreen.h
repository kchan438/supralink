#ifndef SUPRALINK_FULLSCREEN_H
#define SUPRALINK_FULLSCREEN_H
#include "dashboard.h"
#include "guest_io.h"

// Optional Screen surface owned by the focused dashboard in fullscreen mode.
// The native HMI keeps controller focus and owns Back navigation.
extern "C" {
void *dlopen(const char*,int), *dlsym(void*,const char*);
int dlclose(void*);
void free(void*);
}
#include "fullscreen_layer.h"
namespace expanded {
// RHMI can send the initial cursor before the dashboard becomes visible.
class FooterFocus {
    unsigned cursor, expectedGain, expectedSelection, detentGain;
    int focusPage;
    bool active, cursorLost;
public:
    FooterFocus():cursor(0),expectedGain(0),expectedSelection(0),detentGain(0),focusPage(-1),active(false),cursorLost(false) {}
    void visibility(bool enable) {
        active=enable;
        if(!enable) {
            focusPage=-1; expectedGain=expectedSelection=detentGain=0; cursorLost=false;
        }
    }
    bool enabled() const { return active; }
    bool needsFocus(unsigned page) const { return cursor!=page; }
    bool request(unsigned page) {
        if(!active || !needsFocus(page)) return false;
        detentGain=0;
        expectedGain|=1u<<page;
        expectedSelection|=1u<<page;
        cursor=page;
        cursorLost=false;
        focusPage=-1;
        return true;
    }
    bool focusChanged(unsigned page,bool gained) {
        if(!active) return false;
        if(!gained) {
            if(page==cursor) cursorLost=true;
            return false;
        }
        const unsigned bit=1u<<page;
        const bool movedFromCursor=cursorLost && cursor!=page;
        if((expectedGain|detentGain)&bit) {
            // A late unsolicited gain on a requested tab is ambiguous. A
            // matching loss on the current tab confirms a new focus-only move.
            expectedGain&=~bit; detentGain&=~bit;
            if(!movedFromCursor) return false;
            expectedSelection&=~bit;
        }
        expectedSelection&=expectedGain;
        cursor=page;
        cursorLost=false;
        focusPage=page;
        return true;
    }
    bool selects(unsigned page) {
        if(!active) return false;
        const unsigned bit=1u<<page;
        if(expectedSelection&bit) {
            expectedSelection&=~bit;
            if(!cursorLost || cursor==page) return false;
        }
        expectedSelection&=expectedGain;
        if(focusPage!=int(page)) detentGain|=bit;
        cursor=page;
        cursorLost=false;
        focusPage=-1;
        return true;
    }
    int takeFocus() {
        const int result=focusPage;
        // A later selectAction is authoritative. Keep outstanding gain echoes
        // across paint until they arrive or a native loss/gain confirms a move.
        expectedSelection=0;
        focusPage=-1; detentGain=0;
        return result;
    }
};

struct Sprite { unsigned id,w,h,offset,length; };
struct Placement { unsigned model,x,y; };
struct ButtonBounds { unsigned id,standard[4],fullscreen[4]; };
static const unsigned boundsProperties[]={20,21,9,10};
#include "fullscreen_atlas.inc"

inline const Sprite *findSprite(unsigned id) {
    unsigned lo=0,hi=sizeof sprites/sizeof *sprites;
    while(lo<hi) { unsigned mid=(lo+hi)/2; if(sprites[mid].id<id) lo=mid+1; else hi=mid; }
    return lo<sizeof sprites/sizeof *sprites && sprites[lo].id==id ? &sprites[lo] : 0;
}

struct Layer {
    unsigned id,width,height;
    unsigned char *rgba;
    Layer():id(0),width(0),height(0),rgba(0) {}
    void clear() { delete[] rgba; rgba=0; width=height=id=0; }
    void resize(unsigned w,unsigned h) {
        if(width==w && height==h) return;
        // Each RGBA row reserves its PNG filter byte. Sprite rows inflate
        // directly into their final storage on Screen.
        clear(); rgba=new unsigned char[(w*4+1)*h]; width=w; height=h;
    }
};

class View {
    enum { W=1172,H=446 };
    enum { Pointer=6, Buttons=6, Position=35, Type=47, TouchId=73, InputControl=17,
           TouchDown=100, TouchMove=101, TouchUp=102 };
    void *lib,*context,*window,*event;
    DisplayLayer display;
    int contacts,finger,startX,startY,startPage;
    bool dirty,pointerHeld,seenTouch;
    int panel[2];
    unsigned short sourceX[1920];
    uint32_t row[W];
    Layer layers[sizeof layout/sizeof *layout];
    int (*makeContext)(void**,int),(*makeWindow)(void**,void*),
        (*makeGroup)(void*,const char*),(*setName)(void*,int,int,const char*),
        (*set)(void*,int,const int*),(*buffers)(void*,int),
        (*getBuffers)(void*,int,void**),(*pointer)(void*,int,void**),
        (*integer)(void*,int,int*),(*post)(void*,void*,int,const int*,int),
        (*dropWindow)(void*),(*dropContext)(void*);
    int (*makeEvent)(void**),(*dropEvent)(void*),
        (*getEvent)(void*,void*,unsigned long long),(*eventProperty)(void*,int,int*);
    template<class F> bool bind(F &f,const char *name) {
        f=reinterpret_cast<F>(dlsym(lib,name)); return f!=0;
    }
    Layer *model(unsigned id) {
        for(unsigned i=0;i<sizeof layout/sizeof *layout;++i)
            if(layout[i].model==id) return layers+i;
        return 0;
    }
    void composeRow(unsigned y) {
        memset(row,0,sizeof row);
        for(unsigned i=0;i<sizeof layers/sizeof *layers;++i) {
            const Layer &layer=layers[i];
            const Placement &pos=layout[i];
            if(!layer.rgba || pos.x+layer.width>W || y<pos.y || y-pos.y>=layer.height) continue;
            const unsigned char *src=layer.rgba+(y-pos.y)*(4*layer.width+1)+1;
            unsigned char *dst=reinterpret_cast<unsigned char*>(row+pos.x);
            if(pos.model==77 || pos.model==151) { memcpy(dst,src,4*layer.width); continue; }
            for(unsigned x=0;x<layer.width;++x,src+=4,dst+=4) {
                const unsigned alpha=src[3];
                if(alpha==255) memcpy(dst,src,4);
                else if(alpha) for(unsigned c=0;c<3;++c) dst[c]=(src[c]*alpha+dst[c]*(255-alpha)+127)/255;
            }
        }
        // The NBT Evo compositor reads B,G,R,A bytes from Screen format 8.
        // Keep PNGs in RGBA for RHMI and convert only the final, opaque row.
        for(unsigned x=0;x<W;++x) {
            const uint32_t rgba=row[x];
            row[x]=0xff000000u | ((rgba&255u)<<16) | (rgba&0xff00u) | ((rgba>>16)&255u);
        }
    }
    bool configureTouch() {
        // NO_FOCUS keeps the knob with RHMI. CONTINUE passes taps through.
        const int passThrough=1|8|32, insensitive=2;
        if(bind(makeEvent,"screen_create_event") && bind(dropEvent,"screen_destroy_event")
           && bind(getEvent,"screen_get_event") && bind(eventProperty,"screen_get_event_property_iv")
           && !makeEvent(&event) && !set(window,57,&passThrough)) return true;
        if(event) { dropEvent(event); event=0; }
        return set(window,57,&insensitive)==0;
    }
public:
    View():lib(0),context(0),window(0),event(0),contacts(0),finger(-1),startX(0),startY(0),startPage(0),dirty(false),pointerHeld(false),seenTouch(false) {}
    bool active() const { return window!=0; }
    bool visible() const { return display.shown(); }
    // last: the final page of the list, Head unit stats when Options shows it.
    int swipePage(int page,int last=G_METER_PAGE) {
        // Only our visible window's queue. Leave time for telemetry on busy frames.
        for(int i=0;event && i<32;++i) {
            int type,id,point[2];
            if(getEvent(context,event,0) || eventProperty(event,Type,&type)) { contacts=0; finger=-1; pointerHeld=false; break; }
            if(!type) break;
            if(type==InputControl) { contacts=0; finger=-1; pointerHeld=false; continue; }
            if(type==Pointer) {
                int buttons;
                if(seenTouch || eventProperty(event,Buttons,&buttons)) continue;
                const bool pressed=(buttons&1)!=0;
                if(!pressed && !pointerHeld) continue;
                type=pressed?(pointerHeld?TouchMove:TouchDown):TouchUp;
                pointerHeld=pressed;
                id=0;
            } else {
                if(type!=TouchDown && type!=TouchMove && type!=TouchUp) continue;
                // Some drivers synthesize pointer events from the same contact.
                if(!seenTouch) { contacts=0; finger=-1; pointerHeld=false; seenTouch=true; }
                if(eventProperty(event,TouchId,&id)) { contacts=0; finger=-1; continue; }
            }
            if(eventProperty(event,Position,point)) { contacts=0; finger=-1; continue; }
            if(type==TouchDown) {
                if(++contacts>1) { finger=-1; continue; }
                finger=id; startX=point[0]; startY=point[1]; startPage=page;
            } else if(type==TouchUp && contacts>0) {
                if(--contacts || finger!=id) continue;
                finger=-1;
                // Only a gesture in the dashboard body can slide it. Footer
                // taps and their slight drags remain native button actions.
                const int footerY=(400*panel[1]+H-1)/H;
                if(page!=startPage || startY>=footerY || point[1]>=footerY) continue;
                int dx=point[0]-startX, dy=point[1]-startY;
                int distance=dx<0?-dx:dx, vertical=dy<0?-dy:dy;
                if(distance>=40 && distance>vertical*2) {
                    if(dx<0 && page<last) ++page;
                    if(dx>0 && page>0) --page;
                }
            }
        }
        return page;
    }
    void close() {
        display.close();
        if(event) dropEvent(event);
        event=0; contacts=0; finger=-1; pointerHeld=seenTouch=false;
        if(window) dropWindow(window);
        if(context) dropContext(context);
        if(lib) dlclose(lib);
        window=context=lib=0;
        for(unsigned i=0;i<sizeof layers/sizeof *layers;++i) layers[i].clear();
    }
    bool open() {
        if(active()) return true;
        lib=dlopen("libscreen.so.1",2);
        const int usage=6,format=8;
        const int visible=1,origin[]={0,0};
        if(!lib || !display.open() || !display.panelSize(panel) || !bind(makeContext,"screen_create_context") || !bind(makeWindow,"screen_create_window")
           || !bind(makeGroup,"screen_create_window_group") || !bind(setName,"screen_set_window_property_cv")
           || !bind(set,"screen_set_window_property_iv") || !bind(buffers,"screen_create_window_buffers")
           || !bind(getBuffers,"screen_get_window_property_pv") || !bind(pointer,"screen_get_buffer_property_pv")
           || !bind(integer,"screen_get_buffer_property_iv") || !bind(post,"screen_post_window")
           || !bind(dropWindow,"screen_destroy_window") || !bind(dropContext,"screen_destroy_context")
           || makeContext(&context,0) || makeWindow(&window,context)) { close(); return false; }
        char name[16];
        const int length=snprintf(name,sizeof name,"%u",display.id());
        if(makeGroup(window,name) || setName(window,20,length,name) || set(window,48,&usage)
           || set(window,14,&format) || set(window,5,panel) || set(window,40,panel)
           || !configureTouch() || set(window,35,origin) || buffers(window,2)
           || set(window,51,&visible)) { close(); return false; }
        for(int x=0;x<panel[0];++x) sourceX[x]=static_cast<unsigned short>(x*W/panel[0]);
        dirty=true;
        return true;
    }
    void image(unsigned m,unsigned id) {
        Layer *l=model(m);
        if(!active() || !l || l->id==id) return;
        const Sprite *s=findSprite(id);
        if(!s) return;
        l->resize(s->w,s->h);
        const unsigned long expected=(s->w*4+1)*s->h;
        unsigned long size=expected;
        // sprite_png emits signature + IHDR + IDAT header (41 bytes),
        // then the zlib stream, the IDAT CRC and IEND (16 bytes).
        if(uncompress(l->rgba,&size,packed+s->offset+41,s->length-57) || size!=expected) { close(); return; }
        l->id=id; dirty=true;
    }
    // RGBA rows with their filter byte, as a sprite unpacks; a later image()
    // of any id replaces them.
    void rgba(unsigned m,unsigned w,unsigned h,const unsigned char *rows) {
        Layer *l=model(m);
        if(!active() || !l) return;
        l->resize(w,h);
        memcpy(l->rgba,rows,(w*4+1)*h);
        l->id=0; dirty=true;
    }
    void indexed(unsigned m,unsigned w,unsigned h,const unsigned char *rows,
                 const unsigned char *palette,unsigned color) {
        Layer *l=model(m);
        if(!active() || !l) return;
        l->resize(w,h);
        for(unsigned y=0;y<h;++y) for(unsigned x=0;x<w;++x) {
            unsigned k=rows[y*(w+1)+1+x];
            unsigned char *p=l->rgba+y*(w*4+1)+1+4*x;
            p[0]=palette?palette[k*3]:color>>16;
            p[1]=palette?palette[k*3+1]:color>>8;
            p[2]=palette?palette[k*3+2]:color;
            p[3]=palette?(k?255:0):k;
        }
        dirty=true;
    }
    void present(uint64_t now) {
        if(!active()) return;
        if(!dirty) {
            if(!display.show(now,panel[0],panel[1])) close();
            return;
        }
        void *available[2]={0,0},*pixels=0; int stride=0;
        if(getBuffers(window,37,available) || !available[0] || pointer(available[0],34,&pixels) || !pixels ||
           integer(available[0],44,&stride) || stride<panel[0]*4 || stride%4) { close(); return; }
        int lastRow=-1;
        for(int y=0;y<panel[1];++y) {
            const int sourceY=y*H/panel[1];
            if(sourceY!=lastRow) { composeRow(sourceY); lastRow=sourceY; }
            uint32_t *dst=reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(pixels)+y*stride);
            for(int x=0;x<panel[0];++x) dst[x]=row[sourceX[x]];
        }
        const int damage[]={0,0,panel[0],panel[1]};
        if(post(window,available[0],1,damage,0) || !display.show(now,panel[0],panel[1])) close();
        dirty=false;
    }
};
}
#endif
