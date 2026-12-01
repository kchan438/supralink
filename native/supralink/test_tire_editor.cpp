#include <assert.h>
#include "tire_editor.h"

int main() {
    using namespace tires;
    char dir[] = "/tmp/supralink-editor-XXXXXX";
    assert(mkdtemp(dir));
    char path[256];
    snprintf(path, sizeof path, "%s/prefs", dir);
    Settings settings = defaults();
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
    assert(editor.turn(settings, FrontLow, 312));
    assert(editor.confirm(path, settings, FrontLow));
    assert(settings.ranges[0][0].low == 312 && settings.ranges[0][0].high == 0);
    assert(editor.turn(settings, FrontHigh, 300));
    assert(editor.confirm(path, settings, FrontHigh));
    assert(settings.ranges[0][0].high == 313);
    assert(editor.turn(settings, RearLow, 340));
    editor.cancel();
    assert(editor.confirm(path, settings, RearLow));
    assert(!settings.ranges[0][1].low);
    assert(unlink(path) == 0 && rmdir(dir) == 0);
}
