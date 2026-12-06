// MHD+ request bytes and the page/menu state derived from worker results.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "mhd_view.h"

static int failures;
static void expect(bool ok,const char* what) {
    if(!ok) { std::fprintf(stderr,"FAIL: %s\n",what); ++failures; }
}
static bool bytes(const unsigned char* got,unsigned n,const char* hex) {
    char text[40]="";
    for(unsigned i=0;i<n && i<16;++i) std::sprintf(text+2*i,"%02X",got[i]);
    return !std::strcmp(text,hex);
}
static mhd_result result(unsigned control,unsigned status,unsigned nrc=0) {
    mhd_result r;
    std::memset(&r,0,sizeof r);
    r.magic[0]='M'; r.magic[1]='H';
    r.control=(unsigned char)control; r.status=(unsigned char)status; r.nrc=(unsigned char)nrc;
    return r;
}
static bool message(const mhdui::View& v,const char* text,int band) {
    char out[64]; int got=-1;
    mhdui::status(v,out,sizeof out,got);
    if(std::strcmp(out,text) || got!=band) {
        std::fprintf(stderr,"  status \"%s\" band %d\n",out,got);
        return false;
    }
    return true;
}

static void requests() {
    static const char* const expected[MHD_CONTROLS]={
        "2F0100","2F0101","2F0102","2F0103","2F0300","2F0301",
        "2F60FD00","2F60FD0314FE","2F60FD032328"};
    for(unsigned i=0;i<MHD_CONTROLS;++i) {
        unsigned char request[8], prefix[3];
        const unsigned n=mhd_request(i,0,request,prefix);
        expect(n>=3 && bytes(request,n,expected[i]),"request bytes");
        expect(prefix[0]==0x6f && prefix[1]==request[1] && prefix[2]==request[2],"reply prefix echoes the request");
    }
    unsigned char request[8], prefix[3];
    // Only the flap adjustments have an S55 form; releasing the flap does not.
    expect(mhd_request(7,1,request,prefix)==8 && bytes(request,8,"2F60FD0319990AFF"),"S55 flap open");
    expect(mhd_request(8,1,request,prefix)==8 && bytes(request,8,"2F60FD03E6660AFF"),"S55 flap closed");
    expect(!mhd_request(6,1,request,prefix) && !mhd_request(0,1,request,prefix),"no S55 form");
    expect(!mhd_request(MHD_CONTROLS,0,request,prefix),"unknown control");
}

static void view() {
    mhdui::View v=mhdui::idle();
    for(unsigned i=0;i<MHD_CONTROLS;++i) expect(!mhdui::active(v,i),"nothing active before the first echo");
    expect(message(v,"Choose a map or setting",0),"idle message");

    mhdui::sending(v,2);
    expect(v.pending==2 && message(v,"Sending Map 3",5),"sending message");
    expect(!mhdui::active(v,2),"a request is not active until echoed");
    mhdui::apply(v,result(2,MHD_ACCEPTED));
    expect(v.pending==mhdui::None && mhdui::active(v,2) && !mhdui::active(v,0),"map 3 accepted");
    expect(message(v,"Map 3 accepted by the DME",2),"accepted message");

    // Groups are independent: Max Cooling does not change the map.
    mhdui::sending(v,5);
    mhdui::apply(v,result(5,MHD_ACCEPTED));
    expect(mhdui::active(v,5) && !mhdui::active(v,4) && mhdui::active(v,2),"cooling on keeps map 3");

    // A refusal or a lost worker keeps the last accepted value.
    mhdui::sending(v,1);
    mhdui::apply(v,result(1,MHD_REFUSED,0x31));
    expect(mhdui::active(v,2) && !mhdui::active(v,1),"refused map keeps map 3");
    expect(message(v,"DME refused Map 2, code 31",3),"refused message");
    mhdui::sending(v,7);
    mhdui::lost(v);
    expect(v.flap==mhdui::None && v.control==7,"lost flap request");
    expect(message(v,"No DME reply for Exhaust flap open",3),"no reply message");

    mhdui::sending(v,5);
    mhdui::apply(v,result(5,MHD_ENGINE_OFF));
    expect(message(v,"Start the engine for Max Cooling on",3),"engine off message");
    mhdui::apply(v,result(0,MHD_BUSY));
    expect(message(v,"Diagnostics busy, try again",3),"busy message");
    mhdui::apply(v,result(0,MHD_NO_GATEWAY));
    expect(message(v,"No diagnostic connection",4),"no gateway message");
    mhdui::apply(v,result(MHD_CONTROLS,MHD_INVALID));
    expect(message(v,"Request failed",4) && mhdui::active(v,2),"invalid result changes nothing");
    expect(!std::strcmp(mhdui::name(8),"Exhaust flap closed") && !std::strcmp(mhdui::name(9),"Request"),"names");
}

// Seven touch tiles: maps select, the right-hand tiles hold and release.
static void tiles() {
    mhdui::View v=mhdui::idle();
    for(unsigned t=0;t<4;++t) expect(mhdui::press(v,t)==t && mhdui::tile(v,t)==t,"map tiles");
    expect(mhdui::press(v,4)==5 && mhdui::press(v,5)==7 && mhdui::press(v,6)==8,"unknown state holds");
    expect(mhdui::press(v,7)==mhdui::None,"no eighth tile");
    expect(!*mhdui::flapState(v),"no flap state before an echo");
    mhd_result r={{'M','H'},5,MHD_ACCEPTED,0,{0,0,0}};
    mhdui::apply(v,r);
    expect(mhdui::lit(v,4) && mhdui::press(v,4)==4,"cooling on releases to off");
    r.control=4; mhdui::apply(v,r);
    expect(!mhdui::lit(v,4) && mhdui::press(v,4)==5,"cooling off switches on");
    r.control=7; mhdui::apply(v,r);
    expect(mhdui::lit(v,5) && !mhdui::lit(v,6) && !std::strcmp(mhdui::flapState(v),"HELD OPEN"),"flap open");
    expect(mhdui::press(v,5)==6 && mhdui::press(v,6)==8,"open releases, closed moves");
    expect(mhdui::tile(v,6)==5,"releasing marks the open tile");
    r.control=8; mhdui::apply(v,r);
    expect(mhdui::press(v,6)==6 && mhdui::press(v,5)==7 && mhdui::tile(v,6)==6,"closed releases, open moves");
    r.control=6; mhdui::apply(v,r);
    expect(!mhdui::lit(v,5) && !mhdui::lit(v,6) && !std::strcmp(mhdui::flapState(v),"AUTO"),"flap auto");
    expect(mhdui::tile(v,6)==mhdui::None && mhdui::tile(v,4)==4 && mhdui::tile(v,8)==6,"request tiles");
}

int main() {
    requests();
    view();
    tiles();
    if(failures) return EXIT_FAILURE;
    std::puts("PASS: MHD+ request bytes, accepted/refused/lost results, status messages and tile presses");
    return EXIT_SUCCESS;
}
