#ifndef SUPRALINK_TUNING_SESSION_H
#define SUPRALINK_TUNING_SESSION_H
#include "tuning_option.h"
#include "mhd_view.h"
#include "bm3_view.h"
#include "mg_view.h"

namespace tuning {
// Only the foreground suite may dispatch. One worker owns the request
// through pipe drain and child exit. There is deliberately no command queue.
struct Session {
    mhdui::View mhd;
    bm3ui::View bm3;
    mgui::View mg;
    unsigned locks;

    Session():mhd(mhdui::idle()),bm3(bm3ui::idle()),mg(mgui::idle()),locks(0) {}
    static bool foreground(unsigned source,unsigned menu,bool tilesReady) {
        return source==100 ? !menu && tilesReady : source!=0 && source==menu;
    }
    bool allowed(unsigned suite,bool running) const {
        return !running && suite>=Mhd && suite<=MgFlasher && setting()==suite;
    }
    bool locked(unsigned suite) const {
        return suite>=Mhd && suite<=MgFlasher && (locks & (1u<<(suite-1)));
    }
    bool toggleLock(unsigned suite,bool running,const char* path,const char* temporary) {
        if(!allowed(suite,running)) return false;
        const unsigned next=locks^(1u<<(suite-1));
        if(!saveWord(path,temporary,next)) return false;
        locks=next;
        return true;
    }
    // A previous readback must not supply the toggle direction or leave
    // a verified status line behind on the next visit. MHD shows the
    // last acknowledgment, not live readback.
    bool leavePage() {
        if(mgui::shown()) {
            const unsigned profile=mg.profile;
            mg=mgui::idle();
            mgui::setProfile(mg,profile);
        } else if(bm3ui::shown()) bm3=bm3ui::idle();
        else return false;
        return true;
    }
    bool choose(unsigned suite,bool running,const char* path,const char* temporary) {
        if(running || suite>MgFlasher) return false;
        if(suite==setting()) return true;
        if(!saveWord(path,temporary,suite)) return false;
        const unsigned profile=mg.profile;
        setting()=suite;
        mhd=mhdui::idle();
        bm3=bm3ui::idle();
        mg=mgui::idle();
        mgui::setProfile(mg,profile);
        return true;
    }
};
}
#endif
