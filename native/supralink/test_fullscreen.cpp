// Exercise the real frame composer against an in-memory Screen window.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
extern "C" int uncompress(unsigned char*,unsigned long*,const unsigned char*,unsigned long);
#define dlopen test_dlopen
#define dlclose test_dlclose
#define dlsym test_dlsym
#include "fullscreen.h"
#include "free_notice.h"
#include "boost_arc.h"
#include "dashboard_preferences.h"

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
int sensitivity;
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
    assert(std::strcmp(s,"screen_create_event")); // RHMI receives all CID input.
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
#undef SYMBOL
    return 0;
}
static void checkFullscreenPreference() {
    char directory[]="/tmp/supralink-dashboard-XXXXXX";
    assert(mkdtemp(directory));
    char file[128], temporary[128];
    snprintf(file,sizeof file,"%s/prefs",directory);
    snprintf(temporary,sizeof temporary,"%s/staging",directory);
    DashboardPreferences prefs;
    // A new install enables shift lights. Save failure keeps both the current
    // checkbox state and its on-disk value, including when reopened.
    prefs.load(file);
    assert(prefs.shiftLights() && !prefs.alertFlashEnabled());
    assert(prefs.toggle(DashboardPreferences::ShiftLights,file,temporary));
    assert(!prefs.shiftLights());
    DashboardPreferences lightsOff;
    lightsOff.load(file);
    assert(!lightsOff.shiftLights() && !lightsOff.alertFlashEnabled());
    assert(!lightsOff.toggle(DashboardPreferences::ShiftLights,file,directory));
    assert(!lightsOff.shiftLights());
    prefs.load(file);
    assert(!prefs.shiftLights());
    // Older four-byte preferences carry the existing temperature and light bits.
    unsigned old=5;
    FILE *legacy=fopen(file,"wb");
    assert(legacy && fwrite(&old,sizeof old,1,legacy)==1 && fclose(legacy)==0);
    prefs.load(file);
    assert(prefs.alertFlashEnabled());
    assert(prefs.bits==old && prefs.shiftLights() && !prefs.fullscreen());
    assert(prefs.toggle(DashboardPreferences::Fullscreen,file,temporary));
    assert(prefs.fullscreen() && prefs.showFullscreen(true,true));
    assert(!prefs.showFullscreen(true,false));   // native Options has focus
    assert(!prefs.showFullscreen(false,false));  // Back to My Vehicle
    DashboardPreferences relaunched;
    relaunched.load(file);
    assert(relaunched.bits==(old | (1u<<11)) && relaunched.fullscreen());
    assert(!relaunched.showFullscreen(false,true)); // focus before visibility
    assert(relaunched.showFullscreen(true,true));
    assert(!relaunched.toggle(DashboardPreferences::Fullscreen,file,directory) && relaunched.fullscreen());
    assert(relaunched.toggle(DashboardPreferences::Fullscreen,file,temporary) && !relaunched.fullscreen());
    prefs.load(file);
    assert(prefs.bits==old && !prefs.showFullscreen(true,true));
    prefs.setMetric(true);
    assert(prefs.save(file,temporary));
    DashboardPreferences metricLaunch;
    metricLaunch.load(file);
    assert(metricLaunch.metric() && !metricLaunch.fullscreen());
    assert(metricLaunch.toggle(DashboardPreferences::Fullscreen,file,temporary));
    DashboardPreferences fullscreenLaunch;
    fullscreenLaunch.load(file);
    assert(fullscreenLaunch.metric() && fullscreenLaunch.fullscreen());
    fullscreenLaunch.setMetric(false);
    assert(fullscreenLaunch.save(file,temporary));
    metricLaunch.load(file);
    assert(!metricLaunch.metric() && metricLaunch.fullscreen());
    assert(metricLaunch.connection()==DashboardPreferences::Automatic);
    for(int choice=1;choice<=2;++choice) {
        DashboardPreferences::Connection mode=static_cast<DashboardPreferences::Connection>(choice);
        metricLaunch.setConnection(mode);
        assert(metricLaunch.save(file,temporary));
        DashboardPreferences next;
        next.load(file);
        assert(next.connection()==mode && next.fullscreen() && !next.metric());
        next.setMetric(true);
        assert(next.connection()==mode);
    }
    DashboardPreferences allEnabled;
    allEnabled.load(file);
    const unsigned previousBits=allEnabled.bits;
    assert(allEnabled.shiftLights() && allEnabled.fullscreen() && !allEnabled.metric());
    assert(allEnabled.toggle(DashboardPreferences::ShiftLights,file,temporary));
    prefs.load(file);
    assert(!prefs.shiftLights() && prefs.bits==(previousBits ^ 1u));
    assert(prefs.toggle(DashboardPreferences::ShiftLights,file,temporary));
    allEnabled.load(file);
    assert(allEnabled.shiftLights() && allEnabled.bits==previousBits);
    assert(allEnabled.toggle(DashboardPreferences::AlertFlashDisabled,file,temporary));
    allEnabled.setConnection(DashboardPreferences::MostOnly);
    assert(allEnabled.save(file,temporary));
    prefs.load(file);
    assert(!prefs.alertFlashEnabled() && prefs.shiftLights() && prefs.fullscreen());
    assert(prefs.connection()==DashboardPreferences::MostOnly);
    assert(!prefs.toggle(DashboardPreferences::AlertFlashDisabled,file,directory));
    assert(!prefs.alertFlashEnabled());
    assert(prefs.toggle(DashboardPreferences::AlertFlashDisabled,file,temporary));
    assert(prefs.alertFlashEnabled() && prefs.connection()==DashboardPreferences::MostOnly);
    assert(!unlink(file) && !rmdir(directory));
}

