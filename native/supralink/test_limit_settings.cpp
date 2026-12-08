#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "limit_settings.h"

using namespace warnings;

static void writeBytes(const char *path,const void *bytes,size_t length) {
    FILE *file=fopen(path,"wb");
    assert(file && fwrite(bytes,1,length,file)==length);
    assert(fclose(file)==0);
}

static bool same(const limits::Settings& a,const limits::Settings& b) {
    for(unsigned f=0;f<FIELDS;++f) if(get(a,f)!=get(b,f)) return false;
    return true;
}

static void checkDefaults() {
    const limits::Settings d=limits::defaults();
    assert(valid(d));
    assert(get(d,OilHot)==1250 && get(d,CoolantHot)==1150 && get(d,GearboxHot)==1200);
    assert(get(d,IntakeCaution)==500 && get(d,IntakeCritical)==656);
    assert(get(d,OilReserve)==50 && get(d,KnockCaution)==30 && get(d,KnockCritical)==60);
    limits::Settings s=d;
    set(s,KnockCaution,60);
    assert(!valid(s)); // caution must stay below critical
    s=d;
    set(s,OilHot,1510);
    assert(!valid(s));
}

static void checkTurns() {
    const limits::Settings d=limits::defaults();
    // Celsius: one degree per detent, clamped to the range.
    assert(turn(d,OilHot,1250,1,false)==1260);
    assert(turn(d,OilHot,1250,-3,false)==1220);
    assert(turn(d,OilHot,1250,40,false)==1500);
    // Fahrenheit: whole displayed degrees, which return to the same value.
    const int up=turn(d,OilHot,1250,1,true);
    assert(up==1256);
    assert(turn(d,OilHot,up,-1,true)==1250);
    // PSI and ignition angle move in halves.
    assert(turn(d,OilReserve,50,1,false)==55 && turn(d,OilReserve,50,-20,false)==0);
    assert(turn(d,KnockCaution,30,1,true)==35);
    // Caution stays below critical, critical above caution.
    assert(turn(d,KnockCaution,30,20,false)==55);
    assert(turn(d,KnockCritical,60,-20,false)==35);
    assert(turn(d,IntakeCaution,500,30,false)==646);
    assert(turn(d,IntakeCritical,656,-30,false)==510);
}

static void checkDescriptions() {
    const limits::Settings d=limits::defaults();
    char text[64];
    describe(text,sizeof text,d,OilHot,false);
    assert(!strcmp(text,"Oil hot above 257 F"));
    describe(text,sizeof text,d,OilHot,true);
    assert(!strcmp(text,"Oil hot above 125 C"));
    describe(text,sizeof text,d,IntakeCritical,false);
    assert(!strcmp(text,"Intake critical above 150 F"));
    describe(text,sizeof text,d,OilReserve,false);
    assert(!strcmp(text,"Margin caution below 5.0 PSI"));
    describe(text,sizeof text,d,OilReserve,true);
    assert(!strcmp(text,"Margin caution below 0.34 bar"));
    describeValue(text,sizeof text,d,IntakeCaution,false);
    assert(!strcmp(text,"122 F"));
    describe(text,sizeof text,d,KnockCritical,true);
    assert(!strcmp(text,"Ignition critical at 6.0 deg"));
    // Single-byte text short enough for the Options label, also while editing.
    for(unsigned f=0;f<FIELDS;++f) for(int metric=0;metric<2;++metric) {
        describe(text,sizeof text,d,f,metric);
        assert(strlen(text)<=30);
        for(const char *c=text;*c;++c) assert((unsigned char)*c<128);
        char value[24], pending[64];
        describeValue(value,sizeof value,d,f,metric);
        snprintf(pending,sizeof pending,"New limit %s - press to save",value);
        assert(strlen(pending)<=36);
    }
}

static void checkPersistence(const char *path) {
    assert(same(load(path),limits::defaults())); // no file yet
    limits::Settings s=limits::defaults();
    set(s,OilHot,1300); set(s,IntakeCaution,450); set(s,KnockCritical,80);
    assert(save(path,s));
    assert(same(load(path),s));
    // A changed record, a foreign file or values out of range fall back whole.
    RecordV1 record;
    record.signature=SignatureV1;
    for(unsigned f=0;f<FIELDS;++f) record.values[f]=get(s,f);
    record.values[KnockCaution]=record.values[KnockCritical];
    writeBytes(path,&record,sizeof record);
    assert(same(load(path),limits::defaults()));
    record.values[KnockCaution]=30;
    record.signature=0x31455254;
    writeBytes(path,&record,sizeof record);
    assert(same(load(path),limits::defaults()));
    record.signature=SignatureV1;
    writeBytes(path,&record,sizeof record-1);
    assert(same(load(path),limits::defaults()));
    limits::Settings bad=s;
    set(bad,OilReserve,200);
    assert(!save(path,bad));
}

static void checkEditor(const char *path) {
    limits::Settings current=limits::defaults();
    assert(save(path,current));
    Editor editor;
    // A press without a turn changes nothing.
    assert(editor.confirm(path,current,OilHot) && same(current,limits::defaults()));
    assert(editor.rotate(current,OilHot,2,false) && editor.editing(OilHot));
    assert(get(editor.preview(current),OilHot)==1270 && get(current,OilHot)==1250);
    // Turning on continues from the value on screen.
    assert(editor.rotate(current,OilHot,1,false));
    assert(get(editor.preview(current),OilHot)==1280);
    // A press on another limit does not save this one.
    assert(!editor.confirm(path,current,CoolantHot) && get(current,OilHot)==1250);
    assert(editor.editing(OilHot));
    assert(editor.confirm(path,current,OilHot));
    assert(get(current,OilHot)==1280 && !editor.editing(OilHot));
    assert(same(load(path),current));
    // Cancel drops the turn.
    assert(editor.rotate(current,KnockCaution,1,false));
    editor.cancel();
    assert(same(editor.preview(current),current));
}

int main() {
    char dir[]="/tmp/supralink-limits-XXXXXX";
    assert(mkdtemp(dir));
    char path[256];
    snprintf(path,sizeof path,"%s/warning-limits",dir);
    checkDefaults();
    checkTurns();
    checkDescriptions();
    checkPersistence(path);
    checkEditor(path);
    assert(unlink(path)==0 && rmdir(dir)==0); // no abandoned staging files
    puts("PASS: warning limits keep caution below critical, turn in display units, persist whole and edit like the tire gauges");
}
