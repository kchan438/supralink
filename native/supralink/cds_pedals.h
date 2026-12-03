#ifndef SUPRALINK_CDS_PEDALS_H
#define SUPRALINK_CDS_PEDALS_H
#include "cds_percent.h"

#include "cds_subscriptions.h"

class CdsPedals {
    struct Subscription {
        Subscription *next;
        unsigned id;
        unsigned sequence;
        double value;
        bool seen,pending;
    };
    typedef CdsSubscriptions<Subscription> Registry;
    bmw::BasicString<char> accelerator, brake;
    Subscription subscriptions[2];
    uint64_t retry;
    double percentages[2];

    template<unsigned I> static bool changed(void *cookie,const bmw::BasicString<unsigned short>& json) {
        static unsigned sequence=0;
        const unsigned at=__atomic_add_fetch(&sequence,1u,__ATOMIC_RELAXED);
        bmw::Parcel packet;
        packet.writeWString(json);
        double value;
        if(!cds_percent::decode(packet.getRawData(),packet.size(),I==1,value)) value=-1;
        Registry::Guard guard;
        Subscription *s=Registry::find(cookie);
        if(s && (!s->seen || static_cast<int32_t>(at-s->sequence)>0)) {
            s->sequence=at; s->value=value; s->seen=s->pending=true;
        }
        return true;
    }
    template<unsigned I> void subscribe(bmw::PluginApp& app,bmw::BasicString<char>& name) {
        if(subscriptions[I].id || !app.cdsIsPropertyAvailable(name)) return;
        bmw::PluginApp::CdsHandler handler;
        // The delegate only passes this cookie to the callback. Lookup by a
        // unique ID so a late call cannot be mistaken for a new subscription.
        handler.m_obj=Registry::add(subscriptions[I]);
        handler.m_exec=&changed<I>;
        app.cdsAddPropertyChangedEventHandler(name,50,handler);
        app.cdsGetPropertyAsync(name,handler);
    }
    CdsPedals(const CdsPedals&);
    CdsPedals& operator=(const CdsPedals&);
public:
    CdsPedals(): accelerator("driving.acceleratorPedal"),brake("driving.brakeContact"),
                 subscriptions(),retry(0) { percentages[0]=percentages[1]=-1; }
    ~CdsPedals() { Registry::remove(subscriptions[0]); Registry::remove(subscriptions[1]); }
    void connect(bmw::PluginApp& app,uint64_t now) {
        if((subscriptions[0].id && subscriptions[1].id) || now<retry) return;
        subscribe<0>(app,accelerator);
        subscribe<1>(app,brake);
        retry=now+2000;
    }
    void disconnect(bmw::PluginApp& app) {
        if(Registry::remove(subscriptions[0])) app.cdsRemovePropertyChangedEventHandler(accelerator);
        if(Registry::remove(subscriptions[1])) app.cdsRemovePropertyChangedEventHandler(brake);
        subscriptions[0]=subscriptions[1]=Subscription();
        percentages[0]=percentages[1]=-1;
        retry=0;
    }
    void consume() {
        Registry::Guard guard;
        for(unsigned i=0;i<2;++i) {
            Subscription& s=subscriptions[i];
            if(s.pending) { percentages[i]=s.value; s.pending=false; }
        }
    }
    double percent(unsigned i) const { return percentages[i]; }
};
#endif
