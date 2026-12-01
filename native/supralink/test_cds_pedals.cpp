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
        assert(p.text=="driving.acceleratorPedal" || p.text=="driving.brakeContact");
        return brake_available || p.text!="driving.brakeContact";
    }
    void cdsAddPropertyChangedEventHandler(BasicString<char>& p,unsigned ms,const CdsHandler& h) {
        assert(ms==50 && !handlers.count(p.text)); handlers[p.text]=h;
    }
    void send(const std::string& name,const std::u16string& json) {
        std::basic_string<unsigned short> data(json.begin(),json.end());
        auto h=handlers.at(name);
        assert(h.m_exec(h.m_obj,Wide(data.c_str())));
    }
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

int main() {
    unsigned draws=0;
    CdsPedals bars([](void *count){ ++*static_cast<unsigned*>(count); },&draws);
    bmw::PluginApp app;
    app.brake_available=false;
    bars.connect(app,1000);
    assert(app.requests==1 && bars.percent(0)==0 && bars.percent(1)<0);
    app.brake_available=true;
    bars.connect(app,3000);
    assert(app.requests==2 && bars.percent(1)==0);
    app.send("driving.acceleratorPedal",uR"({"position":94,"acceleratorPedal":{"ecoPosition":99,"position":32.5}})");
    app.send("driving.brakeContact",uR"({"brakeContact":6.25,"other":"温度"})");
    bars.connect(app,60000);
    assert(draws==4);
    assert(app.requests==2 && bars.percent(0)==32.5 && bars.percent(1)==6.25);
    const char16_t* invalid[]={u"{}",uR"({"brakeContact":true})",uR"({"brakeContact":-1})",
        uR"({"brakeContact":101})",uR"({"brakeContact":23,"error":401})",
        uR"({"brakeContact":12,"brakeContact":22})",uR"({"brakeContact":4}x)"};
    for(auto json:invalid) {
        app.send("driving.brakeContact",json);
        assert(bars.percent(1)<0 && bars.percent(0)==32.5);
    }
    app.send("driving.brakeContact",uR"({"brakeContact":1})");
    assert(bars.percent(1)==1);
    bars.disconnect(app);
    assert(app.handlers.empty() && bars.percent(0)<0 && bars.percent(1)<0);
    app.deliver_initial=false;
    bars.connect(app,60001);
    assert(app.requests==4 && bars.percent(0)<0 && bars.percent(1)<0);
    app.send("driving.brakeContact",uR"({"brakeContact":100})");
    assert(bars.percent(1)==100);
}
