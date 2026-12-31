#ifndef SUPRALINK_TOPIC_SCREEN_H
#define SUPRALINK_TOPIC_SCREEN_H
#include "g_meter.h"
extern "C" int uncompress(unsigned char*,unsigned long*,const unsigned char*,unsigned long);
extern "C" int snprintf(char*,__SIZE_TYPE__,const char*,...);
#include "value_limits.h"
#include "drive_watch.h"
#include "bar_colors.h"
#include "value_display.h"
#include "peak_markers.h"
#include "head_unit_stats.h"
#include "free_notice.h"
#include "trackday_values.h"
#include "g_trace.h"
#include "mhd_view.h"
#include "bm3_view.h"
#include "mg_view.h"
#include "tuning_option.h"
namespace topics {
enum { WIDTH=1172, HEIGHT=400, PIXELS=WIDTH*HEIGHT };
enum PageMotion { Slide, Immediate };
enum Operation { VALUE, BAR, THERMAL, STATUS, SCALE, SIGNEDBAR, DELTA,
                 ZONEBAR, RIGHTVALUE, MEDIAN, SPREAD, WORST, DRIVEMIN,
                 ROWVALUE, ROWBAR, MARGINBAR, DRIVEPEAK, INTAKE_FUEL_BAR, RAIL_TARGET_VALUE };
struct Slot { int page,kind,key,x,y,width,size; double low,high; };
struct Glyph { unsigned offset,width; };
struct Backplate { const unsigned char* data; unsigned size; };
#include "topic_atlas.inc"
#include "trackday_atlas.inc"
}
#include "topic_values.h"
namespace topics {
// Pressures arrive in PSI. In metric mode they are shown in bar and the
// pressure bars span 0 to 6 bar.
inline double barFromPsi(double psi) { return psi/14.5038; }
static const double BAR_SCALE_TOP_PSI=6*14.5038;
// The oil pressure margin bar spans -15 to +45 PSI, in metric -1 to +3 bar.
static const double BAR_MARGIN_LOW_PSI=-1*14.5038, BAR_MARGIN_HIGH_PSI=3*14.5038;
static const char crankAngleUnit[]="^CA";
struct Screen {
    enum { PanelWidth=1280, PanelHeight=430, Capacity=PanelWidth*PanelHeight };
    unsigned char back[Capacity], next[Capacity], prior[PIXELS], raw[Capacity+PanelHeight], png[PIXELS+4096];
    int width,height;
    int px(int x) const { return width==WIDTH?x:readout::panelX(x); }
    int py(int y) const { return height==HEIGHT?y:readout::panelY(y); }
    // Dashboard selections are immediate. Slides and PNG output use RHMI dimensions.
    void setPanel(bool enabled) {
        const bool large=enabled && !notice.visible && page>=OIL_PAGE && page<=G_METER_PAGE;
        if(large==(width==PanelWidth)) return;
        width=large?int(PanelWidth):int(WIDTH);
        height=large?int(PanelHeight):int(HEIGHT);
        direction=0;
        backgroundPage=-2;
        force=true;
        hasFrame=false;
    }
    int page, direction, backgroundPage;
    uint64_t began;
    snapshot painted;
    unsigned long lastHash, meterHash;
    bool hasFrame, force;
    bool bar;            // pressure in bar instead of PSI (set by the plugin before draw())
    Reading railDifference, paintedRailDifference;
    Reading tankLitres, paintedTankLitres;
    double boostPeakPsi, paintedBoostPeakPsi;
    int paintedUnits;    // units of the last painted frame; a change forces a repaint
    uint64_t staleChannels, paintedStale;
    // Drive peaks (set by the plugin) and the footer warning markers: the
    // band to draw above each footer tab now, 0 for none.
    const drive::Watch* watch;
    unsigned paintedRevision;
    bool filteringLoad, trackingLoad;
    unsigned pendingColor;
    // Footer tabs: footer_layout.py places the buttons BUTTON_PITCH apart,
    // centred: FOOTER_TABS of them, and one more for each optional page the
    // list holds (page_list.h). Markers are indexed by tab position.
    enum { FOOTER_TABS=LAST_PAGE+1, FOOTER_LEFT=(WIDTH-(FOOTER_TABS*64+(FOOTER_TABS-1)*32))/2, BUTTON_PITCH=96 };
    unsigned char markers[pagelist::MAX_TABS], paintedMarkers[pagelist::MAX_TABS];
    unsigned list, paintedList;
    int tabs() const { return pagelist::tabs(list); }
    // Head unit stats (set by the plugin): what the page shows.
    const hustats::View* stats;
    unsigned long statsHash;
    const trackday::GTrace* trackdayTrace;
    unsigned long trackdayHash;
    uint64_t trackdayNextAlertMs;
    trackday::DigitHold trackdayHold[7];
    trackday::FluidAlertFilter trackdayFluidFilter[3];
    trackday::OilPressureAlertFilter trackdayOilpFilter;
    freenotice::Notice notice;
    enum ConnectionIssue { NoIssue, EnetUnavailable, AutoUnavailable, NoReadings, MultipleGateways };
    ConnectionIssue connectionIssue;
    // A page acknowledgement includes the target too. Only a usable read
    // on this particular ENET session proves that it is a live gateway.
    enet_target liveGateway;
    unsigned gatewayGeneration;
    uint64_t gatewayReadAt;
    void forgetGateway() { gatewayReadAt=0; }
    const unsigned char* connectedGateway(uint64_t now) const {
        return factory_fresh(gatewayReadAt,now,DIAGNOSTIC_TTL_MS) ? liveGateway.ip : 0;
    }
    // Keep the failed link eligible for recovery after the dashboard notice fades.
    bool showEnetNotice;
    uint64_t enetNoticeUntil;
    bool useGatewayResult(bool running) const {
        return !running || connectionIssue!=NoIssue;
    }
    const char* enetMessage() const {
        switch(connectionIssue) {
        case NoReadings: return "No vehicle readings. Check ignition. Retrying automatically.";
        case MultipleGateways: return "Multiple ENET gateways found. Retrying automatically.";
        case AutoUnavailable: return "Vehicle data unavailable. Check ENET adapter power. Retrying automatically.";
        case EnetUnavailable: return "ENET unavailable. Check adapter power. Retrying automatically.";
        default: return "";
        }
    }
    void clearConnectionStatus() {
        forgetGateway();
        if(showEnetNotice) force=true;
        connectionIssue=NoIssue;
        showEnetNotice=false;
        enetNoticeUntil=0;
    }
    void connectionStatus(const snapshot& s,bool automatic) {
        if(s.link_generation!=gatewayGeneration ||
           (s.recent_tires & (SNAPSHOT_DME_MOST | SNAPSHOT_ENET_FAILED))) forgetGateway();
        if(!(s.recent_tires & SNAPSHOT_ENET_FAILED)) {
            if(s.valid & s.updated) {
                clearConnectionStatus();
                if(!(s.recent_tires & SNAPSHOT_DME_MOST) && s.enet.ip[0] &&
                   (s.enet.source==ENET_CONFIGURED || s.enet.source==ENET_DEFAULT ||
                    s.enet.source==ENET_DISCOVERED)) {
                    liveGateway=s.enet;
                    gatewayGeneration=s.link_generation;
                    gatewayReadAt=s.time;
                }
            }
            return;
        }
        const ConnectionIssue issue=(s.recent_tires & SNAPSHOT_ENET_AMBIGUOUS) ?
            MultipleGateways : (s.recent_tires & SNAPSHOT_ENET_NO_DATA) ?
            NoReadings : automatic ? AutoUnavailable : EnetUnavailable;
        if(connectionIssue==NoIssue) showEnetNotice=true;
        if(showEnetNotice && connectionIssue!=issue) force=true;
        connectionIssue=issue;
    }
    // Last explicit tuning request only. Dashboard ENET and MOST have their own state.
    enum TuningRoute { OnDemand, Pending, Replied, Unavailable, Ambiguous, CheckResult };
    TuningRoute tuningRoute;
    // A blocked tap must not replace the worker result shared with Options.
    uint64_t tileLockNoticeUntil;
    void showTileLockNotice(uint64_t now) {
        tileLockNoticeUntil=now+3500;
        force=true;
    }
    void clearTileLockNotice() {
        if(tileLockNoticeUntil) force=true;
        tileLockNoticeUntil=0;
    }
    void paintTuningRoute() {
        const char* text=tuningRoute==Pending?"HSFZ requesting":
                         tuningRoute==Replied?"HSFZ last reply OK":
                         tuningRoute==Unavailable?"HSFZ unavailable":
                         tuningRoute==Ambiguous?"HSFZ multiple gateways":
                         tuningRoute==CheckResult?"HSFZ check result":"HSFZ on demand";
        const int band=tuningRoute==Replied?2:tuningRoute==Unavailable || tuningRoute==Ambiguous?4:
                       tuningRoute==OnDemand?0:3;
        label(180,22,19,band,text,250);
    }
    enum { NOTICE_BACKGROUND=-1 };
    // MHD+ (set by the plugin): the last requests and what the DME accepted.
    const mhdui::View* mhd;
    unsigned long mhdHash;
    // Bootmod3 (set by the plugin): the reported map and the last requests.
    // It takes the MHD+ page when the driver chooses bootmod3 (tuning_option.h).
    const bm3ui::View* bm3;
    // MG Flasher (set by the plugin): the settings read or verified, likewise.
    const mgui::View* mg;
    int footerLeft() const { return (WIDTH-(tabs()*64+(tabs()-1)*32))/2; }
    Screen():width(WIDTH),height(HEIGHT),page(0),direction(0),backgroundPage(0),began(0),painted(),lastHash(0),meterHash(0),hasFrame(false),force(true),
             bar(false),boostPeakPsi(0),paintedBoostPeakPsi(0),paintedUnits(-1),staleChannels(0),paintedStale(0),watch(0),paintedRevision(0),filteringLoad(false),trackingLoad(false),pendingColor(0),
             list(0),paintedList(0),stats(0),statsHash(0),trackdayTrace(0),trackdayHash(0),trackdayNextAlertMs(0),connectionIssue(NoIssue),
             liveGateway(),gatewayGeneration(0),gatewayReadAt(0),
             showEnetNotice(false),enetNoticeUntil(0),tuningRoute(OnDemand),tileLockNoticeUntil(0),mhd(0),mhdHash(0),bm3(0),mg(0) {
        memset(next,0,PIXELS); memset(back,0,PIXELS);
        memset(markers,0,sizeof markers); memset(paintedMarkers,0,sizeof paintedMarkers);
    }
    const unsigned char* activePalette() const {
        return (page==TRACKDAY_PAGE && !notice.visible) ? trackdayPalette : palette;
    }
    void resetTrackdayState() {
        trackdayHash=0;
        trackdayNextAlertMs=0;
        for(unsigned i=0;i<sizeof trackdayHold/sizeof trackdayHold[0];++i)
            trackdayHold[i].reset();
        for(unsigned i=0;i<sizeof trackdayFluidFilter/sizeof trackdayFluidFilter[0];++i)
            trackdayFluidFilter[i].reset();
        trackdayOilpFilter.reset();
    }
    void select(int target,uint64_t now,PageMotion motion=Slide) {
        if(target<0 || target>=pagelist::MAX_TABS || target==page) return;
        if(page==TRACKDAY_PAGE || target==TRACKDAY_PAGE) {
            motion=Immediate;
            resetTrackdayState();
        }
        direction=0;
        if(motion==Slide && width==WIDTH) {
            // Continue an interrupted slide from the last visible frame.
            if(hasFrame) {
                for(unsigned y=0;y<HEIGHT;++y)
                    memcpy(prior+y*WIDTH,raw+y*(WIDTH+1)+1,WIDTH);
            } else memcpy(prior,next,PIXELS);
            direction=target>page?1:-1;
        }
        clearTileLockNotice();
        page=target; began=now; force=true;
    }
    static unsigned ink(int band,int shade=16) { return 145+16*band+shade-1; }
    void rect(int x,int y,int w,int h,int color) {
        if(w<=0 || h<=0 || x<0 || y<0 || x+w>WIDTH || y+h>HEIGHT) return;
        const int left=px(x), span=px(x+w)-left, bottom=py(y+h);
        for(int i=py(y);i<bottom;++i) memset(next+i*width+left,color,span);
    }
    // Bars share one shape: the corners are cut by two pixels and one pixel,
    // which rounds the ends of the 11 and 15 px tracks without antialiasing.
    void pill(int x,int y,int w,int h,int color,bool left=true,bool right=true) {
        for(int j=0;j<h;++j) {
            const int inset=(j==0 || j==h-1)?2:(j==1 || j==h-2)?1:0;
            const int a=x+(left?inset:0), b=x+w-(right?inset:0);
            rect(a,y+j,b-a,1,color);
        }
    }
    // A 3 px marker that stands 2 px above and below the bar; f is 0..1.
    void tick(const Slot& s,double f,int color) {
        rect(s.x+int(f*(s.width-3)),s.y-2,3,s.size+4,color);
    }
    // Thermal bars show the cold, normal and hot zones and a white tick at the
    // value, drawn as Options > Color coding > Bar colors selects (bar_colors.h): Fill fills
    // dim zones in the colour of the current zone, the colour of the number;
    // All zones keeps every zone in full colour; Active zone lights only the
    // zone of the value. On a full-colour zone the tick has a dark edge.
    enum { ZONE_SHADE=4 };
    static double thermalHot(int k) {
        return k==OIL_TEMP?limits::current().oilHotC:limits::current().coolantHotC;
    }
    // Position on a thermal bar: cold zone 0-22 %, normal to 78 %, then hot.
    static double thermalFraction(double n,int k) {
        const double cold=limits::COLD_C, hot=thermalHot(k);
        return n<cold?.22*scale(n,limits::COLD_SCALE_C,cold):n<=hot?.22+.56*scale(n,cold,hot):
               .78+.22*scale(n,hot,hot+limits::HOT_SPAN_C);
    }
    // The radiator outlet compares with the coolant on the coolant scale: dim
    // zones, a grey span from the outlet to the coolant and the white tick.
    void thermal(const Slot& s,const Reading& a,int k,const Reading* coolant=0) {
        static const int bands[3]={1,2,4};
        const int cut[4]={0,int(.22*s.width),int(.78*s.width),s.width};
        const unsigned mode=coolant?unsigned(barcolors::ActiveZone):barcolors::current();
        int zone=-1,end=0;
        if(a.ok) {
            const double n=a.value;
            zone=n<limits::COLD_C?0:n<=thermalHot(k)?1:2;
            end=int(thermalFraction(n,k)*(s.width-3))+1;   // centre column of the value tick
        }
        for(int z=0;z<3;++z) {
            const int x=cut[z]+(z?1:0), stop=cut[z+1];   // one panel column between zones
            const bool lit=!coolant && (mode==barcolors::AllZones || (mode==barcolors::ActiveZone && z==zone));
            pill(s.x+x,s.y,stop-x,s.size,lit?ink(bands[z]):ink(bands[z],ZONE_SHADE),z==0,z==2);
            if(mode==barcolors::Fill && zone>=0 && x<end) {
                const int fill=end<stop?end:stop;
                pill(s.x+x,s.y,fill-x,s.size,ink(bands[zone]),z==0,z==2 && fill==stop);
            }
        }
        if(zone<0) return;
        if(coolant && coolant->ok) {
            const int other=int(thermalFraction(coolant->value,COOLANT_TEMP_F)*(s.width-3))+1;
            const int a0=other<end?other:end, a1=other<end?end:other;
            rect(s.x+a0,s.y+3,a1-a0,s.size-6,ink(0,9));
        }
        if(mode!=barcolors::Fill) rect(s.x+end-2,s.y-4,5,s.size+8,ink(0,1));   // near black
        rect(s.x+end-1,s.y-3,3,s.size+6,ink(5));
    }
    // Oil & Cooling rows (oil_cooling_art.py): the range of a row bar, in PSI
    // for pressures. Metric pressure bars span 0 to 6 bar, the margin -1 to +3 bar.
    void rowRange(const Slot& s,double& low,double& high) const {
        low=s.low; high=s.high;
        if(bar && s.key==OIL_PRESSURE) high=BAR_SCALE_TOP_PSI;
        if(bar && s.key==OIL_PRESSURE_MARGIN) { low=BAR_MARGIN_LOW_PSI; high=BAR_MARGIN_HIGH_PSI; }
    }
    int rowX(const Slot& s,double f) const { return int(f*(s.width-1)+.5); }
    // A dim zone of a row bar between the fractions from and to.
    void dimZone(const Slot& s,double from,double to,int band) {
        const int a=rowX(s,from), b=rowX(s,to);
        pill(s.x+a,s.y,b-a,s.size,ink(band,ZONE_SHADE),a==0,b>=s.width-1);
    }
    // Quarter marks sit below the track, clear of the live and peak markers.
    void scaleTicks(const Slot& s) {
        for(int i=0;i<=4;++i)
            rect(s.x+rowX(s,i/4.),s.y+s.size+3,1,i==2?6:3,ink(0,11));
    }
    // The scale ends below a row bar, in the grey of the ignition scale.
    void scaleEnd(const Slot& s,const char* text,double f,int align,int gap=4) {
        const int w=measure(text,13);
        const int x=s.x+(align<0?0:align>0?s.width-w:rowX(s,f)-w/2);
        label(x,s.y+s.size+gap,13,0,text,WIDTH,12);
    }
    // A row bar: the value from zero, a dim zone for high radiator fan request, the
    // calculated minimum, the pump target and the 6,500 RPM shift point as
    // amber ticks. The margin bar has dim zones below zero and within the
    // reserve (Options > Warning limits) and fills from zero in its band.
    void rowBar(const Slot& s,const Values& v,int k,int warning) {
        double low,high;
        rowRange(s,low,high);
        const Reading a=v.r[k];
        const bool margin=s.kind==MARGINBAR;
        const double zero=scale(0,low,high);
        pill(s.x,s.y,s.width,s.size,TRACK_INDEX);
        const int fanHighStart=rowX(s,.85);
        if(k==FAN_REQUEST_PERCENT) dimZone(s,.85,1,3);
        if(margin) {
            dimZone(s,0,zero,4);
            dimZone(s,zero,scale(limits::current().oilReservePsi,low,high),3);
        }
        if(a.ok) {
            const double origin=margin?zero:0, f=scale(a.value,low,high);
            const int x1=rowX(s,origin), x2=rowX(s,f);
            int band=margin?int(limits::oilMargin(a.value)):1;
            // With Bar colors set to Fill, a warning colours the bar like its number.
            if(!margin && (warning==3 || warning==4) && barcolors::current()==barcolors::Fill) band=warning;
            const bool below=x2<x1;
            pill(s.x+(below?x2:x1),s.y,below?x1-x2:x2-x1,s.size,ink(band),!margin || below,!margin || !below);
            if(k==FAN_REQUEST_PERCENT && x2>fanHighStart)
                pill(s.x+fanHighStart,s.y,x2-fanHighStart,s.size,ink(3),false,true);
        }
        Reading marker;
        if(k==OIL_PRESSURE) marker=v.r[OIL_PRESSURE_MIN];
        if(k==TURBO_PUMP_SPEED_RPM) marker=v.r[TURBO_PUMP_TARGET_RPM];
        if(k==RPM) marker=Reading(6500,true);
        if(marker.ok) tick(s,scale(marker.value,low,high),ink(3));
        char end[24];
        if(margin) {
            rect(s.x+rowX(s,zero)-1,s.y-3,2,s.size+6,ink(0,12));
            number(end,sizeof end,bar?-1:low,0,true);
            scaleEnd(s,end,0,-1);
            scaleEnd(s,"0",zero,0);
            snprintf(end,sizeof end,bar?"+3 bar":"%+.0f PSI",high);
        } else {
            scaleEnd(s,"0",0,-1);
            const bool pressure=k==OIL_PRESSURE;
            snprintf(end,sizeof end,"%.0f %s",pressure && bar?barFromPsi(high):high,
                     pressure?(bar?"bar":"PSI"):k==FAN_REQUEST_PERCENT?"%":"RPM");
        }
        scaleEnd(s,end,1,1);
    }
    // Intake & Fuel uses linear scales so the labels, live values, targets and
    // drive-peak markers share one calibration in both unit systems.
    double intakeFuelPosition(const Slot& s,double value) const {
        return scale(temperature(s.key)?toF(value):value,s.low,s.high);
    }
    // The peak and gauge bounds stay in kg/h. Convert only displayed values.
    double displayedFlow(double kgPerHour) const {
        return bar ? kgPerHour : kgPerHour/0.45359237;
    }
    void intakeFuelBar(Slot s,const Values& v,bool fahrenheit) {
        const int k=s.key;
        const Reading a=v.r[k];
        const Reading target=v.r[RAIL_REQUEST];
        // Keep the approved 3,000 PSI scale at low load while giving a
        // higher measured or requested pressure room on the same gauge.
        if(k==RAIL_PRESSURE) {
            const double requested=target.ok && !target.stale ? target.value : 0;
            const double highest=a.ok && a.value>requested ? a.value : requested;
            if(highest>s.high) s.high=highest>6000?7500:6000;
        }
        const bool temp=temperature(k);
        const double f=intakeFuelPosition(s,a.value);
        pill(s.x,s.y,s.width,s.size,TRACK_INDEX);
        if(temp) {
            const bool intake=k==INTAKE_TEMP, outside=k==AMBIENT_TEMP;
            const limits::Settings& lim=limits::current();
            const double cuts[]={0, intake?intakeFuelPosition(s,lim.intakeCautionC):
                                    outside?intakeFuelPosition(s,limits::OUTSIDE_ICE_C):1./3,
                                    intake?intakeFuelPosition(s,lim.intakeHotC):
                                    outside?intakeFuelPosition(s,limits::OUTSIDE_HOT_C):2./3, 1};
            const int bands[]={intake?2:1,intake?3:2,intake?4:3};
            const unsigned mode=barcolors::current();
            const int band=intake ? limits::intake(a.value,2) : limits::outside(a.value,2);
            for(int i=0;i<3;++i) {
                const int start=rowX(s,cuts[i]), end=rowX(s,cuts[i+1]);
                const bool active=mode==barcolors::ActiveZone && a.ok && bands[i]==band;
                const int shade=mode==barcolors::AllZones || active ? 16 : ZONE_SHADE;
                const int gap=i!=0;
                const int color=intake || outside ? ink(bands[i],shade) : ink(0,4+i*2);
                pill(s.x+start+gap,s.y,end-start-gap+(i==2),s.size,color,i==0,i==2);
            }
            if(a.ok && (intake || outside) && mode==barcolors::Fill)
                pill(s.x,s.y,rowX(s,f),s.size,ink(band),true,false);
            if(a.ok) tick(s,f,ink(5));
        } else if(a.ok) {
            if(k==RAIL_PRESSURE || k==PEAK_FUEL_FLOW)
                pill(s.x,s.y,rowX(s,f),s.size,ink(1),true,true);
            else tick(s,f,ink(5));
        }
        if(k==RAIL_PRESSURE && target.ok && !target.stale)
            tick(s,intakeFuelPosition(s,target.value),ink(3));
        scaleTicks(s);
        for(int i=0;i<=4;i+=2) {
            const double f=i/4.;
            const int x=s.x+rowX(s,f);
            double n=s.low+(s.high-s.low)*f;
            if(k==PEAK_FUEL_FLOW) n=displayedFlow(n);
            if(temp && !fahrenheit) n=(n-32)/1.8;
            const bool pressure=k==RAIL_PRESSURE || k==INTAKE_MANIFOLD_PRESSURE;
            if(pressure && bar) n=barFromPsi(n);
            const char* unit=temp?(fahrenheit?" ^F":" ^C"):pressure?(bar?" bar":" PSI"):"";
            char text[28];
            snprintf(text,sizeof text,"%.*f%s",k==LAMBDA?2:bar && k==INTAKE_MANIFOLD_PRESSURE?1:0,n,i==4?unit:"");
            const int w=measure(text,13);
            const int left=i==0?x:i==4?x-w+(k==RAIL_PRESSURE?16:0):x-w/2;
            label(left,s.y+s.size+10,13,0,text,WIDTH,12);
        }
    }
    static int glyph(char c) {
        for(int i=0;chars[i];++i) if(chars[i]==c) return i;
        return 0;
    }
    // The size label() draws s at: size, or smaller to fit the width.
    static int fit(const char* s,int size,int available) {
        if(!*s || available<=0) return 0;
        int advance=0;
        for(const char* p=s;*p;++p) advance+=font[glyph(*p)].width;
        return advance*size>available*64?available*64/advance:size;
    }
    // The last row of a digit drawn at size from its top (font rows 12-58 of 64).
    static int baseRow(int size) { return (59*size+63)/64-1; }
    int label(int x,int y,int size,int band,const char* s,int available,int shade=16) {
        if(page<=G_METER_PAGE && !notice.visible) {
            if(size<=0 || available<=0 || !*s || x<0 || y<0) return 0;
            const readout::Run run=textRun(s,size);
            const int base=py(y+baseRow(size)+1);
            if(base<run.ascent || base-run.ascent+run.height>height || x>=WIDTH) return 0;
            int used=width==WIDTH?run.width:(run.width*WIDTH+640)/1280;
            if(used>available) used=available;
            if(used>WIDTH-x) used=WIDTH-x;
            run.paint(next,width,px(x),base,px(x+used)-px(x),band,shade);
            return used;
        }
        size=fit(s,size,available);
        if(size<1) return 0;
        int start=x;
        for(;*s;++s) {
            const Glyph& g=font[glyph(*s)];
            int w=(g.width*size+32)/64, h=80*size/64;
            if(x+w>WIDTH || y+h>HEIGHT) break;
            for(int j=0;j<h;++j) for(int i=0;i<w;++i) {
                unsigned sx=i*64/size;
                if(sx>=g.width) continue;
                unsigned alpha=fontMask[g.offset+(j*64/size)*g.width+sx];
                if(alpha<12) continue;
                const int level=int((alpha+15)/16)*shade/16;
                next[(y+j)*WIDTH+x+i]=ink(band,level<1?1:level);
            }
            x+=w;
        }
        return x-start;
    }
    static int color(const Values& v,int k) {
        Reading a=v.r[k]; if(!a.ok) return 0;
        double n=a.value;
        if(k>=IGN_FIRE_ANGLE_CYL_1 && k<=IGN_FIRE_ANGLE_CYL_6) {
            Reading delta=v.deviation[k-IGN_FIRE_ANGLE_CYL_1];
            if(!delta.ok) return 1;
            return limits::ignition(delta.value);
        }
        if(k==OIL_PRESSURE_MARGIN) return limits::oilMargin(n);
        if(k==OIL_PRESSURE) {
            const Reading margin=v.r[OIL_PRESSURE_MARGIN];
            return limits::oilPressure(n,margin.ok,margin.value,5);
        }
        if(k==INTAKE_TEMP) return limits::intake(n,2);
        if(k==AMBIENT_TEMP) return limits::outside(n,5);
        // Blue while cold, as on Home and in the bar beside the number.
        if(k==OIL_TEMP) return limits::fluid(n,limits::current().oilHotC);
        if(k==COOLANT_TEMP_F) return limits::fluid(n,limits::current().coolantHotC);
        if(k==RADIATOR_OUTLET_TEMP) return limits::radiator(n);
        if(k==PRE_THROTTLE_TEMP || k==FUEL_TEMPERATURE) return 5;
        if(temperature(k)) return 2;
        return 5;
    }
    bool quietCylinder(int k) const {
        if(page!=IGNITION_PAGE || !filteringLoad ||
           k<IGN_FIRE_ANGLE_CYL_1 || k>IGN_FIRE_ANGLE_CYL_6) return false;
        return !trackingLoad || (pendingColor & (1u<<(k-IGN_FIRE_ANGLE_CYL_1)));
    }
    void paint(const Slot& s,const Values& v,bool fahrenheit) {
        // warning: the colour from the limits; c: the colour of the number,
        // white with Options > Color coding > Colored values off.
        const int k=s.key, warning=color(v,k);
        const bool quiet=quietCylinder(k);
        const int c=valuedisplay::band(quiet ? 0 : warning);
        const Reading a=v.r[k];
        double n=a.value;
        char text[40];
        if(s.kind==THERMAL) { thermal(s,a,k,k==RADIATOR_OUTLET_TEMP?&v.r[COOLANT_TEMP_F]:0); return; }
        if(s.kind==INTAKE_FUEL_BAR) { intakeFuelBar(s,v,fahrenheit); return; }
        if(s.kind==RAIL_TARGET_VALUE) {
            char text[24];
            if(a.ok && !a.stale) number(text,sizeof text,bar?barFromPsi(n):n,bar?1:0);
            else snprintf(text,sizeof text,"--");
            rightValue(s,text,a.ok && !a.stale?3:0,"");
            return;
        }
        if(s.kind==ZONEBAR) { zoneBar(s,v,k); return; }
        if(s.kind==ROWBAR || s.kind==MARGINBAR) { rowBar(s,v,k,warning); return; }
        if(s.kind==WORST || s.kind==DRIVEMIN || s.kind==DRIVEPEAK) return;   // drive peaks: paintPeaks()
        if(s.kind==MEDIAN) {
            if(!v.median.ok) {
                for(unsigned i=0;i<6;++i) if(v.r[IGN_FIRE_ANGLE_CYL_1+i].ok) {
                    const char* pending="AWAITING SWEEP";
                    label(s.x+s.width-measure(pending,18),s.y+4,18,0,pending,s.width);
                    return;
                }
            }
            if(v.median.ok) number(text,sizeof text,v.median.value,1);
            rightValue(s,v.median.ok?text:"--",v.median.ok?5:0,crankAngleUnit);
            return;
        }
        if(s.kind==SPREAD) {
            // Largest minus smallest angle of one sweep, once all six compare.
            double low=0,high=0;
            bool all=true;
            for(int i=0;all && i<6;++i) {
                const Reading d=v.deviation[i];
                all=d.ok;
                if(!i || d.value<low) low=d.value;
                if(!i || d.value>high) high=d.value;
            }
            if(all) degreeValue(s,high-low,5);
            else rightValue(s,"--",0,"");
            return;
        }
        if(s.kind==RIGHTVALUE) {
            if(a.ok) number(text,sizeof text,n,1);
            // No room for a separate tag: a held value names itself in place of the unit.
            rightValue(s,a.ok?text:"--",c,a.stale?"STALE":crankAngleUnit,a.stale?3:0);
            return;
        }
        if(s.kind==BAR || s.kind==SIGNEDBAR) {
            const double low=s.low,high=s.high;
            pill(s.x,s.y,s.width,s.size,TRACK_INDEX);
            if(a.ok) {
                if(temperature(k)) n=toF(n);
                double origin=s.kind==SIGNEDBAR?scale(0,low,high):0;
                int x1=int(origin*s.width),x2=int(scale(n,low,high)*s.width);
                int band=k==INTAKE_TEMP?2:1;
                // With Bar colors set to Fill, a warning colours the bar like its number.
                if((warning==3 || warning==4) && barcolors::current()==barcolors::Fill) band=warning;
                // A signed bar keeps a square end at zero and rounds the value end.
                const bool below=x2<x1, signedBar=s.kind==SIGNEDBAR;
                pill(s.x+(below?x2:x1),s.y,below?x1-x2:x2-x1,s.size,ink(band),
                     !signedBar || below,!signedBar || !below);
            }
            return;
        }
        if(s.kind==STATUS) {
            label(s.x,s.y,s.size,a.ok?c:0,!a.ok?"Awaiting readings":n<0?"Below minimum":"Above minimum",s.width); return;
        }
        if(s.kind==SCALE) {
            snprintf(text,sizeof text,"%.0f^%s",fahrenheit?s.low:(s.low-32)/1.8,s.low==194?(fahrenheit?"F":"C"):"");
            label(s.x,s.y,s.size,0,text,s.width); return;
        }
        if(s.kind==DELTA) {
            if(filteringLoad && !a.ok) {
                label(s.x,s.y+(s.size-16)/2,16,0,"NO DATA",s.width);
                return;
            }
            Reading delta=v.deviation[k-IGN_FIRE_ANGLE_CYL_1];
            if(!delta.ok && a.stale) { label(s.x,s.y+(s.size-19)/2,19,3,"STALE",s.width); return; }
            if(delta.ok) degreeValue(s,delta.value,c);
            else numberColumn(s.x,s.y,s.size,c,"--",s.width);
            return;
        }
        // Amber legend ticks: the calculated minimum and the pump target mark their bars.
        if(page==OIL_PAGE && (k==OIL_PRESSURE_MIN || k==TURBO_PUMP_TARGET_RPM)) rect(s.x,s.y-20,3,13,ink(3));
        const char* unit=valueText(text,sizeof text,a,k,fahrenheit);
        // Align decimals and units across cylinders. A held angle already
        // has its STALE tag in the Now column.
        if(k>=IGN_FIRE_ANGLE_CYL_1 && k<=IGN_FIRE_ANGLE_CYL_6) {
            rightValue(s,text,c,unit,0,17);
            return;
        }
        const bool narrow=s.kind==ROWVALUE && page==INTAKE_PAGE;
        if(a.stale && s.kind==VALUE) {
            // The three narrow Cooling columns have a spare line below
            // the reading. Keep the same layout for both Oil cards.
            if(page==OIL_PAGE) label(s.x,s.y+30,16,3,"STALE",s.width);
            else label(s.x+s.width-60,s.y+baseRow(s.size)-baseRow(19),19,3,"STALE",60);
        }
        const bool compact=narrow && (k==RAIL_PRESSURE || k==PEAK_FUEL_FLOW || k==INTAKE_MANIFOLD_PRESSURE);
        value(s.x,s.y,s.size,s.width,text,c,unit,a.stale && s.kind==ROWVALUE,narrow,compact);
    }
    // Reserve a number column from the format, never from the current sample.
    void value(int x,int y,int size,int room,const char* text,int band,const char* unit,bool stale,
               bool narrow=false,bool compact=false,const char* sample="8888") {
        const char* tag=stale?"STALE":unit;
        const int small=stale?15:narrow?16:17;
        const bool smaller=readout::boldEnabled() && (compact || stale);
        const int gap=smaller?8:stale || narrow?5:8;
        if(narrow) room-=7; // Preserve clearance before the bar.
        const int base=y+baseRow(size);
        const int tagWidth=*tag?measure(tag,small):0;
        const int tail=*tag?gap+tagWidth:0;
        const int digits=smaller?(stale?(size>22?22:size):size-2):
                         stale && size>23 && measure(text,size)>room-tail?23:size;
        const int top=base-baseRow(digits);
        if(!*tag) { label(x,top,digits,band,text,room); return; }
        const int nominal=measure(sample,size);
        const int field=nominal<room-tail?nominal:room-tail;
        numberColumn(x,top,digits,band,text,field);
        label(x+field+gap,base-baseRow(small),small,stale?3:0,tag,tagWidth);
    }
    // The text of a reading and its unit.
    const char* valueText(char* text,unsigned capacity,const Reading& a,int k,bool fahrenheit) const {
        double n=a.value;
        const char* unit="";
        int decimals=0; bool sign=false;
        if(temperature(k) || deltaTemp(k)) {
            unit=fahrenheit?"^F":"^C"; if(fahrenheit) n=n*1.8+(deltaTemp(k)?0:32);
            sign=k==HEAT_SOAK_DELTA;
        } else if(k==RPM || k==TURBO_PUMP_SPEED_RPM || k==TURBO_PUMP_TARGET_RPM) unit="RPM";
        else if(k==TURBO_PUMP_CURRENT_AMPS) { unit="A"; decimals=1; }
        else if(k==FAN_REQUEST_PERCENT) unit="%";
        else if(k>=IGN_FIRE_ANGLE_CYL_1 && k<=IGN_TORQUE_TARGET_ANGLE) { unit=crankAngleUnit; decimals=1; }
        else if(k==LAMBDA) decimals=2;
        else if(k==PEAK_FUEL_FLOW) {
            unit=bar?"kg/h":"lb/h";
            n=displayedFlow(n);
            decimals=1;
        }
        else if(k==FUEL_REMAINING) {
            unit=bar?"L":"gal";
            if(!bar) n/=3.785411784;
            decimals=1;
        }
        else {   // pressure: oil pressure, computed minimum, margin, manifold pressure
            unit=bar?"bar":"PSI"; decimals=bar?2:1; sign=k==OIL_PRESSURE_MARGIN || k==RAIL_ERROR;
            if(k==RAIL_PRESSURE || k==RAIL_ERROR)
                decimals=bar?1:0;
            if(bar) n=barFromPsi(n);
        }
        if(!a.ok) snprintf(text,capacity,"--");
        else number(text,capacity,n,decimals,sign);
        return unit;
    }
    // A held drive peak: grey name, the value in its warning colour, grey
    // unit. Right-aligned tags end at x. Temperature peaks sit below the zone
    // captions or on the caption line, clear of the STALE tag of the reading.
    void peakTag(int x,int y,int size,const char* name,const char* value,int band,const char* unit,bool right) {
        const int width=measure(name,size)+8+measure(value,size)+(unit[0]?4+measure(unit,size):0);
        if(right) x-=width;
        x+=label(x,y,size,0,name,WIDTH)+8;
        x+=label(x,y,size,valuedisplay::band(band),value,WIDTH);
        if(unit[0]) label(x+4,y,size,0,unit,WIDTH);
    }
    // Drive peak on a bar: a small pointer above the track.
    void pointerAt(int cx,int top) {
        for(int j=0;j<5;++j) rect(cx-4+j,top-11+j,9-2*j,1,ink(0));
    }
    void pointer(const Slot& s,double f) { pointerAt(s.x+int(f*(s.width-3))+1,s.y); }
    void numberColumn(int x,int y,int size,int band,const char* text,int room) {
        const int w=measure(text,size);
        label(x+(w<room?room-w:0),y,size,band,text,room);
    }
    // Keep the degree mark outside the width-limited run. Only the digits
    // should compress when a signed deviation gains another digit.
    void degreeValue(const Slot& s,double angle,int band) {
        char digits[24];
        number(digits,sizeof digits,angle,1,s.kind!=SPREAD);
        const int start=s.kind==DELTA?label(s.x,s.y,s.size,band,"~",s.width)+8:0;
        const int degree=measure("^",s.size);
        const int end=s.x+s.width-degree;
        numberColumn(s.x+start,s.y,s.size,band,digits,end-s.x-start-2);
        label(end,s.y,s.size,band,"^",degree);
    }
    // A value and its unit, ending at the right edge of the slot.
    void rightValue(const Slot& s,const char* text,int band,const char* unit,int unitBand=0,int unitSize=18) {
        const int unitWidth=unit[0]?measure(unit,unitSize):0;
        const int unitX=s.x+s.width-unitWidth;
        const int room=s.width-(unit[0]?8+unitWidth:0);
        numberColumn(s.x,s.y,s.size,band,text,room);
        if(unit[0]) label(unitX,s.y+baseRow(s.size)-baseRow(unitSize),unitSize,unitBand,unit,unitWidth);
    }
    // Ignition deviation bars: the median is the centre line, at least
    // s.high degrees each side and wider when the critical limit needs it.
    static double zoneSpan(const Slot& s) {
        const double need=limits::current().knockCriticalDeg+2;
        return need>s.high?need:s.high;
    }
    static int zoneX(const Slot& s,double d) {
        const double span=zoneSpan(s);
        return int(scale(d,-span,span)*(s.width-1)+.5);
    }
    // Dim caution and critical zones from the warning limits, the deviation
    // filled from the centre in its warning colour; the first row carries the
    // scale. The drive minimum adds a pointer (paintPeaks).
    void zoneBar(const Slot& s,const Values& v,int k) {
        const limits::Settings& lim=limits::current();
        const double caution=lim.knockCautionDeg, critical=lim.knockCriticalDeg;
        const double edges[4]={-critical,-caution,caution,critical};
        static const int bands[5]={4,3,-1,3,4};
        int cut[6]; cut[0]=0; cut[5]=s.width;
        for(int z=0;z<4;++z) cut[z+1]=zoneX(s,edges[z]);
        for(int z=0;z<5;++z) {
            const int x=cut[z]+(z?1:0);   // one panel column between zones
            pill(s.x+x,s.y,cut[z+1]-x,s.size,bands[z]<0?int(TRACK_INDEX):int(ink(bands[z],ZONE_SHADE)),z==0,z==4);
        }
        const int centre=zoneX(s,0);
        const Reading d=v.deviation[k-IGN_FIRE_ANGLE_CYL_1];
        if(d.ok) {
            const int end=zoneX(s,d.value);
            const bool below=end<centre;
            pill(s.x+(below?end:centre),s.y,(below?centre-end:end-centre)+1,s.size,
                 quietCylinder(k) ? ink(0,11) : ink(limits::ignition(d.value)),below,!below);
        }
        rect(s.x+centre-1,s.y-3,2,s.size+6,ink(0,12));
        if(k!=IGN_FIRE_ANGLE_CYL_1) return;
        const double marks[5]={0,-critical,critical,-caution,caution};
        static const int markBands[5]={0,4,4,3,3};
        int left[5],right[5],drawn=0;
        for(int m=0;m<5;++m) {
            char text[16];
            if(!marks[m]) snprintf(text,sizeof text,"0");
            else number(text,sizeof text,marks[m],marks[m]==double(int(marks[m]))?0:1,true);
            const int w=measure(text,13), x=s.x+zoneX(s,marks[m])-w/2;
            bool clear=x>=s.x-8 && x+w<=s.x+s.width+8;
            for(int j=0;clear && j<drawn;++j) if(x<right[j]+6 && x+w+6>left[j]) clear=false;
            if(!clear) continue;   // close limits: keep the outer mark
            label(x,s.y-30,13,markBands[m],text,WIDTH,12);
            left[drawn]=x; right[drawn]=x+w; ++drawn;
        }
    }
    const Slot* slot(int kind,int key) const {
        for(unsigned i=0;i<sizeof slots/sizeof slots[0];++i)
            if(slots[i].page==page && slots[i].kind==kind && slots[i].key==key) return slots+i;
        return 0;
    }
    // The drive peak of an Oil & Cooling row: the pointer that marks it on the
    // bar, then the value in its warning colour. The pressure row holds the
    // pressure of the lowest margin, the margin row the lowest margin.
    void rowPeak(const Slot& s,bool fahrenheit) {
        const int k=s.key;
        const limits::Settings& lim=limits::current();
        drive::Peak p=drive::MARGIN_MIN;
        if(k==OIL_TEMP) p=drive::OIL_MAX;
        if(k==RPM) p=drive::RPM_MAX;
        if(k==COOLANT_TEMP_F) p=drive::COOLANT_MAX;
        if(k==RADIATOR_OUTLET_TEMP) p=drive::RADIATOR_MAX;
        if(k==FAN_REQUEST_PERCENT) p=drive::FAN_REQUEST_MAX;
        if(k==TURBO_PUMP_SPEED_RPM) p=drive::PUMP_MAX;
        if(k==INTAKE_TEMP) p=drive::INTAKE_MAX;
        if(k==PRE_THROTTLE_TEMP) p=drive::PRE_THROTTLE_MAX;
        if(k==AMBIENT_TEMP) p=drive::OUTSIDE_MAX;
        if(k==FUEL_TEMPERATURE) p=drive::FUEL_TEMP_MAX;
        if(peakmarkers::shown())
            for(int j=0;j<5;++j) rect(s.x+j,s.y+10+j,9-2*j,1,ink(0));
        if(!watch->has(p)) {
            label(s.x+16,s.y,s.size,0,"--",s.width-16);
            return;
        }
        const double n=k==OIL_PRESSURE?watch->lowestMarginPressure():watch->peak(p);
        int band=5;
        char text[24];
        if(k==OIL_PRESSURE || k==OIL_PRESSURE_MARGIN) {
            band=k==OIL_PRESSURE?limits::oilPressure(n,true,watch->peak(p),5):limits::oilMargin(n);
            number(text,sizeof text,bar?barFromPsi(n):n,bar?2:1,k==OIL_PRESSURE_MARGIN);
        } else if(temperature(k)) {
            if(k==INTAKE_TEMP) band=limits::intake(n,2);
            else if(k==AMBIENT_TEMP) band=limits::outside(n,5);
            else if(k!=FUEL_TEMPERATURE && k!=PRE_THROTTLE_TEMP)
                band=k==RADIATOR_OUTLET_TEMP?limits::radiator(n):limits::fluid(n,k==OIL_TEMP?lim.oilHotC:lim.coolantHotC);
            snprintf(text,sizeof text,"%.0f",fahrenheit?toF(n):n);
        } else snprintf(text,sizeof text,"%.0f",n);
        label(s.x+16,s.y,s.size,valuedisplay::band(band),text,s.width-16);
        if(!peakmarkers::shown()) return;
        const Slot* b=slot(INTAKE_FUEL_BAR,k);
        if(b) { pointer(*b,intakeFuelPosition(*b,n)); return; }
        b=slot(THERMAL,k);
        if(b) { pointer(*b,thermalFraction(n,k)); return; }
        b=slot(k==OIL_PRESSURE_MARGIN?MARGINBAR:ROWBAR,k);
        if(!b) return;
        double low,high;
        rowRange(*b,low,high);
        pointer(*b,scale(n,low,high));
    }
    void paintPeaks(bool fahrenheit) {
        switch(page) {
        case OIL_PAGE:
        case INTAKE_PAGE:
            for(unsigned i=0;i<sizeof slots/sizeof slots[0];++i)
                if(slots[i].page==page && slots[i].kind==DRIVEPEAK) rowPeak(slots[i],fahrenheit);
            break;
        case IGNITION_PAGE: {
            int worst=-1;
            for(int i=0;i<6;++i) {
                const Slot* s=slot(DRIVEMIN,IGN_FIRE_ANGLE_CYL_1+i);
                if(!s) continue;
                if(!watch->hasRetard(i)) { numberColumn(s->x,s->y,s->size,0,"--",s->width); continue; }
                const double d=watch->retard(i);
                degreeValue(*s,d,valuedisplay::band(limits::ignition(d)));
                const Slot* b=slot(ZONEBAR,IGN_FIRE_ANGLE_CYL_1+i);
                if(b && peakmarkers::shown()) pointerAt(b->x+zoneX(*b,d),b->y);
                if(worst<0 || d<watch->retard(worst)) worst=i;
            }
            const Slot* s=slot(WORST,IGN_FIRE_ANGLE_CYL_1);
            if(!s) break;
            if(worst<0) { rightValue(*s,"--",0,""); break; }
            const double d=watch->retard(worst);
            char name[]="Cylinder 1";
            degreeValue(*s,d,valuedisplay::band(limits::ignition(d)));
            name[sizeof name-2]=char('1'+worst);   // worst is 0..5
            label(s->x,s->y+34,16,0,name,s->width);
            break;
        }
        }
    }
    // Footer warning markers: a short bar above each footer tab.
    void paintMarkers() {
        for(int i=0;i<tabs() && i<pagelist::MAX_TABS;++i)
            if(markers[i]) pill(footerLeft()+BUTTON_PITCH*i+8,HEIGHT-5,48,4,ink(markers[i]));
    }
    // Held readings that carry the STALE tag: none with Options > Developers options > Show STALE off.
    uint64_t shownStale() const { return valuedisplay::showStale()?staleChannels:0; }
    void paintMeter(const gm::View&);
    void paintStats(const hustats::View&);
    void paintTrackday(const snapshot& data,uint64_t stale,bool fahrenheit,uint64_t now);
    void paintMhd(const snapshot&,const mhdui::View&);
    void paintBm3(const bm3ui::View&);
    void paintMg(const mgui::View&);
    void statusLines(int x,int y,int band,const char* text,int available);
    void statsBar(int row,unsigned char filled,unsigned char band);
    readout::Run textRun(const char* s,int size) const {
        // Scale ticks stay in the label face. Values use the custom digits,
        // including their signs, delta prefix, comma and degree suffix.
        const bool degree=*s=='^' && !s[1];
        const bool numeric=size>13 && ((*s>='0' && *s<='9') || *s=='-' || *s=='+' || *s=='~' || degree);
        if(!numeric) return readout::Run(s,py(size),readout::Label);
        if(!readout::boldEnabled()) return readout::Run(s,py(size),readout::Standard);
        int cap=(py(size)*705+500)/1000;
        if(page==IGNITION_PAGE && size<=24 && (*s=='~' || *s=='+' || *s=='-' || degree)) --cap;
        return readout::Run(s,cap,readout::Custom);
    }
    int measure(const char* s,int size) const {
        if(page<=G_METER_PAGE && !notice.visible) {
            int n=textRun(s,size).width;
            return width==WIDTH?n:(n*WIDTH+640)/1280;
        }
        int width=0;
        for(;*s;++s) width+=(font[glyph(*s)].width*size+32)/64;
        return width;
    }
    bool render(const snapshot& data,bool fahrenheit,uint64_t now,const gm::View* meter=0) {
        if(tileLockNoticeUntil && now>=tileLockNoticeUntil) clearTileLockNotice();
        if(notice.visible && backgroundPage==NOTICE_BACKGROUND && hasFrame && !force) return false;
        if(showEnetNotice && !notice.visible) {
            if(!enetNoticeUntil) enetNoticeUntil=now+5000;
            if(now>=enetNoticeUntil) {
                showEnetNotice=false;
                force=true;
            }
        }
        uint64_t relevant=data.valid & page_channels(page);
        bool changed=page && relevant!=(painted.valid & page_channels(page));
        for(unsigned ch=0;page && !changed && ch<CHANNELS;++ch)
            if((relevant & BIT(ch)) && data.value[ch]!=painted.value[ch]) changed=true;
        const uint64_t cylinders=uint64_t(63)<<CYL1;
        uint64_t comparable=page==IGNITION_PAGE && (data.valid & ~staleChannels & cylinders)==cylinders ?
                            comparable_cylinders(&data,now) : 0;
        if(page==INTAKE_PAGE && (railDifference.ok!=paintedRailDifference.ok ||
           (railDifference.ok && railDifference.value!=paintedRailDifference.value) ||
           tankLitres.ok!=paintedTankLitres.ok ||
           (tankLitres.ok && tankLitres.value!=paintedTankLitres.value) ||
           boostPeakPsi!=paintedBoostPeakPsi)) changed=true;
        if(page==IGNITION_PAGE) {
            const bool filter=watch!=0;
            const bool active=filter && comparable && watch->tracking(now);
            const unsigned pending=active ? watch->unconfirmedColors() : 0;
            if(filter!=filteringLoad || active!=trackingLoad || pending!=pendingColor) changed=true;
            pendingColor=pending;
            filteringLoad=filter;
            trackingLoad=active;
            if(comparable!=painted.ignition.comparable ||
               (comparable && data.ignition.median!=painted.ignition.median)) changed=true;
            for(unsigned i=0;!changed && i<6;++i)
                if((comparable & (1u<<i)) && data.ignition.deviation[i]!=painted.ignition.deviation[i])
                    changed=true;
        }
        if(page==G_METER_PAGE) {
            unsigned long hash=meter?crc32(0,(const unsigned char*)meter,sizeof *meter):0;
            changed=hash!=meterHash;
            meterHash=hash;
        }
        const int units=(fahrenheit?1:0)|(bar?2:0);
        uint64_t stale=(shownStale() | (staleChannels & BIT(RAIL_TARGET))) & page_channels(page);
        // A grouped comparison can age out before the individual readings.
        // Distinguish this from a fresh deviation awaiting confirmation.
        if(page==IGNITION_PAGE && filteringLoad &&
           valuedisplay::showStale() && data.ignition.time && now>=data.ignition.time &&
           now-data.ignition.time>comparison_lifetime(&data.ignition))
            stale|=cylinders & data.valid;
        if(page && (units!=paintedUnits || stale!=paintedStale)) changed=true;
        const unsigned revision=watch?watch->revision():0;
        if(page>=OIL_PAGE && page<=IGNITION_PAGE && revision!=paintedRevision) changed=true;
        if(page==hustats::STATS_PAGE) {
            const unsigned long hash=stats?crc32(0,(const unsigned char*)stats,sizeof *stats):0;
            if(hash!=statsHash) changed=true;
            statsHash=hash;
        }
        if(page==TRACKDAY_PAGE) {
            struct {
                trackday::Config cfg;
                uint64_t bucket;
                bool showStale;
                bool pendingConfirmReached;
                trackday::GTrace::Signature gSig;
            } tdState;
            __builtin_memset(&tdState,0,sizeof tdState);
            tdState.cfg=trackday::currentConfig();
            tdState.bucket=now/uint64_t(trackday::DIGIT_HOLD_MS);
            tdState.showStale=valuedisplay::showStale();
            tdState.pendingConfirmReached=(trackdayNextAlertMs!=0 && now>=trackdayNextAlertMs);
            if(trackdayTrace)
                trackdayTrace->signature(now,tdState.showStale,tdState.gSig);
            if(tdState.gSig.band==trackday::BandOperating && tdState.gSig.count>1)
                tdState.bucket=now/50u;
            const unsigned long hash=crc32(0,(const unsigned char*)&tdState,sizeof tdState);
            if(hash!=trackdayHash) changed=true;
            trackdayHash=hash;
        }
        if(page==pagelist::MHD_PAGE) {
            const unsigned long hash=bm3ui::shown()?(bm3?crc32(0,(const unsigned char*)bm3,sizeof *bm3):0):
                                     mgui::shown()?(mg?crc32(0,(const unsigned char*)mg,sizeof *mg):0):
                                     mhd?crc32(0,(const unsigned char*)mhd,sizeof *mhd):0;
            if(hash!=mhdHash) changed=true;
            mhdHash=hash;
        }
        for(int i=0;i<pagelist::MAX_TABS;++i) if(markers[i]!=paintedMarkers[i]) changed=true;
        if(list!=paintedList) changed=true;
        const int background=notice.visible?int(NOTICE_BACKGROUND):page;
        if(backgroundPage!=background) changed=true;
        if(!force && !direction && !changed) return false;
        if(backgroundPage!=background) {
            // Read the latest selected page once even if several detents arrived
            // between presentations.
            unsigned long size=width*height;
            const Backplate& plate=notice.visible?noticeBackplate:width!=WIDTH?panels[page]:
                page==TRACKDAY_PAGE?trackdayBackplate:
                page==hustats::STATS_PAGE?art[5]:
                page!=pagelist::MHD_PAGE?art[page]:bm3ui::shown()?bm3Backplate:
                mgui::shown()?mgBackplate:art[6];
            if((!notice.visible && !page) || uncompress(back,&size,plate.data,plate.size)!=0 || size!=unsigned(width*height))
                memset(back,0,width*height);
            backgroundPage=background;
        }
        if(force || changed) {
            memcpy(next,back,width*height);
            paintedUnits=units;
            paintedStale=stale;
            paintedRailDifference=railDifference;
            paintedTankLitres=tankLitres;
            paintedBoostPeakPsi=boostPeakPsi;
            if(notice.visible) {
                // The opaque backplate is the whole notice.
            } else if(page==G_METER_PAGE) {
                static const gm::View missing={};
                paintMeter(meter?*meter:missing);
            } else if(page==TRACKDAY_PAGE) {
                paintTrackday(data,stale,fahrenheit,now);
            } else if(page==hustats::STATS_PAGE) {
                if(stats) paintStats(*stats);
            } else if(page==pagelist::MHD_PAGE && bm3ui::shown()) {
                // Built in place: a copied view would call __aeabi_memcpy4, which the plugin lacks.
                if(bm3) paintBm3(*bm3);
                else { const bm3ui::View none=bm3ui::idle(); paintBm3(none); }
            } else if(page==pagelist::MHD_PAGE && mgui::shown()) {
                // Built in place: a copied view would call __aeabi_memcpy4, which the plugin lacks.
                if(mg) paintMg(*mg);
                else { const mgui::View none=mgui::idle(); paintMg(none); }
            } else if(page==pagelist::MHD_PAGE) {
                // Built in place: a copied view would call __aeabi_memcpy4, which the plugin lacks.
                if(mhd) paintMhd(data,*mhd);
                else { const mhdui::View none=mhdui::idle(); paintMhd(data,none); }
            } else if(page) {
                Values values(data,comparable,stale);
                if(page==INTAKE_PAGE) {
                    values.r[RAIL_ERROR]=railDifference;
                    values.r[FUEL_REMAINING]=tankLitres;
                    if(watch && watch->has(drive::FUEL_FLOW_MAX))
                        values.r[PEAK_FUEL_FLOW]=Reading(watch->peak(drive::FUEL_FLOW_MAX),true);
                    if(boostPeakPsi) values.r[PEAK_BOOST]=Reading(boostPeakPsi,true);
                }
                for(unsigned i=0;i<sizeof slots/sizeof slots[0];++i)
                    if(slots[i].page==page) paint(slots[i],values,fahrenheit);
                if(watch) paintPeaks(fahrenheit);
                if(page==IGNITION_PAGE && filteringLoad) {
                    const char* state=trackingLoad?"UNDER LOAD":"LIVE ONLY";
                    label(770-measure(state,17),24,17,trackingLoad?1:0,state,160);
                }
            }
            if(!notice.visible && page==pagelist::MHD_PAGE && tuning::shown()) paintTuningRoute();
            if(!notice.visible && showEnetNotice) {
                const char* message=enetMessage();
                rect(0,0,WIDTH,19,ink(0,1));
                // Leave one row above the glyph origin for the native font mask.
                const int size=fit(message,16,WIDTH-24);
                label((WIDTH-measure(message,size))/2,1,size,3,message,WIDTH);
            }
            if(!notice.visible) paintMarkers();
            memcpy(paintedMarkers,markers,sizeof markers);
            paintedList=list;
            paintedRevision=revision;
            painted=data;
            painted.ignition.comparable=comparable;
        }
        force=false;
        int dx=0;
        if(direction) {
            const uint64_t elapsed=now>=began?now-began:0;
            double t=elapsed>=320?1:double((unsigned)elapsed)/320.;
            dx=int(WIDTH*(1-t)*(1-t)+.5);
            if(!dx) direction=0;
        }
        for(int y=0;y<height;++y) {
            unsigned char* dest=raw+y*(width+1);
            *dest++=0;
            const unsigned char* current=next+y*width;
            if(!dx) { memcpy(dest,current,width); continue; }
            const unsigned char* old=prior+y*WIDTH;
            if(direction>0) { memcpy(dest,old,dx); memcpy(dest+dx,current,WIDTH-dx); }
            else { memcpy(dest,current+dx,WIDTH-dx); memcpy(dest+WIDTH-dx,old+WIDTH-dx,dx); }
        }
        unsigned long hash=crc32(0,raw,(width+1)*height);
        if(hasFrame && hash==lastHash) return false;
        hasFrame=true; lastHash=hash;
        return true;
    }
    unsigned encode() {
        if(width!=WIDTH) return 0;
        unsigned char hdr[13]={0},alpha=0;
        readout::word(hdr,WIDTH); readout::word(hdr+4,HEIGHT); hdr[8]=8; hdr[9]=3;
        const unsigned char sig[]={137,80,78,71,13,10,26,10};
        memcpy(png,sig,8);
        unsigned char *p=readout::chunk(png+8,"IHDR",hdr,13);
        p=readout::chunk(p,"PLTE",activePalette(),sizeof palette); p=readout::chunk(p,"tRNS",&alpha,1);
        unsigned long capacity=sizeof png-(p-png)-24;
        if(compress2(p+8,&capacity,raw,(WIDTH+1)*HEIGHT,1)) {
            hasFrame=false; force=true;
            return 0;
        }
        p=readout::chunk(p,"IDAT",p+8,capacity);
        return readout::chunk(p,"IEND",0,0)-png;
    }
    unsigned draw(const snapshot& data,bool fahrenheit,uint64_t now,const gm::View* meter=0) {
        return render(data,fahrenheit,now,meter)?encode():0;
    }
};

// Native rotary, touch and swipe callbacks all select a complete dashboard page.
struct DashboardScreen : Screen {
    // A marker above a footer tab while one of its values is beyond a limit
    // (blinking) and afterwards until the tab is opened: steady after amber,
    // still blinking after red.
    static bool blinkOn(uint64_t now) { return (now/500)%2==0; }
    void warningMarkers(drive::Watch& watch,uint64_t now) {
        const unsigned tab=unsigned(page);
        // A covered page cannot acknowledge a warning, even if it is selected.
        if(notice.visible) return;
        watch.seen(tab,now);
        for(unsigned i=0;i<unsigned(tabs());++i) {
            bool blink=false;
            const unsigned band=i==tab ? 0 : watch.marker(i,now,blink);
            markers[i]=(unsigned char)(band && (!blink || blinkOn(now)) ? band : 0);
        }
    }
    void select(int target,uint64_t now) { Screen::select(target,now,Immediate); }
    // One footer image per page list and tab: 52000+10*list+slot (page_list.h).
    // Bootmod3 and MG Flasher share the MHD+ tab and icon; only their own page's title differs.
    unsigned footerImage() const {
        if(page==pagelist::MHD_PAGE && bm3ui::shown()) return pagelist::BM3_FOOTER+((list&pagelist::STATS)?1u:0u);
        if(page==pagelist::MHD_PAGE && mgui::shown()) return pagelist::MG_FOOTER+((list&pagelist::STATS)?1u:0u);
        return 52000u+10u*list+unsigned(pagelist::slot(page,list));
    }
};
}
#include "g_meter_screen.h"
#include "stats_screen.h"
#include "trackday_screen.h"
#include "mhd_screen.h"
#include "bm3_screen.h"
#include "mg_screen.h"
#endif
