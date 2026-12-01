#ifndef SUPRALINK_TIRE_EDITOR_H
#define SUPRALINK_TIRE_EDITOR_H

#include "tire_settings.h"

namespace tires {
enum Field { WarmStart, HotStart, FrontLow, FrontHigh, RearLow, RearHigh, NoField };

inline unsigned axleFor(Field field) { return (field - FrontLow) / 2; }
inline bool isLow(Field field) { return field == FrontLow || field == RearLow; }

inline int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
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
