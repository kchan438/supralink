#ifndef SUPRALINK_CDS_PEDALS_H
#define SUPRALINK_CDS_PEDALS_H
#include "cds_percent.h"

class CdsPedals {
    bmw::BasicString<char> accelerator, brake;
    unsigned subscribed;
    uint64_t retry;
    double percentages[2];
    void (*notify)(void*);
    void *context;

    template<unsigned I> bool changed(const bmw::BasicString<unsigned short>& json) {
        if(!(subscribed & (1u<<I))) return true;
        bmw::Parcel packet;
        packet.writeWString(json);
        double value;
        percentages[I]=cds_percent::decode(packet.getRawData(),packet.size(),I==1,value) ? value : -1;
        if(notify) notify(context);
        return true;
    }
    template<unsigned I> void subscribe(bmw::PluginApp& app,bmw::BasicString<char>& name) {
        if((subscribed & (1u<<I)) || !app.cdsIsPropertyAvailable(name)) return;
        bmw::PluginApp::CdsHandler handler;
        handler.m_obj=this;
        handler.m_exec=&bmw::PluginApp::CdsHandler::execImpl<CdsPedals,&CdsPedals::changed<I> >;
        subscribed|=1u<<I;
        app.cdsAddPropertyChangedEventHandler(name,50,handler);
        app.cdsGetPropertyAsync(name,handler);
    }
public:
    CdsPedals(void (*callback)(void*)=0,void *owner=0): accelerator("driving.acceleratorPedal"),brake("driving.brakeContact"),
                 subscribed(0),retry(0),notify(callback),context(owner) { percentages[0]=percentages[1]=-1; }
    void connect(bmw::PluginApp& app,uint64_t now) {
        if(subscribed==3 || now<retry) return;
        subscribe<0>(app,accelerator);
        subscribe<1>(app,brake);
        retry=now+2000;
    }
    void disconnect(bmw::PluginApp& app) {
        unsigned old=subscribed;
        subscribed=0;
        percentages[0]=percentages[1]=-1;
        retry=0;
        if(old&1) app.cdsRemovePropertyChangedEventHandler(accelerator);
        if(old&2) app.cdsRemovePropertyChangedEventHandler(brake);
    }
    double percent(unsigned i) const { return percentages[i]; }
};
#endif
