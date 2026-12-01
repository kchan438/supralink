#ifndef SUPRALINK_TIRE_SETTINGS_H
#define SUPRALINK_TIRE_SETTINGS_H

#include <stdint.h>
#include "guest_io.h"
#if __STDC_HOSTED__
#include <stdlib.h>
#include <string.h>
#else
extern "C" {
int mkstemp(char*), fsync(int), unlink(const char*);
int snprintf(char*,unsigned,const char*,...);
void *memcpy(void*,const void*,__SIZE_TYPE__);
}
#endif

namespace tires {
enum PressureMode { Off, Cold, Warmed };
enum { MinimumF = -76, MaximumF = 392, MaximumPsi10 = 1000 };
struct Range { int low, high; };
struct Settings {
    int warmF, hotF;
    PressureMode mode;
    Range ranges[2][2];
};

inline const char *modeName(PressureMode mode) {
    return mode == Cold ? "Cold" : mode == Warmed ? "Warmed up" : "Off";
}
inline bool valid(const Settings& s) {
    if (s.warmF < MinimumF || s.hotF > MaximumF || s.warmF >= s.hotF ||
        s.mode < Off || s.mode > Warmed) return false;
    for (unsigned m = 0; m < 2; ++m) {
        for (unsigned axle = 0; axle < 2; ++axle) {
            const Range& r = s.ranges[m][axle];
            // A bound can be saved first, provided the other still has room.
            if (r.low < 0 || r.low >= MaximumPsi10 || r.high < 0 ||
                r.high == 1 || r.high > MaximumPsi10 ||
                (r.high && r.low >= r.high)) return false;
        }
    }
    return true;
}

inline unsigned temperatureBand(const Settings& s, bool fresh, double celsius) {
    if (!fresh || !(celsius >= -60 && celsius <= 200)) return 0;
    if (celsius < (s.warmF - 32) / 1.8) return 1;
    return celsius < (s.hotF - 32) / 1.8 ? 2 : 4;
}

inline unsigned pressureBand(const Settings& s, unsigned corner, bool fresh, double psi) {
    if (!fresh || corner >= 4 || !(psi >= 0 && psi <= 100)) return 0;
    if (s.mode == Off) return 5;
    const Range& range = s.ranges[s.mode - 1][corner / 2];
    if (!range.low || !range.high) return 5;
    if (psi < range.low / 10.0) return 1;
    return psi > range.high / 10.0 ? 4 : 2;
}

// This local head-unit record consists only of 32-bit words. Validate the
// whole record before allowing any of its settings into the active display.
struct RecordV1 {
    uint32_t signature;
    int32_t warmF, hotF, mode;
    int32_t bounds[2][2][2];
};
static const uint32_t SignatureV1 = 0x31544c53; // "SLT1" in the little-endian file

inline Settings defaults() {
    Settings settings = {};
    settings.warmF = 95;
    settings.hotF = 140;
    return settings;
}

inline Settings decode(const char *bytes, unsigned count) {
    Settings settings = defaults();
    if (count == sizeof(RecordV1)) {
        RecordV1 record;
        memcpy(&record, bytes, sizeof record);
        if (record.signature != SignatureV1 || record.mode < Off || record.mode > Warmed)
            return settings;
        settings.warmF = record.warmF;
        settings.hotF = record.hotF;
        settings.mode = static_cast<PressureMode>(record.mode);
        for (unsigned m = 0; m < 2; ++m)
            for (unsigned axle = 0; axle < 2; ++axle) {
                settings.ranges[m][axle].low = record.bounds[m][axle][0];
                settings.ranges[m][axle].high = record.bounds[m][axle][1];
            }
        return valid(settings) ? settings : defaults();
    }
    // Older installations wrote exactly the preset ID, without a terminator.
    static const struct { const char *id; unsigned size; int warmF, hotF; } legacy[] = {
#define TIRE_PROFILE(i,id,name,normal,hot,cooldown) {id,sizeof(id)-1,normal*9/5+32,hot*9/5+32},
#include "tire_profiles.inc"
#undef TIRE_PROFILE
    };
    for (unsigned i = 0; i < sizeof legacy / sizeof legacy[0]; ++i) {
        if (count != legacy[i].size) continue;
        unsigned j = 0;
        while (j < count && bytes[j] == legacy[i].id[j]) ++j;
        if (j == count) {
            settings.warmF = legacy[i].warmF;
            settings.hotF = legacy[i].hotF;
            break;
        }
    }
    return settings;
}

inline Settings load(const char *path) {
    char bytes[96];
    int fd = open(path, 0); // O_RDONLY on QNX and the host
    if (fd < 0) return defaults();
    unsigned used = 0;
    int n = 0;
    while (used < sizeof bytes && (n = read(fd, bytes + used, sizeof bytes - used)) > 0)
        used += static_cast<unsigned>(n);
    bool ok = close(fd) == 0 && n == 0;
    return ok ? decode(bytes, used) : defaults();
}

inline bool save(const char *path, const Settings& settings) {
    if (!valid(settings)) return false;
    RecordV1 record;
    record.signature = SignatureV1;
    record.warmF = settings.warmF;
    record.hotF = settings.hotF;
    record.mode = settings.mode;
    for (unsigned m = 0; m < 2; ++m)
        for (unsigned axle = 0; axle < 2; ++axle) {
            record.bounds[m][axle][0] = settings.ranges[m][axle].low;
            record.bounds[m][axle][1] = settings.ranges[m][axle].high;
        }
    char temporary[512];
    int length = snprintf(temporary, sizeof temporary, "%s.XXXXXX", path);
    if (length < 0 || static_cast<unsigned>(length) >= sizeof temporary) return false;
    int fd = mkstemp(temporary);
    if (fd < 0) return false;
    const char *bytes = reinterpret_cast<const char*>(&record);
    unsigned used = 0;
    while (used < sizeof record) {
        int n = write(fd, bytes + used, sizeof record - used);
        if (n <= 0) break;
        used += static_cast<unsigned>(n);
    }
    bool flushed = used == sizeof record && fsync(fd) == 0;
    if (close(fd) == 0 && flushed && rename(temporary, path) == 0) return true;
    unlink(temporary);
    return false;
}
}
#endif
