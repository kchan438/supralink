// Exercise the real frame composer against an in-memory Screen window.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
extern "C" int uncompress(unsigned char*,unsigned long*,const unsigned char*,unsigned long);
#define dlopen test_dlopen
#define dlclose test_dlclose
#define dlsym test_dlsym
#include "fullscreen.h"
#include "boost_arc.h"

namespace {
unsigned char frame[540][1440*4+16];
unsigned panelWidth=1440, panelHeight=540;
int resolution(unsigned screen,unsigned *width,unsigned *height) {
    assert(screen==0); *width=panelWidth; *height=panelHeight; return 0;
}
const unsigned char *artPixel(unsigned x,unsigned y) {
    return &frame[(y*panelHeight+445)/446][4*((x*panelWidth+1171)/1172)];
}
unsigned posts, windows, contexts;
bool reject, rejectVisibility, rejectCompositor;
const unsigned ownedSurface=0x5432, factorySurface=0x100, cidLayer=0x80000000;
bool session,reserved,named,grouped,inLayer,layerVisible,busyLayer,rejectAttachment,registrationDelayed;
bool visibleReadback=true;
bool layerChangePending, removalPending, dashboardOnDisplay;
unsigned factoryOrders, detachRequests;
int initSession() { assert(!session); session=true; return 0; }
int destroySession() { assert(session && !reserved); session=false; return 0; }
unsigned hasSession() { return session; }
int reserveSurface(unsigned *id) {
    assert(session && !reserved && *id==0xffffffffu);
    *id=ownedSurface; reserved=true; return 0;
}
int removeSurface(unsigned id) {
    assert(id==ownedSurface && reserved);
    reserved=inLayer=layerVisible=false;
    removalPending=true;
    return 0;
}
int commit() {
    assert(session);
    // The F32 rejected this combined transaction and kept the last dashboard frame.
    const bool removedBeforeHandoff=layerChangePending && removalPending;
    layerChangePending=removalPending=false;
    if(removedBeforeHandoff) return 2;
    dashboardOnDisplay=inLayer && layerVisible;
    return 0;
}
int createGroup(void*,const char *name) { assert(reserved && name[0]); grouped=true; return 0; }
int setName(void*,int prop,int length,const char *name) {
    assert(grouped && prop==20 && length==5 && !std::strcmp(name,"21554")); named=true; return 0;
}
int getSurfaceProperties(unsigned id,expanded::SurfaceProperties *state) {
    assert(named && posts && id==ownedSurface);
    state->nativeSurface=registrationDelayed?0:0xa123;
    return 0;
}
int setOrder(unsigned layer,const unsigned *ids,int n) {
    assert(!busyLayer && layer==cidLayer && reserved);
    if(n==1) {
        assert(ids[0]==factorySurface && !layerVisible);
        ++factoryOrders;
        inLayer=false;
    } else {
        assert(n==2 && ids[0]==ownedSurface && ids[1]==factorySurface);
        if(rejectAttachment) return 1;
        inLayer=true;
    }
    layerChangePending=true;
    return 0;
}
int detachSurface(unsigned layer,unsigned id) {
    assert(layer==cidLayer && id==ownedSurface);
    ++detachRequests;
    inLayer=false;
    layerChangePending=true;
    return 0;
}
int sourceRect(unsigned id,int x,int y,int w,int h) {
    assert(id==ownedSurface && !x && !y && unsigned(w)==panelWidth && unsigned(h)==panelHeight); return 0;
}
int destRect(unsigned id,int x,int y,int w,int h) {
    assert(id==ownedSurface && !x && !y && unsigned(w)==panelWidth && unsigned(h)==panelHeight); return 0;
}
int setOpacity(unsigned id,double value) { assert(id==ownedSurface && value==1); return 0; }
int setVisible(unsigned id,unsigned v) { assert(id==ownedSurface && v<=1); layerVisible=v!=0; return 0; }
int getVisible(unsigned id,unsigned *v) { assert(id==ownedSurface); *v=visibleReadback && layerVisible; return 0; }
int listSurfaces(unsigned layer,int *n,unsigned **ids) {
    assert(layer==cidLayer); *n=1+(busyLayer || inLayer);
    *ids=static_cast<unsigned*>(std::malloc(*n*sizeof(unsigned)));
    (*ids)[0]=inLayer?ownedSurface:factorySurface;
    if(*n==2) (*ids)[1]=busyLayer?1234:factorySurface;
    return 0;
}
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
int window(void **p,void*) { *p=&windows; ++windows; grouped=named=false; return 0; }
int dropWindow(void*) { --windows; return 0; }
int dropContext(void*) { --contexts; return 0; }
int set(void*,int k,const int *v) {
    if(k==40 || k==5) assert(unsigned(v[0])==panelWidth && unsigned(v[1])==panelHeight);
    if(k==57) sensitivity=*v;
    if(k==51 && rejectVisibility) return -1;
    return 0;
}
int buffers(void*,int n) { assert(n==2); return 0; }
int buffer(void*,int,void **p) { p[0]=p[1]=frame; return 0; }
int pointer(void*,int,void **p) { *p=frame; return 0; }
int stride(void*,int,int *v) { *v=sizeof frame[0]; return 0; }
int post(void*,void*,int n,const int *rect,int) {
    assert(n==1 && rect[0]==0 && rect[1]==0 && unsigned(rect[2])==panelWidth && unsigned(rect[3])==panelHeight);
    ++posts; return reject?-1:0;
}
}
extern "C" void *test_dlopen(const char *name,int) {
    // F32 X20511I and T24081I HmiMain3D both load the GNU C++ ILM client.
    if(std::strstr(name,"libilmClient") &&
       (rejectCompositor || std::strcmp(name,"/opt/sys/lib/libilmClient.gpp.so.1"))) return 0;
    return frame;
}
extern "C" int test_dlclose(void*) { return 0; }
extern "C" void *test_dlsym(void*,const char *s) {
#define ILM(name,fn) if(!std::strcmp(s,"ilm_" name)) return reinterpret_cast<void*>(fn);
    ILM("isInitialized",hasSession) ILM("init",initSession) ILM("destroy",destroySession)
    ILM("surfaceInitialize",reserveSurface) ILM("surfaceRemove",removeSurface) ILM("commitChanges",commit)
    ILM("getPropertiesOfSurface",getSurfaceProperties) ILM("layerSetRenderOrder",setOrder) ILM("layerRemoveSurface",detachSurface)
    ILM("surfaceSetSourceRectangle",sourceRect) ILM("surfaceSetDestinationRectangle",destRect)
    ILM("surfaceSetOpacity",setOpacity) ILM("surfaceSetVisibility",setVisible) ILM("surfaceGetVisibility",getVisible)
    ILM("getSurfaceIDsOnLayer",listSurfaces)
    ILM("getScreenResolution",resolution)
#undef ILM
#define SYMBOL(name,fn) if(!std::strcmp(s,"screen_" name)) return reinterpret_cast<void*>(fn);
    SYMBOL("create_context",context) SYMBOL("create_window",window)
    SYMBOL("create_window_group",createGroup) SYMBOL("set_window_property_cv",setName)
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

    // Both native footers can select Overview before the state is visible.
    // Re-requesting it would queue a second selection behind the first detent.
    expanded::FooterFocus standard,child;
    assert(!standard.selects(0));
    standard.visibility(true);
    assert(!standard.needsFocus(0));
    assert(standard.selects(1)); // first detent selects Oil
    standard.visibility(false);
    assert(!child.selects(0));
    child.visibility(true);
    assert(child.needsFocus(1)); // restore Oil onto a different cursor
    child.focusChanged(1,true);
    child.focusChanged(0,false); // losing another tab cannot move the cursor
    assert(!child.needsFocus(1));

    // RHMI retained Oil across this re-entry and sent no gained or select
    // notification before the first reverse detent. Accept Overview directly.
    child.visibility(false);
    child.visibility(true);
    assert(!child.needsFocus(1));
    assert(child.selects(0));
    assert(child.selects(1)); // one forward detent returns to Oil

    // Activity in the hidden parent tracks its cursor without changing page.
    assert(!standard.selects(3));
    standard.visibility(true);
    assert(standard.needsFocus(1));
    assert(standard.selects(1));
    assert(!standard.needsFocus(1));

    expanded::View v;
    // A functioning QNX Screen window alone cannot put SupraLink on the CID.
    rejectCompositor=true;
    assert(!v.open() && !v.active() && !contexts && !windows && !events);
    rejectCompositor=false;
    busyLayer=true;
    assert(!v.open() && !session && !reserved);
    busyLayer=false;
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
    v.image(77,5100); v.image(151,52000);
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
    v.present(20);
    // The unlit dial track is visible even before the first boost sample.
    assert(!std::memcmp(artPixel(197,47),"\x2d\x25\x0d\xff",4));
    assert(posts==1 && inLayer && layerVisible && !std::memcmp(artPixel(64,140),"\x56\x34\x12\xff",4));
    for(unsigned wheel=0;wheel<4;++wheel) {
        unsigned x=wheel%2?1000:714, y=215+103*(wheel/2);
        for(unsigned channel=0;channel<3;++channel) {
            unsigned shift=8*channel;
            assert(artPixel(x,y)[channel]==((pressureColors[wheel]>>shift)&255));
            assert(artPixel(x,y+37)[channel]==((temperatureColors[wheel]>>shift)&255));
        }
    }
    assert(!std::memcmp(artPixel(818,191),"\xfa\xfa\xfa\xff",4));
    v.present(40); assert(posts==1);
    // The selected G Meter icon is part of the native footer sprite. Check
    // the actual fullscreen framebuffer so a missing sixth sprite fails here.
    v.image(151,52005);
    v.present(60); assert(posts==2);
    assert(!std::memcmp(artPixel(825,423),"\xff\xdf\x78\xff",4));
    assert(frame[panelHeight-1][panelWidth*4-1]==255 && frame[panelHeight-1][panelWidth*4]==0);
    assert(dashboardOnDisplay);
    v.close(); assert(!v.active() && !contexts && !windows && !events);
    assert(!dashboardOnDisplay && !removalPending && factoryOrders==1 && detachRequests==0);
    assert(!reserved && !inLayer && !session);
    panelWidth=1280; panelHeight=480;
    assert(v.open());
    v.image(77,5100);
    boost_arc::Renderer arc;
    arc.render(270);
    v.indexed(70,boost_arc::WIDTH,boost_arc::HEIGHT,arc.raw,boost_arc::palette,0);
    v.image(151,52005); v.present(70);
    // At maximum boost the top of the dial is blue. An invalid sample
    // clears the overlay and reveals the track again on the same surface.
    assert(!std::memcmp(artPixel(197,47),"\xfa\xa9\x00\xff",4));
    arc.render(-1);
    v.indexed(70,boost_arc::WIDTH,boost_arc::HEIGHT,arc.raw,boost_arc::palette,0);
    v.present(72);
    assert(!std::memcmp(artPixel(197,47),"\x2d\x25\x0d\xff",4));
    assert(!std::memcmp(artPixel(825,423),"\xff\xdf\x78\xff",4));
    assert(frame[panelHeight-1][panelWidth*4-1]==255);
    v.close();
    session=true; // A client already used by the HMI belongs to its original owner.
    rejectAttachment=true;
    assert(v.open());
    v.present(80);
    assert(!v.active() && session && !reserved && !inLayer);
    rejectAttachment=false;
    visibleReadback=false;
    assert(v.open());
    v.present(100);
    assert(!v.active() && session && !reserved && !inLayer);
    visibleReadback=true; session=false;
    registrationDelayed=true;
    assert(v.open() && !v.visible());
    v.present(200);
    assert(v.active() && !v.visible() && !inLayer);
    registrationDelayed=false;
    v.present(260);
    assert(v.visible() && inLayer); // registration completed after first post
    busyLayer=true;
    const unsigned beforeForeignLayer=factoryOrders, beforeDetach=detachRequests;
    v.present(1300); // ownership of the foreground changed
    assert(!v.active() && !inLayer && !reserved && !session);
    assert(!dashboardOnDisplay && factoryOrders==beforeForeignLayer && detachRequests==beforeDetach+1);
    busyLayer=false;
    registrationDelayed=true;
    assert(v.open());
    v.present(2000);
    v.present(4100);
    assert(!v.active() && !inLayer && !reserved && !session);
    registrationDelayed=false;
    rejectVisibility=true;
    assert(!v.open() && !v.active() && !contexts && !windows && !events);
    rejectVisibility=false;
    assert(v.open());
    touch(102,5,630,245); assert(v.swipePage(2)==2);
    reject=true; v.image(77,5100); v.present(4200);
    assert(!v.active() && !contexts && !windows && !events);
    reject=false;
    inputAvailable=false;
    assert(v.open() && sensitivity==2 && !events && v.swipePage(2)==2);
    v.close();
}
