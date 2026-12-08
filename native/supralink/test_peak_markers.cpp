// Options > Peak markers: the stored setting and the pointer on the Home bars.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
extern "C" int uncompress(unsigned char*,unsigned long*,const unsigned char*,unsigned long);
#include "fullscreen.h"
#include "peak_markers.h"
#include "home_peaks.h"
#include "bar_colors.h"

static void write_bytes(const char* path,const void* data,size_t size) {
    FILE* f=fopen(path,"wb");
    assert(f && fwrite(data,1,size,f)==size && !fclose(f));
}

// One 32-bit word, 0 or 1; anything else reads as the default, on.
static void check_setting() {
    char dir[]="/tmp/supralink-peak-markers-XXXXXX";
    assert(mkdtemp(dir));
    char path[128], temporary[128];
    snprintf(path,sizeof path,"%s/peak-markers",dir);
    snprintf(temporary,sizeof temporary,"%s/peak-markers.tmp",dir);
    assert(peakmarkers::Default==1 && peakmarkers::shown());
    assert(peakmarkers::load(path)==1);                     // no file yet
    assert(peakmarkers::save(path,temporary,0) && peakmarkers::load(path)==0);
    assert(access(temporary,F_OK)!=0);
    assert(!peakmarkers::save(path,temporary,2));
    assert(peakmarkers::load(path)==0);                     // a refused save keeps the file
    assert(peakmarkers::save(path,temporary,1) && peakmarkers::load(path)==1);
    const unsigned outOfRange=2;
    write_bytes(path,&outOfRange,sizeof outOfRange);
    assert(peakmarkers::load(path)==1);
    const unsigned char shortFile[2]={0,0};
    write_bytes(path,shortFile,sizeof shortFile);
    assert(peakmarkers::load(path)==1);
    const unsigned longFile[2]={0,0};
    write_bytes(path,longFile,sizeof longFile);
    assert(peakmarkers::load(path)==1);
    unlink(path);
    rmdir(dir);
}

static bool unpack(homepeaks::Bar& bar,unsigned id) {
    const expanded::Sprite* s=expanded::findSprite(id);
    return s && s->w==homepeaks::WIDTH && s->h==homepeaks::HEIGHT &&
           bar.unpack(expanded::packed+s->offset,s->length);
}
static const unsigned char* pixel(const homepeaks::Bar& bar,int x,int y) {
    return bar.rows+y*homepeaks::ROW+1+4*x;
}
static bool white(const unsigned char* p) { return p[0]==250 && p[1]==250 && p[2]==250 && p[3]==255; }
static bool grey(const unsigned char* p) { return p[0]==0xb7 && p[1]==0xca && p[2]==0xd9 && p[3]==255; }

// The pointer sits at the tick column of the peak's frame, in every bar mode.
static void check_tick_columns() {
    static homepeaks::Bar bar;
    assert(homepeaks::tick(0)==-1 && homepeaks::tick(homepeaks::FRAMES)==-1);
    for(unsigned mode=0;mode<barcolors::MODES;++mode)
        for(unsigned f=1;f<homepeaks::FRAMES;++f) {
            assert(unpack(bar,barcolors::homeFrames(mode)+f));
            int first=-1,count=0;
            for(int x=0;x<homepeaks::WIDTH;++x)
                if(white(pixel(bar,x,10))) { if(first<0) first=x; ++count; }
            assert(count==3 && homepeaks::tick(f)==first+1);
        }
    // Frames by zone, as plugin.cpp picked them before.
    const double hot=120;
    assert(homepeaks::frame(limits::COLD_SCALE_C-5,hot)==1);
    assert(homepeaks::frame(limits::COLD_C-.01,hot)==10);
    assert(homepeaks::frame(limits::COLD_C,hot)==11);
    assert(homepeaks::frame(hot,hot)==33);
    assert(homepeaks::frame(hot+.01,hot)==34);
    assert(homepeaks::frame(hot+limits::HOT_SPAN_C+5,hot)==43);
}

// The marked frame: a 7-5-3-1 pointer above the track, the rest unchanged,
// encoded as an RGBA PNG that inflates back to the same rows.
static void check_marked_frame() {
    static homepeaks::Bar bar, plain;
    const unsigned id=barcolors::homeFrames(barcolors::AllZones)+20;
    const int cx=homepeaks::tick(30);
    assert(unpack(bar,id) && unpack(plain,id));
    homepeaks::mark(bar.rows,cx);
    for(int j=0;j<4;++j)
        for(int x=0;x<homepeaks::WIDTH;++x) {
            const bool inside=x>=cx-3+j && x<=cx+3-j;
            if(inside) assert(grey(pixel(bar,x,j)));
            else assert(!memcmp(pixel(bar,x,j),pixel(plain,x,j),4));
        }
    assert(!memcmp(bar.rows+4*homepeaks::ROW,plain.rows+4*homepeaks::ROW,(homepeaks::HEIGHT-4)*homepeaks::ROW));
    // Near the ends the pointer stays inside the image.
    homepeaks::mark(plain.rows,1);
    assert(grey(pixel(plain,0,0)) && grey(pixel(plain,4,0)));

    const unsigned size=bar.encode();
    assert(size>57 && !memcmp(bar.png+1,"PNG",3));
    const unsigned char* ihdr=bar.png+16;
    assert(ihdr[3]==homepeaks::WIDTH && ihdr[7]==homepeaks::HEIGHT && ihdr[8]==8 && ihdr[9]==6);
    static unsigned char back[homepeaks::BYTES];
    unsigned long length=sizeof back;
    assert(!uncompress(back,&length,bar.png+41,size-57) && length==homepeaks::BYTES);
    assert(!memcmp(back,bar.rows,homepeaks::BYTES));
}

int main() {
    check_setting();
    check_tick_columns();
    check_marked_frame();
    puts("PASS: Peak markers persist and mark the Home bars at the tick column of the peak");
    return 0;
}
