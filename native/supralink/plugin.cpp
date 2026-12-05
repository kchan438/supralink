#include "../src/plugin_factory.h"
#include "dashboard.h"
#include "factory_tires.h"
#include "cds_pedals.h"
#include "cds_acceleration.h"
#include "g_meter.h"
#include "guest_io.h"
#include "readout.h"
#include "boost_arc.h"
#include "topic_screen.h"
#include "fullscreen.h"
#include "tire_editor.h"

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
int kill(int,int),waitpid(int,int*,int);
int pthread_create(int*,const void*,void*(*)(void*),void*),pthread_join(int,void**);
int spawn(const char*,int,const int*,const void*,char *const*,char *const*);
int clock_gettime(int,timespec32*),snprintf(char*,unsigned,const char*,...);
int strcmp(const char*,const char*);
void *fopen(const char*,const char*);
unsigned fread(void*,unsigned,unsigned,void*),fwrite(const void*,unsigned,unsigned,void*);
int fclose(void*),rename(const char*,const char*);
}
namespace {
const char profilePreference[]="/var/opt/hmi/data/ID5/Plugins/BoostDeck/tire-profile";
const unsigned poll_key=0x53554c4b;
const unsigned sample_key=0x53554c53;
const unsigned acceleration_key=0x53554c47;
const int qnx_wait_nohang=0x0040;
char collectorPath[]="/var/opt/hmi/data/ID5/Plugins/BoostDeck/boostdeck-collector-qnx";
char collectorLibs[]="LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib";
const char prefs[]="/var/opt/hmi/data/ID5/Plugins/BoostDeck/supralink.prefs";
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
class SupraLink: public bmw::PluginApp {
    int child,input;
    int watcher,ack[2];
    unsigned streamGeneration;
    bool watching;
    int control[2];
    unsigned sentPage,sentGeneration;
    bool newGVisit;
    tires::Settings tireSettings;
    tires::Editor tireEditor;
    tires::RotaryInput tireKnob;
    tires::Field focusedTireField;
    unsigned tireState;
    unsigned used;
    snapshot pending;
    snapshot primary;
    int tireChild,tireInput;
    unsigned tireUsed;
    uint64_t tireRetry,tireCompleteAt;
    factory_tires tirePending,factory;
    bool visible, have_peak;
    enum { FooterImage=13 };
    unsigned settings, generation, images[FooterImage+1];
    CdsPedals pedals;
    CdsAcceleration acceleration;
    gm::Model meter;
    uint64_t meterSince;
    unsigned cdsFault;
    uint64_t retry;
    double peak;
    snapshot data;
    readout::Renderer renderer;
    boost_arc::Renderer boostArc;
    bool boostArcNeedsPublish;
    topics::Screen topics;
    expanded::View fullscreen;
    unsigned visibleStates;
    uint64_t hideAt;
    expanded::FooterFocus footerFocus[2];
    enum { FullscreenPreference = 1u << 11 };
    bool fullscreenFocused, fullscreenVisible, fullscreenGeometry, fullscreenOptionsDirty;
    void invalidateFrame() {
        memset(previous_band,0xff,sizeof previous_band);
        memset(images,0,sizeof images);
        boostArcNeedsPublish=true;
        topics.force=true;
        topics.hasFrame=false;
    }
    void syncFullscreenMode() {
        const bool active=fullscreen.visible();
        if((visibleStates&2) && fullscreenGeometry!=active) {
            // State 102 can also display the standard RHMI layers after a
            // Screen failure. Keep the input bounds aligned to that surface.
            for(unsigned i=0;i<sizeof expanded::buttonBounds/sizeof *expanded::buttonBounds;++i) {
                const expanded::ButtonBounds& button=expanded::buttonBounds[i];
                const unsigned* bounds=active?button.fullscreen:button.standard;
                for(unsigned j=0;j<sizeof expanded::boundsProperties/sizeof *expanded::boundsProperties;++j) {
                    bmw::Parcel value;
                    value.writeUInt32(bounds[j]);
                    setProperty(button.id,expanded::boundsProperties[j],value);
                }
            }
            fullscreenGeometry=active;
        }
        if(fullscreenVisible==active) return;
        fullscreenVisible=active;
        invalidateFrame();
    }
    bool prefersFullscreen() const { return (settings & FullscreenPreference)!=0; }
    bool openPreferredView(const bmw::Parcel&) {
        triggerEvent(prefersFullscreen() ? 65u : 64u);
        return true;
    }
    void updateFullscreenOptions(bool expanded) {
        const bool preferred=prefersFullscreen();
        // iDrive dismisses Options through a native action with a fixed target.
        // Show the action for the next choice, including after a temporary Back.
        setProperty(302,3,bmw::Parcel(!expanded && !preferred));
        setProperty(303,3,bmw::Parcel(!expanded && preferred));
        setProperty(2302,3,bmw::Parcel(expanded && !preferred));
        setProperty(2303,3,bmw::Parcel(expanded && preferred));
        fullscreenOptionsDirty=false;
    }
    void updateDashboardOptions(bool expanded) {
        // ID6 also lists the parent state's Options while its child is open.
        const bmw::Parcel standard(!expanded), full(expanded);
        setProperty(3220,3,standard); setProperty(3420,3,full);
        setProperty(3222,3,standard); setProperty(3422,3,full);
        updateFullscreenOptions(expanded);
    }
    char previous_text[sizeof readout::rows / sizeof readout::rows[0]][32];
    unsigned previous_band[sizeof readout::rows / sizeof readout::rows[0]];
    struct Preferences { unsigned bits; int legacyTravel[2]; } disk;
    bool save() {
        const char tmp[]="/var/opt/hmi/data/ID5/Plugins/BoostDeck/supralink.prefs.tmp";
        void *f=fopen(tmp,"wb");
        if(f) {
            disk.bits=settings;
            bool ok=fwrite(&disk,sizeof disk,1,f)==1;
            return fclose(f)==0 && ok && rename(tmp,prefs)==0;
        }
        return false;
    }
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
        if(topics.page==G_METER_PAGE) {
            meter.interrupt(); meterSince=milliseconds();
        }
        for(int i=0;i<2;++i) {
            if(control[i]>=0) close(control[i]);
            control[i]=-1;
        }
    }
    void sendPage() {
        // One outstanding byte, acknowledged in the next collector snapshot.
        // Keep the read end open locally so a child exit cannot raise SIGPIPE.
        unsigned char page=(unsigned char)topics.page;
        if(control[1]>=0 && primary.page_generation==sentGeneration &&
           (page!=sentPage || newGVisit) && write(control[1],&page,1)==1) {
            sentPage=page; ++sentGeneration; newGVisit=false;
        }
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
    void reap() {
        if(child>0 && waitpid(child,0,qnx_wait_nohang)==child) child=-1;
        if(tireChild>0 && waitpid(tireChild,0,qnx_wait_nohang)==tireChild) {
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
        char *argv[]={collectorPath,0}, *env[]={collectorLibs,0};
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
    void text(unsigned i,const char *s,unsigned band=5) {
        if(previous_band[i]==band && strcmp(previous_text[i],s)==0) return;
        if(!fullscreenVisible) {
            const unsigned size=renderer.draw(i,s,band);
            if(!size) return;
            updateModel(110+i,bmw::Image(renderer.png,size));
        } else if(!renderer.rasterize(i,s,band)) return;
        if(fullscreen.active()) {
            const readout::Row &r=readout::rows[i];
            fullscreen.indexed(110+i,r.width,r.height,renderer.pixels,0,readout::colors[band]);
        }
        snprintf(previous_text[i],sizeof previous_text[i],"%s",s);
        previous_band[i]=band;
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
    void drawBoostArc() {
        const int degree=valid(BOOST)?step(data.value[BOOST],-14.5038,29.0076,270):-1;
        if(!boostArc.render(degree) && !boostArcNeedsPublish) return;
        if(!fullscreenVisible) {
            const unsigned size=boostArc.encode();
            if(!size) { boostArcNeedsPublish=true; return; }
            updateModel(70,bmw::Image(boostArc.png,size));
        }
        if(fullscreen.active())
            fullscreen.indexed(70,boost_arc::WIDTH,boost_arc::HEIGHT,boostArc.raw,boost_arc::palette,0);
        boostArcNeedsPublish=false;
    }
    bool fahrenheit(unsigned bit) const { return !(settings & (1u<<bit)); }
    void temp(unsigned label,unsigned ch,unsigned bit,unsigned band=5) {
        char s[48];
        const bool f=fahrenheit(bit);
        if(valid(ch)) snprintf(s,sizeof s,"%.0f^%s",f?data.value[ch]*1.8+32:data.value[ch],f?"F":"C");
        else snprintf(s,sizeof s,"--^%s",f?"F":"C");
        text(label,s,band);
    }
    void drawFrame(uint64_t now) {
        char s[48];
        image(7,5100);
        image(FooterImage,52000+topics.page);
        select_tire_source(&data,&primary,&factory,now);
        if(valid(BOOST)) {
            snprintf(s,sizeof s,"%.1f",data.value[BOOST]);
        } else snprintf(s,sizeof s,"--");
        if(visible) {
            gm::View view;
            const bool showMeter=topics.page==G_METER_PAGE;
            if(showMeter) meter.view(now,view);
            if(topics.render(data,fahrenheit(7+topics.page),now,showMeter?&view:0)) {
                if(fullscreen.active()) {
                    fullscreen.indexed(150,topics::WIDTH,topics::HEIGHT,topics.raw,topics::palette,0);
                }
                if(!fullscreenVisible) {
                    const unsigned size=topics.encode();
                    if(size) updateModel(150,bmw::Image(topics.png,size));
                }
            }
        }
        if(topics.page && !topics.direction) return;
        text(0,s);
        if(have_peak) snprintf(s,sizeof s,"%.1f",peak);
        else snprintf(s,sizeof s,"--");
        text(1,s,3);
        if(valid(AFR)) snprintf(s,sizeof s,"%.1f",data.value[AFR]);
        else snprintf(s,sizeof s,"--");
        text(2,s);
        if(valid(PRESSURE)) snprintf(s,sizeof s,"%.1f",data.value[PRESSURE]);
        else snprintf(s,sizeof s,"--");
        text(17,s);
        temp(3,INTAKE,1);
        temp(4,OUTSIDE,2);
        text(19,tireSettings.mode==tires::Cold ? "COLD PSI" :
                tireSettings.mode==tires::Warmed ? "WARMED UP PSI" : "");
        for(unsigned i=0;i<4;++i) {
            unsigned ch=FL_P+2*i;
            if(valid(ch)) snprintf(s,sizeof s,"%.1f PSI",data.value[ch]); else snprintf(s,sizeof s,"-- PSI");
            const unsigned heat=tires::temperatureBand(tireSettings,valid(ch+1),data.value[ch+1]);
            text(8+2*i,s,tires::pressureBand(tireSettings,i,valid(ch),data.value[ch]));
            temp(9+2*i,ch+1,6,heat);
            image(9+i,51900+heat);
        }
        image(8,51800+(have_peak?1+step(peak,-14.5038,29.0076,90):0));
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
            const double hot=i==0?125:i==1?115:120;
            double v=data.value[OIL+i];
            unsigned band=valid(OIL+i)?(v<80?1:v<=hot?2:4):0;
            temp(5+i,OIL+i,3+i,band);
            unsigned pos=v<80?step(v,20,80,9):v<=hot?9+step(v,80,hot,22):31+step(v,hot,hot+15,9);
            image(3+i,51400+(valid(OIL+i)?1+pos:0));
        }
        image(6,51600+((settings&1)?(valid(RPM)?lights(data.value[RPM],now):0):15));
    }
    void refresh(uint64_t now) {
        // Options takes focus without hiding state 102. Leave the factory menu
        // and its fullscreen checkbox alone until the dashboard regains focus.
        if((visibleStates&2) && !fullscreenFocused) return;
        if(!topics.page) pedals.consume();
        drawFrame(now);
        const bool wasFullscreen=fullscreenVisible;
        fullscreen.present(now);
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
        if(!visibleStates || topics.page!=G_METER_PAGE || !acceleration.accepts(token)) return true;
        const uint64_t at=((uint64_t)high<<32)|low, now=milliseconds();
        if(at<meterSince || !factory_fresh(at,now,gm::GapMs)) return true;
        double values[2];
        memcpy(values,words,sizeof values);
        meter.acceleration(at,(flags&1)!=0,values[0],(flags&2)!=0,values[1]);
        return true;
    }
    void receiveEngine(const snapshot& s,uint64_t now) {
        if(!visibleStates || topics.page!=G_METER_PAGE || newGVisit || s.page!=G_METER_PAGE ||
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
       : PluginApp(d,n,a,b,v,cfg,res),child(-1),input(-1),watcher(0),streamGeneration(0),watching(false),sentPage(0),sentGeneration(0),newGVisit(false),tireSettings(),focusedTireField(tires::NoField),tireState(0),used(0),pending(),primary(),
         tireChild(-1),tireInput(-1),tireUsed(0),tireRetry(0),tireCompleteAt(0),tirePending(),factory(),visible(false),have_peak(false),settings(1),
         generation(0),images(),pedals(),acceleration(accelerationChanged,this),meterSince(0),cdsFault(0),retry(0),peak(0),data(),boostArcNeedsPublish(true),visibleStates(0),hideAt(0),fullscreenFocused(false),fullscreenVisible(false),fullscreenGeometry(true),fullscreenOptionsDirty(false),previous_text(),previous_band(),disk() { control[0]=control[1]=-1; }
    ~SupraLink() { onFinalize(); }
    bool onFinalize() {
        pedals.disconnect(*this); acceleration.disconnect(*this);
        fullscreen.close(); visibleStates=0; fullscreenFocused=false; hideAt=0;
        visible=false; ++generation; stopChild(); stopTires(); reap();

        return true;
    }
    void focusPage(unsigned state) {
        bmw::Parcel target;
        target.writeUInt32((state==102?2350u:350u)+topics.page);
        triggerEvent(expanded::footerEvent(state,topics.page),target);
    }
    void updateFullscreenWindow() {
        if(!(visibleStates&2) || !fullscreenFocused) {
            fullscreen.close();
            if(!(visibleStates&2)) syncFullscreenMode();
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
    template<unsigned State> bool dashboardFocus(const EventMap& args) {
        const bmw::Variant *v=args.find(4); // RHMI FOCUS, boolean focused
        if(!v || !v->m_impl || v->m_impl->type()!=bmw::VariantTag<bool>::value) return true;
        const bool focused=static_cast<const bmw::Variant::ObjectContainer<bool>*>(v->m_impl)->m_val;
        if(focused && fullscreenOptionsDirty && expanded::footerState(visibleStates)==State)
            updateFullscreenOptions(State==102);
        if(State!=102 || focused==fullscreenFocused) return true;
        fullscreenFocused=focused;
        if(visibleStates&2) {
            updateFullscreenWindow();
            if(focused) refresh(milliseconds());
        }
        return true;
    }
    template<unsigned State> bool visibility(const bmw::Parcel& p) {
        bool shown;
        if(!p.readBool(shown)) return true;
        const unsigned previousFooter=expanded::footerState(visibleStates);
        unsigned bit=State==102?2:1;
        bool wasShown=visibleStates!=0;
        if(shown) visibleStates|=bit; else visibleStates&=~bit;
        const unsigned currentFooter=expanded::footerState(visibleStates);
        if(previousFooter!=currentFooter) {
            if(previousFooter) footerFocus[previousFooter==102].visibility(false);
            if(currentFooter) {
                expanded::FooterFocus &footer=footerFocus[currentFooter==102];
                footer.visibility(true);
                invalidateFrame();
                if(footer.needsFocus(topics.page)) focusPage(currentFooter);
                updateDashboardOptions(currentFooter==102);
            }
        }
        uint64_t now=milliseconds();
        if(State==102) {
            if(!shown) fullscreenFocused=false;
            updateFullscreenWindow();
        }
        if(visibleStates) {
            hideAt=0;
            if(!wasShown && topics.page==G_METER_PAGE) {
                meterSince=now; newGVisit=true; acceleration.connect(*this,now);
            }
            if(!visible) {
                visible=true; retry=0; tireRetry=now+DIAGNOSTIC_TTL_MS;
                ++generation; schedule();
                if(!topics.page) pedals.connect(*this,now);
                start(now);
            }
            if(!wasShown && topics.page==G_METER_PAGE) sendPage();
            refresh(now);
        } else {
            if(wasShown && topics.page==G_METER_PAGE) {
                acceleration.disconnect(*this); meter.interrupt();
            }
            // Adjacent hide/show events share the existing collector. Genuine
            // navigation away stops it on the next housekeeping ticks.
            hideAt=now+200;
        }
        return true;
    }
    void select(int page,topics::PageMotion motion=topics::Slide) {
        if(page==topics.page) return;
        uint64_t now=milliseconds();
        if(topics.page==G_METER_PAGE) {
            acceleration.disconnect(*this); meter.interrupt();
        }
        topics.select(page,now,motion);
        newGVisit=page==G_METER_PAGE;
        if(newGVisit && visibleStates) {
            meterSince=now; acceleration.connect(*this,now);
        }
        if(page) { pedals.disconnect(*this); stopTires(); }
        else pedals.connect(*this,milliseconds());
        sendPage();
        if(motion==topics::Immediate) refresh(now);
        else image(FooterImage,52000+page);
        for(unsigned i=0;i<7;++i) setProperty(320+i,3,bmw::Parcel(page==0));
        for(unsigned i=0;i<4;++i)
            setProperty(360+i,3,bmw::Parcel(page==(i<2?int(i)+1:3)));
        for(unsigned i=0;i<7;++i) setProperty(2320+i,3,bmw::Parcel(page==0));
        for(unsigned i=0;i<4;++i)
            setProperty(2360+i,3,bmw::Parcel(page==(i<2?int(i)+1:3)));
        trace_event("SupraLink page changed\n");
    }
    template<unsigned State,unsigned Page> bool focus(const bmw::Parcel& p) {
        bool gained=false;
        if(p.readBool(gained)) footerFocus[State==102].focusChanged(Page,gained);
        return true;
    }
    template<unsigned State,unsigned Page> bool rotarySelect(const bmw::Parcel&) {
        // RHMI invokes selectAction on a detent, without a gained/lost flag.
        if(footerFocus[State==102].selects(Page)) select(Page,topics::Immediate);
        return true;
    }
    template<unsigned A> bool action(const bmw::Parcel&) {
        uint64_t now=milliseconds();
        if(A==13) {
            if(topics.page>0 && topics.page<=3) {
                settings^=1u<<(7+topics.page); save(); topics.force=true; refresh(now);
            }
            return true;
        }
        if(A>=8) { select(A==14?G_METER_PAGE:int(A)-8); return true; }
        if(A && topics.page) return true;
        if(A==7) {
            select_tire_source(&data,&primary,&factory,now);
            have_peak=valid(BOOST);
            if(have_peak) peak=data.value[BOOST];
        }
        else { settings^=1u<<A; save(); }
        refresh(now);
        return true;
    }
    template<bool Enabled> bool setFullscreenPreference(const bmw::Parcel&) {
        if(prefersFullscreen()==Enabled) return true;
        const unsigned previous=settings;
        if(Enabled) settings|=FullscreenPreference; else settings&=~FullscreenPreference;
        if(!save()) {
            settings=previous;
            updateModel(153u,prefersFullscreen());
            trace_event("SupraLink could not save fullscreen preference\n");
            return false;
        }
        // Hiding the selected checkbox here can cancel the native navigation
        // that follows this callback. Refresh the choices on focus or entry.
        fullscreenOptionsDirty=true;
        updateModel(153u,Enabled);
        return true;
    }
    // Both native Options trees have the same local page ordering (tire_menu.py).
    enum TirePage { Temperature, WarmRange, Pressure, FrontRange, RearRange };
    unsigned tirePage() const { return tireState % 100; }
    void tireSummary(const tires::Settings& s,bool failed=false) {
        if(!tireState) return;
        unsigned page=tirePage(), model=3150+(page>WarmRange?page-1:0);
        char text[64];
        if(failed) snprintf(text,sizeof text,"Could not save setting");
        else if(page<=WarmRange)
            tires::temperatureSummary(text,sizeof text,s);
        else if(page==Pressure || s.mode==tires::Off)
            snprintf(text,sizeof text,"Pressure coloring: %s",tires::modeName(s.mode));
        else tires::pressureSummary(text,sizeof text,s,page-FrontRange,focusedTireField);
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
            for(unsigned axle=0;axle<2;++axle)
                setProperty(base+23+axle,3,bmw::Parcel(tireSettings.mode!=tires::Off));
        }
        tireSummary(tireSettings,failed);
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
        if(!tireEditor.rotate(tireSettings,field,detents)) return false;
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
    bool onInit() {
        tireSettings=tires::load(profilePreference);
        void *f=fopen(prefs,"rb");
        if(f) {
            unsigned n=fread(&disk,1,sizeof disk,f);
            char extra;
            if((n==sizeof disk.bits || n==sizeof disk) && !fread(&extra,1,1,f) && disk.bits<(FullscreenPreference<<1)) {
                settings=disk.bits;
            }
            fclose(f);
        }
        updateModel(153u,prefersFullscreen());
        typedef bmw::Delegate<bool,const EventMap&> MapHandler;
        MapHandler focusHandler;
        focusHandler.m_obj=this;
        focusHandler.m_exec=&MapHandler::execImpl<SupraLink,&SupraLink::dashboardFocus<100> >;
        addHandlerWithMap(100,1,focusHandler);
        focusHandler.m_exec=&MapHandler::execImpl<SupraLink,&SupraLink::dashboardFocus<102> >;
        addHandlerWithMap(102,1,focusHandler);
        typedef bmw::Delegate<bool,const bmw::Parcel&> Handler;
        Handler h; h.m_obj=this;
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::openPreferredView>;
        addHandler(10,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::setFullscreenPreference<true> >;
        addHandler(63,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::setFullscreenPreference<false> >;
        addHandler(66,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::visibility<100> >;
        addHandler(100,11,h);
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::visibility<102> >;
        addHandler(102,11,h);
#define REGISTER(bit) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::action<bit> >; addHandler(40+bit,h)
        REGISTER(0); REGISTER(1); REGISTER(2); REGISTER(3); REGISTER(4); REGISTER(5); REGISTER(6); REGISTER(7);
        REGISTER(8); REGISTER(9); REGISTER(10); REGISTER(11); REGISTER(12); REGISTER(13); REGISTER(14);
#undef REGISTER
#define TIRE_STATE(id) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireVisibility<id> >; addHandler(id,11,h)
        TIRE_STATE(3200); TIRE_STATE(3201); TIRE_STATE(3202); TIRE_STATE(3203); TIRE_STATE(3204);
        TIRE_STATE(3400); TIRE_STATE(3401); TIRE_STATE(3402); TIRE_STATE(3403); TIRE_STATE(3404);
#undef TIRE_STATE
#define TIRE_GAUGE(slot,field) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireGauge<slot,field,false> >; addHandler(4020+slot,h); \
                               h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireGauge<slot,field,true> >; addHandler(4040+slot,h)
#define TIRE_VIEW(offset) TIRE_GAUGE(offset,0); TIRE_GAUGE(offset+1,1); TIRE_GAUGE(offset+2,0); TIRE_GAUGE(offset+3,1); \
                          TIRE_GAUGE(offset+4,2); TIRE_GAUGE(offset+5,3); TIRE_GAUGE(offset+6,4); TIRE_GAUGE(offset+7,5)
        TIRE_VIEW(0); TIRE_VIEW(8);
#undef TIRE_VIEW
#undef TIRE_GAUGE
#define TIRE_FOCUS(slot,field) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireFocus<field> >; \
                               addHandler(3240+slot,1,h); addHandler(3440+slot,1,h)
        TIRE_FOCUS(0,0); TIRE_FOCUS(1,1); TIRE_FOCUS(2,0); TIRE_FOCUS(3,1);
        TIRE_FOCUS(4,2); TIRE_FOCUS(5,3); TIRE_FOCUS(6,4); TIRE_FOCUS(7,5);
#undef TIRE_FOCUS
#define TIRE_CHOICE(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::tireChoice<i> >; addHandler(3140+i,h)
        TIRE_CHOICE(0); TIRE_CHOICE(1); TIRE_CHOICE(2); TIRE_CHOICE(3); TIRE_CHOICE(4);
#undef TIRE_CHOICE
#define FOCUS(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::focus<100,i> >; addHandler(350+i,1,h)
        FOCUS(0); FOCUS(1); FOCUS(2); FOCUS(3); FOCUS(4); FOCUS(5);
#define FULL_FOCUS(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::focus<102,i> >; addHandler(2350+i,1,h)
        FULL_FOCUS(0); FULL_FOCUS(1); FULL_FOCUS(2); FULL_FOCUS(3); FULL_FOCUS(4); FULL_FOCUS(5);
#undef FULL_FOCUS
#undef FOCUS
#define ROTARY(i) h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::rotarySelect<100,i> >; addHandler(2480+i,h); \
                  h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::rotarySelect<102,i> >; addHandler(2490+i,h)
        ROTARY(0); ROTARY(1); ROTARY(2); ROTARY(3); ROTARY(4); ROTARY(5);
#undef ROTARY
        ++generation; schedule(); return true;
    }
    bool onError(unsigned code,const bmw::BasicString<char>& detail) {
        __atomic_store_n(&cdsFault,1,__ATOMIC_RELEASE);
        return PluginApp::onError(code,detail);
    }
    bool invokeDataUpdate(unsigned key,const bmw::Parcel& p) {
        if(key==acceleration_key) return receiveAcceleration(p);
        bool ready=key==sample_key;
        if(!ready && key!=poll_key) return PluginApp::invokeDataUpdate(key,p);
        unsigned g;
        if(!p.readUInt32(g) || g!=(ready?streamGeneration:generation)) return true;
        reap();
        uint64_t now=milliseconds();
        if(hideAt && !visibleStates && now>=hideAt) {
            visible=false; hideAt=0;
            pedals.disconnect(*this); stopChild(); stopTires(); primary=snapshot(); data.valid=0;
        }
        if(__atomic_exchange_n(&cdsFault,0,__ATOMIC_ACQ_REL)) {
            pedals.disconnect(*this); acceleration.disconnect(*this);
            if(visibleStates && topics.page==G_METER_PAGE) meter.acceleration(now,false,0,false,0);
        }
        if(visible) {
            if(!topics.page) pedals.connect(*this,now);
            if(visibleStates && topics.page==G_METER_PAGE) acceleration.connect(*this,now);
            start(now);
        }
        if(!ready) schedule();
        for(unsigned i=0;visible && input>=0 && i<16;++i) {
            pollfd f={input,1,0};
            if(poll(&f,1,0)<=0) break;
            int n=read(input,(char*)&pending+used,sizeof pending-used);
            if(n<=0) { closeInput(); break; }
            used+=n;
            if(used==sizeof pending) {
                used=0; now=milliseconds();
                if(factory_fresh(pending.time,now,DIAGNOSTIC_TTL_MS) && pending.time>=primary.time) {
                    if(!primary.time) trace_event("SupraLink display received telemetry\n");
                    receiveEngine(pending,now);
                    primary=pending;
                    if((primary.valid&BIT(BOOST)) && (!have_peak || primary.value[BOOST]>peak)) {
                        have_peak=true; peak=primary.value[BOOST];
                    }
                }
            }
        }
        if(visible) {
            if(!ready && fullscreen.active()) {
                int page=fullscreen.swipePage(topics.page);
                if(page!=topics.page) {
                    select(page);
                    focusPage(102);
                }
            }
            if(!ready) {
                serviceTires(now);
                // Sample callbacks only ingest data. Keep paint pacing on the
                // dispatcher timer even when telemetry arrives in bursts.
                if(visibleStates) refresh(milliseconds());
            }
            sendPage();
        }
        if(ready) {
            if(watching && g==streamGeneration) write(ack[1],"r",1);
        }
        return true;
    }
};
extern "C" {
extern const char supraLinkSnapshotABI[] = SUPRALINK_SNAPSHOT_ABI;
extern const char supraLinkBoostArcVersion[] = "SupraLink live boost arc v1";
PluginAppInfo pluginAppInfo={1,"BoostDeck","owner-development",1,create_app<SupraLink>,destroy_app};
}
