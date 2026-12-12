// Host service for the two native CDS delegates.
#include <cassert>
#include <atomic>
#include <chrono>
#include <thread>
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
        assert(p.text=="driving.acceleratorPedal" || p.text=="driving.brakeContact" || p.text=="driving.acceleration" || p.text=="sensors.fuel");
        return brake_available || p.text!="driving.brakeContact";
    }
    void cdsAddPropertyChangedEventHandler(BasicString<char>& p,unsigned ms,const CdsHandler& h) {
        assert(ms==(p.text=="sensors.fuel"?1000u:50u) && !handlers.count(p.text)); handlers[p.text]=h;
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
#include "cds_fuel.h"

static uint64_t testTime;
static uint64_t clockMs() { return testTime; }

static void test_fuel() {
    bmw::PluginApp app;
    app.deliver_initial=false;
    CdsFuel tank(clockMs);
    testTime=100;
    tank.connect(app,testTime);
    assert(app.requests==1 && tank.litres(testTime)<0);
    const auto old=app.handlers.at("sensors.fuel");
    app.send("sensors.fuel",uR"({"fuel":{"range":500,"tanklevel":31.5,"reserve":0}})");
    assert(tank.litres(100)==31.5);
    tank.connect(app,10100);
    assert(app.requests==1 && tank.litres(10100)==31.5);
    // The simulated head unit supplies a stable value only on registration.
    tank.connect(app,20100);
    assert(app.requests==2 && app.handlers.at("sensors.fuel").m_obj!=old.m_obj);
    assert(tank.litres(20100)==31.5);
    app.deliver(old,uR"({"fuel":{"tanklevel":7}})");
    assert(tank.litres(20100)==31.5);
    testTime=20120;
    app.send("sensors.fuel",uR"({"fuel":{"tanklevel":31.5}})");
    assert(tank.litres(30101)==31.5);
    assert(tank.litres(50121)<0);
    testTime=52000;
    for(auto bad:{uR"({"fuel":{"tanklevel":255}})",uR"({"fuel":{"tanklevel":-1}})",
                  uR"({"fuel":{"tanklevel":9,"tanklevel":15}})",uR"({"tanklevel":51})",
                  uR"({"fuel":{"tanklevel":20},"error":1})",uR"({"fuel":{"range":500}})"}) {
        app.send("sensors.fuel",uR"({"fuel":{"tanklevel":0}})");
        assert(tank.litres(testTime)==0);
        app.send("sensors.fuel",bad);
        assert(tank.litres(testTime)<0);
    }
    app.send("sensors.fuel",uR"({"fuel":{"tanklevel":28}})");
    assert(tank.litres(testTime)==28);
    tank.disconnect(app);
    tank.connect(app,53000);
    app.deliver(old,uR"({"fuel":{"tanklevel":7}})");
    assert(tank.litres(53000)<0);
    tank.disconnect(app);
    assert(app.handlers.empty());
}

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
    const auto oldMotion=app.handlers.at("driving.acceleration");
    unsigned earlier=delivered;
    motion.disconnect(app);
    assert(app.handlers.empty() && !motion.accepts(earlier));
    motion.connect(app,100);
    delivered=0;
    bmw::PluginApp::deliver(oldMotion,json);
    assert(delivered==0); // An old callback cannot borrow the new registration token.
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

static void test_acceleration_teardown() {
    using Handler=bmw::PluginApp::CdsHandler;
    bmw::PluginApp app;
    struct Observer {
        std::atomic<unsigned> calls{0};
        std::atomic<bool> release{false},finished{false};
    } observer;
    Handler retained;
    {
        CdsAcceleration motion([](void *ctx,unsigned,const bmw::PluginApp::Wide&){
            Observer& o=*static_cast<Observer*>(ctx);
            if(o.calls.fetch_add(1)==0) {
                while(!o.release.load()) std::this_thread::yield();
                o.finished.store(true);
            }
        },&observer);
        motion.connect(app,10);
        retained=app.handlers.at("driving.acceleration");
        std::thread delivering([&]{ app.deliver(retained,u"{}"); });
        while(!observer.calls.load()) std::this_thread::yield();
        std::thread removing([&]{
            motion.disconnect(app);
            assert(observer.finished.load()); // owner is safe to destroy on return
        });
        // Wait for removal to reject new calls while the first is still active.
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        for(;;) {
            unsigned before=observer.calls.load();
            app.deliver(retained,u"{}");
            if(observer.calls.load()==before) break;
            assert(std::chrono::steady_clock::now()<deadline);
            std::this_thread::yield();
        }
        observer.release.store(true);
        delivering.join(); removing.join();
        // Destructor also retires an active registration independently.
        motion.connect(app,20);
        retained=app.handlers.at("driving.acceleration");
    }
    unsigned before=observer.calls.load();
    app.deliver(retained,u"{}");
    assert(observer.calls.load()==before);
}

int main() {
    test_fuel();
    test_acceleration();
    test_acceleration_teardown();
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
