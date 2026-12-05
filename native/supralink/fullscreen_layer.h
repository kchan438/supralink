#ifndef SUPRALINK_FULLSCREEN_LAYER_H
#define SUPRALINK_FULLSCREEN_LAYER_H

// T24081I's CID is composed by LayerManagerService. It identifies native
// Screen content by the window's decimal SCREEN_PROPERTY_ID_STRING.
namespace expanded {
// T24081I /opt/sys/bin/LayerManagerControl prints "native surface:" from
// the word at +0x58 of ilm_getPropertiesOfSurface's response (0x12b38c).
// The target client decodes its last 32-bit field at +112 (0x959c).
struct SurfaceProperties {
    double opacity;
    unsigned beforeHandle[20];
    unsigned nativeSurface;
    unsigned remaining[7];
};
typedef char CheckSurfaceHandle[__builtin_offsetof(SurfaceProperties,nativeSurface)==88 ? 1 : -1];
typedef char CheckSurfacePropertiesSize[sizeof(SurfaceProperties)==120 ? 1 : -1];

class DisplayLayer {
    enum { InvalidId=0xffffffffu, CidLayer=0x80000000u, FactorySurface=0x100u };
    void *library;
    unsigned surface;
    bool ownSession, ordered, attached;
    uint64_t registrationDeadline, nextCheck;
    int (*initialize)(), (*destroy)(), (*reserve)(unsigned*), (*remove)(unsigned), (*commit)();
    unsigned (*initialized)();
    int (*order)(unsigned,const unsigned*,int), (*detach)(unsigned,unsigned);
    int (*properties)(unsigned,SurfaceProperties*);
    int (*source)(unsigned,int,int,int,int), (*destination)(unsigned,int,int,int,int);
    int (*opacity)(unsigned,double), (*visibility)(unsigned,unsigned), (*getVisibility)(unsigned,unsigned*);
    int (*surfacesOnLayer)(unsigned,int*,unsigned**);
    int (*resolution)(unsigned,unsigned*,unsigned*);

    template<class F> bool bind(F &fn,const char *name) {
        fn=reinterpret_cast<F>(dlsym(library,name));
        return fn!=0;
    }
    bool expectedOrder(bool withDashboard) {
        int count=0;
        unsigned *ids=0;
        const bool found=!surfacesOnLayer(CidLayer,&count,&ids) && ids &&
            (withDashboard ? count==2 && ids[0]==surface && ids[1]==FactorySurface
                           : count==1 && ids[0]==FactorySurface);
        free(ids);
        return found;
    }
public:
    DisplayLayer():library(0),surface(InvalidId),ownSession(false),ordered(false),attached(false),
        registrationDeadline(0),nextCheck(0) {}
    bool open() {
        // Reuse the ILM client and C++ runtime already loaded by HmiMain3D.
        library=dlopen("/opt/sys/lib/libilmClient.gpp.so.1",2);
        if(!library || !bind(initialized,"ilm_isInitialized") || !bind(initialize,"ilm_init")
           || !bind(destroy,"ilm_destroy") || !bind(reserve,"ilm_surfaceInitialize")
           || !bind(remove,"ilm_surfaceRemove") || !bind(commit,"ilm_commitChanges")
           || !bind(order,"ilm_layerSetRenderOrder") || !bind(detach,"ilm_layerRemoveSurface")
           || !bind(properties,"ilm_getPropertiesOfSurface")
           || !bind(source,"ilm_surfaceSetSourceRectangle") || !bind(destination,"ilm_surfaceSetDestinationRectangle")
           || !bind(opacity,"ilm_surfaceSetOpacity") || !bind(visibility,"ilm_surfaceSetVisibility")
           || !bind(getVisibility,"ilm_surfaceGetVisibility") || !bind(surfacesOnLayer,"ilm_getSurfaceIDsOnLayer")
           || !bind(resolution,"ilm_getScreenResolution")) return false;
        trace_event("SupraLink fullscreen compositor client loaded\n");
        if(!initialized()) {
            if(initialize()) return false;
            ownSession=true;
        }
        trace_event("SupraLink fullscreen compositor session ready\n");
        if(!expectedOrder(false)) return false;
        unsigned allocated=InvalidId;
        if(reserve(&allocated) || allocated==InvalidId) return false;
        surface=allocated;
        trace_event("SupraLink fullscreen surface reserved\n");
        return true;
    }
    unsigned id() const { return surface; }
    bool panelSize(int size[2]) const {
        unsigned width=0,height=0;
        if(resolution(0,&width,&height) || width<800 || width>1920 || height<480 || height>720) return false;
        size[0]=int(width); size[1]=int(height);
        return true;
    }
    bool shown() const { return attached; }
    bool show(uint64_t now,int width,int height) {
        if(now<nextCheck) return true;
        unsigned visible=0;
        if(attached) {
            nextCheck=now+1000;
            return !getVisibility(surface,&visible) && visible && expectedOrder(true);
        }
        if(!registrationDeadline) registrationDeadline=now+1500;
        // Screen registration runs on LayerManagerService's own event loop.
        // Poll on later dashboard ticks, keeping RHMI live during the handoff.
        SurfaceProperties state={};
        if(properties(surface,&state) || !state.nativeSurface || state.nativeSurface==InvalidId) {
            nextCheck=now+50;
            return now<registrationDeadline;
        }
        const unsigned stack[]={surface,FactorySurface};
        if(!expectedOrder(false) || source(surface,0,0,width,height) || destination(surface,0,0,width,height)
           || opacity(surface,1.0) || !expectedOrder(false) || order(CidLayer,stack,2)) return false;
        ordered=true;
        if(visibility(surface,1) || commit() || getVisibility(surface,&visible) || !visible || !expectedOrder(true)) return false;
        attached=true;
        trace_event("SupraLink fullscreen surface visible\n");
        nextCheck=now+1000;
        return true;
    }
    void close() {
        if(surface!=InvalidId) {
            if(ordered) {
                // Commit the display handoff while both surfaces still exist.
                // On F32, removing the dashboard in that transaction leaves its last frame on the CID.
                const unsigned factory[]={FactorySurface};
                const int hideResult=visibility(surface,0);
                const bool factoryOrderSet=expectedOrder(true) && !order(CidLayer,factory,1);
                // Another app can take the foreground while the dashboard is open.
                const int detachResult=factoryOrderSet ? 0 : detach(CidLayer,surface);
                const int handoffResult=commit();
                if(hideResult || detachResult || handoffResult || (factoryOrderSet && !expectedOrder(false)))
                    trace_event("SupraLink fullscreen display handoff failed\n");
            }
            const int removeResult=remove(surface);
            const int commitResult=commit();
            if(removeResult || commitResult) trace_event("SupraLink fullscreen surface removal failed\n");
        }
        if(ownSession) destroy();
        if(library) dlclose(library);
        library=0;
        surface=InvalidId;
        ownSession=ordered=attached=false;
        registrationDeadline=nextCheck=0;
    }
};
}
#endif
