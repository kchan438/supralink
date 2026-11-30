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
bool reject;
int context(void **p,int) { *p=&contexts; ++contexts; return 0; }
int window(void **p,void*) { *p=&windows; ++windows; return 0; }
int dropWindow(void*) { --windows; return 0; }
int dropContext(void*) { --contexts; return 0; }
int set(void*,int k,const int *v) {
    if(k==40) assert(v[0]==1280 && v[1]==480);
    if(k==57) assert(*v==2);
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
#undef SYMBOL
    return 0;
}
int main() {
    // The incoming state can report its default Overview focus on either
    // side of visibility. The first real move must select its tab.
    expanded::FooterFocus focus;
    focus.visibility(true);
    assert(!focus.selects(0,true));
    assert(focus.selects(2,true));
    focus.visibility(false);
    assert(!focus.selects(0,true));
    focus.visibility(true);
    assert(focus.selects(3,true));
    focus.visibility(false);
    focus.visibility(true);
    assert(focus.selects(1,true)); // no initial Overview event
    focus.visibility(false);
    focus.visibility(true);
    assert(!focus.selects(1,false)); // moving from a restored tab to Overview
    assert(focus.selects(0,true));

    expanded::View v;
    assert(v.open() && v.open() && windows==1);
    v.image(77,5100); v.image(151,52000); v.image(70,55001);
    const unsigned char mask[]={0,255};
    v.indexed(110,1,1,mask,0,0x123456);
    v.present();
    assert(posts==1 && !std::memcmp(&frame[140][64*4],"\x12\x34\x56\xff",4));
    v.present(); assert(posts==1);
    v.close(); assert(!v.active() && !contexts && !windows);
    assert(v.open());
    reject=true; v.image(77,5100); v.present();
    assert(!v.active() && !contexts && !windows);
}
