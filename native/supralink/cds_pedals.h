#ifndef SUPRALINK_CDS_PEDALS_H
#define SUPRALINK_CDS_PEDALS_H
#include "cds_percent.h"

extern "C" int usleep(unsigned);

class CdsPedals {
    struct Subscription {
        Subscription *next;
        uintptr_t id;
        unsigned sequence;
        double value;
        bool seen,pending;
    };
    bmw::BasicString<char> accelerator, brake;
    Subscription subscriptions[2];
    uint64_t retry;
    double percentages[2];

    static Subscription*& active() {
        static Subscription *head=0;
        return head;
    }
    static bool& busy() {
        static bool locked=false;
        return locked;
    }
    static void lock() {
        while(__atomic_test_and_set(&busy(),__ATOMIC_ACQUIRE)) usleep(50);
    }
    static void unlock() { __atomic_clear(&busy(),__ATOMIC_RELEASE); }

    template<unsigned I> static bool changed(void *cookie,const bmw::BasicString<unsigned short>& json) {
        static unsigned sequence=0;
        const unsigned at=__atomic_add_fetch(&sequence,1u,__ATOMIC_RELAXED);
        bmw::Parcel packet;
        packet.writeWString(json);
        double value;
        if(!cds_percent::decode(packet.getRawData(),packet.size(),I==1,value)) value=-1;
        lock();
        for(Subscription *s=active();s;s=s->next) {
            if(s->id!=reinterpret_cast<uintptr_t>(cookie)) continue;
            if(!s->seen || static_cast<int32_t>(at-s->sequence)>0) {
                s->sequence=at; s->value=value; s->seen=s->pending=true;
            }
            break;
        }
        unlock();
        return true;
    }
    static uintptr_t activate(Subscription& s) {
        static uintptr_t id=0;
        lock();
        if(++id==0) ++id;
        s.id=id; s.next=active(); active()=&s;
        unlock();
        return s.id;
    }
    static bool deactivate(Subscription& s) {
        if(!s.id) return false;
        lock();
        Subscription **entry=&active();
        while(*entry!=&s) entry=&(*entry)->next;
        *entry=s.next;
        s=Subscription();
        unlock();
        return true;
    }
    template<unsigned I> void subscribe(bmw::PluginApp& app,bmw::BasicString<char>& name) {
        if(subscriptions[I].id || !app.cdsIsPropertyAvailable(name)) return;
        bmw::PluginApp::CdsHandler handler;
        // The delegate only passes this cookie to the callback. Lookup by a
        // unique ID so a late call cannot be mistaken for a new subscription.
        handler.m_obj=reinterpret_cast<void*>(activate(subscriptions[I]));
        handler.m_exec=&changed<I>;
        app.cdsAddPropertyChangedEventHandler(name,50,handler);
        app.cdsGetPropertyAsync(name,handler);
    }
    CdsPedals(const CdsPedals&);
    CdsPedals& operator=(const CdsPedals&);
public:
    CdsPedals(): accelerator("driving.acceleratorPedal"),brake("driving.brakeContact"),
                 subscriptions(),retry(0) { percentages[0]=percentages[1]=-1; }
    ~CdsPedals() { deactivate(subscriptions[0]); deactivate(subscriptions[1]); }
    void connect(bmw::PluginApp& app,uint64_t now) {
        if((subscriptions[0].id && subscriptions[1].id) || now<retry) return;
        subscribe<0>(app,accelerator);
        subscribe<1>(app,brake);
        retry=now+2000;
    }
    void disconnect(bmw::PluginApp& app) {
        if(deactivate(subscriptions[0])) app.cdsRemovePropertyChangedEventHandler(accelerator);
        if(deactivate(subscriptions[1])) app.cdsRemovePropertyChangedEventHandler(brake);
        percentages[0]=percentages[1]=-1;
        retry=0;
    }
    void consume() {
        lock();
        for(unsigned i=0;i<2;++i) {
            Subscription& s=subscriptions[i];
            if(s.pending) { percentages[i]=s.value; s.pending=false; }
        }
        unlock();
    }
    double percent(unsigned i) const { return percentages[i]; }
};
#endif