// Map a physical tap on the 1280 x 480 CID into the dashboard's logical
// coordinates and check every footer target. Overlap makes dispatch ambiguous.
template<size_t N>
static int footerButtonAt(bool fullscreen, int screenX, int screenY,
                          const expanded::ButtonBounds (&targets)[N], int count) {
    const int x = screenX * 1440 / 1280 - 180;
    const int y = screenY * 540 / 480 - 62;
    int hit = -1;
    for (const expanded::ButtonBounds& button : targets) {
        if (button.id < 350 || int(button.id) >= 350+count) continue;
        const int* r = fullscreen ? button.fullscreen : button.standard;
        if (x >= int(r[0]) && x < int(r[0] + r[2]) &&
            y >= int(r[1]) && y < int(r[1] + r[3])) {
            assert(hit == -1);
            hit = int(button.id);
        }
    }
    return hit;
}

// Six base tab centers on the F32 1280 x 480 panel (incl. Trackday).
static const int fullscreenIconX[] = {378,483,588,692,797,902};

static void checkFooterTapTargets(bool fullscreen, bool stats) {
    // Screen coordinates derived from the centered 6-tab and 7-tab layouts.
    const int standardX[] = {489,574,659,745,830,915};
    const int sevenStandard[] = {446,531,617,702,787,873,958};
    const int sevenFull[] = {325,430,535,640,745,850,955};
    const int* centers = stats ? (fullscreen ? sevenFull : sevenStandard) : (fullscreen ? fullscreenIconX : standardX);
    const int count = stats ? 7 : 6;
    // The seven-tab list (page_list.h) is footerBounds row 1, here numbered by slot.
    expanded::ButtonBounds seven[7];
    for (int slot = 0; slot < 7; ++slot) {
        seven[slot] = expanded::footerBounds[1][slot];
        seven[slot].id = 350 + slot;
    }
    auto hit = [=](int x, int y) {
        return stats ? footerButtonAt(fullscreen,x,y,seven,count)
                     : footerButtonAt(fullscreen,x,y,expanded::buttonBounds,count);
    };
    const int row = fullscreen ? 455 : 443;
    for (int page = 0; page < count; ++page) {
        const int target = 350 + page;
        for (int dx : {-16, 0, 16})
            for (int dy : {-10, 0, 10})
                assert(hit(centers[page] + dx, row + dy) == target);
        assert(hit(centers[page], row - 32) == -1);
        if (page+1 < count) {
            const int boundary = (centers[page] + centers[page + 1]) / 2;
            assert(hit(boundary - 3, row) == target);
            assert(hit(boundary + 3, row) == target + 1);
        }
    }
}

