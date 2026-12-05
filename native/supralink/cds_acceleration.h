#ifndef SUPRALINK_CDS_ACCELERATION_H
#define SUPRALINK_CDS_ACCELERATION_H
#include "cds_percent.h"
#include "cds_subscriptions.h"

class CdsAcceleration {
    typedef bmw::BasicString<unsigned short> Wide;
    typedef void (*Notify)(void*,unsigned,const Wide&);
    struct Subscription {
        Subscription *next;
        unsigned id, callbacks;
        Notify notify;
        void *owner;
    };
    typedef CdsSubscriptions<Subscription> Registry;
    bmw::BasicString<char> property;
    Subscription sub;
    bool primed;
    uint64_t retry;

    static bool changed(void *cookie,const Wide& value) {
        Subscription *s;
        unsigned token;
        {
            Registry::Guard guard;
            s=Registry::find(cookie);
            if(!s) return true;
            token=s->id;
            __atomic_add_fetch(&s->callbacks,1u,__ATOMIC_RELAXED);
        }
        // Posting to the dispatcher can call into the framework. Keep the
        // owner alive until post returns without holding the registry lock.
        s->notify(s->owner,token,value);
        __atomic_sub_fetch(&s->callbacks,1u,__ATOMIC_ACQ_REL);
        return true;
    }
    bool deactivate() {
        if(!Registry::remove(sub)) return false;
        while(__atomic_load_n(&sub.callbacks,__ATOMIC_ACQUIRE)) usleep(50);
        return true;
    }
    CdsAcceleration(const CdsAcceleration&);
    CdsAcceleration& operator=(const CdsAcceleration&);
public:
    CdsAcceleration(Notify callback,void *context):property("driving.acceleration"),
        sub(),primed(false),retry(0) { sub.notify=callback; sub.owner=context; }
    ~CdsAcceleration() { deactivate(); }
    void connect(bmw::PluginApp& app,uint64_t now) {
        if(sub.id || now<retry) return;
        retry=now+2000;
        if(!app.cdsIsPropertyAvailable(property)) return;
        bmw::PluginApp::CdsHandler h;
        h.m_obj=Registry::add(sub);
        h.m_exec=&changed;
        app.cdsAddPropertyChangedEventHandler(property,50,h);
    }
    void disconnect(bmw::PluginApp& app) {
        primed=false; retry=0;
        if(deactivate()) app.cdsRemovePropertyChangedEventHandler(property);
    }
    bool accepts(unsigned token) {
        if(!token || token!=sub.id) return false;
        // The first change notification may contain the registration-time cache.
        if(!primed) { primed=true; return false; }
        return true;
    }
};
#endif
