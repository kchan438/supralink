#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "bar_colors.h"

// Options > Color coding > Bar colors persists one mode in its own file. A missing, short,
// long or out-of-range file reads as the default, All zones.
static void write_bytes(const char* path,const void* data,size_t size) {
    FILE* f=fopen(path,"wb");
    assert(f && fwrite(data,1,size,f)==size && !fclose(f));
}

int main() {
    char dir[]="/tmp/supralink-bar-colors-XXXXXX";
    assert(mkdtemp(dir));
    char path[128], temporary[128];
    snprintf(path,sizeof path,"%s/bar-colors",dir);
    snprintf(temporary,sizeof temporary,"%s/bar-colors.tmp",dir);

    assert(barcolors::Default==barcolors::AllZones && barcolors::current()==barcolors::AllZones);
    assert(barcolors::load(path)==barcolors::AllZones);   // no file yet
    for(unsigned mode=0;mode<barcolors::MODES;++mode) {
        assert(barcolors::save(path,temporary,mode));
        assert(barcolors::load(path)==mode);
        assert(access(temporary,F_OK)!=0);
    }
    assert(!barcolors::save(path,temporary,barcolors::MODES));
    assert(barcolors::load(path)==barcolors::ActiveZone);  // a refused save keeps the file

    const unsigned outOfRange=7;
    write_bytes(path,&outOfRange,sizeof outOfRange);
    assert(barcolors::load(path)==barcolors::AllZones);
    const unsigned char shortFile[2]={1,0};
    write_bytes(path,shortFile,sizeof shortFile);
    assert(barcolors::load(path)==barcolors::AllZones);
    const unsigned longFile[2]={barcolors::Fill,0};
    write_bytes(path,longFile,sizeof longFile);
    assert(barcolors::load(path)==barcolors::AllZones);

    // Each mode has its own 44 Home frames.
    assert(barcolors::homeFrames(barcolors::Fill)==51400);
    assert(barcolors::homeFrames(barcolors::AllZones)==51450);
    assert(barcolors::homeFrames(barcolors::ActiveZone)==51500);

    unlink(path);
    rmdir(dir);
    puts("PASS: bar colors persist one valid mode and select their own Home frames");
    return 0;
}
