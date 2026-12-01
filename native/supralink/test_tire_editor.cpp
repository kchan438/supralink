#include <assert.h>
#include "tire_editor.h"

int main() {
    using namespace tires;
    char dir[] = "/tmp/supralink-editor-XXXXXX";
    assert(mkdtemp(dir));
    char path[256];
    snprintf(path, sizeof path, "%s/prefs", dir);
    Settings settings = defaults();
    // ID6 reveals the parent after Back without a fresh parent-show event.
    // It can then send a final press from the child it just dismissed.
    assert(menuParent(3203)==3202 && menuParent(3204)==3202);
    assert(menuParent(3401)==3400 && menuParent(3402)==0);
    assert(gaugeState(4)==3203 && gaugeState(5)!=menuParent(3203));
    assert(gaugeState(0)==menuParent(3201) && gaugeState(2)!=menuParent(3201));
    assert(gaugeState(15)==3404 && menuParent(gaugeState(15))==3402);
    char summary[64];
    temperatureSummary(summary,sizeof summary,settings);
    assert(!strcmp(summary,"Cold <95  Warm 95+  Hot 140+ F"));
    settings.mode=Warmed;
    pressureSummary(summary,sizeof summary,settings,0);
    assert(!strcmp(summary,"Warmed up PSI: unset (dial 30.0)"));
    pressureSummary(summary,sizeof summary,settings,0,FrontLow);
    assert(!strcmp(summary,"Warmed up: Low 30.0 PSI (unset)"));
    settings.ranges[1][0].high=1000;
    pressureSummary(summary,sizeof summary,settings,0);
    assert(!strcmp(summary,"Warmed up PSI: -- (99.9) to 100.0"));
    pressureSummary(summary,sizeof summary,settings,0,FrontLow);
    assert(!strcmp(summary,"Warmed up: Low 99.9 PSI (unset)"));
    settings=defaults();
    Editor editor;
    // On F32, Back closes the state and delivers a late press at its last
    // native cursor. One detent on reopen must start at the saved threshold.
    RotaryInput knob;
    int steps;
    assert(knob.observe(0,32768,steps) && editor.rotate(settings,WarmStart,steps));
    assert(knob.observe(0,32769,steps) && editor.rotate(settings,WarmStart,steps));
    assert(editor.preview(settings).warmF==97);
    editor.cancel();
    assert(knob.observe(0,32769,steps) && !steps);
    assert(knob.observe(0,32770,steps) && editor.rotate(settings,WarmStart,steps));
    assert(editor.preview(settings).warmF==96);
    editor.cancel();
    // The nested Warm screen, the fullscreen screen, and a restarted editor
    // each use their own native cursor against the same migrated cutoff.
    settings.warmF=86;
    assert(knob.observe(2,32766,steps) && editor.rotate(settings,WarmStart,steps));
    assert(editor.preview(settings).warmF==85);
    editor.cancel();
    assert(knob.observe(8,32768,steps) && editor.rotate(settings,WarmStart,steps));
    assert(editor.preview(settings).warmF==87);
    editor.cancel();
    settings.mode=Cold;
    settings.ranges[0][0].low=300;
    assert(knob.observe(5,32768,steps) && editor.rotate(settings,FrontHigh,steps));
    assert(editor.preview(settings).ranges[0][0].high==302);
    editor.cancel();
    settings.mode=Warmed;
    settings.ranges[1][0].high=423;
    assert(knob.observe(5,32769,steps) && editor.rotate(settings,FrontHigh,steps));
    assert(editor.preview(settings).ranges[1][0].high==424);
    editor.cancel();
    settings=defaults();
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
    // An F32 press packet can carry a different native position from the
    // last change. Save the number shown, then count the next actual turn.
    settings = defaults();
    RotaryInput nextKnob;
    assert(nextKnob.observe(0,32768,steps) && editor.rotate(settings,WarmStart,steps));
    assert(nextKnob.observe(0,32769,steps) && steps==1);
    assert(editor.confirm(path,settings,WarmStart) && load(path).warmF==96);
    assert(nextKnob.observe(0,32770,steps) && editor.rotate(settings,WarmStart,steps));
    assert(editor.preview(settings).warmF==97);
    assert(unlink(path) == 0 && rmdir(dir) == 0);
}
