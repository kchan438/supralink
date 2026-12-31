#include "../src/plugin_factory.h"
#include "dashboard.h"
#include "factory_tires.h"
#include "cds_pedals.h"
#include "cds_fuel.h"
#include "full_load.h"
#include "cds_acceleration.h"
#include "g_meter.h"
#include "reading_hold.h"
#include "worker_process.h"
#include "guest_io.h"
#include "readout.h"
#include "boost_arc.h"
#include "boost_peak.h"
#include "topic_screen.h"
#include "tuning_session.h"
#include "fullscreen.h"
#include "dashboard_preferences.h"
#include "tire_editor.h"
#include "limit_settings.h"
#include "shift_points.h"
#include "bar_colors.h"
#include "font_style.h"
#include "value_display.h"
#include "peak_markers.h"
#include "home_peaks.h"
#include "app_identity.h"

namespace bmw {
// F32 libCoreFramework.A stores the image path followed by its 24-byte buffer.
class BufferStream { unsigned storage[6]; public: ~BufferStream(); };
class Image {
    BasicString<char> path;
    BufferStream stream;
public:
    Image(const unsigned char*,unsigned);
};
}

extern "C" {
struct timespec32 { int sec,nsec; };
struct pollfd { int fd; short events,revents; };
int pipe(int*),read(int,void*,unsigned),poll(pollfd*,unsigned,int);
int pthread_create(int*,const void*,void*(*)(void*),void*),pthread_join(int,void**);
int spawn(const char*,int,const int*,const void*,char *const*,char *const*);
int clock_gettime(int,timespec32*),snprintf(char*,unsigned,const char*,...);
int strcmp(const char*,const char*);
void *fopen(const char*,const char*);
unsigned fread(void*,unsigned,unsigned,void*),fwrite(const void*,unsigned,unsigned,void*);
int fclose(void*),rename(const char*,const char*);
}
#include "stats_sampler.h"
#include "tuning_process.h"
namespace {
const char profilePreference[]=SUPRALINK_APP_DIR "tire-profile";
const char limitPreference[]=SUPRALINK_APP_DIR "warning-limits";
const char shiftPreference[]=SUPRALINK_APP_DIR "shift-points";
const char barPreference[]=SUPRALINK_APP_DIR "bar-colors";
const char barTemporary[]=SUPRALINK_APP_DIR "bar-colors.tmp";
const char fontPreference[]=SUPRALINK_APP_DIR "font-style";
const char fontTemporary[]=SUPRALINK_APP_DIR "font-style.tmp";
const char valuePreference[]=SUPRALINK_APP_DIR "value-display";
const char valueTemporary[]=SUPRALINK_APP_DIR "value-display.tmp";
const char peakPreference[]=SUPRALINK_APP_DIR "peak-markers";
const char peakTemporary[]=SUPRALINK_APP_DIR "peak-markers.tmp";
const char statsPreference[]=SUPRALINK_APP_DIR "head-unit-stats";
const char statsTemporary[]=SUPRALINK_APP_DIR "head-unit-stats.tmp";
const char trackdayPreference[]=SUPRALINK_APP_DIR "trackday-config";
const char trackdayTemporary[]=SUPRALINK_APP_DIR "trackday-config.tmp";
const char noticePath[]=SUPRALINK_APP_DIR "free-notice";
const char noticeTemporary[]=SUPRALINK_APP_DIR "free-notice.tmp";
const char tuningTemporary[]=SUPRALINK_APP_DIR "tuning-suite.tmp";
const char lockPath[]=SUPRALINK_APP_DIR "tuning-preferences";
const char lockTemporary[]=SUPRALINK_APP_DIR "tuning-preferences.tmp";
const char tuningPreference[]=SUPRALINK_APP_DIR "tuning-suite";
// The MG Flasher DME profile (mg_view.h), chosen under Options and read by its worker.
char mgProfilePath[]=SUPRALINK_APP_DIR "mg-flasher-profile";
const char mgProfileTemporary[]=SUPRALINK_APP_DIR "mg-flasher-profile.tmp";
const unsigned poll_key=0x53554c4b;
const unsigned sample_key=0x53554c53;
const unsigned page_frame_key=0x53554c50;
const unsigned acceleration_key=0x53554c47;
char collectorPath[]=SUPRALINK_APP_DIR SUPRALINK_COLLECTOR;
char collectorLibs[]="LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib";
const char prefsTemporary[]=SUPRALINK_APP_DIR "supralink.prefs.tmp";
const char prefs[]=SUPRALINK_APP_DIR "supralink.prefs";
uint64_t milliseconds() {
    timespec32 t;
    if(clock_gettime(2,&t)) return 0;
    return (uint64_t)(unsigned)t.sec*1000+(unsigned)t.nsec/1000000;
}
int step(double value,double low,double high,int count) {
    if(value<=low) return 0;
    if(value>=high) return count;
    return (int)((value-low)*count/(high-low)+.5);
}
}
class SupraLink: public bmw::PluginApp, private tuning::Session {
    int child,input;
    int watcher,ack[2];
    unsigned streamGeneration;
    bool watching;
    int control[2];
    unsigned sentPage,sentGeneration;
    FullLoad load;
    unsigned char sentLoad;
    bool newGVisit;
    tires::Settings tireSettings;
    tires::Editor tireEditor;
    tires::RotaryInput tireKnob;
    tires::Field focusedTireField;
    unsigned tireState;
    unsigned used;
    snapshot pending;
    snapshot primary;
    ReadingHold hold;
    int searchChild,searchInput;
    uint64_t searchAfter;
    char searchHost[16];
    bool searchRequested;
    unsigned displayedGateway;
    int tireChild,tireInput;
    unsigned tireUsed;
    uint64_t tireRetry,tireCompleteAt;
    factory_tires tirePending,factory;
    bool visible;
    enum { FooterImage=13 };
    DashboardPreferences preferences;
    unsigned generation, images[FooterImage+1];
    CdsPedals pedals;
    CdsFuel fuel;
    CdsAcceleration acceleration;
    gm::Model meter;
    trackday::GTrace trackdayTrace;
    uint64_t meterSince;
    static bool usesAcceleration(int page) { return page==G_METER_PAGE || page==TRACKDAY_PAGE; }
    unsigned cdsFault;
    uint64_t retry;
    BoostPeak peak;
    // Drive peaks and footer warning markers, across all pages.
    drive::Watch watch;
    // Options > Warning limits.
    warnings::Editor limitEditor;
    tires::RotaryInput limitKnob;
    unsigned focusedLimit;
    // Options > Shift lights > Shift points.
    shiftpoints::Settings shiftSettings;
    shiftpoints::Editor shiftEditor;
    tires::RotaryInput shiftKnob;
    unsigned focusedShift;
    snapshot data;
    // A Home bar with its peak pointer (Options > Peak markers).
    homepeaks::Bar homeBar;
    readout::Renderer renderer;
    boost_arc::Renderer boostArc;
    bool boostArcNeedsPublish;
    topics::DashboardScreen topics;
    tuning::Process request;
    uint64_t mhdClearAt;
    // The radio indicators of Options > MG Flasher controls as last sent, one bit per request.
    unsigned mgSent[(mgui::REQUESTS+31)/32];
    bool mgSentValid;
    expanded::View fullscreen;
    bool dashboardVisible, pageFramePending;
    uint64_t hideAt;
    expanded::FooterFocus footerFocus;
    bool dashboardFocused, dashboardFocusKnown, fullscreenVisible;
    enum { NoticeLayout=16 };
    unsigned footerLayout;
    bool restoreFooter;
    unsigned tuningMenuState;
    bool returnToOptions;
    // Head unit stats: the sampler thread, its latest sample, the page's text
    // and the HMI's CPU use on the dashboard page shown before it.
    hustats::Sampler statsSampler;
    hustats::Baseline hmiBaseline;
    hustats::Sample statsSample;
    hustats::View statsView;
    unsigned statsSerial, statsOpenSerial;
    uint64_t statsBuiltAt;
    bool statsOpen;
    void invalidateFrame() {
        memset(previous_band,0xff,sizeof previous_band);
        memset(images,0,sizeof images);
        boostArcNeedsPublish=true;
        topics.force=true;
        topics.hasFrame=false;
    }
    void setTouchBounds(bool active) {
        const unsigned list=topics.list;
        // The tuning page moves the Overview body targets onto its tiles.
        const bool tiles=topics.page==pagelist::MHD_PAGE;
        const unsigned layout=(active?1u:0u)|(list<<1)|(tiles?8u:0u)|(topics.notice.visible?unsigned(NoticeLayout):0u);
        if(dashboardVisible && dashboardFocused && footerLayout!=layout) {
            // The dashboard also displays the standard RHMI layers after a
            // Screen failure. Keep the input bounds aligned to that surface.
            for(unsigned i=0;i<sizeof expanded::buttonBounds/sizeof *expanded::buttonBounds;++i) {
                const unsigned id=expanded::buttonBounds[i].id;
                const expanded::ButtonBounds* button=&expanded::buttonBounds[i];
                // Showing or hiding OK alone only moves the tire target.
                if((footerLayout^layout)==NoticeLayout && button->id!=expanded::noticeOK.id) continue;
                // A footer tab sits where the page list puts it: five to seven centred tabs.
                const int page=int(id)-350;
                if(page>=0 && page<pagelist::MAX_TABS) {
                    if(!pagelist::shown(page,list)) continue;
                    button=&expanded::footerBounds[pagelist::tabs(list)-pagelist::BASE_TABS][pagelist::slot(page,list)];
                }
                const unsigned tile=id-expanded::tileBounds[0].id;
                if(tiles && tile<sizeof expanded::tileBounds/sizeof *expanded::tileBounds) button=&expanded::tileBounds[tile];
                const int* bounds=expanded::touchBounds(*button,active,topics.notice.visible);
                for(unsigned j=0;j<sizeof expanded::boundsProperties/sizeof *expanded::boundsProperties;++j) {
                    bmw::Parcel value;
                    value.writeInt32(bounds[j]);
                    setProperty(id,expanded::boundsProperties[j],value);
                }
            }
            footerLayout=layout;
        }
    }
    static void prepareFullscreen(void *owner) {
        static_cast<SupraLink*>(owner)->setTouchBounds(true);
    }
    void syncFullscreenMode() {
        const bool active=fullscreen.visible();
        // Also restore the inset targets if the compositor rejected the handoff.
        setTouchBounds(active);
        if(fullscreenVisible==active) return;
        fullscreenVisible=active;
        invalidateFrame();
    }
    char previous_text[sizeof readout::rows / sizeof readout::rows[0]][32];
    unsigned previous_band[sizeof readout::rows / sizeof readout::rows[0]];
    bool save() { return preferences.save(prefs,prefsTemporary); }
    // Only the dispatcher reads snapshots and updates models. Post one ready
    // event, then wait for its acknowledgement before rearming the pipe.
    static void* watchInput(void *context) {
        SupraLink *app=static_cast<SupraLink*>(context);
        pollfd f[2]={{app->input,1,0},{app->ack[0],1,0}};
        while(poll(f,2,-1)>0 && !f[1].revents) {
            bmw::Parcel p; p.writeUInt32(sample_key); p.writeUInt32(app->streamGeneration);
            bmw::Message m(0x40000003,p); app->post(m);
            char token;
            if(read(app->ack[0],&token,1)!=1 || token!='r') break;
        }
        return 0;
    }
    void closeInput() {
        if(watching) {
            write(ack[1],"q",1);
            close(ack[1]);
            pthread_join(watcher,0);
            close(ack[0]); watching=false;
        }
        ++streamGeneration;
        if(input>=0) close(input);
        input=-1; used=0;
        hold.clear();
        primary=snapshot();
        topics.forgetGateway();
        data=snapshot();
        if(topics.page==G_METER_PAGE) {
            meter.interrupt(); meterSince=milliseconds();
        }
        if(topics.page==TRACKDAY_PAGE) {
            trackdayTrace.interrupt(); meterSince=milliseconds();
        }
        for(int i=0;i<2;++i) {
            if(control[i]>=0) close(control[i]);
            control[i]=-1;
        }
    }
    // Options > Color coding > Bar colors: the radio indicators follow the stored mode.
    void barModels() {
        for(unsigned m=0;m<barcolors::MODES;++m) updateModel(3630u+m,barcolors::current()==m);
    }
    bool barMenuShown(const bmw::Parcel& p) {
        bool shown;
        if(p.readBool(shown) && shown) barModels();
        return true;
    }
    template<unsigned M> bool barColor(const bmw::Parcel&) {
        if(!barcolors::save(barPreference,barTemporary,M)) {
            trace_event("SupraLink could not save bar colors\n");
            barModels();
            return false;
        }
        barcolors::current()=M;
        barModels();
        topics.force=true;
        if(dashboardVisible) refresh(milliseconds());
        return true;
    }
    // Options > Display > Fonts. A failed write keeps the previous selection.
    void fontModels() {
        updateModel(5807u,!readout::boldEnabled());
        updateModel(5808u,readout::boldEnabled());
    }
    bool fontMenuShown(const bmw::Parcel& p) {
        bool shown;
        if(p.readBool(shown) && shown) fontModels();
        return true;
    }
    template<bool Bold> bool chooseFont(const bmw::Parcel&) {
        if(!fonts::save(fontPreference,fontTemporary,Bold)) {
            trace_event("SupraLink could not save the dashboard font\n");
            fontModels();
            return false;
        }
        readout::setBold(Bold);
        fontModels();
        // Repaint even unchanged Home readings and topic backgrounds on return.
        invalidateFrame();
        if(dashboardVisible) refresh(milliseconds());
        return true;
    }
    // Show STALE and Color coding > Colored values: checkboxes 3979 and 3980.
    void valueModels() {
        updateModel(3633u,valuedisplay::showStale());
        updateModel(3634u,valuedisplay::colored());
    }
    template<unsigned FLAG> bool toggleValueDisplay(const bmw::Parcel&) {
        const unsigned next=valuedisplay::current()^FLAG;
        if(!valuedisplay::save(valuePreference,valueTemporary,next)) {
            trace_event("SupraLink could not save the value display\n");
            valueModels();
            return false;
        }
        valuedisplay::current()=next;
        valueModels();
        topics.force=true;
        if(dashboardVisible) refresh(milliseconds());
        return true;
    }
    // Options > Peak markers: checkbox 3983.
    void peakModels() { updateModel(3635u,peakmarkers::shown()); }
    bool togglePeakMarkers(const bmw::Parcel&) {
        const unsigned next=peakmarkers::shown()?0:1;
        if(!peakmarkers::save(peakPreference,peakTemporary,next)) {
            trace_event("SupraLink could not save peak markers\n");
            peakModels();
            return false;
        }
        peakmarkers::current()=next;
        peakModels();
        topics.force=true;
        if(dashboardVisible) refresh(milliseconds());
        return true;
    }
    bool tuningBusy() const { return request.busy(); }
    bool activeSource(unsigned source) const {
        return foreground(source,tuningMenuState,dashboardVisible && dashboardFocused &&
                          topics.page==pagelist::MHD_PAGE && !pageFramePending &&
                          !topics.direction && !topics.notice.visible);
    }
    void tuningStatus(unsigned model,const char* text) {
        updateModel(model,bmw::BasicString<char>(menuStatus(model,text)));
    }
    void clearBm3Messages() {
        for(unsigned i=1;i<=4;++i) tuningStatus(4502u+10u*i,"");
    }
    void clearMgMessages() {
        for(unsigned g=mgui::STATUS;g<mgui::GROUPS;++g)
            tuningStatus(mgStatusModel(g),"");
    }
    bool startTuning(char** args,unsigned source,uint64_t now) {
        int nullfd=open("/dev/null",2), ends[2];
        if(nullfd<0) return false;
        if(pipe(ends)) { close(nullfd); return false; }
        char *env[]={collectorLibs,0};
        int descriptors[]={nullfd,ends[1],nullfd};
        const int pid=spawn(collectorPath,3,descriptors,0,args,env);
        close(ends[1]); close(nullfd);
        if(pid<=0) { close(ends[0]); return false; }
        request.attach(pid,ends[0],source,now);
        topics.tuningRoute=topics::Screen::Pending;
        return true;
    }
    void serviceTuning(uint64_t now) {
        const bool busy=tuningBusy();
        if(request.complete(now)) {
            if(request.canceled) {
                // Invalidate even unrelated toggles that were displayed before Back.
                mgui::forget(mg);
                bm3.map=bm3.flap=bm3.sound=bm3.burbles=bm3ui::None;
                clearMgMessages();
                clearBm3Messages();
            }
            if(mhdui::shown()) {
                mhdui::finish(mhd,request.line);
                if(mhdui::dismissed(mhd)) mhdClearAt=now+3500;
                mhdModels();
            } else if(bm3ui::shown()) {
                bm3ui::finish(bm3,request.line);
                if(bm3.band==4) clearBm3Messages();
                bm3Models();
            } else if(mgui::shown()) {
                const unsigned group=mg.group;
                mgui::finish(mg,request.line);
                if(mg.band==4) clearMgMessages();
                if(group<mgui::GROUPS)
                    tuningStatus(mgStatusModel(group),mg.text);
                mgIndicators(mgui::None,false);
            }
            const int band=mhdui::shown()?mhd.band:bm3ui::shown()?bm3.band:mg.band;
            topics.tuningRoute=band==2?topics::Screen::Replied:
                               band!=4?topics::Screen::CheckResult:
                               mhdui::detail::starts(request.line,"Multiple gateways.")?
                               topics::Screen::Ambiguous:topics::Screen::Unavailable;
            if(dashboardVisible) refresh(now);
        }
        if(busy && !tuningBusy()) tuningNote();
        if(mhdClearAt && now>=mhdClearAt) {
            mhdClearAt=0;
            mhdui::clear(mhd);
            mhdModels();
            if(dashboardVisible) refresh(now);
        }
    }
    void tuningNote(const char* note="") {
        updateModel(5304u,bmw::BasicString<char>(*note?note:
                    tuning::shown()?"Controls require ENET (HSFZ)":"Stock leaves the tune unchanged"));
    }
    void tuningModels(const char* note="") {
        const unsigned suite=tuning::setting();
        for(unsigned i=0;i<4;++i) updateModel(5320u+i,i==suite);
        const unsigned mhdRows[]={3761,3763,3765,5341};
        const unsigned bmRows[]={5371,5372,4501,4523,4533,4543,5342};
        const unsigned mgRows[]={4715,4711,4723,4733,4743,4753,4763,4773,4783,4793,4803,4813,5343};
        for(unsigned i=0;i<sizeof mhdRows/sizeof *mhdRows;++i) setProperty(mhdRows[i],3,bmw::Parcel(mhdui::shown()));
        for(unsigned i=0;i<sizeof bmRows/sizeof *bmRows;++i) setProperty(bmRows[i],3,bmw::Parcel(bm3ui::shown()));
        for(unsigned i=0;i<sizeof mgRows/sizeof *mgRows;++i) setProperty(mgRows[i],3,bmw::Parcel(mgui::shown()));
        for(unsigned i=1;i<=3;++i) updateModel(5350u+i,locked(i));
        tuningNote(note);
    }
    void clearReportedSettings() {
        if(request.input<0 && leavePage()) resetTuningModels();
    }
    void resetTuningModels() {
        mhdClearAt=0;
        mhdModels();
        clearBm3Messages();
        bm3Models();
        clearMgMessages();
        const char* profile=menuStatus(4712u,"");
        updateModel(4722u,bmw::BasicString<char>(profile));
        if(mg.profile>1) mgui::setText(mg,profile);
        mgIndicators(mgui::None,true);
        mgSentValid=true;
    }
    template<unsigned Suite> bool chooseTuning(const bmw::Parcel&) {
        const bool changed=Suite!=tuning::setting();
        if(!choose(Suite,tuningBusy(),tuningPreference,tuningTemporary)) {
            tuningModels(tuningBusy()?"Request in progress":"Could not save selection");
            return true;
        }
        tuningModels();
        if(!changed) return true;
        topics.tuningRoute=topics::Screen::OnDemand;
        resetTuningModels();
        topics.backgroundPage=-2;
        updatePageList();
        return true;
    }
    void showOptionalTabs(unsigned list) {
        setProperty(350u+pagelist::MHD_PAGE,3,bmw::Parcel(pagelist::shown(pagelist::MHD_PAGE,list)));
        setProperty(350u+pagelist::STATS_PAGE,3,bmw::Parcel(pagelist::shown(pagelist::STATS_PAGE,list)));
    }
    void updatePageList() {
        const unsigned previous=topics.list;
        topics.list=pageList();
        hmiBaseline.restart();
        footerFocus.takeFocus();
        const int page=pagelist::keep(topics.page,topics.list);
        if(previous!=topics.list) {
            // Change visibility while Options still owns the native cursor.
            // Hiding the focused tab after Back selects its neighbour on ID6.
            restoreFooter=true;
            showOptionalTabs(topics.list);
        }
        if(page!=topics.page) select(page);
        topics.force=true;
        if(dashboardVisible) refresh(milliseconds());
    }
    template<unsigned Suite> bool toggleTiles(const bmw::Parcel&) {
        const bool ok=toggleLock(Suite,tuningBusy(),lockPath,lockTemporary);
        tuningModels(ok?"":tuningBusy()?"Request in progress":"Could not save preference");
        return true;
    }
    unsigned pageList() const { return pagelist::list(tuning::shown(),hustats::shown()); }
    // Options > Display > Trackday: 4 submenus (IDs 6000..6100), radio models 6060..6077 (actions 6080..6097).
    void trackdayModels() {
        const trackday::Config& c=trackday::currentConfig();
        unsigned slot=0;
        for(unsigned i=0;i<trackday::GAUGE_STYLES;++i,++slot)
            updateModel(6060u+slot,unsigned(c.gaugeStyle)==i);
        for(unsigned i=0;i<trackday::G_LAYOUTS;++i,++slot)
            updateModel(6060u+slot,unsigned(c.gLayout)==i);
        for(unsigned i=0;i<trackday::TRACER_STYLES;++i,++slot)
            updateModel(6060u+slot,unsigned(c.tracerStyle)==i);
        for(unsigned i=0;i<trackday::PERSISTENCE_MODES;++i,++slot)
            updateModel(6060u+slot,unsigned(c.persistence)==i);
    }
    bool trackdayMenuShown(const bmw::Parcel& p) {
        bool shown;
        if(p.readBool(shown) && shown) trackdayModels();
        return true;
    }
    template<unsigned Group,unsigned Value> bool chooseTrackday(const bmw::Parcel&) {
        trackday::Config next=trackday::currentConfig();
        if(Group==0) next.gaugeStyle=trackday::GaugeStyle(Value);
        else if(Group==1) next.gLayout=trackday::GLayout(Value);
        else if(Group==2) next.tracerStyle=trackday::TracerStyle(Value);
        else next.persistence=trackday::Persistence(Value);
        if(!trackday::saveConfig(trackdayPreference,trackdayTemporary,next)) {
            trace_event("SupraLink could not save Trackday display setting\n");
            trackdayModels();
            return false;
        }
        trackday::currentConfig()=next;
        trackdayModels();
        topics.force=true;
        if(dashboardVisible) refresh(milliseconds());
        return true;
    }
    // Options > Developers options > Show head unit stats: checkbox 4470.
    void statsModels() { updateModel(4471u,hustats::shown()); }
    bool toggleHeadUnitStats(const bmw::Parcel&) {
        const unsigned next=hustats::shown()?0:1;
        if(!hustats::save(statsPreference,statsTemporary,next)) {
            trace_event("SupraLink could not save head unit stats\n");
            statsModels();
            return false;
        }
        hustats::current()=next;
        statsModels();
        updatePageList();
        return true;
    }
    static const char* pageName(int page) {
        static const char* const names[]={"Home","Oil & Cooling","Intake & Fuel","Cylinders","G Meter","Trackday"};
        return page>=0 && page<=LAST_PAGE ? names[page] : "";
    }
    // A fresh start of the page: no figures until the sampler has some.
    void openStats(uint64_t now) {
        statsOpen=true;
        statsOpenSerial=statsSerial=statsSampler.serial();
        statsBuiltAt=0;
        buildStats(now);
    }
    void buildStats(uint64_t now) {
        hustats::Context c;
        c.sampled=statsSerial!=statsOpenSerial;
        c.age=c.sampled && now>statsSample.time?now-statsSample.time:0;
        c.link=child<0?hustats::LINK_STOPPED:
               !primary.time || !factory_fresh(primary.time,now,DIAGNOSTIC_TTL_MS)?hustats::LINK_WAITING:
               (primary.recent_tires & SNAPSHOT_DME_MOST)?hustats::LINK_MOST:hustats::LINK_ENET;
        static const char* const modes[]={"Auto","MOST only","ENET only"};
        c.mode=modes[preferences.connection()<=DashboardPreferences::EnetOnly?preferences.connection():0];
        c.baseline=hmiBaseline.measuredPage>=0;
        c.baselineTenths=hmiBaseline.tenths;
        c.baselinePage=pageName(hmiBaseline.measuredPage);
        hustats::build(statsSample,c,statsView,&primary.enet);
        statsBuiltAt=now;
    }
    // Run the sampler while Head unit stats is on screen. On the other pages
    // measure the HMI's CPU use for the page's estimate; with the option off
    // nothing runs.
    void serviceStats(uint64_t now) {
        const bool stats=hustats::shown();
        const bool onPage=stats && dashboardVisible && topics.page==hustats::STATS_PAGE;
        statsSampler.service(onPage,child,tireChild,now);
        uint64_t hmiCpu;
        if(!stats || !dashboardVisible || !dashboardFocused || onPage) hmiBaseline.restart();
        else if(hmiBaseline.due(topics.page,now) && hustats::nanoseconds(hustats::CLOCK_PROCESS_CPUTIME_ID,hmiCpu))
            hmiBaseline.observe(topics.page,now,hmiCpu,hustats::onlineCpus());
        if(!onPage) { statsOpen=false; return; }
        if(!statsOpen) openStats(now);
        if(statsSampler.latest(statsSample,statsSerial) || now-statsBuiltAt>=1000) buildStats(now);
    }
    // The MHD+ page shows engine speed from the Overview set, which the collector already polls.
    unsigned collectorPage() const { return topics.page==pagelist::MHD_PAGE?unsigned(OVERVIEW_PAGE):unsigned(topics.page); }
    // The Options submenu mirrors the page: radio indicators and the status line.
    void mhdModels() {
        for(unsigned i=0;i<mhdui::REQUESTS;++i) updateModel(3610u+i,mhdui::active(mhd,i));
        int band;
        updateModel(3620u,bmw::BasicString<char>(mhdui::status(mhd,band)));
    }
    void sendMhd(unsigned function,unsigned value,bool tile=false) {
        const unsigned source=tile?100u:3750u+(function==mhdui::MAP?0u:function==mhdui::COOLING?1u:2u);
        if(!activeSource(source) || !allowed(tuning::Mhd,tuningBusy())) { mhdModels(); return; }
        const uint64_t now=milliseconds();
        mhdui::sending(mhd,function,value);
        mhdClearAt=0;
        char mode[16], option[16], argument[]={char('0'+value),0};
        snprintf(mode,sizeof mode,"%s",mhdui::mode(function));
        snprintf(option,sizeof option,"%s",mhdui::option(function));
        char *args[]={collectorPath,mode,option,argument,0};
        if(!startTuning(args,source,now)) {
            mhdui::notStarted(mhd);
            trace_event("SupraLink MHD worker launch failed\n");
        }
        mhdModels();
        if(dashboardVisible) refresh(now);
    }
    template<unsigned I> bool mhdAction(const bmw::Parcel&) {
        sendMhd(mhdui::requests[I].function,mhdui::requests[I].value);
        return true;
    }
    // A tile tap on the page; a lit right-hand tile releases its setting.
    // The active platform shares the same seven touch targets.
    bool tuningTile(unsigned tile) {
        if(topics.page!=pagelist::MHD_PAGE || tile>=mhdui::TILES) return true;
        if(tuningBusy() || !activeSource(100)) return true;
        if(locked(tuning::setting())) {
            const uint64_t now=milliseconds();
            topics.showTileLockNotice(now);
            refresh(now);
            return true;
        }
        if(bm3ui::shown()) {
            const unsigned request=bm3ui::press(bm3,tile);
            if(request<bm3ui::REQUESTS) sendBm3(bm3ui::requests[request].function,bm3ui::requests[request].value,true);
        } else if(mgui::shown()) {
            const unsigned request=mgui::press(mg,tile);
            if(request<mgui::COMMANDS) sendMg(mgui::groupOf(request),mgui::valueOf(request),true);
        } else {
            const unsigned request=mhdui::press(mhd,tile);
            if(request<mhdui::REQUESTS) sendMhd(mhdui::requests[request].function,mhdui::requests[request].value,true);
        }
        return true;
    }
    // Options > Bootmod3 controls: radio indicators and each group's status line.
    void bm3Models() {
        for(unsigned i=0;i<bm3ui::REQUESTS;++i) updateModel(4600u+i,bm3ui::active(bm3,i));
        tuningStatus(4502u+10u*bm3.group,bm3.text);
    }
    void sendBm3(unsigned function,unsigned value,bool tile=false) {
        const unsigned source=tile?100u:function==bm3ui::CURRENT_MAP?5300u:4500u+10u*bm3ui::group(function);
        if(!activeSource(source) || !allowed(tuning::Bootmod3,tuningBusy())) { bm3Models(); return; }
        const uint64_t now=milliseconds();
        bm3ui::sending(bm3,function,value);
        char option[]="--bm3", mode[16], argument[]={char('0'+value),0};
        snprintf(mode,sizeof mode,"%s",bm3ui::mode(function));
        char *args[]={collectorPath,option,mode,argument,0};
        if(!startTuning(args,source,now)) {
            bm3ui::notStarted(bm3,function);
            trace_event("SupraLink Bootmod3 worker launch failed\n");
        }
        bm3Models();
        if(dashboardVisible) refresh(now);
    }
    template<unsigned I> bool bm3Action(const bmw::Parcel&) {
        sendBm3(bm3ui::requests[I].function,bm3ui::requests[I].value);
        return true;
    }
    bool readMap(const bmw::Parcel&) {
        sendBm3(bm3ui::CURRENT_MAP,0);
        return true;
    }
    // Options > MG Flasher controls: the status line of a group (mg_menu.py:
    // 4712 for Refresh, 4722 for the profile, 4722+10*group for the settings).
    static unsigned mgStatusModel(unsigned group) { return group==mgui::STATUS?4712u:4722u+10u*group; }
    // The radio indicators of one group (mgui::GROUPS for the profiles, None
    // for all) as they changed, or all of them with force: the HMI flips a
    // pressed radiobutton itself.
    void mgIndicators(unsigned group,bool force) {
        for(unsigned r=1;r<mgui::REQUESTS;++r) {
            const unsigned g=r<mgui::COMMANDS?mgui::groupOf(r):unsigned(mgui::GROUPS);
            if(group!=mgui::None && g!=group) continue;
            const bool on=mgui::active(mg,r);
            const unsigned bit=1u<<(r&31);
            if(!force && mgSentValid && ((mgSent[r>>5]&bit)!=0)==on) continue;
            mgSent[r>>5]=on?(mgSent[r>>5]|bit):(mgSent[r>>5]&~bit);
            updateModel(5020u+r,on);
        }
    }
    void sendMg(unsigned group,unsigned value,bool tile=false) {
        const unsigned source=tile?100u:group==mgui::STATUS?5300u:4720u+10u*group;
        if(!activeSource(source) || !allowed(tuning::MgFlasher,tuningBusy())) { mgIndicators(group,true); return; }
        if(mg.profile>1 || (group==mgui::RADIATOR && mg.profile!=1)) {
            const char* reason=mg.profile==2?"Live controls disabled":mg.profile>1?
                               "Select a DME profile first":"Gen 2 DME required";
            mgui::setText(mg,reason);
            mg.band=3;
            tuningStatus(mgStatusModel(group),reason);
            mgIndicators(group,true);
            if(dashboardVisible) refresh(milliseconds());
            return;
        }
        const uint64_t now=milliseconds();
        if(group==mgui::STATUS) clearMgMessages();
        else tuningStatus(mgStatusModel(mgui::STATUS),"");
        mgui::sending(mg,group,value);
        tuningStatus(mgStatusModel(group),mgui::progress(group));
        char option[]="--mg", profile[]="--profile", mode[24], argument[8];
        snprintf(mode,sizeof mode,"%s",mgui::mode(group));
        snprintf(argument,sizeof argument,"%u",value);
        char *args[]={collectorPath,option,profile,mgProfilePath,mode,argument,0};
        if(!startTuning(args,source,now)) {
            mgui::notStarted(mg);
            tuningStatus(mgStatusModel(group),mgui::notStartedText);
            trace_event("SupraLink MG Flasher worker launch failed\n");
        }
        mgIndicators(group,true);
        if(dashboardVisible) refresh(now);
    }
    // The DME profile, saved for the worker as in the original (setProfile),
    // and only while no request runs.
    void setMgProfile(unsigned profile) {
        if(allowed(tuning::MgFlasher,tuningBusy())) {
            const bool saved=tuning::writeText(mgProfilePath,mgProfileTemporary,mgui::profileText(profile));
            if(saved && mg.profile!=profile) {
                mg=mgui::idle();
                mgui::setProfile(mg,profile);
                topics.tuningRoute=topics::Screen::OnDemand;
                resetTuningModels();
            }
            updateModel(4722u,bmw::BasicString<char>(mgui::profileSaved(saved?profile:unsigned(mgui::None))));
            if(dashboardVisible) refresh(milliseconds());
        }
        mgIndicators(mgui::GROUPS,true);
        mgIndicators(mgui::None,false);
    }
    template<unsigned R> bool mgAction(const bmw::Parcel&) {
        if(R<mgui::COMMANDS) sendMg(mgui::groupOf(R),mgui::valueOf(R));
        else setMgProfile(R-mgui::COMMANDS);
        return true;
    }
    template<unsigned State> bool tuningVisibility(const bmw::Parcel& p) {
        bool shown;
        if(!p.readBool(shown)) return true;
        if(shown) tuningMenuState=State;
        else if(tuningMenuState==State) tuningMenuState=0;
        if(!shown) request.cancel(State);
        else if(State==5300) {
            topics.clearTileLockNotice();
            tuningModels();
        }
        else if(mhdui::shown()) mhdModels();
        else if(bm3ui::shown()) bm3Models();
        else if(mgui::shown()) mgIndicators(mgui::None,false);
        return true;
    }
    void sendPage() {
        // Head unit stats is no collector page: the collector keeps the
        // previous page's readings and the stats page sends no request.
        if(topics.page==hustats::STATS_PAGE) return;
        // One outstanding byte, acknowledged in the next collector snapshot.
        // Keep the read end open locally so a child exit cannot raise SIGPIPE.
        unsigned char page=(unsigned char)collectorPage();
        if(control[1]>=0 && primary.page_generation==sentGeneration &&
           (page!=sentPage || newGVisit) && write(control[1],&page,1)==1) {
            sentPage=page; ++sentGeneration; newGVisit=false;
            primary.valid=0;
        }
    }
    // Stats keeps the previous collector page. If that was Ignition,
    // retain warning checks at the normal rate and track the pedal for return.
    void sendLoad(uint64_t now) {
        load.update(pedals.percent(0),now);
        const unsigned char byte=load.control(topics.page==hustats::STATS_PAGE,sentPage==IGNITION_PAGE);
        if(control[1]>=0 && byte!=sentLoad && write(control[1],&byte,1)==1) sentLoad=byte;
    }
    void stopChild() { if(child>0) kill(child,15); closeInput(); }
    void closeTires() {
        if(tireInput>=0) close(tireInput);
        tireInput=-1; tireUsed=0; factory=factory_tires();
    }
    void stopTires() {
        if(tireChild>0 && tireInput>=0) kill(tireChild,15);
        closeTires(); tireCompleteAt=0;
    }
    void searchText(const char* message) {
        updateModel(5406u,bmw::BasicString<char>(message));
    }
    void connectionHint() {
        displayedGateway=0;
        const char* hint=topics.connectionIssue==topics::Screen::NoIssue ? "" :
            topics.connectionIssue==topics::Screen::MultipleGateways ? "Check ENET networks" :
            topics.connectionIssue==topics::Screen::NoReadings ? "Check ignition" :
            "Check adapter power";
        updateModel(5407u,bmw::BasicString<char>(hint));
    }
    // The gateway that actually supplied fresh data takes precedence over
    // broadcast identification, including recovery while a search was running.
    bool showConnectedGateway(uint64_t now) {
        const unsigned char* ip=child>0 && input>=0 ? topics.connectedGateway(now) : 0;
        if(!ip) {
            if(displayedGateway) {
                connectionHint();
                searchText("");
            }
            return false;
        }
        unsigned address=0;
        memcpy(&address,ip,4);
        if(displayedGateway!=address) {
            char text[16];
            hustats::address(text,sizeof text,ip);
            updateModel(5407u,bmw::BasicString<char>("Gateway connected"));
            searchText(text);
            displayedGateway=address;
        }
        return true;
    }
    void cancelSearch() {
        searchRequested=false;
        displayedGateway=0;
        searchAfter=0;
        searchHost[0]=0;
        if(searchInput>=0) {
            if(searchChild>0) kill(searchChild,15);
            close(searchInput);
            searchInput=-1;
        }
    }
    bool searchGateway(const bmw::Parcel&) {
        if(preferences.connection()==DashboardPreferences::MostOnly) {
            searchText("MOST only selected");
            return true;
        }
        const uint64_t now=milliseconds();
        searchRequested=true;
        if(showConnectedGateway(now)) return true;
        if(searchChild>0 || now<searchAfter) return true;
        searchAfter=now+2000;
        // A separate UDP-only worker keeps the dispatcher and a working
        // diagnostic session responsive throughout the discovery window.
        int nullfd=open("/dev/null",2), ends[2];
        if(nullfd>=0) {
            if(!pipe(ends)) {
                char option[]="--search-gateway";
                char *args[]={collectorPath,option,0}, *env[]={collectorLibs,0};
                int descriptors[]={nullfd,ends[1],nullfd};
                searchChild=spawn(collectorPath,3,descriptors,0,args,env);
                close(ends[1]);
                if(searchChild>0) searchInput=ends[0];
                else close(ends[0]);
            }
            close(nullfd);
        }
        searchText(searchChild>0?"Searching...":"Search unavailable");
        return true;
    }
    void finishSearch() {
        searchChild=-1;
        if(searchInput<0) return;
        enet_target found={};
        const int n=read(searchInput,&found,sizeof found);
        close(searchInput);
        searchInput=-1;
        if(showConnectedGateway(milliseconds())) return;
        if(n!=sizeof found) { searchText("Search unavailable"); return; }
        if(found.source!=ENET_DISCOVERED) {
            searchText(found.source==ENET_MULTIPLE?"Multiple gateways":"No valid result");
            return;
        }
        searchText("Gateway found");
        // Finding a gateway does not prove that telemetry works. Only a
        // failed link needs restarting. Never interrupt healthy MOST or ENET.
        if(!topics.useGatewayResult(child>0 && input>=0) ||
           preferences.connection()==DashboardPreferences::MostOnly) return;
        hustats::address(searchHost,sizeof searchHost,found.ip);
        stopChild();
        retry=0;
    }
    void reap() {
        if(searchInput<0 && worker_process::finished(searchChild)) searchChild=-1;
        if(worker_process::finished(child)) child=-1;
        if(worker_process::finished(tireChild)) {
            tireChild=-1; closeTires();
        }
    }
    void serviceTires(uint64_t now) {
        if(topics.page!=0) {
            if(tireInput>=0) stopTires();
            tireRetry=0;
            return;
        }
        const bool complete=hsfz_tire_fields(&primary,now)==WHEEL_BITS;
        if(complete) {
            tireRetry=0;
            if(tireInput<0) return;
            if(!tireCompleteAt) tireCompleteAt=now;
            // Keep the backup warm until the preferred source has settled.
            if(now-tireCompleteAt>=FACTORY_TTL_MS) { stopTires(); return; }
        } else tireCompleteAt=0;
        if(!complete && tireChild<=0 && now>=tireRetry) {
            tireRetry=now+5000;
            int nullfd=open("/dev/null",2), ends[2];
            if(nullfd>=0) {
                if(!pipe(ends)) {
                    char mode[]="--factory-tires";
                    char *args[]={collectorPath,mode,0}, *env[]={collectorLibs,0};
                    int descriptors[]={nullfd,ends[1],nullfd};
                    tireChild=spawn(collectorPath,3,descriptors,0,args,env);
                    close(ends[1]);
                    if(tireChild>0) tireInput=ends[0]; else close(ends[0]);
                }
                close(nullfd);
            }
        }
        for(unsigned i=0;tireInput>=0 && i<16;++i) {
            pollfd fd={tireInput,1,0};
            if(poll(&fd,1,0)<=0) break;
            int n=read(tireInput,(char*)&tirePending+tireUsed,sizeof tirePending-tireUsed);
            if(n<=0) { stopTires(); break; }
            tireUsed+=n;
            if(tireUsed==sizeof tirePending) { factory=tirePending; tireUsed=0; }
        }
    }
    void start(uint64_t now) {
        if(child>0 || now<retry) return;
        char option[]="--transport",automatic[]="auto",most[]="most",enet[]="hsfz";
        const DashboardPreferences::Connection mode=preferences.connection();
        char *argv[]={collectorPath,option,mode==DashboardPreferences::MostOnly?most:
            mode==DashboardPreferences::EnetOnly?enet:automatic,
            searchHost[0] && mode!=DashboardPreferences::MostOnly?searchHost:0,0}, *env[]={collectorLibs,0};
        closeInput();
        int nullfd=open("/dev/null",2);
        if(nullfd>=0) {
            int ends[2];
            if(!pipe(ends)) {
                int command[2];
                if(!pipe(command)) {
                    control[0]=command[0]; control[1]=command[1];
                    int descriptors[]={control[0],ends[1],nullfd};
                    child=spawn(collectorPath,3,descriptors,0,argv,env);
                }
                close(ends[1]);
                input=ends[0];
                if(child>0) {
                    searchHost[0]=0;
                    sentLoad=CONTROL_PART_LOAD;
                    sentPage=primary.page=data.page=0;
                    sentGeneration=primary.page_generation=primary.link_generation=0;
                    newGVisit=topics.page==G_METER_PAGE;
                    sendPage();
                    if(!pipe(ack)) {
                        watching=pthread_create(&watcher,0,watchInput,this)==0;
                        if(!watching) { close(ack[0]); close(ack[1]); }
                    }
                }
                else closeInput();
            }
            close(nullfd);
        }
        if(retry==0) trace_event(child>0?"SupraLink child launched\n":"SupraLink child launch failed\n");
        retry=now+2000;
    }
    bool valid(unsigned ch) const { return (data.valid & BIT(ch))!=0; }
    void text(unsigned i,const char *s,unsigned band=5,bool stale=false) {
        const unsigned style=band+(stale?8:0);
        if(previous_band[i]==style && strcmp(previous_text[i],s)==0) return;
        if(!fullscreenVisible) {
            const unsigned size=renderer.draw(i,s,band,stale);
            if(!size) return;
            updateModel(110+i,bmw::Image(renderer.png,size));
        } else if(!renderer.rasterize(i,s,band,stale,fullscreen.nativePanel())) return;
        if(fullscreen.active()) {
            fullscreen.indexed(110+i,renderer.width,renderer.height,renderer.pixels,0,readout::colors[band],
                               fullscreenVisible && fullscreen.nativePanel());
        }
        snprintf(previous_text[i],sizeof previous_text[i],"%s",s);
        previous_band[i]=style;
    }
    void image(unsigned i,unsigned resource) {
        if(images[i]==resource) return;
        const unsigned model=i==FooterImage?151:70+i;
        if(fullscreen.active()) fullscreen.image(model,resource);
        if(!fullscreenVisible) {
            const expanded::Sprite *s=expanded::findSprite(resource);
            if(!s) return;
            updateModel(model,bmw::Image(expanded::packed+s->offset,s->length));
        }
        images[i]=resource;
    }
    // A Home bar with the pointer of its drive peak at column cx. The key in
    // images[] holds frame and column, so a plain image() sends again.
    void markedImage(unsigned i,unsigned resource,int cx) {
        if(cx<0 || cx>=homepeaks::WIDTH) { image(i,resource); return; }
        const unsigned key=0x80000000u|resource<<8|unsigned(cx);
        if(images[i]==key) return;
        const expanded::Sprite *s=expanded::findSprite(resource);
        if(!s || s->w!=homepeaks::WIDTH || s->h!=homepeaks::HEIGHT ||
           !homeBar.unpack(expanded::packed+s->offset,s->length)) { image(i,resource); return; }
        homepeaks::mark(homeBar.rows,cx);
        const unsigned model=70+i;
        if(fullscreen.active()) fullscreen.rgba(model,homepeaks::WIDTH,homepeaks::HEIGHT,homeBar.rows);
        if(!fullscreenVisible) {
            const unsigned size=homeBar.encode();
            if(!size) return;
            updateModel(model,bmw::Image(homeBar.png,size));
        }
        images[i]=key;
    }
    void drawBoostArc() {
        const bool available=valid(BOOST);
        const bool panel=fullscreenVisible && fullscreen.nativePanel();
        if(!boostArc.renderPsi(available,available?data.value[BOOST]:0,panel) && !boostArcNeedsPublish) return;
        if(!fullscreenVisible) {
            const unsigned size=boostArc.encode();
            if(!size) { boostArcNeedsPublish=true; return; }
            updateModel(70,bmw::Image(boostArc.png,size));
        }
        if(fullscreen.active())
            fullscreen.indexed(70,boostArc.width,boostArc.height,boostArc.raw,0,boost_arc::BLUE,panel);
        boostArcNeedsPublish=false;
    }
    bool fahrenheit(unsigned bit) const { return !(preferences.bits & (1u<<bit)); }
    // The Fahrenheit/Celsius bit of a topic page (action 53): Oil & Cooling keeps the bit of
    // the former Oil page, Intake its own; bit 9 of the former Coolant page is unused.
    static unsigned unitBit(unsigned page) { return page==OIL_PAGE?8:page==INTAKE_PAGE?10:0; }
    // Topic pages without their own bit (G meter) follow Units.
    bool pageFahrenheit() const {
        const unsigned bit=unitBit(unsigned(topics.page));
        return bit?fahrenheit(bit):!barUnit();
    }
    bool barUnit() const { return preferences.metric(); }
    double pressure(double psi) const { return barUnit()?psi/14.5038:psi; }
    const char *psiUnit() const { return barUnit()?"bar":"PSI"; }
    bool stale(unsigned ch) const { return (topics.staleChannels & BIT(ch))!=0; }
    // The STALE tag of a held reading, unless Options > Developers options > Show STALE is off.
    bool staleTag(unsigned ch) const { return valuedisplay::showStale() && stale(ch); }
    void temp(unsigned label,unsigned ch,unsigned bit,unsigned band=5) {
        char s[48];
        const bool f=fahrenheit(bit);
        if(valid(ch)) snprintf(s,sizeof s,"%.0f^%s",f?data.value[ch]*1.8+32:data.value[ch],f?"F":"C");
        else snprintf(s,sizeof s,"--^%s",f?"F":"C");
        text(label,s,band,staleTag(ch));
    }
    void drawFrame(uint64_t now) {
        char s[48];
        image(7,barUnit()?5101:5100);
        image(FooterImage,topics.footerImage());
        select_tire_source(&data,&primary,&factory,now);
        topics.staleChannels=hold.display(data,now);
        topics.railDifference.ok=hold.railDifference(data,topics.staleChannels,now,topics.railDifference.value);
        if(topics.page==INTAKE_PAGE) {
            const double litres=fuel.litres(now);
            topics.tankLitres=topics::Reading(litres,litres>=0);
        }
        topics.boostPeakPsi=peak.value;
        topics.bar=barUnit();
        if(valid(BOOST)) {
            snprintf(s,sizeof s,barUnit()?"%.2f":"%.1f",pressure(data.value[BOOST]));
        } else snprintf(s,sizeof s,"--");
        if(visible) {
            topics.warningMarkers(watch,now);
            gm::View view;
            const bool showMeter=topics.page==G_METER_PAGE;
            if(showMeter) {
                meter.view(now,view);
                view.pressure.valid=valid(PRESSURE);
                view.rpm.valid=valid(RPM);
                view.pressure.value=view.pressure.valid?data.value[PRESSURE]:0;
                view.rpm.value=view.rpm.valid?data.value[RPM]:0;
            }
            topics.setPanel(fullscreenVisible && fullscreen.nativePanel());
            if(topics.render(data,pageFahrenheit(),now,showMeter?&view:0)) {
                if(fullscreen.active()) {
                    if(topics.page==TRACKDAY_PAGE && !topics.notice.visible)
                        fullscreen.topic(topics.width,topics.height,topics.raw,topics::trackdayPalette);
                    else
                        fullscreen.topic(topics.width,topics.height,topics.raw,topics::palette);
                }
                if(!fullscreenVisible) {
                    const unsigned size=topics.encode();
                    if(size) updateModel(150,bmw::Image(topics.png,size));
                }
            }
        }
        if(topics.page) return;
        text(0,s,5,staleTag(BOOST));
        if(peak.value) snprintf(s,sizeof s,barUnit()?"%.2f":"%.1f",pressure(peak.value));
        else snprintf(s,sizeof s,"--");
        text(1,s,3);
        if(valid(AFR)) snprintf(s,sizeof s,"%.1f",data.value[AFR]);
        else snprintf(s,sizeof s,"--");
        text(2,s,5,staleTag(AFR));
        if(valid(PRESSURE)) snprintf(s,sizeof s,barUnit()?"%.2f":"%.1f",pressure(data.value[PRESSURE]));
        else snprintf(s,sizeof s,"--");
        // Same limits as the topic pages: white while normal, colour when critical,
        // white throughout with Options > Color coding > Colored values off.
        const topics::Values limitsView(data,0);
        const topics::Reading margin=limitsView.r[topics::OIL_PRESSURE_MARGIN];
        text(17,s,valuedisplay::band(valid(PRESSURE)?limits::oilPressure(data.value[PRESSURE],margin.ok,margin.value,5):5),
             staleTag(PRESSURE));
        temp(3,INTAKE,1,valuedisplay::band(valid(INTAKE)?limits::intake(data.value[INTAKE],5):5));
        temp(4,OUTSIDE,2,valuedisplay::band(valid(OUTSIDE)?limits::outside(data.value[OUTSIDE],5):5));
        if(tireSettings.mode==tires::Cold) snprintf(s,sizeof s,"COLD %s",psiUnit());
        else if(tireSettings.mode==tires::Warmed) snprintf(s,sizeof s,"WARMED UP %s",psiUnit());
        else s[0]=0;
        text(19,s);
        for(unsigned i=0;i<4;++i) {
            unsigned ch=FL_P+2*i;
            if(valid(ch) && barUnit()) {
                const int cb=tires::centibarFromPsi(data.value[ch]);
                snprintf(s,sizeof s,"%d.%02d bar",cb/100,cb%100);
            } else if(valid(ch)) {
                const int psi10=tires::psiTenths(data.value[ch]);
                snprintf(s,sizeof s,"%d.%d PSI",psi10/10,psi10%10);
            } else snprintf(s,sizeof s,"-- %s",psiUnit());
            const bool metricTemp=!fahrenheit(6);
            const unsigned heat=tires::temperatureBand(tireSettings,valid(ch+1),data.value[ch+1],metricTemp);
            text(8+2*i,s,tires::pressureBand(tireSettings,i,valid(ch),data.value[ch],barUnit()));
            const char unit=metricTemp?'C':'F';
            if(heat) snprintf(s,sizeof s,"%d^%c",tires::displayedTemperature(data.value[ch+1],metricTemp),unit);
            else snprintf(s,sizeof s,"--^%c",unit);
            text(9+2*i,s,heat,staleTag(ch+1));
            image(9+i,51900+heat);
        }
        image(8,51800+(peak.value?1+step(peak.value,-14.5038,29.0076,90):0));
        drawBoostArc();
        for(unsigned i=0;i<2;++i) {
            double percent=pedals.percent(i);
            image(1+i,53000+i*300+(percent>=0 ? 1+step(percent,0,100,297) : 0));
            if(percent<0) snprintf(s,sizeof s,"--");
            else if(percent==(unsigned)percent) snprintf(s,sizeof s,"%u%%",(unsigned)percent);
            else snprintf(s,sizeof s,"%.1f%%",percent);
            text(i==0 ? 18 : 16,s,i==0 ? 1 : 4);
        }
        for(unsigned i=0;i<3;++i) {
            const limits::Settings& lim=limits::current();
            const double hot=i==0?lim.oilHotC:i==1?lim.coolantHotC:lim.transHotC;
            double v=data.value[OIL+i];
            unsigned band=valid(OIL+i)?limits::fluid(v,hot):0;
            temp(5+i,OIL+i,3+i,valuedisplay::band(band));
            // Each zone has its own frames so the bar matches the number's colour.
            const unsigned frame=valid(OIL+i)?homepeaks::frame(v,hot):0;
            const unsigned resource=barcolors::homeFrames(barcolors::current())+frame;
            const drive::Peak highest=drive::Peak(drive::OIL_MAX+i);
            if(peakmarkers::shown() && watch.has(highest))
                markedImage(3+i,resource,homepeaks::tick(homepeaks::frame(watch.peak(highest),hot)));
            else image(3+i,resource);
        }
        // When enabled, active or latched red alerts take priority over RPM.
        if(preferences.alertFlashEnabled() && watch.redAlert(now)) image(6,51600+(topics.blinkOn(now)?13:15));
        else image(6,51600+(preferences.shiftLights()?(valid(RPM) && !stale(RPM)?shiftpoints::frame(shiftSettings,data.value[RPM],now):0):15));
    }
    void refresh(uint64_t now) {
        // Options takes focus without hiding the dashboard. Leave the factory menu
        // and its fullscreen checkbox alone until the dashboard regains focus.
        if(dashboardFocusKnown && !dashboardFocused) return;
        // Every page reads the pedals: Overview shows them, and all pages
        // report full load to the collector.
        pedals.consume();
        sendLoad(now);
        drawFrame(now);
        const bool wasFullscreen=fullscreenVisible;
        fullscreen.present(now,prepareFullscreen,this);
        syncFullscreenMode();
        if(wasFullscreen && !fullscreenVisible) drawFrame(now);
    }
    // The CDS service can deliver on a different thread. Carry the receipt
    // time and the exact decoded doubles to the dashboard dispatcher.
    static void accelerationChanged(void *owner,unsigned token,const bmw::BasicString<unsigned short>& value) {
        SupraLink *app=static_cast<SupraLink*>(owner);
        const uint64_t now=milliseconds();
        bmw::Parcel json;
        json.writeWString(value);
        const cds_percent::Axes axes=cds_percent::acceleration(json.getRawData(),json.size());
        const double values[2]={axes.lat,axes.lon};
        unsigned words[4];
        memcpy(words,values,sizeof words);
        bmw::Parcel p;
        p.writeUInt32(acceleration_key); p.writeUInt32(token);
        p.writeUInt32((unsigned)(now>>32)); p.writeUInt32((unsigned)now);
        p.writeUInt32((axes.latValid?1u:0u)|(axes.lonValid?2u:0u));
        for(unsigned i=0;i<4;++i) p.writeUInt32(words[i]);
        bmw::Message m(0x40000003,p); app->post(m);
    }
    bool receiveAcceleration(const bmw::Parcel& p) {
        unsigned token,high,low,flags,words[4];
        if(!p.readUInt32(token) || !p.readUInt32(high) || !p.readUInt32(low) || !p.readUInt32(flags)) return true;
        for(unsigned i=0;i<4;++i) if(!p.readUInt32(words[i])) return true;
        if(!dashboardVisible || !usesAcceleration(topics.page) || !acceleration.accepts(token)) return true;
        const uint64_t at=((uint64_t)high<<32)|low, now=milliseconds();
        if(at<meterSince || !factory_fresh(at,now,gm::GapMs)) return true;
        double values[2];
        memcpy(values,words,sizeof values);
        if(topics.page==TRACKDAY_PAGE)
            trackdayTrace.observe(at,(flags&1)!=0,values[0],(flags&2)!=0,values[1]);
        else
            meter.acceleration(at,(flags&1)!=0,values[0],(flags&2)!=0,values[1]);
        return true;
    }
    void receiveEngine(const snapshot& s,uint64_t now) {
        if(!dashboardVisible || topics.page!=G_METER_PAGE || newGVisit || s.page!=G_METER_PAGE ||
           s.page_generation!=sentGeneration || sentPage!=G_METER_PAGE || s.time<meterSince) return;
        if(primary.link_generation && s.link_generation!=primary.link_generation) {
            meter.interrupt(); meterSince=s.time;
        }
        if(!factory_fresh(s.time,now,gm::GapMs)) return;
        meter.engine(s.time,(s.updated&BIT(RPM))!=0,(s.valid&BIT(RPM))!=0,s.value[RPM],
                     (s.updated&BIT(PRESSURE))!=0,(s.valid&BIT(PRESSURE))!=0,s.value[PRESSURE]);
    }
    void schedule() {
        bmw::Parcel p; p.writeUInt32(poll_key); p.writeUInt32(generation);
        bmw::Message m(0x40000003,p); post(m,visible?33:400);
    }
public:
    SupraLink(bmw::IDispatcher& d,bmw::BasicString<char> n,unsigned a,unsigned b,bmw::RHMIInterfaceVersion v,
              const bmw::Bundle& cfg,const bmw::Bundle& res)
       : PluginApp(d,n,a,b,v,cfg,res),child(-1),input(-1),watcher(0),streamGeneration(0),watching(false),sentPage(0),sentGeneration(0),load(),sentLoad(CONTROL_PART_LOAD),newGVisit(false),tireSettings(),focusedTireField(tires::NoField),tireState(0),used(0),pending(),primary(),
         searchChild(-1),searchInput(-1),searchAfter(0),searchHost(),searchRequested(false),displayedGateway(0),
         tireChild(-1),tireInput(-1),tireUsed(0),tireRetry(0),tireCompleteAt(0),tirePending(),factory(),visible(false),preferences(),
         generation(0),images(),pedals(),fuel(milliseconds),acceleration(accelerationChanged,this),meterSince(0),cdsFault(0),retry(0),peak(),data(),boostArcNeedsPublish(true),mhdClearAt(0),mgSent(),mgSentValid(false),dashboardVisible(false),pageFramePending(false),hideAt(0),dashboardFocused(false),dashboardFocusKnown(false),fullscreenVisible(false),footerLayout(0),restoreFooter(false),tuningMenuState(0),returnToOptions(false),
         statsSample(),statsView(),statsSerial(0),statsOpenSerial(0),statsBuiltAt(0),statsOpen(false),previous_text(),previous_band() {
        control[0]=control[1]=-1; topics.watch=&watch; topics.stats=&statsView; topics.mhd=&mhd; topics.bm3=&bm3; topics.mg=&mg;
        focusedLimit=warnings::NoField;
        shiftSettings=shiftpoints::defaults(); focusedShift=shiftpoints::NoField;
    }
    ~SupraLink() { onFinalize(); }
    bool onFinalize() {
        pedals.disconnect(*this); fuel.disconnect(*this); acceleration.disconnect(*this);
        pageFramePending=false; fullscreen.close(); dashboardVisible=false; dashboardFocused=false; dashboardFocusKnown=false; hideAt=0;
        returnToOptions=false;
        statsSampler.finalize();
        // Cancel lease waits on exit. Never retry a write whose outcome is unknown.
        request.cancel(request.source);
        if(request.input>=0) { close(request.input); request.input=-1; }
        visible=false; ++generation; cancelSearch(); stopChild(); stopTires(); reap();

        return true;
    }
    void focusPage() {
        const bool restore=restoreFooter && dashboardFocused;
        if(!footerFocus.request(topics.page,restore)) return;
        if(restore) restoreFooter=false;
        bmw::Parcel target;
        target.writeUInt32(350u+topics.page);
        triggerEvent(2500u+topics.page,target);
        queuePageFrame();
    }
    void updateFullscreenWindow() {
        if(!preferences.showFullscreen(dashboardVisible,dashboardFocused)) {
            fullscreen.close();
            syncFullscreenMode();
        } else if(!fullscreen.active()) {
            // A previous window's image IDs still match, but the new window
            // needs all its layers, including the current footer and readings.
            invalidateFrame();
            trace_event("SupraLink entering fullscreen\n");
            if(fullscreen.open()) trace_event("SupraLink fullscreen window ready\n");
            else {
                trace_event("SupraLink fullscreen using RHMI\n");
                syncFullscreenMode();
            }
        }
    }
    typedef bmw::Map<unsigned,bmw::Variant> EventMap;
    bool dashboardFocus(const EventMap& args) {
        const bmw::Variant *v=args.find(4); // RHMI FOCUS, boolean focused
        if(!v || !v->m_impl || v->m_impl->type()!=bmw::VariantTag<bool>::value) return true;
        const bool focused=static_cast<const bmw::Variant::ObjectContainer<bool>*>(v->m_impl)->m_val;
        if(dashboardFocusKnown && focused==dashboardFocused) return true;
        dashboardFocusKnown=true;
        dashboardFocused=focused;
        if(!focused) request.cancel(100);
        if(focused && dashboardVisible) topics.notice.opened(noticePath,noticeTemporary,milliseconds());
        // Back from a direct Options child focuses the dashboard underneath
        // the factory overlay. Restore it once, so its own Back exits normally.
        if(focused && returnToOptions) {
            returnToOptions=false;
            triggerEvent(4401u);
        }
        footerFocus.visibility(dashboardVisible && focused);
        if(dashboardVisible) {
            updateFullscreenWindow();
            if(focused) {
                refresh(milliseconds());
                // A page list changed in Options can leave the cursor on a
                // hidden tab; return it to the selected one.
                if(restoreFooter || footerFocus.needsFocus(topics.page)) focusPage();
            }
        }
        return true;
    }
    bool visibility(const bmw::Parcel& p) {
        bool shown;
        if(!p.readBool(shown)) return true;
        const bool wasShown=dashboardVisible;
        dashboardVisible=shown;
        footerFocus.visibility(shown && (!dashboardFocusKnown || dashboardFocused));
        if(shown && !wasShown) {
            invalidateFrame();
            topics.notice.appear(noticePath,noticeTemporary,dashboardFocused,milliseconds());
            if(restoreFooter || footerFocus.needsFocus(topics.page)) focusPage();
            statsOpen=false;
        }
        if(!shown && wasShown) request.cancel(100);
        if(!shown) { dashboardFocusKnown=false; dashboardFocused=false; returnToOptions=false; }
        updateFullscreenWindow();
        uint64_t now=milliseconds();
        if(dashboardVisible) {
            hideAt=0;
            if(topics.page==INTAKE_PAGE) fuel.connect(*this,now);
            if(!wasShown && usesAcceleration(topics.page)) {
                meterSince=now; newGVisit=topics.page==G_METER_PAGE; acceleration.connect(*this,now);
            }
            if(!visible) {
                visible=true; retry=0; tireRetry=now+DIAGNOSTIC_TTL_MS;
                ++generation; schedule();
                pedals.connect(*this,now);
                start(now);
            }
            if(!wasShown && usesAcceleration(topics.page)) sendPage();
            serviceStats(now);
            refresh(now);
        } else {
            hold.clear();
            primary.valid=0;
            if(wasShown && topics.page==INTAKE_PAGE) fuel.disconnect(*this);
            if(wasShown && usesAcceleration(topics.page)) {
                acceleration.disconnect(*this);
                if(topics.page==TRACKDAY_PAGE) trackdayTrace.interrupt();
                else meter.interrupt();
            }
            // A brief hide/show shares the collector. Leaving the dashboard
            // stops it on the next housekeeping ticks.
            hideAt=now+200;
        }
        return true;
    }
    void queuePageFrame() {
        if(pageFramePending) return;
        pageFramePending=true;
        bmw::Parcel paint;
        paint.writeUInt32(page_frame_key);
        bmw::Message message(0x40000003,paint);
        post(message);
    }
    void select(int page) {
        if(page==topics.page) return;
        const int previous=topics.page;
        if(previous==pagelist::MHD_PAGE) {
            request.cancel(100);
            clearReportedSettings();
        }
        primary.valid=0;
        uint64_t now=milliseconds();
        hold.selectPage(page,now);
        if(usesAcceleration(topics.page)) {
            acceleration.disconnect(*this);
            if(topics.page==TRACKDAY_PAGE) trackdayTrace.interrupt();
            else meter.interrupt();
        }
        if(previous==INTAKE_PAGE) fuel.disconnect(*this);
        topics.select(page,now);
        if(page==hustats::STATS_PAGE) openStats(now);
        if(page==INTAKE_PAGE && dashboardVisible) fuel.connect(*this,now);
        newGVisit=page==G_METER_PAGE;
        if(usesAcceleration(page) && dashboardVisible) {
            meterSince=now; acceleration.connect(*this,now);
        }
        if(page) stopTires();
        pedals.connect(*this,milliseconds());
        sendPage();
        // Selection callbacks share the RHMI dispatcher. Queue one immediate
        // presentation behind already delivered detents; the footer and body
        // then paint the same latest selection, including a reversal.
        queuePageFrame();
        // The Overview body targets also serve as the tuning page's tiles.
        const bool targets=page==0 || page==pagelist::MHD_PAGE;
        if((previous==0 || previous==pagelist::MHD_PAGE)!=targets)
            for(unsigned i=0;i<7;++i) setProperty(320+i,3,bmw::Parcel(targets));
        for(unsigned i=0;i<4;++i) {
            const int owner=i<2?int(OIL_PAGE):int(INTAKE_PAGE);
            if(previous==owner || page==owner) setProperty(360+i,3,bmw::Parcel(page==owner));
        }
        if(previous==pagelist::MHD_PAGE || page==pagelist::MHD_PAGE) setTouchBounds(fullscreenVisible);

        trace_event("SupraLink page changed\n");
    }
    template<unsigned TapAction> bool bodyGesture(const bmw::Parcel& p) {
        int gesture;
        if(!p.readInt32(gesture)) return false;
        if(!footerFocus.enabled()) return true;
        if(topics.notice.visible) {
            // Wait until the focused dashboard has applied the OK rectangle.
            if(dashboardFocused && (footerLayout&NoticeLayout) && topics.notice.tapOK(TapAction,gesture,milliseconds())) {
                setTouchBounds(fullscreenVisible);
                footerFocus.takeFocus();
                focusPage();
                queuePageFrame();
            }
            return true;
        }
        // The native widget commits exactly one value on release. On the
        // tuning page the Overview targets 320-326 (actions 47, 41-46) are its tiles.
        if(gesture==1 && topics.page==pagelist::MHD_PAGE)
            return TapAction==0 || tuningTile(TapAction==7?0u:TapAction);
        if(gesture==1) return TapAction==0 || action<TapAction>(p);
        // A swipe moves one tab: past a page the list does not hold (page_list.h).
        int page=swipe_page(topics.page,gesture,pagelist::MAX_TABS);
        if(page!=topics.page) page=pagelist::step(topics.page,page>topics.page?1:-1,topics.list);
        if(page!=topics.page) {
            footerFocus.takeFocus();
            select(page);
            focusPage();
        }
        return true;
    }
    template<unsigned Page> bool focus(const bmw::Parcel& p) {
        if(!pagelist::shown(Page,topics.list)) return true;  // a tab the list does not hold
        bool gained=false;
        if(p.readBool(gained) && topics.notice.focusChanged(footerFocus,Page,gained)) queuePageFrame();
        return true;
    }
    template<unsigned Page> bool rotarySelect(const bmw::Parcel&) {
        // RHMI invokes selectAction on a detent, without a gained/lost flag.
        if(!pagelist::shown(Page,topics.list)) return true;
        if(topics.notice.rotarySelect(footerFocus,Page)) select(Page);
        return true;
    }
    // When the Units submenu opens, show the current setting as the radio indicator.
    bool unitsMenuShown(const bmw::Parcel& p) {
        bool shown;
        if(p.readBool(shown) && shown) {
            updateModel(3600u,!barUnit()); updateModel(3601u,barUnit());
        }
        return true;
    }
    void connectionModels() {
        for(unsigned i=0;i<3;++i) updateModel(4153u+i,i==unsigned(preferences.connection()));
    }
    bool connectionMenuShown(const bmw::Parcel& p) {
        bool shown=false;
        if(p.readBool(shown) && shown) connectionModels();
        return true;
    }
    template<DashboardPreferences::Connection Mode> bool chooseConnection(const bmw::Parcel&) {
        if(preferences.connection()==Mode) return true;
        DashboardPreferences next=preferences;
        next.setConnection(Mode);
        if(!next.save(prefs,prefsTemporary)) { connectionModels(); return false; }
        preferences=next;
        connectionModels();
        cancelSearch();
        topics.clearConnectionStatus();
        connectionHint();
        searchText("");
        // Discard old-route samples before the normal worker lifecycle restarts telemetry.
        stopChild();
        retry=0;
        topics.force=true;
        if(dashboardVisible) refresh(milliseconds());
        return true;
    }
    template<unsigned A> bool action(const bmw::Parcel&) {
        uint64_t now=milliseconds();
        if(A==15 || A==16) {
            DashboardPreferences next=preferences;
            next.setMetric(A==15);
            if(!next.save(prefs,prefsTemporary)) return false;
            preferences=next;
            peak.setMetric(barUnit());
            updateModel(3600u,!barUnit()); updateModel(3601u,barUnit());
            topics.force=true;
            refresh(now);
            return true;
        }
        if(!footerFocus.enabled() || topics.notice.visible) return true;
        if(A==13) {
            if(const unsigned bit=unitBit(unsigned(topics.page))) {
                preferences.bits^=1u<<bit; save(); topics.force=true; refresh(now);
            }
            return true;
        }
        if(A==17 || A==18) {
            // The Head unit stats tab while Options shows it, the MHD+ tab
            // while a platform is selected.
            const int page=A==17?int(hustats::STATS_PAGE):int(pagelist::MHD_PAGE);
            if(!pagelist::shown(page,topics.list)) return true;
            footerFocus.takeFocus();
            select(page);
            focusPage();
            return true;
        }
        if(A>=8) {
            // The former Coolant action (50) opens the combined Oil & Cooling page.
            const int page=A==19?TRACKDAY_PAGE:
                           A==8?OVERVIEW_PAGE:A<=10?OIL_PAGE:
                           A==11?INTAKE_PAGE:A==12?IGNITION_PAGE:G_METER_PAGE;
            footerFocus.takeFocus();
            select(page);
            focusPage();
            return true;
        }
        if(topics.page) return true;
        if(A==7) {
            select_tire_source(&data,&primary,&factory,now);
            const uint64_t held=hold.display(data,now);
            peak.reset(valid(BOOST) && !(held & BIT(BOOST)),data.value[BOOST]);
        }
        else { preferences.bits^=1u<<A; save(); }
        refresh(now);
        return true;
    }
    void shiftLightModels() {
        updateModel(3636u,preferences.shiftLights());
        updateModel(4414u,preferences.alertFlashEnabled());
    }
    template<DashboardPreferences::Toggle Flag> bool toggleShiftLights(const bmw::Parcel&) {
        const bool saved=preferences.toggle(Flag,prefs,prefsTemporary);
        shiftLightModels();
        if(!saved) {
            trace_event("SupraLink could not save shift-light preference\n");
            return false;
        }
        if(dashboardVisible) refresh(milliseconds());
        return true;
    }
    bool toggleFullscreen(const bmw::Parcel&) {
        const bool saved=preferences.toggle(DashboardPreferences::Fullscreen,prefs,prefsTemporary);
        updateModel(153u,preferences.fullscreen());
        if(!saved) {
            trace_event("SupraLink could not save fullscreen preference\n");
            return false;
        }
        updateFullscreenWindow();
        if(dashboardVisible && dashboardFocused) refresh(milliseconds());
        return true;
    }
    enum TirePage { Temperature, WarmRange, Pressure, FrontRange, RearRange };
    unsigned tirePage() const { return tireState % 100; }
    void tireSummary(const tires::Settings& s,bool failed=false) {
        if(!tireState) return;
        unsigned page=tirePage(), model=3150+(page>WarmRange?page-1:0);
        char text[64];
        if(failed) snprintf(text,sizeof text,"Could not save setting");
        else if(page<=WarmRange)
            tires::temperatureSummary(text,sizeof text,s,barUnit());
        else if(page==Pressure || s.mode==tires::Off)
            snprintf(text,sizeof text,"Pressure coloring: %s",tires::modeName(s.mode));
        else tires::pressureSummary(text,sizeof text,s,page-FrontRange,focusedTireField,barUnit());
        updateModel(model,bmw::BasicString<char>(text));
    }
    void resetTireMenu(bool failed=false) {
        tireEditor.cancel();
        if(!tireState) return;
        unsigned page=tirePage();
        if(page==Pressure) {
            for(unsigned mode=0;mode<3;++mode)
                updateModel(3110+mode,mode==(unsigned)tireSettings.mode);
            unsigned base=tireState-Pressure;
            for(unsigned axle=0;axle<2;++axle) {
                setProperty(base+23+axle,3,bmw::Parcel(tireSettings.mode!=tires::Off));
                char text[64];
                tires::pressureSummary(text,sizeof text,tireSettings,axle,tires::NoField,barUnit());
                updateModel(3152u+axle,bmw::BasicString<char>(text));
            }
        }
        tireSummary(tireSettings,failed);
    }
    // An editor can stay visible in its parent's preview across Back and reentry.
    // Focus identifies the active menu before the dismissed gauge's final press.
    template<unsigned State> bool tireStateFocus(const bmw::Parcel& p) {
        bool gained;
        if(!p.readBool(gained)) return false;
        if(gained) {
            tireState=State;
            focusedTireField=tires::NoField;
            resetTireMenu();
        }
        return true;
    }
    template<unsigned State> bool tireVisibility(const bmw::Parcel& p) {
        bool shown;
        if(!p.readBool(shown)) return false;
        if(shown) {
            tireState=State;
            resetTireMenu();
        } else if(tireState==State) {
            tireState=tires::menuParent(State);
            focusedTireField=tires::NoField;
            resetTireMenu();
        }
        return true;
    }
    template<unsigned Field> bool tireFocus(const bmw::Parcel& p) {
        bool gained;
        if(!p.readBool(gained)) return false;
        const tires::Field field=tires::Field(Field);
        if(gained) focusedTireField=field;
        else if(focusedTireField==field) focusedTireField=tires::NoField;
        if(!gained && tireEditor.editing(field)) resetTireMenu();
        else if(tireState && tirePage()>=FrontRange && Field>=tires::FrontLow)
            tireSummary(tireEditor.preview(tireSettings));
        return true;
    }
    template<unsigned Slot,unsigned Field,bool Confirm> bool tireGauge(const bmw::Parcel& p) {
        int value;
        if(!p.readInt32(value)) return false;
        int detents;
        if(!tireKnob.observe(Slot,value,detents)) return false;
        // Back can deliver a final raw press after the state has already
        // closed. Remember the native position without applying that press.
        if(tireState!=tires::gaugeState(Slot) || (Field>=tires::FrontLow && tireSettings.mode==tires::Off))
            return true;
        const tires::Field field=tires::Field(Field);
        if(Confirm) {
            // As on the stock volume gauge, change actions move the value.
            // A press checkpoints its raw cursor for the next turn and saves
            // the displayed value, even when the press packet itself differs.
            bool ok=tireEditor.confirm(profilePreference,tireSettings,field);
            resetTireMenu(!ok);
            return ok;
        }
        if(!tireEditor.rotate(tireSettings,field,detents,barUnit())) return false;
        tireSummary(tireEditor.preview(tireSettings));
        return true;
    }
    template<unsigned Choice> bool tireChoice(const bmw::Parcel&) {
        if(!tireState) return true;
        tires::Settings next=tireSettings;
        if(Choice<3) {
            if(tirePage()!=Pressure) return true;
            next.mode=tires::PressureMode(Choice);
        } else {
            if(tirePage()!=FrontRange+Choice-3 || next.mode==tires::Off) return true;
            next.ranges[next.mode-1][Choice-3]=tires::Range();
        }
        bool ok=tires::commit(profilePreference,tireSettings,next);
        resetTireMenu(!ok);
        return ok;
    }
    // Options > Warning limits: each list's label shows its focused limit,
    // turning previews a new value and a press saves it. The head unit reports
    // both gauge lists as shown when Warning limits opens, so the labels follow
    // gauge focus rather than list visibility.
    static unsigned limitListOf(unsigned f) { return f<warnings::OilReserve?2:4; }
    void limitText(unsigned list,const char* text) {
        updateModel(list==2?3950u:list==4?3952u:3951u,bmw::BasicString<char>(text));
    }
    void limitSummary(unsigned f,const char* note=0) {
        char text[72];
        if(note) snprintf(text,sizeof text,"%s",note);
        else if(focusedLimit==f) {
            const limits::Settings shown=limitEditor.preview(limits::current());
            if(limitEditor.editing(f)) {
                char value[32];
                warnings::describeValue(value,sizeof value,shown,f,barUnit());
                snprintf(text,sizeof text,"New limit %s - press to save",value);
            } else warnings::describe(text,sizeof text,shown,f,barUnit());
        } else snprintf(text,sizeof text,"Turn to change, press to save");
        limitText(limitListOf(f),text);
    }
    void limitsChanged() {
        topics.force=true;
        if(dashboardVisible) refresh(milliseconds());
    }
    void clearList(unsigned list) {
        for(unsigned f=0;f<warnings::FIELDS;++f)
            if(limitListOf(f)==list && limitEditor.editing(f)) limitEditor.cancel();
        if(focusedLimit<warnings::FIELDS && limitListOf(focusedLimit)==list) focusedLimit=warnings::NoField;
        limitText(list,"Turn to change, press to save");
    }
    template<unsigned List> bool limitVisibility(const bmw::Parcel& p) {
        bool shown;
        if(!p.readBool(shown)) return false;
        if(!shown) clearList(List);   // leaving a list drops its unsaved turn
        return true;
    }
    // Back from a list reports neither a hidden list nor a lost gauge focus,
    // but Warning limits regains its focus before the press that Back then
    // delivers to the gauge it left. Dropping the pending turn here keeps that
    // press from saving it, and both lists open neutral again.
    template<bool WarningLimits> bool optionsGroupFocus(const bmw::Parcel& p) {
        bool gained;
        if(!p.readBool(gained)) return false;
        if(gained) {
            returnToOptions=true;
            if(WarningLimits) { limitEditor.cancel(); clearList(2); clearList(4); }
        }
        return true;
    }
    template<unsigned Field> bool limitFocus(const bmw::Parcel& p) {
        bool gained;
        if(!p.readBool(gained)) return false;
        if(gained) focusedLimit=Field;
        else if(focusedLimit==Field) focusedLimit=warnings::NoField;
        if(!gained && limitEditor.editing(Field)) limitEditor.cancel();
        limitSummary(Field);
        if(gained) limitText(1,"Choose limits to change");
        return true;
    }
    template<unsigned Field,bool Confirm> bool limitGauge(const bmw::Parcel& p) {
        int value,detents;
        if(!p.readInt32(value) || !limitKnob.observe(Field,value,detents)) return false;
        // A press without a pending turn saves nothing, so the press that Back
        // delivers after Warning limits regains focus changes no limit.
        focusedLimit=Field;
        if(Confirm) {
            limits::Settings next=limits::current();
            const bool ok=limitEditor.confirm(limitPreference,next,Field);
            if(ok) { limits::current()=next; limitsChanged(); }
            limitSummary(Field,ok?0:"Could not save setting");
            return ok;
        }
        if(!limitEditor.rotate(limits::current(),Field,detents,!barUnit())) return false;
        limitSummary(Field);
        return true;
    }
    bool restoreLimits(const bmw::Parcel&) {
        limitEditor.cancel();
        const limits::Settings defaults=limits::defaults();
        const bool ok=warnings::save(limitPreference,defaults);
        if(ok) { limits::current()=defaults; limitsChanged(); }
        limitText(1,ok?"Defaults restored":"Could not save setting");
        return ok;
    }
    // Options > Shift lights > Shift points: the label shows the focused
    // shift point, turning previews a new engine speed and a press saves it.
    void shiftText(const char* text) { updateModel(4444u,bmw::BasicString<char>(text)); }
    void shiftSummary(unsigned f,const char* note=0) {
        char text[72];
        if(note) snprintf(text,sizeof text,"%s",note);
        else if(focusedShift==f) {
            char point[48];
            shiftpoints::describe(point,sizeof point,shiftEditor.preview(shiftSettings),f);
            snprintf(text,sizeof text,shiftEditor.editing(f)?"%s - press to save":"%s",point);
        } else if(focusedShift==shiftpoints::NoField) snprintf(text,sizeof text,"Turn to change, press to save");
        else return;   // the other shift point has the focus and shows itself
        shiftText(text);
    }
    void clearShiftPoints() {
        shiftEditor.cancel();
        focusedShift=shiftpoints::NoField;
        shiftText("Turn to change, press to save");
    }
    bool shiftPointsVisibility(const bmw::Parcel& p) {
        bool shown;
        if(!p.readBool(shown)) return false;
        if(!shown) clearShiftPoints();   // leaving Shift points drops its unsaved turn
        return true;
    }
    // As with Warning limits, Back from Shift points reports no lost gauge
    // focus, but Shift lights regains its focus before the press that Back
    // delivers to the gauge it left: dropping the pending turn keeps that press
    // from saving it.
    bool shiftLightsFocus(const bmw::Parcel& p) {
        bool gained;
        if(!p.readBool(gained)) return false;
        if(gained) { returnToOptions=true; clearShiftPoints(); }
        return true;
    }
    template<unsigned Field> bool shiftFocus(const bmw::Parcel& p) {
        bool gained;
        if(!p.readBool(gained)) return false;
        if(gained) focusedShift=Field;
        else if(focusedShift==Field) focusedShift=shiftpoints::NoField;
        if(!gained && shiftEditor.editing(Field)) shiftEditor.cancel();
        shiftSummary(Field);
        return true;
    }
    template<unsigned Field,bool Confirm> bool shiftGauge(const bmw::Parcel& p) {
        int value,detents;
        if(!p.readInt32(value) || !shiftKnob.observe(Field,value,detents)) return false;
        focusedShift=Field;
        if(Confirm) {
            shiftpoints::Settings next=shiftSettings;
            const bool ok=shiftEditor.confirm(shiftPreference,next,Field);
            if(ok) shiftSettings=next;
            shiftSummary(Field,ok?0:"Could not save setting");
            return ok;
        }
        if(!shiftEditor.rotate(shiftSettings,Field,detents)) return false;
        shiftSummary(Field);
        return true;
    }
    bool restoreShiftPoints(const bmw::Parcel&) {
        shiftEditor.cancel();
        const shiftpoints::Settings defaults=shiftpoints::defaults();
        const bool ok=shiftpoints::save(shiftPreference,defaults);
        if(ok) shiftSettings=defaults;
        shiftText(ok?"Defaults restored":"Could not save setting");
        return ok;
    }
    // A new drive: drop every held peak, the boost peak, the markers and the
    // G meter's reach area, extremes and sustained g.
    bool resetPeaks(const bmw::Parcel&) {
        watch.reset();
        peak.reset(false,0);
        meter.resetPeaks();
        trackdayTrace.resetPeaks();
        limitsChanged();
        return true;
    }
    bool onInit() {
        tireSettings=tires::load(profilePreference);
        limits::current()=warnings::load(limitPreference);
        barcolors::current()=barcolors::load(barPreference);
        readout::setBold(fonts::load(fontPreference));
        valuedisplay::current()=valuedisplay::load(valuePreference);
        peakmarkers::current()=peakmarkers::load(peakPreference);
        trackday::currentConfig()=trackday::loadConfig(trackdayPreference);
        hustats::current()=hustats::load(statsPreference);
        topics.trackdayTrace=&trackdayTrace;
        tuning::setting()=tuning::load(tuningPreference);
        topics.list=pageList();
        showOptionalTabs(topics.list);
        limitText(1,"Choose limits to change");
        limitText(2,"Turn to change, press to save");
        limitText(4,"Turn to change, press to save");
        shiftSettings=shiftpoints::load(shiftPreference);
        shiftText("Turn to change, press to save");
        preferences.load(prefs);
        shiftLightModels();
        peak.setMetric(barUnit());
        updateModel(153u,preferences.fullscreen());
        typedef bmw::Delegate<bool,const EventMap&> MapHandler;
        MapHandler focusHandler;
        focusHandler.m_obj=this;
        focusHandler.m_exec=&MapHandler::execImpl<SupraLink,&SupraLink::dashboardFocus>;
        addHandlerWithMap(100,1,focusHandler);
        typedef bmw::Delegate<bool,const bmw::Parcel&> Handler;
        Handler h; h.m_obj=this;
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::bodyGesture<0> >;
        addHandler(4492,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::toggleShiftLights<DashboardPreferences::ShiftLights> >;
        addHandler(40,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::toggleShiftLights<DashboardPreferences::AlertFlashDisabled> >;
        addHandler(4413,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::toggleFullscreen>;
        addHandler(63,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::visibility>;
        addHandler(100,11,h);
#define REGISTER(bit) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::action<bit> >; addHandler(40+bit,h)
#define BODY(bit) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::bodyGesture<bit> >; addHandler(40+bit,h)
        BODY(1); BODY(2); BODY(3); BODY(4); BODY(5); BODY(6); BODY(7); BODY(13);
#undef BODY
        REGISTER(8); REGISTER(9); REGISTER(10); REGISTER(11); REGISTER(12); REGISTER(14);
        REGISTER(15); REGISTER(16); REGISTER(17); REGISTER(18); REGISTER(19);
#undef REGISTER
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::connectionMenuShown>;
        addHandler(4150,11,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::chooseConnection<DashboardPreferences::Automatic> >;
        addHandler(4160,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::chooseConnection<DashboardPreferences::MostOnly> >;
        addHandler(4161,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::chooseConnection<DashboardPreferences::EnetOnly> >;
        addHandler(4162,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::searchGateway>;
        addHandler(4163,h);
        connectionModels();
        // Options > Color coding > Bar colors: radio buttons 3976-3978, submenu 3970.
#define BAR(m) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::barColor<m> >; addHandler(3976+m,h)
        BAR(0); BAR(1); BAR(2);
#undef BAR
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::barMenuShown>;
        addHandler(3970,11,h);
        barModels();
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::fontMenuShown>;
        addHandler(5800,11,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::chooseFont<false> >;
        addHandler(5805,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::chooseFont<true> >;
        addHandler(5806,h);
        fontModels();
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::toggleValueDisplay<valuedisplay::ShowStale> >;
        addHandler(3981,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::toggleValueDisplay<valuedisplay::ColoredValues> >;
        addHandler(3982,h);
        valueModels();
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::togglePeakMarkers>;
        addHandler(3984,h);
        peakModels();
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::toggleHeadUnitStats>;
        addHandler(4472,h);
        statsModels();
#define TD_OPT(slot,grp,val) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::chooseTrackday<grp,val> >; addHandler(6080+slot,h)
        TD_OPT(0,0,0); TD_OPT(1,0,1); TD_OPT(2,0,2); TD_OPT(3,0,3); TD_OPT(4,0,4); TD_OPT(5,0,5);
        TD_OPT(6,1,0); TD_OPT(7,1,1); TD_OPT(8,1,2);
        TD_OPT(9,2,0); TD_OPT(10,2,1); TD_OPT(11,2,2); TD_OPT(12,2,3);
        TD_OPT(13,3,0); TD_OPT(14,3,1); TD_OPT(15,3,2); TD_OPT(16,3,3); TD_OPT(17,3,4);
#undef TD_OPT
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::trackdayMenuShown>;
        addHandler(6010,11,h); addHandler(6020,11,h); addHandler(6030,11,h); addHandler(6040,11,h);
        trackdayModels();
        // MHD+ requests from the Options radiobuttons (3800-3808). The page
        // tiles arrive as taps on the Overview body targets (bodyGesture).
#define MHD(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::mhdAction<i> >; addHandler(3800+i,h)
        MHD(0); MHD(1); MHD(2); MHD(3); MHD(4); MHD(5); MHD(6); MHD(7); MHD(8);
#undef MHD
        // Bootmod3 requests from the Options radiobuttons (4560-4572); the
        // page tiles are the MHD+ tiles (tuningTile).
#define BM3(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::bm3Action<i> >; addHandler(4560+i,h)
        BM3(0); BM3(1); BM3(2); BM3(3); BM3(4); BM3(5); BM3(6); BM3(7); BM3(8); BM3(9); BM3(10); BM3(11); BM3(12);
#undef BM3
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::readMap>;
        addHandler(5370,h);
        // MG Flasher requests from Options (4820-4913): Refresh, the settings
        // and the DME profiles. The page tiles are the MHD+ tiles (tuningTile).
#define MG(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::mgAction<i> >; addHandler(4820+(i),h)
#define MG10(i) MG(i); MG(i+1); MG(i+2); MG(i+3); MG(i+4); MG(i+5); MG(i+6); MG(i+7); MG(i+8); MG(i+9)
        MG10(0); MG10(10); MG10(20); MG10(30); MG10(40); MG10(50); MG10(60); MG10(70); MG10(80);
        MG(90); MG(91); MG(92); MG(93);
#undef MG10
#undef MG
#define TUNE_STATE(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tuningVisibility<i> >; addHandler(i,11,h)
        TUNE_STATE(5300);
        TUNE_STATE(3750); TUNE_STATE(3751); TUNE_STATE(3752);
        TUNE_STATE(4510); TUNE_STATE(4520); TUNE_STATE(4530); TUNE_STATE(4540);
        TUNE_STATE(4720); TUNE_STATE(4730); TUNE_STATE(4740); TUNE_STATE(4750); TUNE_STATE(4760);
        TUNE_STATE(4770); TUNE_STATE(4780); TUNE_STATE(4790); TUNE_STATE(4800); TUNE_STATE(4810);
#undef TUNE_STATE
        {
            char text[32];
            const int size=tuning::readText(mgProfilePath,text,sizeof text);
            mgui::setProfile(mg,size>0?mgui::parseProfile(text,unsigned(size)):unsigned(mgui::None));
        }
        locks=tuning::loadLocks(lockPath);
#define SUITE(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::chooseTuning<i> >; addHandler(5330+i,h)
        SUITE(0); SUITE(1); SUITE(2); SUITE(3);
#undef SUITE
#define TILE_LOCK(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::toggleTiles<i> >; addHandler(5360+i,h)
        TILE_LOCK(1); TILE_LOCK(2); TILE_LOCK(3);
#undef TILE_LOCK
        resetTuningModels();
        tuningModels();
        // Units submenu visibility (both dashboards) -> refresh the radio indicator.
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::unitsMenuShown>;
        addHandler(3700,11,h);
#define TIRE_STATE(id) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireVisibility<id> >; addHandler(id,11,h); \
                       h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireStateFocus<id> >; addHandler(id,1,h)
        TIRE_STATE(3200); TIRE_STATE(3201); TIRE_STATE(3202); TIRE_STATE(3203); TIRE_STATE(3204);
#undef TIRE_STATE
#define TIRE_GAUGE(slot,field) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireGauge<slot,field,false> >; addHandler(4020+slot,h); \
                               h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireGauge<slot,field,true> >; addHandler(4040+slot,h)
        TIRE_GAUGE(0,0); TIRE_GAUGE(1,1); TIRE_GAUGE(2,0); TIRE_GAUGE(3,1);
        TIRE_GAUGE(4,2); TIRE_GAUGE(5,3); TIRE_GAUGE(6,4); TIRE_GAUGE(7,5);
#undef TIRE_GAUGE
#define TIRE_FOCUS(slot,field) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireFocus<field> >; \
                               addHandler(3240+slot,1,h)
        TIRE_FOCUS(0,0); TIRE_FOCUS(1,1); TIRE_FOCUS(2,0); TIRE_FOCUS(3,1);
        TIRE_FOCUS(4,2); TIRE_FOCUS(5,3); TIRE_FOCUS(6,4); TIRE_FOCUS(7,5);
#undef TIRE_FOCUS
#define LIMIT(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::limitGauge<i,false> >; addHandler(4120+i,h); \
                 h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::limitGauge<i,true> >; addHandler(4140+i,h); \
                 h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::limitFocus<i> >; addHandler(3940+i,1,h)
        LIMIT(0); LIMIT(1); LIMIT(2); LIMIT(3); LIMIT(4); LIMIT(5); LIMIT(6); LIMIT(7);
#undef LIMIT
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::limitVisibility<2> >;
        addHandler(3901,11,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::limitVisibility<4> >;
        addHandler(3902,11,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::optionsGroupFocus<false> >;
        addHandler(4260,1,h);  // Tire profile
        addHandler(3700,1,h);  // Units
        addHandler(3985,1,h);  // Color coding
        addHandler(5800,1,h);  // Fonts
        addHandler(6000,1,h);  // Trackday
        addHandler(4270,1,h);  // Developers options
        addHandler(5300,1,h);  // Tuning options
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::optionsGroupFocus<true> >;
        addHandler(3900,1,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::shiftLightsFocus>;
        addHandler(4410,1,h);  // Shift lights
#define SHIFT_POINT(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::shiftGauge<i,false> >; addHandler(4452+i,h); \
                       h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::shiftGauge<i,true> >; addHandler(4455+i,h); \
                       h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::shiftFocus<i> >; addHandler(4445+i,1,h)
        SHIFT_POINT(0); SHIFT_POINT(1); SHIFT_POINT(2);
#undef SHIFT_POINT
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::shiftPointsVisibility>;
        addHandler(4440,11,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::restoreShiftPoints>;
        addHandler(4458,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::restoreLimits>;
        addHandler(3961,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::resetPeaks>;
        addHandler(3913,h);
#define TIRE_CHOICE(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireChoice<i> >; addHandler(3140+i,h)
        TIRE_CHOICE(0); TIRE_CHOICE(1); TIRE_CHOICE(2); TIRE_CHOICE(3); TIRE_CHOICE(4);
#undef TIRE_CHOICE
#define FOCUS(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::focus<i> >; addHandler(350+i,1,h)
        FOCUS(0); FOCUS(1); FOCUS(2); FOCUS(3); FOCUS(4); FOCUS(5); FOCUS(6); FOCUS(7);
#undef FOCUS
#define ROTARY(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::rotarySelect<i> >; addHandler(2480+i,h)
        ROTARY(0); ROTARY(1); ROTARY(2); ROTARY(3); ROTARY(4); ROTARY(5); ROTARY(6); ROTARY(7);
#undef ROTARY
        ++generation; schedule(); return true;
    }
    bool onError(unsigned code,const bmw::BasicString<char>& detail) {
        __atomic_store_n(&cdsFault,1,__ATOMIC_RELEASE);
        return PluginApp::onError(code,detail);
    }
    bool invokeDataUpdate(unsigned key,const bmw::Parcel& p) {
        if(key==page_frame_key) {
            const int focused=footerFocus.takeFocus();
            if(focused>=0) select(focused);
            pageFramePending=false;
            if(footerFocus.enabled()) refresh(milliseconds());
            return true;
        }
        if(key==acceleration_key) return receiveAcceleration(p);
        bool ready=key==sample_key;
        if(!ready && key!=poll_key) return PluginApp::invokeDataUpdate(key,p);
        unsigned g;
        if(!p.readUInt32(g) || g!=(ready?streamGeneration:generation)) return true;
        reap();
        uint64_t now=milliseconds();
        if(hideAt && !dashboardVisible && now>=hideAt) {
            if(topics.page==pagelist::MHD_PAGE && !tuningMenuState) clearReportedSettings();
            visible=false; hideAt=0;
            pedals.disconnect(*this); stopChild(); stopTires();
        }
        if(__atomic_exchange_n(&cdsFault,0,__ATOMIC_ACQ_REL)) {
            pedals.disconnect(*this); fuel.disconnect(*this); acceleration.disconnect(*this);
            if(dashboardVisible && topics.page==G_METER_PAGE) meter.acceleration(now,false,0,false,0);
            if(dashboardVisible && topics.page==TRACKDAY_PAGE) trackdayTrace.observe(now,false,0,false,0);
        }
        if(visible) {
            pedals.connect(*this,now);
            if(dashboardVisible && topics.page==INTAKE_PAGE) fuel.connect(*this,now);
            if(dashboardVisible && usesAcceleration(topics.page)) acceleration.connect(*this,now);
            start(now);
        }
        if(!ready) { schedule(); serviceStats(now); serviceTuning(now); }
        for(unsigned i=0;visible && input>=0 && i<16;++i) {
            pollfd f={input,1,0};
            if(poll(&f,1,0)<=0) break;
            int n=read(input,(char*)&pending+used,sizeof pending-used);
            if(n<=0) { closeInput(); break; }
            used+=n;
            if(used==sizeof pending) {
                used=0; now=milliseconds();
                if(factory_fresh(pending.time,now,DIAGNOSTIC_TTL_MS) && pending.time>=primary.time) {
                    const topics::Screen::ConnectionIssue previous=topics.connectionIssue;
                    topics.connectionStatus(pending,preferences.connection()==DashboardPreferences::Automatic);
                    if(previous!=topics.connectionIssue) {
                        connectionHint();
                        if(searchInput<0) searchText("");
                    }
                    if(pending.recent_tires & SNAPSHOT_ENET_FAILED) continue;
                    watch.observe(pending);
                    if(!primary.time) trace_event("SupraLink display received telemetry\n");
                    const bool current=dashboardVisible && pending.page==sentPage &&
                        pending.page==collectorPage() && pending.page_generation==sentGeneration;
                    if(current) {
                        hold.observe(pending);
                        receiveEngine(pending,now);
                        if(pending.valid & pending.updated & BIT(BOOST)) peak.observe(pending.value[BOOST]);
                    } else if(dashboardVisible) {
                        hold.observeOutgoing(pending);
                    }
                    primary=pending;
                    if(!current) primary.valid=0;
                }
            }
        }
        if(visible) {
            if(!ready) {
                serviceTires(now);
                // Sample callbacks only ingest data. Keep paint pacing on the
                // dispatcher timer even when telemetry arrives in bursts.
                if(dashboardVisible) refresh(milliseconds());
            }
            sendPage();
        }
        if(ready) {
            if(watching && g==streamGeneration) write(ack[1],"r",1);
        }
        // Give queued telemetry priority over a completed search. The
        // current worker may already have recovered during discovery.
        // On completion only finishSearch should resolve freshness this tick.
        if(searchChild>0) {
            pollfd f={input,1,0};
            if((input<0 || topics.connectionIssue==topics::Screen::NoIssue || poll(&f,1,0)<=0) &&
               worker_process::finished(searchChild)) finishSearch();
        } else if(searchRequested) {
            showConnectedGateway(milliseconds());
        }
        return true;
    }
};
extern "C" {
extern const char supraLinkSnapshotABI[] = SUPRALINK_SNAPSHOT_ABI;
extern const char supraLinkShiftLightsVersion[] = "SupraLink independent shift lights v2";
extern const char supraLinkBoostArcVersion[] = "SupraLink live boost arc v1";
extern const char supraLinkGestureVersion[] = "SupraLink native CID gestures v1";
PluginAppInfo pluginAppInfo={1,"SupraLink","owner-development",1,create_app<SupraLink>,destroy_app};
}
