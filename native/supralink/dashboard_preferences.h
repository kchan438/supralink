#ifndef SUPRALINK_DASHBOARD_PREFERENCES_H
#define SUPRALINK_DASHBOARD_PREFERENCES_H
#include "guest_io.h"

struct DashboardPreferences {
    enum Connection { Automatic, MostOnly, EnetOnly };
    enum Toggle { ShiftLights = 1u, Fullscreen = 1u << 11, AlertFlashDisabled = 1u << 15 };
    enum { MetricPressure = 1u << 12, ConnectionShift=13, ConnectionMask=3u << ConnectionShift };
    // Preserve both versions of the on-disk record, including the legacy calibration.
    unsigned bits;
    int legacyTravel[2];

    DashboardPreferences():bits(ShiftLights | AlertFlashDisabled),legacyTravel() {}
    bool shiftLights() const { return (bits & ShiftLights)!=0; }
    bool alertFlashEnabled() const { return (bits & AlertFlashDisabled)==0; }
    bool fullscreen() const { return (bits & Fullscreen)!=0; }
    bool metric() const { return (bits & MetricPressure)!=0; }
    Connection connection() const { return static_cast<Connection>((bits & ConnectionMask) >> ConnectionShift); }
    void setConnection(Connection mode) {
        bits=(bits & ~ConnectionMask) | (unsigned(mode)<<ConnectionShift);
    }
    void setMetric(bool enabled) {
        const unsigned units=MetricPressure | 0x7feu; // temperature bits 1 through 10
        if(enabled) bits|=units; else bits&=~units;
    }
    bool showFullscreen(bool visible,bool focused) const { return fullscreen() && visible && focused; }

#if __STDC_HOSTED__
    typedef FILE File;
#else
    typedef void File;
#endif
    void load(const char* path) {
        File* f=fopen(path,"rb");
        if(!f) return;
        DashboardPreferences record;
        unsigned n=fread(&record,1,sizeof record,f);
        char extra;
        const unsigned storedConnection=(record.bits & ~AlertFlashDisabled) >> ConnectionShift;
        if((n==sizeof bits || n==sizeof record) && !fread(&extra,1,1,f) && storedConnection<=EnetOnly)
            *this=record;
        fclose(f);
    }
    bool save(const char* path,const char* temporary) const {
        File* f=fopen(temporary,"wb");
        if(!f) return false;
        bool written=fwrite(this,sizeof *this,1,f)==1;
        return fclose(f)==0 && written && rename(temporary,path)==0;
    }
    bool toggle(Toggle flag,const char* path,const char* temporary) {
        DashboardPreferences next=*this;
        next.bits^=flag;
        if(!next.save(path,temporary)) return false;
        *this=next;
        return true;
    }
};
#endif