#include "test_dashboard_frames.h"
int main(int argc,char** argv) {
    if(argc==2 && !strcmp(argv[1],"--frames")) {
        for(int i=0;i<8;++i) {
            readout::setBold(i&4);
            renderFrames(i&1,i&2,true);
        }
        return 0;
    }
    checkFullscreenPreference();
    checkFooterTapTargets(false,false);
    checkFooterTapTargets(false,true);
    checkFooterTapTargets(true,false);
    checkFooterTapTargets(true,true);
    // Glyph centers projected onto the 1280 x 480 fullscreen dashboard.
    unsigned checked=0;
    assert(expanded::boundsProperties[0]==20 && expanded::boundsProperties[1]==21);
    for(const expanded::ButtonBounds& button : expanded::buttonBounds) {
        if(button.id<350 || button.id>355) continue;
        const int page=int(button.id)-350;
        assert(button.standard[0]==322+96*page && button.standard[1]==413);
        // RHMI first offsets into the ID6 canvas, then scales it to the CID.
        const int *r=button.fullscreen;
        const int centerX=(180+r[0]+r[2]/2)*1280/1440;
        const int centerY=(62+r[1]+r[3]/2)*480/540;
        assert(abs(centerX-fullscreenIconX[page])<=2 && abs(centerY-455)<=2);
        checked|=1u<<page;
    }
    assert(checked==0x3f);
    // The OK label is centred at (1030,342) in the 1172 x 400 artwork.
    // The tire widget underneath it returns to full size after dismissal.
    bool foundOK=false;
    for(const expanded::ButtonBounds& button : expanded::buttonBounds) {
        for(bool full : {false,true}) {
            const int* normal=expanded::touchBounds(button,full,false);
            const int* r=expanded::touchBounds(button,full,true);
            if(button.id!=326) { assert(r==normal); continue; }
            foundOK=true;
            auto hit=[](const int* box,int sx,int sy) {
                const int x=sx*1440/1280-180, y=sy*540/480-62;
                return x>=box[0] && x<box[0]+box[2] && y>=box[1] && y<box[1]+box[3];
            };
            const int x=full?1125:1097, y=full?368:371;
            assert(hit(r,x,y) && hit(r,x-75,y-18) && hit(r,x+75,y+18));
            assert(!hit(r,x-104,y) && !hit(r,x+104,y));
            assert(!hit(r,x,y-28) && !hit(r,x,y+28));
            assert(hit(normal,x-104,y) && hit(normal,x,y-28));
        }
    }
    assert(foundOK);
    expanded::FooterFocus cursor;
    cursor.visibility(true);
    freenotice::Notice notice;
    notice.visible=notice.counted=true;
    notice.since=1000;
    assert(!notice.focusChanged(cursor,0,true) && notice.visible);
    assert(!notice.focusChanged(cursor,1,true) && cursor.takeFocus()==-1);
    assert(!notice.rotarySelect(cursor,2) && notice.visible);
    assert(notice.tapOK(6,1,1800));
    assert(notice.rotarySelect(cursor,3) && !notice.visible);
    assert(notice.focusChanged(cursor,4,true) && cursor.takeFocus()==4);
    // The tuning page moves the seven Overview body targets onto its tiles.
    assert(sizeof expanded::tileBounds/sizeof *expanded::tileBounds==7);
    for(unsigned j=0;j<7;++j) {
        const expanded::ButtonBounds& tile=expanded::tileBounds[j];
        assert(tile.id==320+j && tile.standard[2]>0 && tile.standard[3]>0 && tile.fullscreen[2]>0);
        bool overview=false;
        for(const expanded::ButtonBounds& button : expanded::buttonBounds)
            if(button.id==tile.id) overview=button.standard[0]!=tile.standard[0] || button.standard[1]!=tile.standard[1];
        assert(overview);
    }
    // Removing the selected page can focus its new neighbour automatically.
    expanded::FooterFocus restored;
    restored.visibility(true);
    assert(restored.selects(5));
    restored.visibility(false);
    assert(!restored.selects(6) && !restored.focusChanged(6,true));
    restored.visibility(true);
    assert(restored.request(4));
    assert(!restored.focusChanged(4,true) && !restored.selects(4));
    assert(restored.selects(6)); // intentional next detent reaches stats
    restored.visibility(false);
    restored.visibility(true);
    assert(restored.request(6,true)); // same page, different physical slot

    expanded::FooterFocus footer;
    assert(!footer.selects(0)); // initial selection may precede dashboard entry
    footer.visibility(true);
    assert(!footer.needsFocus(0));
    assert(footer.selects(1));
    assert(!footer.focusChanged(1,true)); // late gain for the same detent
    assert(footer.takeFocus()==-1);
    // Standard RHMI can move focus without a selection action. Restore the
    // selected page in both directions when this is the only event delivered.
    assert(footer.focusChanged(2,true) && footer.takeFocus()==2);
    assert(footer.focusChanged(1,true) && footer.takeFocus()==1);
    assert(footer.focusChanged(2,true) && footer.selects(2));
    assert(footer.takeFocus()==-1); // one detent, focus before select
    assert(footer.selects(3) && footer.selects(4) && footer.selects(3));
    assert(!footer.focusChanged(4,true)); // queued gain for an older detent
    assert(footer.takeFocus()==-1 && !footer.needsFocus(3));
    // A focus request sent after a dashboard swipe may be acknowledged after
    // a subsequent detent. Neither echo should take the later page back.
    assert(footer.request(2));
    assert(footer.selects(1));
    assert(!footer.focusChanged(2,true) && !footer.selects(2));
    assert(!footer.needsFocus(1) && footer.takeFocus()==-1);
    assert(footer.selects(2)); // genuine reversal to the same tab
    assert(footer.request(3));
    assert(!footer.focusChanged(3,true)); // this target produces no select echo
    assert(footer.selects(4) && footer.selects(3));
    assert(footer.request(2));
    assert(!footer.selects(2)); // another target produces no gained echo
    assert(footer.selects(3));
    assert(!footer.focusChanged(3,false));
    assert(footer.focusChanged(2,true) && footer.takeFocus()==2);
    assert(footer.request(3));
    assert(footer.selects(4)); // no echo at all from the request
    assert(footer.takeFocus()==-1);
    assert(footer.selects(3) && footer.selects(2)); // subsequent burst
    assert(footer.request(3));
    assert(footer.takeFocus()==-1); // no acknowledgement before next presentation
    assert(footer.selects(4) && footer.selects(3) && footer.selects(2));
    // A delayed programmatic gain can arrive AFTER the frame boundary
    // and after a real detent. Only a genuine reversal may take it back.
    for(int reversal=0;reversal<3;++reversal) {
        expanded::FooterFocus crossed;
        crossed.visibility(true);
        assert(crossed.request(2) && crossed.takeFocus()==-1);
        assert(crossed.selects(3));
        if(reversal==0) {
            assert(!crossed.focusChanged(2,true));
            assert(crossed.takeFocus()==-1 && !crossed.needsFocus(3));
        } else if(reversal==1) {
            assert(crossed.selects(2) && !crossed.needsFocus(2));
        } else {
            assert(!crossed.focusChanged(3,false));
            assert(crossed.focusChanged(2,true) && crossed.takeFocus()==2);
        }
    }
    // Options leaves the dashboard visible, but removes its input focus.
    footer.visibility(false);
    assert(!footer.selects(4) && !footer.focusChanged(4,true));
    assert(!footer.request(4) && footer.takeFocus()==-1);
    footer.visibility(true);
    assert(!footer.needsFocus(2));
    assert(footer.selects(1));

    expanded::View v;
    // A functioning QNX Screen window alone cannot put SupraLink on the CID.
    rejectCompositor=true;
    assert(!v.open() && !v.active() && !contexts && !windows);
    rejectCompositor=false;
    busyLayer=true;
    assert(!v.open() && !session && !reserved);
    busyLayer=false;
    assert(v.open() && v.open() && windows==1);
    assert(sensitivity==2); // The fullscreen artwork lets RHMI receive every gesture.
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
    assert(!std::memcmp(artPixel(197,47),"\x33\x28\x17\xff",4));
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
    // The selected G Meter icon (the fifth tab) is part of the native footer
    // sprite. Check the actual fullscreen framebuffer so a missing sprite fails here.
    v.image(151,52004);
    v.present(60); assert(posts==2);
    // On the 6-tab footer, tab 4 (G Meter) shifts left by 48 px (777 -> 729).
    assert(!std::memcmp(artPixel(729,423),"\xff\xdf\x78\xff",4));
    // A Home bar with its peak pointer arrives as RGBA rows (markedImage in
    // plugin.cpp); a later image() of the same sprite replaces it again.
    v.image(73,51450); v.present(61);
    unsigned char sprite[4];
    std::memcpy(sprite,artPixel(1047,36),4);
    static unsigned char bar[(213*4+1)*20];
    for(unsigned y=0;y<20;++y) for(unsigned x=0;x<213;++x)
        std::memcpy(bar+y*(213*4+1)+1+4*x,"\x12\x34\x56\xff",4);
    v.rgba(73,213,20,bar); v.present(62);
    assert(!std::memcmp(artPixel(1047,36),"\x56\x34\x12\xff",4));
    v.image(73,51450); v.present(63);
    assert(!std::memcmp(artPixel(1047,36),sprite,4) && std::memcmp(sprite,"\x56\x34\x12\xff",4));
    assert(frame[panelHeight-1][panelWidth*4-1]==255 && frame[panelHeight-1][panelWidth*4]==0);
    assert(dashboardOnDisplay);
    v.close(); assert(!v.active() && !contexts && !windows);
    assert(!dashboardOnDisplay && !removalPending && factoryOrders==1 && detachRequests==0);
    assert(!reserved && !inLayer && !session);
    panelWidth=1280; panelHeight=480;
    assert(v.open());
    v.image(77,5101); // Exercise the same live arc over the metric face.
    boost_arc::Renderer arc;
    arc.render(270);
    v.indexed(70,boost_arc::WIDTH,boost_arc::HEIGHT,arc.raw,0,boost_arc::BLUE);
    v.image(151,52004); v.present(70);
    // At maximum boost the top of the dial is blue. An invalid sample
    // clears the overlay and reveals the track again on the same surface.
    assert(!std::memcmp(artPixel(197,47),"\xff\xb6\x00\xff",4));
    arc.render(-1);
    v.indexed(70,boost_arc::WIDTH,boost_arc::HEIGHT,arc.raw,0,boost_arc::BLUE);
    v.present(72);
    assert(!std::memcmp(artPixel(197,47),"\x33\x28\x17\xff",4));
    // The filtered footer can move an edge pixel. Check the selected icon inside its tile.
    unsigned bluePixels=0;
    for(int y=409;y<437;++y) for(int x=716;x<744;++x)
        bluePixels+=artPixel(x,y)[0]>220 && artPixel(x,y)[1]>190 && artPixel(x,y)[2]<150;
    assert(bluePixels>20);
    assert(frame[panelHeight-1][panelWidth*4-1]==255);

    expanded::Layer body;
    body.resize(1172,400,true);
    const unsigned char *storage=body.pixels;
    body.resize(1280,430,true);
    assert(storage==body.pixels);
    body.resize(1172,400,true);
    assert(storage==body.pixels);
    body.clear();
    // Alternate opaque native plates and transparent Home overlays. The
    // overlay must still reveal the dial and show warnings after each swap.
    static unsigned char topicRows[(1280+1)*430];
    const unsigned char colors[]={0,0,0, 0x12,0x34,0x56};
    for(int i=0;i<3;++i) {
        std::memset(topicRows,1,sizeof topicRows);
        v.topic(1280,430,topicRows,colors);
        v.present(73);
        assert(!std::memcmp(artPixel(197,47),"\x56\x34\x12\xff",4));
        std::memset(topicRows,0,sizeof topicRows);
        topicRows[48*1173+1+197]=1;
        v.topic(1172,400,topicRows,colors);
        v.present(74);
        assert(!std::memcmp(artPixel(197,47),"\x33\x28\x17\xff",4));
        assert(!std::memcmp(artPixel(197,48),"\x56\x34\x12\xff",4));
    }
    const int detents[]={0,1,2,3,4,5,4,5,4,3,2,1,0};
    for(unsigned n=0;n<sizeof detents/sizeof *detents;++n) {
        v.image(151,52000+detents[n]);
        v.present(73+n);
        for(int tab=0;tab<6;++tab) {
            bool blue=false;
            // Read the displayed glyph, excluding the rounded selector.
            for(int y=409;y<437;++y) for(int x=332+96*tab;x<360+96*tab;++x)
                if(artPixel(x,y)[0]>220 && artPixel(x,y)[1]>190 && artPixel(x,y)[2]<150) blue=true;
            assert(blue==(tab==detents[n]));
        }
    }
    v.close();
    session=true; // A client already used by the HMI belongs to its original owner.
    rejectAttachment=true;
    assert(v.open());
    unsigned prepared=0;
    auto prepare=[](void *owner) {
        // Input should stay inset during registration, then move before the
        // first visible frame, even if the compositor rejects the new order.
        assert(!registrationDelayed && !dashboardOnDisplay && !inLayer);
        ++*static_cast<unsigned*>(owner);
    };
    v.present(80,prepare,&prepared);
    assert(prepared==1);
    assert(!v.active() && session && !reserved && !inLayer);
    rejectAttachment=false;
    visibleReadback=false;
    assert(v.open());
    v.present(100);
    assert(!v.active() && session && !reserved && !inLayer);
    visibleReadback=true; session=false;
    registrationDelayed=true;
    assert(v.open() && !v.visible());
    v.present(200,prepare,&prepared);
    assert(prepared==1);
    assert(v.active() && !v.visible() && !inLayer);
    registrationDelayed=false;
    v.present(260,prepare,&prepared);
    assert(prepared==2);
    v.present(270,prepare,&prepared);
    assert(prepared==2);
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
    assert(!v.open() && !v.active() && !contexts && !windows);
    rejectVisibility=false;
    assert(v.open());
    reject=true; v.image(77,5100); v.present(4200);
    assert(!v.active() && !contexts && !windows);
    reject=false;
    assert(v.open() && sensitivity==2);
    v.close();
    for(int i=0;i<8;++i) {
        readout::setBold(i&4);
        renderFrames(i&1,i&2,false);
    }
}
