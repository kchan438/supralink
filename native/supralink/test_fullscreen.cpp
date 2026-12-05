// Exercise the real frame composer against an in-memory Screen window.
#include <cassert>
#include <cstring>
extern "C" int uncompress(unsigned char*,unsigned long*,const unsigned char*,unsigned long);
#define dlopen test_dlopen
#define dlclose test_dlclose
#define dlsym test_dlsym
#include "fullscreen.h"

namespace {
unsigned char frame[446][1172*4+16];
unsigned posts, windows, contexts;
bool reject, rejectVisibility;
struct Touch { int type,id,x,y; };
Touch queue[32], current;
int count, next, sensitivity, events;
bool inputAvailable=true;
void touch(int type,int id,int x,int y) { queue[count++]=Touch{type,id,x,y}; }
int makeEvent(void **p) { *p=&current; ++events; return 0; }
int dropEvent(void*) { --events; return 0; }
int getEvent(void*,void*,unsigned long long timeout) {
    assert(timeout==0);
    current=next<count?queue[next++]:Touch{};
    if(!current.type) next=count=0;
    return 0;
}
int eventProperty(void*,int key,int *value) {
    if(key==47) *value=current.type;
    else if(key==73) *value=current.id;
    else if(key==35) { value[0]=current.x; value[1]=current.y; }
    else return -1;
    return 0;
}
int context(void **p,int) { *p=&contexts; ++contexts; return 0; }
int window(void **p,void*) { *p=&windows; ++windows; return 0; }
int dropWindow(void*) { --windows; return 0; }
int dropContext(void*) { --contexts; return 0; }
int set(void*,int k,const int *v) {
    if(k==40) assert(v[0]==1280 && v[1]==480);
    if(k==57) sensitivity=*v;
    if(k==51 && rejectVisibility) return -1;
    return 0;
}
int buffers(void*,int n) { assert(n==2); return 0; }
int buffer(void*,int,void **p) { p[0]=p[1]=frame; return 0; }
int pointer(void*,int,void **p) { *p=frame; return 0; }
int stride(void*,int,int *v) { *v=sizeof frame[0]; return 0; }
int post(void*,void*,int,const int*,int) { ++posts; return reject?-1:0; }
}
extern "C" void *test_dlopen(const char*,int) { return frame; }
extern "C" int test_dlclose(void*) { return 0; }
extern "C" void *test_dlsym(void*,const char *s) {
#define SYMBOL(name,fn) if(!std::strcmp(s,"screen_" name)) return reinterpret_cast<void*>(fn);
    SYMBOL("create_context",context) SYMBOL("create_window",window)
    SYMBOL("set_window_property_iv",set) SYMBOL("create_window_buffers",buffers)
    SYMBOL("get_window_property_pv",buffer) SYMBOL("get_buffer_property_pv",pointer)
    SYMBOL("get_buffer_property_iv",stride) SYMBOL("post_window",post)
    SYMBOL("destroy_window",dropWindow) SYMBOL("destroy_context",dropContext)
    if(inputAvailable) {
        SYMBOL("create_event",makeEvent) SYMBOL("destroy_event",dropEvent)
        SYMBOL("get_event",getEvent) SYMBOL("get_event_property_iv",eventProperty)
    }
#undef SYMBOL
    return 0;
}
int main() {
    const expanded::ButtonBounds *meter=0;
    for(unsigned i=0;i<sizeof expanded::buttonBounds/sizeof *expanded::buttonBounds;++i)
        if(expanded::buttonBounds[i].id==2355) meter=expanded::buttonBounds+i;
    assert(meter && expanded::boundsProperties[0]==20 && expanded::boundsProperties[1]==21);
    assert(meter->standard[0]==823 && meter->standard[1]==422);
    assert(meter->fullscreen[0]==873 && meter->fullscreen[1]==440);
    assert(expanded::footerState(0)==0 && expanded::footerState(1)==100);
    assert(expanded::footerState(2)==102 && expanded::footerState(3)==102);
    assert(expanded::footerEvent(100,5)==2505 && expanded::footerEvent(102,5)==2405);

    // The incoming state can report its default Overview focus on either
    // side of visibility. The first real move must select its tab.
    expanded::FooterFocus focus;
    focus.visibility(true,2);
    assert(!focus.selects(0,true));
    assert(!focus.selects(3,false) && !focus.selects(0,true));
    assert(focus.selects(2,true));
    focus.visibility(false);
    assert(!focus.selects(4,true)); // delayed event from the footer that went behind the child
    assert(!focus.selects(0,true));
    focus.visibility(true,3);
    assert(focus.selects(3,true));
    focus.visibility(false);
    focus.visibility(true,1);
    assert(focus.selects(1,true)); // no initial Overview event
    focus.visibility(false);
    focus.visibility(true,1);
    assert(!focus.selects(1,false)); // moving from a restored tab to Overview
    assert(focus.selects(0,true));

    expanded::View v;
    assert(v.open() && v.open() && windows==1);
    assert(sensitivity==41 && events==1);
    touch(100,3,700,240); touch(101,3,580,243);
    assert(v.swipePage(1)==1); // a drag commits on release
    touch(102,3,510,245); assert(v.swipePage(1)==2);
    touch(100,5,500,240); touch(102,5,630,245); assert(v.swipePage(2)==1);
    touch(100,5,500,240); touch(102,5,630,245); assert(v.swipePage(0)==0);
    touch(100,5,500,240); touch(102,5,370,245); assert(v.swipePage(4)==5);
    touch(100,5,500,240); touch(102,5,370,245); assert(v.swipePage(5)==5);
    touch(100,5,500,240); touch(102,5,630,245); assert(v.swipePage(5)==4);
    touch(100,5,500,240); touch(102,5,505,242); assert(v.swipePage(2)==2);
    touch(100,5,500,240); touch(102,5,550,330); assert(v.swipePage(2)==2);
    touch(100,5,500,240); touch(100,6,550,240);
    touch(102,6,560,240); touch(102,5,630,245); assert(v.swipePage(2)==2);
    touch(100,5,500,240); assert(v.swipePage(2)==2);
    v.image(77,5100); v.image(151,52000); v.image(70,55001);
    const unsigned char mask[]={0,255};
    v.indexed(110,1,1,mask,0,0x123456);
    // Front-left, front-right, rear-left and rear-right each receive separate
    // pressure and temperature layers. The context sits above the first pair.
    const unsigned pressureColors[]={0x00a9fa,0x00f53a,0xff393e,0xfafafa};
    const unsigned temperatureColors[]={0xff393e,0x97aab4,0x00f53a,0x00a9fa};
    for(unsigned wheel=0;wheel<4;++wheel) {
        v.indexed(118+2*wheel,1,1,mask,0,pressureColors[wheel]);
        v.indexed(119+2*wheel,1,1,mask,0,temperatureColors[wheel]);
    }
    v.indexed(129,1,1,mask,0,0xfafafa);
    v.present();
    assert(posts==1 && !std::memcmp(&frame[140][64*4],"\x12\x34\x56\xff",4));
    for(unsigned wheel=0;wheel<4;++wheel) {
        unsigned x=wheel%2?1000:714, y=215+103*(wheel/2);
        for(unsigned channel=0;channel<3;++channel) {
            unsigned shift=16-8*channel;
            assert(frame[y][x*4+channel]==((pressureColors[wheel]>>shift)&255));
            assert(frame[y+37][x*4+channel]==((temperatureColors[wheel]>>shift)&255));
        }
    }
    assert(!std::memcmp(&frame[191][818*4],"\xfa\xfa\xfa\xff",4));
    v.present(); assert(posts==1);
    // The selected G Meter icon is part of the native footer sprite. Check
    // the actual fullscreen framebuffer so a missing sixth sprite fails here.
    v.image(151,52005);
    v.present(); assert(posts==2);
    assert(!std::memcmp(&frame[423][825*4],"\x78\xdf\xff\xff",4));
    v.close(); assert(!v.active() && !contexts && !windows && !events);
    rejectVisibility=true;
    assert(!v.open() && !v.active() && !contexts && !windows && !events);
    rejectVisibility=false;
    assert(v.open());
    touch(102,5,630,245); assert(v.swipePage(2)==2);
    reject=true; v.image(77,5100); v.present();
    assert(!v.active() && !contexts && !windows && !events);
    reject=false;
    inputAvailable=false;
    assert(v.open() && sensitivity==2 && !events && v.swipePage(2)==2);
    v.close();
}
