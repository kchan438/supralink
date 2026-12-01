#include <assert.h>
#include "tire_editor.h"

int main() {
    using namespace tires;
    char dir[] = "/tmp/supralink-editor-XXXXXX";
    assert(mkdtemp(dir));
    char path[256];
    snprintf(path, sizeof path, "%s/prefs", dir);
    Settings settings = defaults();
    char summary[64];
    temperatureSummary(summary,sizeof summary,settings);
    assert(!strcmp(summary,"Cold <95  Warm 95+  Hot 140+ F"));
    settings.mode=Warmed;
    pressureSummary(summary,sizeof summary,settings,0);
    assert(!strcmp(summary,"Warmed up PSI: unset"));
    pressureSummary(summary,sizeof summary,settings,0,FrontLow);
    assert(!strcmp(summary,"Warmed up: Low 30.0 PSI (unset)"));
    settings.ranges[1][0].high=1000;
    pressureSummary(summary,sizeof summary,settings,0);
    assert(!strcmp(summary,"Warmed up PSI: -- to 100.0"));
    pressureSummary(summary,sizeof summary,settings,0,FrontLow);
    assert(!strcmp(summary,"Warmed up: Low 99.9 PSI (unset)"));
    settings=defaults();
    Editor editor;
    assert(editor.turn(settings, WarmStart, 96));
    assert(editor.preview(settings).warmF == 96 && settings.warmF == 95);
    editor.cancel();
    assert(editor.confirm(path, settings, WarmStart) && access(path, F_OK) != 0);
    assert(editor.turn(settings, WarmStart, 175));
    assert(editor.preview(settings).warmF == 139);
    assert(!editor.confirm("/nonexistent/supralink/prefs", settings, WarmStart));
    assert(settings.warmF == 95 && editor.preview(settings).warmF == 95);
    assert(editor.turn(settings, HotStart, 138));
    assert(editor.confirm(path, settings, HotStart) && load(path).hotF == 138);
    assert(!editor.turn(settings, FrontLow, 300));
    settings.mode = Cold;
    // Back alone must leave an unset axle untouched. An explicit press can
    // accept the displayed cursor even when the owner wants exactly 30.0 PSI.
    assert(gaugeValue(settings, RearLow) == 300);
    editor.cancel();
    assert(!load(path).ranges[0][1].low);
    assert(editor.confirm(path, settings, RearLow));
    assert(gaugeValue(settings, RearHigh) == 301);
    assert(editor.confirm(path, settings, RearHigh));
    const Settings saved = load(path);
    assert(saved.ranges[0][1].low == 300 && saved.ranges[0][1].high == 301);
    assert(editor.turn(settings, FrontLow, 312));
    assert(editor.confirm(path, settings, FrontLow));
    assert(settings.ranges[0][0].low == 312 && settings.ranges[0][0].high == 0);
    assert(editor.turn(settings, FrontHigh, 300));
    assert(editor.confirm(path, settings, FrontHigh));
    assert(settings.ranges[0][0].high == 313);
    assert(editor.turn(settings, RearLow, 340));
    editor.cancel();
    assert(load(path).ranges[0][1].low == 300);
    assert(unlink(path) == 0 && rmdir(dir) == 0);
}
