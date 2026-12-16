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
    assert(menuParent(3201)==3200 && menuParent(3202)==0);
    assert(gaugeState(4)==3203 && gaugeState(5)!=menuParent(3203));
    assert(gaugeState(0)==menuParent(3201) && gaugeState(2)!=menuParent(3201));
    assert(gaugeState(7)==3204 && menuParent(gaugeState(7))==3202);
    char summary[64];
    temperatureSummary(summary,sizeof summary,settings);
    assert(!strcmp(summary,"Cold <95  Warm 95-139  Hot 140+ F"));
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
    // The nested Warm screen and a restarted editor each use their own cursor.
    settings.warmF=86;
    assert(knob.observe(2,32766,steps) && editor.rotate(settings,WarmStart,steps));
    assert(editor.preview(settings).warmF==85);
    editor.cancel();
    assert(!knob.observe(8,32768,steps));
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
    // Options > Units > Metric: the same settings in whole degrees C and bar.
    {
        Settings m=defaults();
        char text[64];
        temperatureSummary(text,sizeof text,m,true);
        assert(!strcmp(text,"Cold <35  Warm 35-59  Hot 60+ C"));
        Editor metric;
        assert(metric.rotate(m,WarmStart,1,true) && metric.preview(m).warmF==97);
        temperatureSummary(text,sizeof text,metric.preview(m),true);
        assert(!strcmp(text,"Cold <36  Warm 36-59  Hot 60+ C"));
        assert(metric.rotate(m,WarmStart,1,true) && metric.preview(m).warmF==99);
        assert(metric.rotate(m,WarmStart,-2,true) && metric.preview(m).warmF==95);
        metric.cancel();
        // The bands meet: turning Cold up to Hot leaves Warm one degree wide.
        assert(metric.rotate(m,WarmStart,40,true) && celsiusFromF(metric.preview(m).warmF)==59);
        temperatureSummary(text,sizeof text,metric.preview(m),true);
        assert(!strcmp(text,"Cold <59  Warm 59  Hot 60+ C"));
        metric.cancel();
        assert(metric.rotate(m,HotStart,-40,true) && celsiusFromF(metric.preview(m).hotF)==36);
        metric.cancel();
        Editor f;
        assert(f.rotate(m,WarmStart,100) && f.preview(m).warmF==139);
        temperatureSummary(text,sizeof text,f.preview(m));
        assert(!strcmp(text,"Cold <139  Warm 139  Hot 140+ F"));
        // Every whole degree C maps back to itself.
        for(int c=-60;c<=200;++c) assert(celsiusFromF(fFromCelsius(c))==c);
        m.mode=Warmed;
        pressureSummary(text,sizeof text,m,0,NoField,true);
        assert(!strcmp(text,"Warmed up bar: unset (dial 2.07)"));
        pressureSummary(text,sizeof text,m,0,FrontLow,true);
        assert(!strcmp(text,"Warmed up: Low 2.07 bar (unset)"));
        m.ranges[1][0].low=300;
        // From the cursor 30.1 PSI (2.08 bar) one detent snaps to 2.10 and steps to 2.15 bar.
        assert(metric.rotate(m,FrontHigh,1,true) && metric.preview(m).ranges[1][0].high==312);
        assert(metric.rotate(m,FrontHigh,2,true));
        pressureSummary(text,sizeof text,metric.preview(m),0,NoField,true);
        assert(!strcmp(text,"Warmed up bar: 2.07 to 2.25"));
        // Every 0.05 bar step maps back to itself.
        for(int cb=5;cb<=685;cb+=5) assert(centibarFromPsi10(psi10FromCentibar(cb))==cb);
    }
    assert(unlink(path) == 0 && rmdir(dir) == 0);
}
