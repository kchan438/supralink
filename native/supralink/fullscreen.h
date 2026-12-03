#ifndef SUPRALINK_FULLSCREEN_H
#define SUPRALINK_FULLSCREEN_H
#include "dashboard.h"

// Optional Screen surface owned exclusively by the full-screen child state.
// The native HMI keeps controller focus and owns Back navigation.
extern "C" {
void *dlopen(const char*,int), *dlsym(void*,const char*);
int dlclose(void*);
}
namespace expanded {
inline unsigned footerState(unsigned visibleStates) {
    if(visibleStates&2) return 102;
    return (visibleStates&1)?100:0;
}
inline unsigned footerEvent(unsigned state,unsigned page) { return (state==102?2400:2500)+page; }

// Each RHMI state owns a separate footer. Entering it can focus its first
// button (Overview) before or after the visibility notification.
class FooterFocus {
    bool initial, visible;
    unsigned entryPage;
public:
    FooterFocus():initial(true),visible(false),entryPage(0) {}
    void visibility(bool shown,unsigned page=0) {
        visible=shown;
        initial=true;
        entryPage=page;
    }
    bool selects(unsigned page,bool gained) {
        if(!visible) return false;
        if(!gained) {
            if(page==entryPage) initial=false;
            return false;
        }
        if(initial && page==0) return false;
        initial=false;
        return true;
    }
};

struct Sprite { unsigned id,w,h,offset,length; };
struct Placement { unsigned model,x,y; };
struct ButtonBounds { unsigned id,standard[4],fullscreen[4]; };
static const unsigned boundsProperties[]={20,21,9,10};
#include "fullscreen_atlas.inc"

struct Layer {
    unsigned id,width,height;
    unsigned char *rgba;
    Layer():id(0),width(0),height(0),rgba(0) {}
    void clear() { delete[] rgba; rgba=0; width=height=id=0; }
    void resize(unsigned w,unsigned h) {
        if(width==w && height==h) return;
        clear(); rgba=new unsigned char[w*h*4]; width=w; height=h;
    }
};

class View {
    enum { W=1172,H=446 };
    enum { Position=35, Type=47, TouchId=73, InputControl=17,
           TouchDown=100, TouchMove=101, TouchUp=102 };
    void *lib,*context,*window,*event;
    int contacts,finger,startX,startY;
    bool dirty;
    Layer layers[sizeof layout/sizeof *layout];
    int (*makeContext)(void**,int),(*makeWindow)(void**,void*),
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
    View():lib(0),context(0),window(0),event(0),contacts(0),finger(-1),startX(0),startY(0),dirty(false) {}
    bool active() const { return window!=0; }
    int swipePage(int page) {
        // Only our visible window's queue. Leave time for telemetry on busy frames.
        for(int i=0;event && i<32;++i) {
            int type,id,point[2];
            if(getEvent(context,event,0) || eventProperty(event,Type,&type)) { contacts=0; finger=-1; break; }
            if(!type) break;
            if(type==InputControl) { contacts=0; finger=-1; continue; }
            if(type!=TouchDown && type!=TouchMove && type!=TouchUp) continue;
            if(eventProperty(event,TouchId,&id) || eventProperty(event,Position,point)) {
                contacts=0; finger=-1; continue;
            }
            if(type==TouchDown) {
                if(++contacts>1) { finger=-1; continue; }
                finger=id; startX=point[0]; startY=point[1];
            } else if(type==TouchUp && contacts>0) {
                if(--contacts || finger!=id) continue;
                finger=-1;
                int dx=point[0]-startX, dy=point[1]-startY;
                int distance=dx<0?-dx:dx, vertical=dy<0?-dy:dy;
                if(distance>=40 && distance>vertical*2) {
                    if(dx<0 && page<G_METER_PAGE) ++page;
                    if(dx>0 && page>0) --page;
                }
            }
        }
        return page;
    }
    void close() {
        if(event) dropEvent(event);
        event=0; contacts=0; finger=-1;
        if(window) dropWindow(window);
        if(context) dropContext(context);
        if(lib) dlclose(lib);
        window=context=lib=0;
        for(unsigned i=0;i<sizeof layers/sizeof *layers;++i) layers[i].clear();
    }
    bool open() {
        if(active()) return true;
        lib=dlopen("libscreen.so.1",2);
        const int usage=6,format=8,bufferSize[]={W,H},panel[]={1280,480};
        const int visible=1,zorder=1000;
        if(!lib || !bind(makeContext,"screen_create_context") || !bind(makeWindow,"screen_create_window")
           || !bind(set,"screen_set_window_property_iv") || !bind(buffers,"screen_create_window_buffers")
           || !bind(getBuffers,"screen_get_window_property_pv") || !bind(pointer,"screen_get_buffer_property_pv")
           || !bind(integer,"screen_get_buffer_property_iv") || !bind(post,"screen_post_window")
           || !bind(dropWindow,"screen_destroy_window") || !bind(dropContext,"screen_destroy_context")
           || makeContext(&context,0) || makeWindow(&window,context) || set(window,48,&usage)
           || set(window,14,&format) || set(window,5,bufferSize) || set(window,40,panel)
           || !configureTouch() || set(window,54,&zorder) || buffers(window,2)
           || set(window,51,&visible)) { close(); return false; }
        dirty=true;
        return true;
    }
    void image(unsigned m,unsigned id) {
        Layer *l=model(m);
        if(!active() || !l || l->id==id) return;
        unsigned lo=0,hi=sizeof sprites/sizeof *sprites;
        while(lo<hi) { unsigned mid=(lo+hi)/2; if(sprites[mid].id<id) lo=mid+1; else hi=mid; }
        if(lo>=sizeof sprites/sizeof *sprites || sprites[lo].id!=id) return;
        const Sprite &s=sprites[lo];
        l->resize(s.w,s.h);
        unsigned long size=s.w*s.h*4;
        if(uncompress(l->rgba,&size,packed+s.offset,s.length) || size!=s.w*s.h*4) { close(); return; }
        l->id=id; dirty=true;
    }
    void indexed(unsigned m,unsigned w,unsigned h,const unsigned char *rows,
                 const unsigned char *palette,unsigned color) {
        Layer *l=model(m);
        if(!active() || !l) return;
        l->resize(w,h);
        for(unsigned y=0;y<h;++y) for(unsigned x=0;x<w;++x) {
            unsigned k=rows[y*(w+1)+1+x];
            unsigned char *p=l->rgba+4*(y*w+x);
            p[0]=palette?palette[k*3]:color>>16;
            p[1]=palette?palette[k*3+1]:color>>8;
            p[2]=palette?palette[k*3+2]:color;
            p[3]=palette?(k?255:0):k;
        }
        dirty=true;
    }
    void present() {
        if(!active() || !dirty) return;
        void *available[2]={0,0},*pixels=0; int stride=0;
        if(getBuffers(window,37,available) || !available[0] || pointer(available[0],34,&pixels) || !pixels ||
           integer(available[0],44,&stride) || stride<W*4) { close(); return; }
        for(unsigned i=0;i<sizeof layers/sizeof *layers;++i) {
            const Layer &l=layers[i]; const Placement &pos=layout[i];
            if(!l.rgba || pos.x+l.width>W || pos.y+l.height>H) continue;
            for(unsigned y=0;y<l.height;++y) {
                const unsigned char *s=l.rgba+4*y*l.width;
                unsigned char *d=(unsigned char*)pixels+(pos.y+y)*stride+4*pos.x;
                if(pos.model==77 || pos.model==151) { memcpy(d,s,4*l.width); continue; }
                for(unsigned x=0;x<l.width;++x,s+=4,d+=4) {
                    unsigned a=s[3];
                    if(a==255) memcpy(d,s,4);
                    else if(a) for(unsigned c=0;c<3;++c) d[c]=(s[c]*a+d[c]*(255-a)+127)/255;
                }
            }
        }
        const int damage[]={0,0,W,H};
        if(post(window,available[0],1,damage,0)) close();
        dirty=false;
    }
};
}
#endif
