// EntryNav2 native state and dispatcher lifecycle adapted from WarmDeck (see README).
#include "platform/plugin_factory.h"
#include "platform/diagnostic_worker.h"
#include "display.h"
#include "gauge_core.h"
#include <sys/wait.h>

namespace {
const unsigned pollKey=0x53554c4b;
const char worker[]="/opt/hmi/data/ro/Plugins/SupraLink/supralink-collector";
const char gateway[]="/var/local/data/EntryNavApps/gateway-ip.txt";

class SupraLink : public bmw::PluginApp {
    CdsFallback cds_;
    pid_t child_;
    int reader_;
    unsigned generation_;
    bool visible_;
    uint64_t retry_;
    frame latest_, pending_;
    size_t used_;
    Label previous_[GAUGE_COUNT];

    void disconnect() {
        if (reader_>=0) close(reader_);
        reader_=-1;
        used_=0;
        memset(&latest_,0,sizeof latest_);
    }

    void reap() {
        if (child_<=0) return;
        pid_t ended=waitpid(child_,0,WNOHANG);
        if (ended==child_ || (ended<0 && errno==ECHILD)) {
            child_=-1;
            disconnect();
        }
    }

    void hide() {
        visible_=false;
        cds_.stop();
        reap();
        if (child_>0 && reader_>=0) kill(child_,SIGTERM);
        disconnect();
    }

    void connectWorker() {
        char host[16];
        if (!read_gateway(gateway,host)) return;
        int fd[2];
        if (pipe2(fd,O_CLOEXEC)) return;
        if (fd[0]>2 && fcntl(fd[0],F_SETFL,O_NONBLOCK)==0) {
            const char *args[]={worker,host,0};
            child_=launch(args,fd[1]);
        }
        close(fd[1]);
        if (child_>0) reader_=fd[0];
        else close(fd[0]);
    }

    void receive() {
        // Bound dispatcher work even if the worker fills the pipe.
        for (unsigned n=0; reader_>=0 && n<32; ++n) {
            ssize_t bytes=read(reader_,reinterpret_cast<char*>(&pending_)+used_,sizeof pending_-used_);
            if (bytes<0 && (errno==EAGAIN || errno==EINTR)) break;
            if (bytes<=0) { disconnect(); break; }
            used_+=bytes;
            if (used_==sizeof pending_) { latest_=pending_; used_=0; }
        }
    }

    void tick() {
        reap();
        if (visible_) {
            uint64_t now=bd_mono_ms();
            cds_.poll(now);
            if (child_<=0 && now>=retry_) {
                connectWorker();
                retry_=now+3000;
            }
            receive();
            now=bd_mono_ms();
            for (unsigned i=0; i<GAUGE_COUNT; ++i) {
                Label text;
                formatReading(text,gauges[i],latest_.samples[i],cds_,now);
                if (strcmp(text,previous_[i])) {
                    updateModel(50+i,bmw::BasicString<char>(text));
                    strcpy(previous_[i],text);
                }
            }
        }
        if (visible_ || child_>0) {
            bmw::Parcel p;
            p.writeUInt32(pollKey);
            p.writeUInt32(generation_);
            post(bmw::Message(0x40000003u,p),100u);
        }
    }

    bool visibility(const bmw::Parcel& e) {
        bool show;
        if (!e.readBool(show) || visible_==show) return true;
        ++generation_;
        if (show) {
            visible_=true;
            retry_=0;
            memset(previous_,0,sizeof previous_);
            cds_.start(*this,(1u<<CdsFallback::ENGINE_RPM)|(1u<<CdsFallback::TEMPERATURE),bd_mono_ms());
        } else hide();
        tick();
        return true;
    }

public:
    SupraLink(bmw::IDispatcher& d,bmw::BasicString<char> name,unsigned major,unsigned minor,
              bmw::RHMIInterfaceVersion v,const bmw::Bundle& config,const bmw::Bundle& resources)
        : PluginApp(d,name,major,minor,v,config,resources),child_(-1),reader_(-1),
          generation_(0),visible_(false),retry_(0),latest_(),pending_(),used_(0) {}

    virtual ~SupraLink() { hide(); }
    virtual bool onFinalize() { ++generation_; hide(); return true; }
    virtual bool onInit() {
        ++generation_;
        hide();
        typedef bmw::Delegate<bool,const bmw::Parcel&> Handler;
        Handler h;
        h.m_obj=this;
        h.m_exec=&Handler::execImpl<SupraLink,&SupraLink::visibility>;
        addHandler(100,11,h);
        return true;
    }
    virtual bool invokeDataUpdate(unsigned key,const bmw::Parcel& data) {
        if (key!=pollKey) return PluginApp::invokeDataUpdate(key,data);
        unsigned generation;
        if (!data.readUInt32(generation)) return false;
        if (generation==generation_) tick();
        return true;
    }
};
}

extern "C" {
PLUGIN_EXPORT PluginAppInfo pluginAppInfo={1,"SupraLink","owner-development",1,
                                          create_app<SupraLink>,destroy_app};
}
