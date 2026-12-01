#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "tire_settings.h"

using namespace tires;

static void writeBytes(const char *path, const void *bytes, size_t length) {
    FILE *file = fopen(path, "wb");
    assert(file && fwrite(bytes, 1, length, file) == length);
    assert(fclose(file) == 0);
}

static void checkMigration(const char *path) {
    const struct { const char *id; int warmF, hotF; } cases[] = {
        {"michelin-pilot-super-sport", 95, 131},
        {"bridgestone-potenza-re-71rz", 86, 122},
        {"michelin-pilot-sport-4-s", 95, 140},
        {"unknown-tire", 95, 140},
        {"bridgestone-potenza-re-71rz\n", 95, 140}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        writeBytes(path, cases[i].id, strlen(cases[i].id));
        const Settings s = load(path);
        assert(s.warmF == cases[i].warmF && s.hotF == cases[i].hotF);
        assert(s.mode == Off && s.ranges[0][0].low == 0 && s.ranges[1][1].high == 0);
    }
}

static void checkClassification(Settings s) {
    assert(temperatureBand(s, true, 34.999) == 1);
    assert(temperatureBand(s, true, 35) == 2);
    assert(temperatureBand(s, true, 59.999) == 2);
    assert(temperatureBand(s, true, 60) == 4);
    assert(temperatureBand(s, false, 60) == 0);
    assert(temperatureBand(s, true, NAN) == 0);
    assert(pressureBand(s, 0, true, 31) == 5);
    s.mode = Cold;
    s.ranges[0][0].low = 315;
    s.ranges[0][0].high = 335;
    s.ranges[0][1].high = 305;
    for (unsigned wheel = 0; wheel < 2; ++wheel) {
        assert(pressureBand(s, wheel, true, 31.4999) == 1);
        assert(pressureBand(s, wheel, true, 31.5) == 2);
        assert(pressureBand(s, wheel, true, 33.5) == 2);
        assert(pressureBand(s, wheel, true, 33.501) == 4);
    }
    assert(pressureBand(s, 2, true, 32) == 5);
    s.ranges[0][1].low = 290;
    assert(pressureBand(s, 2, true, 29) == 2);
    assert(pressureBand(s, 3, true, 32) == 4);
    assert(pressureBand(s, 3, false, 32) == 0);
    s.mode = Warmed;
    assert(pressureBand(s, 3, true, 32) == 5);
    assert(pressureBand(s, 4, true, 32) == 0);
    assert(pressureBand(s, 0, true, INFINITY) == 0);
}

static void checkPersistence(const char *path, const char *dir) {
    Settings s = load(path);
    s.warmF = -4;
    s.hotF = 103;
    s.mode = Warmed;
    s.ranges[0][0].low = 320;
    s.ranges[0][1].high = 360;
    s.ranges[1][0].low = 331;
    s.ranges[1][0].high = 342;
    assert(valid(s) && save(path, s));
    const Settings actual = load(path);
    assert(actual.warmF == -4 && actual.hotF == 103 && actual.mode == Warmed);
    for (unsigned m = 0; m < 2; ++m)
        for (unsigned axle = 0; axle < 2; ++axle) {
            assert(actual.ranges[m][axle].low == s.ranges[m][axle].low);
            assert(actual.ranges[m][axle].high == s.ranges[m][axle].high);
        }
    Settings bad = s;
    bad.hotF = s.warmF;
    assert(!save(path, bad) && load(path).hotF == 103);
    bad = s;
    bad.ranges[1][0].high = s.ranges[1][0].low;
    assert(!save(path, bad) && load(path).ranges[1][0].high == 342);
    bad = s;
    bad.ranges[1][1].high = 1;
    assert(!valid(bad));
    bad.ranges[1][1].high = 0;
    bad.ranges[1][1].low = MaximumPsi10;
    assert(!valid(bad));
    char blocked[512];
    snprintf(blocked, sizeof blocked, "%s/directory", dir);
    assert(mkdir(blocked, 0700) == 0);
    assert(!save(blocked, s)); // The final rename cannot replace a directory.
    assert(rmdir(blocked) == 0);
    FILE *file = fopen(path, "rb");
    char data[256];
    assert(file);
    size_t n = fread(data, 1, sizeof data - 1, file);
    assert(n > 1 && n < sizeof data - 1 && fclose(file) == 0);
    writeBytes(path, data, n - 1);
    assert(load(path).warmF == 95);
    data[n] = '!';
    writeBytes(path, data, n + 1);
    assert(load(path).warmF == 95);
    data[0] = '!';
    writeBytes(path, data, n);
    assert(load(path).warmF == 95);
}

int main() {
    char dir[] = "/tmp/supralink-tires-XXXXXX";
    assert(mkdtemp(dir));
    char path[256];
    snprintf(path, sizeof path, "%s/prefs", dir);
    Settings fresh = load(path);
    assert(fresh.warmF == 95 && fresh.hotF == 140 && fresh.mode == Off);
    checkClassification(fresh);
    checkMigration(path);
    checkPersistence(path, dir);
    assert(unlink(path) == 0 && rmdir(dir) == 0); // No abandoned staging files.
    puts("Manual tire settings, migration, persistence and colors passed.");
}
