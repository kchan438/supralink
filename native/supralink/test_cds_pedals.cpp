// Host service for the two native CDS delegates.
#include <cassert>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace bmw {
template<class T> struct BasicString {
    std::basic_string<T> text;
    explicit BasicString(const T *value):text(value) {}
};
struct Parcel {
    std::vector<unsigned char> bytes;
    void word(unsigned n) { bytes.push_back(n>>8); bytes.push_back(n&255); }
    void writeWString(const BasicString<unsigned short>& s) {
        word(s.text.size());
        for(unsigned short c:s.text) word(c);
    }
    const unsigned char *getRawData() const { return bytes.data(); }
    unsigned size() const { return bytes.size(); }
};
struct PluginApp {
    using Wide=BasicString<unsigned short>;
    struct CdsHandler {
        void *m_obj;
        bool (*m_exec)(void*,const Wide&);
        template<class C,bool (C::*M)(const Wide&)>
        static bool execImpl(void *o,const Wide& s) { return (static_cast<C*>(o)->*M)(s); }
    };
    std::map<std::string,CdsHandler> handlers;
    unsigned requests=0;
    bool brake_available=true, deliver_initial=true;
    bool cdsIsPropertyAvailable(BasicString<char>& p) {
        assert(p.text=="driving.acceleratorPedal" || p.text=="driving.brakeContact" || p.text=="driving.acceleration");
        return brake_available || p.text!="driving.brakeContact";
    }
    void cdsAddPropertyChangedEventHandler(BasicString<char>& p,unsigned ms,const CdsHandler& h) {
        assert(ms==50 && !handlers.count(p.text)); handlers[p.text]=h;
    }
    static void deliver(CdsHandler h,const std::u16string& json) {
        std::basic_string<unsigned short> data(json.begin(),json.end());
        assert(h.m_exec(h.m_obj,Wide(data.c_str())));
    }
    void send(const std::string& name,const std::u16string& json) { deliver(handlers.at(name),json); }
    void cdsGetPropertyAsync(BasicString<char>& p,const CdsHandler& handler) {
        ++requests;
        assert(handler.m_exec==handlers.at(p.text).m_exec);
        if(!deliver_initial) return;
        send(p.text,p.text=="driving.brakeContact" ? u"{ \"brakeContact\" : 0 }" :
             u"{\"acceleratorPedal\":{\"ecoPosition\":99,\"position\":0}}");
    }
    void cdsRemovePropertyChangedEventHandler(BasicString<char>& p) { assert(handlers.erase(p.text)==1); }
};
}
#include "cds_pedals.h"
#include "cds_acceleration.h"

static void test_acceleration() {
    bmw::PluginApp app;
    unsigned delivered=0;
    CdsAcceleration motion([](void *ctx,unsigned generation,const bmw::PluginApp::Wide&){
        *static_cast<unsigned*>(ctx)=generation;
    },&delivered);
    const auto json=uR"({"acceleration":{"lateral":-4.90,"longitudinal":65535.00}})";
    motion.connect(app,50);
    assert(app.requests==0 && app.handlers.count("driving.acceleration"));
    app.send("driving.acceleration",json);
    assert(!motion.accepts(delivered)); // registration may seed its first notification from cache
    app.send("driving.acceleration",json);
    assert(motion.accepts(delivered));
    unsigned earlier=delivered;
    motion.disconnect(app);
    assert(app.handlers.empty() && !motion.accepts(earlier));
    motion.connect(app,100);
    app.send("driving.acceleration",json);
    assert(!motion.accepts(earlier) && !motion.accepts(delivered));
    app.send("driving.acceleration",json);
    assert(motion.accepts(delivered));

    auto decode=[](std::u16string value) {
        bmw::Parcel p;
        std::basic_string<unsigned short> wide(value.begin(),value.end());
        p.writeWString(bmw::PluginApp::Wide(wide.c_str()));
        return cds_percent::acceleration(p.getRawData(),p.size());
    };
    auto a=decode(json);
    assert(a.latValid && a.lat<-.499 && a.lat>-.501 && !a.lonValid);
    a=decode(uR"({"acceleration":{"lateral":65535.00,"longitudinal":9.81}})");
    assert(!a.latValid && a.lonValid && a.lon>1. && a.lon<1.001);
    a=decode(uR"({"acceleration":{"lateral":0,"longitudinal":-0.0}})");
    assert(a.latValid && a.lonValid && a.lat==0 && a.lon==0);
    a=decode(uR"({"acceleration":{"longitudinal":1}})");
    assert(!a.latValid && a.lonValid);
    for(auto bad:{uR"({"lateral":4,"longitudinal":4})",uR"({"acceleration":{"lateral":1},"error":401})",
                  uR"({"acceleration":{"lateral":1,"lateral":9}})",uR"({"acceleration":{"longitudinal":1e300,"lateral":-1000}})"}) {
        a=decode(bad); assert(!a.latValid && !a.lonValid);
    }
}

int main() {
    test_acceleration();
    CdsPedals bars;
    bmw::PluginApp app;
    app.brake_available=false;
    bars.connect(app,1000);
    assert(bars.percent(0)<0);
    bars.consume();
    assert(app.requests==1 && bars.percent(0)==0 && bars.percent(1)<0);
    app.brake_available=true;
    bars.connect(app,3000);
    bars.consume();
    assert(app.requests==2 && bars.percent(1)==0);
    app.send("driving.acceleratorPedal",uR"({"acceleratorPedal":{"position":64}})");
    app.send("driving.acceleratorPedal",uR"({"position":94,"acceleratorPedal":{"ecoPosition":99,"position":32.5}})");
    app.send("driving.brakeContact",uR"({"brakeContact":6.25,"other":"温度"})");
    bars.connect(app,60000);
    assert(bars.percent(0)==0 && bars.percent(1)==0);
    bars.consume();
    assert(app.requests==2 && bars.percent(0)==32.5 && bars.percent(1)==6.25);
    const char16_t* invalid[]={u"{}",uR"({"brakeContact":true})",uR"({"brakeContact":-1})",
        uR"({"brakeContact":101})",uR"({"brakeContact":23,"error":401})",
        uR"({"brakeContact":12,"brakeContact":22})",uR"({"brakeContact":4}x)"};
    for(auto json:invalid) {
        app.send("driving.brakeContact",json);
        bars.consume();
        assert(bars.percent(1)<0 && bars.percent(0)==32.5);
    }
    app.send("driving.brakeContact",uR"({"brakeContact":1})");
    bars.consume();
    assert(bars.percent(1)==1);
    const auto oldBrake=app.handlers.at("driving.brakeContact");
    app.send("driving.brakeContact",uR"({"brakeContact":33})");
    bars.disconnect(app);
    assert(app.handlers.empty() && bars.percent(0)<0 && bars.percent(1)<0);
    app.deliver_initial=false;
    bars.connect(app,60001);
    assert(app.requests==4 && bars.percent(0)<0 && bars.percent(1)<0);
    bars.consume();
    assert(bars.percent(1)<0); // A queued update from the previous visit stays invalid.
    app.send("driving.brakeContact",uR"({"brakeContact":100})");
    bmw::PluginApp::deliver(oldBrake,uR"({"brakeContact":7})");
    bars.consume();
    assert(bars.percent(1)==100);
}
