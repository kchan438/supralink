#ifndef SUPRALINK_CDS_FUEL_H
#define SUPRALINK_CDS_FUEL_H
#include "cds_percent.h"
#include "cds_subscriptions.h"

// T24081I can suppress repeat replies for an unchanged level. Re-register
// after 20 quiet seconds and allow 10 more for a reply before expiring it.
class CdsFuel {
    struct Subscription {
        Subscription *next;
        unsigned id,sequence;
        uint64_t (*clockMs)();
        uint64_t received;
        double level;
    };
    typedef CdsSubscriptions<Subscription> Registry;
    Subscription subscription;
    bmw::BasicString<char> property;
    uint64_t nextRead;

    static bool changed(void *cookie,const bmw::BasicString<unsigned short>& json) {
        static unsigned sequence=0;
        const unsigned order=__atomic_add_fetch(&sequence,1u,__ATOMIC_RELAXED);
        bmw::Parcel packet;
        packet.writeWString(json);
        double level;
        if(!cds_percent::tank_litres(packet.getRawData(),packet.size(),level)) level=-1;
        Registry::Guard guard;
        Subscription *s=Registry::find(cookie);
        if(s && (!s->received || static_cast<int32_t>(order-s->sequence)>0)) {
            s->sequence=order;
            s->received=s->clockMs();
            s->level=level;
        }
        return true;
    }
    CdsFuel(const CdsFuel&);
    CdsFuel& operator=(const CdsFuel&);
public:
    explicit CdsFuel(uint64_t (*clockMs)()):subscription(),property("sensors.fuel"),nextRead(0) {
        subscription.clockMs=clockMs;
    }
    ~CdsFuel() { Registry::remove(subscription); }
    void connect(bmw::PluginApp& app,uint64_t now) {
        if(now<nextRead) return;
        if(subscription.id) {
            {
                Registry::Guard guard;
                if(subscription.received && now<subscription.received+20000) {
                    nextRead=subscription.received+20000;
                    return;
                }
            }
            Registry::remove(subscription);
            app.cdsRemovePropertyChangedEventHandler(property);
        }
        nextRead=now+20000;
        if(!app.cdsIsPropertyAvailable(property)) {
            subscription.received=0;
            return;
        }
        bmw::PluginApp::CdsHandler handler;
        handler.m_obj=Registry::add(subscription);
        handler.m_exec=&changed;
        app.cdsAddPropertyChangedEventHandler(property,1000,handler);
        app.cdsGetPropertyAsync(property,handler);
    }
    void disconnect(bmw::PluginApp& app) {
        if(Registry::remove(subscription)) app.cdsRemovePropertyChangedEventHandler(property);
        subscription.received=0;
        nextRead=0;
    }
    double litres(uint64_t now) const {
        Registry::Guard guard;
        const uint64_t at=subscription.received;
        if(!at || now<at || now-at>30000) return -1;
        return subscription.level;
    }
};
#endif
