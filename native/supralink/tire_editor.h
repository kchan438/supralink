#ifndef SUPRALINK_TIRE_EDITOR_H
#define SUPRALINK_TIRE_EDITOR_H

#include "tire_settings.h"

namespace tires {
enum Field { WarmStart, HotStart, FrontLow, FrontHigh, RearLow, RearHigh, NoField };

// The native Back target is the menu's XML parent. ID6 can uncover a parent
// without sending the plugin another visibility(true) for that state.
inline unsigned menuParent(unsigned state) {
    switch(state%100) {
    case 1: return state-1; // Warm range -> Tire temperature
    case 3: return state-1; // Front axle -> Tire pressure
    case 4: return state-2; // Rear axle -> Tire pressure
    default: return 0;     // A dashboard owns the top-level editor.
    }
}

inline unsigned gaugeState(unsigned slot) {
    return 3200+slot/2+(slot>=4?1:0);
}

inline unsigned axleFor(Field field) { return (field - FrontLow) / 2; }
inline bool isLow(Field field) { return field == FrontLow || field == RearLow; }

inline int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

// The settings keep whole degrees F and tenths of a PSI. With Options > Units
// set to Metric the menu shows and turns whole degrees C and 0.05 bar steps.
inline int roundHalf(double v) { return int(v<0?v-.5:v+.5); }
inline int celsiusFromF(int f) { return roundHalf((f-32)/1.8); }
inline int fFromCelsius(int c) { return roundHalf(c*1.8+32); }
inline int centibarFromPsi10(int psi10) { return roundHalf(psi10/1.450377); }
inline int psi10FromCentibar(int centibar) { return roundHalf(centibar*1.450377); }
inline int shownTemperature(int f,bool metric) { return metric?celsiusFromF(f):f; }
// "2.35 bar" or "34.1 PSI" without the unit.
inline void pressureText(char *out,unsigned size,int psi10,bool metric) {
    if(metric) {
        const int cb=centibarFromPsi10(psi10);
        snprintf(out,size,"%d.%02d",cb/100,cb%100);
    } else snprintf(out,size,"%d.%d",psi10/10,psi10%10);
}

// Native RHMI labels use a narrow column and read BasicString<char> as
// single-byte text. Keep each complete summary on one line, including units.
// The three bands share two cutoffs, so they always meet without a gap or an
// overlap: Cold ends where Warm begins, and Warm ends where Hot begins.
inline void temperatureSummary(char *out,unsigned size,const Settings& s,bool metric=false) {
    const int warm=shownTemperature(s.warmF,metric), hot=shownTemperature(s.hotF,metric);
    const char *unit=metric?"C":"F";
    if(hot-1>warm)
        snprintf(out,size,"Cold <%d  Warm %d-%d  Hot %d+ %s",warm,warm,hot-1,hot,unit);
    else snprintf(out,size,"Cold <%d  Warm %d  Hot %d+ %s",warm,warm,hot,unit);
}

// raGaugeModel values use whole degrees F or tenths of a PSI. An unset pressure
// starts adjacent to its other limit, or at 30 PSI; the start is only a cursor.
inline int gaugeValue(const Settings& s, Field field) {
    if (field == WarmStart) return s.warmF;
    if (field == HotStart) return s.hotF;
    if (s.mode == Off) return 300;
    const Range& r = s.ranges[s.mode - 1][axleFor(field)];
    if (isLow(field))
        return r.low ? r.low : r.high ? r.high - 1 : 300;
    return r.high ? r.high : r.low ? r.low + 1 : 300;
}

class RotaryInput {
    // The XML initializes all eight independent controls at their midpoint.
    // Keep their last native position across edits, context changes and Back.
    int last[8];
public:
    RotaryInput() { for(unsigned i=0;i<8;++i) last[i]=32767; }
    bool observe(unsigned slot,int raw,int& detents) {
        if(slot>=8 || raw<0 || raw>65534) return false;
        detents=raw-last[slot];
        last[slot]=raw;
        return true;
    }
};

inline void pressureSummary(char *out,unsigned size,const Settings& s,unsigned axle,Field focus=NoField,
                            bool metric=false) {
    const char *unit=metric?"bar":"PSI";
    if(s.mode==Off || axle>1) {
        snprintf(out,size,"Pressure coloring: Off");
        return;
    }
    const Range& r=s.ranges[s.mode-1][axle];
    if(focus>=FrontLow && focus<=RearHigh && axleFor(focus)==axle && !(isLow(focus)?r.low:r.high)) {
        char cursor[16];
        pressureText(cursor,sizeof cursor,gaugeValue(s,focus),metric);
        snprintf(out,size,"%s: %s %s %s (unset)",modeName(s.mode),isLow(focus)?"Low":"High",cursor,unit);
        return;
    }
    if(!r.low && !r.high) {
        // Initial automatic focus does not always carry a component event.
        char cursor[16];
        pressureText(cursor,sizeof cursor,300,metric);
        snprintf(out,size,"%s %s: unset (dial %s)",modeName(s.mode),unit,cursor);
        return;
    }
    char lowDial[16], highDial[16], low[24], high[24];
    pressureText(lowDial,sizeof lowDial,gaugeValue(s,axle==0?FrontLow:RearLow),metric);
    pressureText(highDial,sizeof highDial,gaugeValue(s,axle==0?FrontHigh:RearHigh),metric);
    snprintf(low,sizeof low,r.low?"%s":"-- (%s)",lowDial);
    snprintf(high,sizeof high,r.high?"%s":"-- (%s)",highDial);
    snprintf(out,size,"%s %s: %s to %s",modeName(s.mode),unit,low,high);
}

inline bool commit(const char *path, Settings& current, const Settings& candidate) {
    if (!save(path, candidate)) return false;
    current = candidate;
    return true;
}

class Editor {
    Field active;
    int tentative;
public:
    Editor() : active(NoField), tentative(0) {}
    void cancel() { active = NoField; }
    bool editing(Field field) const { return active == field; }
    bool turn(const Settings& s, Field field, int value) {
        if (field == WarmStart) tentative = clamp(value, MinimumF, s.hotF - 1);
        else if (field == HotStart) tentative = clamp(value, s.warmF + 1, MaximumF);
        else {
            if (s.mode == Off || field < FrontLow || field > RearHigh) return false;
            const Range& r = s.ranges[s.mode - 1][axleFor(field)];
            if (isLow(field))
                tentative = clamp(value, 1, r.high ? r.high - 1 : MaximumPsi10 - 1);
            else
                tentative = clamp(value, r.low ? r.low + 1 : 2, MaximumPsi10);
        }
        active = field;
        return true;
    }
    // One detent is one displayed step: 1 degree F or C, 0.1 PSI or 0.05 bar.
    bool rotate(const Settings& settings,Field field,int detents,bool metric=false) {
        if(!detents) return true;
        int from=active==field?tentative:gaugeValue(settings,field);
        if(!metric) return turn(settings,field,from+detents);
        if(field==WarmStart || field==HotStart) {
            // Keep Warm at least one whole degree C wide, as it is in F.
            int c=celsiusFromF(from)+detents;
            if(field==WarmStart) { const int top=celsiusFromF(settings.hotF)-1; if(c>top) c=top; }
            else { const int bottom=celsiusFromF(settings.warmF)+1; if(c<bottom) c=bottom; }
            return turn(settings,field,fFromCelsius(c));
        }
        // Snap to the 0.05 bar grid first, so every value it shows is a step.
        const int grid=roundHalf(centibarFromPsi10(from)/5.)*5;
        return turn(settings,field,psi10FromCentibar(grid+5*detents));
    }
    Settings preview(const Settings& current) const {
        Settings result = current;
        if (active == WarmStart) result.warmF = tentative;
        else if (active == HotStart) result.hotF = tentative;
        else if (active != NoField && current.mode != Off) {
            Range& r = result.ranges[current.mode - 1][axleFor(active)];
            if (isLow(active)) r.low = tentative;
            else r.high = tentative;
        }
        return result;
    }
    bool confirm(const char *path, Settings& current, Field field) {
        if (active == NoField) {
            if (field < FrontLow || field > RearHigh || current.mode == Off) return true;
            const Range& r = current.ranges[current.mode - 1][axleFor(field)];
            if (isLow(field) ? r.low : r.high) return true;
            // A press also confirms an unset endpoint at its displayed cursor.
            turn(current, field, gaugeValue(current, field));
        }
        if (active != field) return false;
        Settings candidate = preview(current);
        cancel();
        return commit(path, current, candidate);
    }
};
}
#endif
