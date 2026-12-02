#ifndef SUPRALINK_CDS_ACCELERATION_H
#define SUPRALINK_CDS_ACCELERATION_H
#include "cds_percent.h"

class CdsAcceleration {
    typedef bmw::BasicString<unsigned short> Wide;
    typedef void (*Notify)(void*,unsigned,const Wide&);
    bmw::BasicString<char> property;
    unsigned generation;
    bool primed;
    uint64_t retry;
    Notify notify;
    void *owner;
    bool changed(const Wide& value) {
        unsigned token=__atomic_load_n(&generation,__ATOMIC_ACQUIRE);
        if(token&1) notify(owner,token,value);
        return true;
    }
public:
    CdsAcceleration(Notify callback,void *context):property("driving.acceleration"),
        generation(0),primed(false),retry(0),notify(callback),owner(context) {}
    void connect(bmw::PluginApp& app,uint64_t now) {
        if((__atomic_load_n(&generation,__ATOMIC_ACQUIRE)&1) || now<retry) return;
        retry=now+2000;
        if(!app.cdsIsPropertyAvailable(property)) return;
        bmw::PluginApp::CdsHandler h;
        h.m_obj=this;
        h.m_exec=&bmw::PluginApp::CdsHandler::execImpl<CdsAcceleration,&CdsAcceleration::changed>;
        __atomic_add_fetch(&generation,1u,__ATOMIC_RELEASE);
        app.cdsAddPropertyChangedEventHandler(property,50,h);
    }
    void disconnect(bmw::PluginApp& app) {
        primed=false; retry=0;
        if(!(__atomic_load_n(&generation,__ATOMIC_ACQUIRE)&1)) return;
        __atomic_add_fetch(&generation,1u,__ATOMIC_RELEASE);
        app.cdsRemovePropertyChangedEventHandler(property);
    }
    bool accepts(unsigned token) {
        if(!(token&1) || token!=__atomic_load_n(&generation,__ATOMIC_ACQUIRE)) return false;
        // The first change notification may contain the registration-time cache.
        if(!primed) { primed=true; return false; }
        return true;
    }
};
#endif
