#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "shift_points.h"

using namespace shiftpoints;

static void writeBytes(const char *path,const void *bytes,size_t length) {
    FILE *file=fopen(path,"wb");
    assert(file && fwrite(bytes,1,length,file)==length);
    assert(fclose(file)==0);
}
static Settings make(int start,int red,int flash) {
    Settings s;
    s.start=start; s.red=red; s.flash=flash;
    return s;
}
static bool same(const Settings& a,const Settings& b) {
    return a.start==b.start && a.red==b.red && a.flash==b.flash;
}

static void checkFrames() {
    const Settings d=defaults();
    assert(d.start==4500 && d.red==6200 && d.flash==6500 && valid(d));
    // The first segment lights at the start and the strip is full just below
    // the red point. From there all segments are red, and from the flash they
    // blink red every 250 ms.
    assert(frame(d,4499,0)==0 && frame(d,4500,0)==1 && frame(d,4641,0)==1 && frame(d,4642,0)==2);
    assert(frame(d,5350,0)==7 && frame(d,6199,0)==12);
    assert(frame(d,6200,0)==13 && frame(d,6499,0)==13 && frame(d,6499,250)==13);
    assert(frame(d,6500,0)==14 && frame(d,6500,250)==13 && frame(d,7000,500)==14);
    // Red at the flash skips the steady red.
    const Settings direct=make(4500,6500,6500);
    assert(frame(direct,6499,0)==12 && frame(direct,6500,0)==14);
    // Moved shift points move the whole strip.
    const Settings early=make(3000,4200,4500);
    assert(frame(early,2999,0)==0 && frame(early,3000,0)==1 && frame(early,3600,0)==7);
    assert(frame(early,4199,0)==12 && frame(early,4200,0)==13 && frame(early,4500,0)==14);
    assert(frame(make(6500,7000,7500),6999,0)==12);
}

static void checkTurns() {
    const Settings d=defaults();
    assert(turn(d,Start,4500,3)==4800 && turn(d,Start,4500,-30)==2000);
    // Red stays at least 500 RPM above the start and at most at the flash.
    assert(turn(d,Start,4500,20)==5700 && turn(d,Red,6200,-30)==5000 && turn(d,Red,6200,10)==6500);
    assert(turn(d,Flash,6500,-30)==6200 && turn(d,Flash,6500,20)==7500);
    assert(turn(make(7000,7500,7500),Start,7000,-1)==6900);
    assert(valid(make(2000,2500,2500)) && valid(make(7000,7500,7500)) && valid(make(4500,6500,6500)));
    assert(!valid(make(4500,4900,6500)) && !valid(make(4550,6200,6500)) && !valid(make(1900,6200,6500)));
    assert(!valid(make(4500,6200,7600)) && !valid(make(4500,6600,6500)));
}

static void checkDescriptions() {
    char text[48];
    describe(text,sizeof text,defaults(),Start);
    assert(!strcmp(text,"Lights from 4,500 RPM"));
    describe(text,sizeof text,defaults(),Red);
    assert(!strcmp(text,"Red from 6,200 RPM"));
    describe(text,sizeof text,make(4500,6200,7000),Flash);
    assert(!strcmp(text,"Flash from 7,000 RPM"));
    describeValue(text,sizeof text,make(2000,6200,6500),Start);
    assert(!strcmp(text,"2,000 RPM"));
}

static void checkPersistence(const char *path) {
    assert(same(load(path),defaults()));   // no file yet
    const Settings s=make(3800,5900,6200);
    assert(save(path,s) && same(load(path),s));
    struct stat st;
    assert(stat(path,&st)==0 && st.st_size==int(sizeof(RecordV1)));
    // A foreign, short or inconsistent record falls back to the defaults.
    RecordV1 record;
    record.signature=0;
    record.values[Start]=3800; record.values[Red]=5900; record.values[Flash]=6200;
    writeBytes(path,&record,sizeof record);
    assert(same(load(path),defaults()));
    record.signature=SignatureV1;
    writeBytes(path,&record,sizeof record-sizeof record.values[Flash]);
    assert(same(load(path),defaults()));
    record.values[Red]=6300;
    writeBytes(path,&record,sizeof record);
    assert(same(load(path),defaults()));
    assert(!save(path,make(4500,4800,6500)));
}

static void checkEditor(const char *path) {
    Settings current=defaults();
    assert(save(path,current));
    Editor editor;
    // A press without a turn changes nothing.
    assert(editor.confirm(path,current,Start) && same(current,defaults()));
    assert(editor.rotate(current,Flash,5) && editor.editing(Flash));
    assert(editor.preview(current).flash==7000 && current.flash==6500);
    // Turning on continues from the value on screen.
    assert(editor.rotate(current,Flash,-2) && editor.preview(current).flash==6800);
    // A press on another field does not save this one.
    assert(!editor.confirm(path,current,Red) && current.flash==6500 && editor.editing(Flash));
    assert(editor.confirm(path,current,Flash));
    assert(current.flash==6800 && !editor.editing(Flash) && same(load(path),current));
    assert(editor.rotate(current,Red,-3) && editor.preview(current).red==5900 && current.red==6200);
    assert(editor.confirm(path,current,Red) && current.red==5900 && same(load(path),current));
    // Cancel drops the turn.
    assert(editor.rotate(current,Start,4));
    editor.cancel();
    assert(same(editor.preview(current),current));
}

int main() {
    char dir[]="/tmp/supralink-shift-points-XXXXXX";
    assert(mkdtemp(dir));
    char path[256];
    snprintf(path,sizeof path,"%s/shift-points",dir);
    checkFrames();
    checkTurns();
    checkDescriptions();
    checkPersistence(path);
    checkEditor(path);
    assert(unlink(path)==0 && rmdir(dir)==0); // no abandoned staging files
    puts("PASS: shift points light the first segment at the start, turn the strip red at the red point, flash from the flash point and persist whole");
}
