#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "value_display.h"

// Show STALE and Color coding > Colored values persist in one file. A missing,
// short, long or out-of-range file reads as the default, both on.
static void write_bytes(const char* path,const void* data,size_t size) {
    FILE* f=fopen(path,"wb");
    assert(f && fwrite(data,1,size,f)==size && !fclose(f));
}

int main() {
    char dir[]="/tmp/supralink-value-display-XXXXXX";
    assert(mkdtemp(dir));
    char path[128], temporary[128];
    snprintf(path,sizeof path,"%s/value-display",dir);
    snprintf(temporary,sizeof temporary,"%s/value-display.tmp",dir);

    assert(valuedisplay::current()==valuedisplay::Default && valuedisplay::Default==valuedisplay::ALL);
    assert(valuedisplay::showStale() && valuedisplay::colored());
    assert(valuedisplay::load(path)==valuedisplay::Default);   // no file yet
    for(unsigned flags=0;flags<=valuedisplay::ALL;++flags) {
        assert(valuedisplay::save(path,temporary,flags));
        assert(valuedisplay::load(path)==flags);
        assert(access(temporary,F_OK)!=0);
    }
    assert(!valuedisplay::save(path,temporary,valuedisplay::ALL+1));
    assert(valuedisplay::load(path)==valuedisplay::ALL);       // a refused save keeps the file

    const unsigned outOfRange=4;
    write_bytes(path,&outOfRange,sizeof outOfRange);
    assert(valuedisplay::load(path)==valuedisplay::Default);
    const unsigned char shortFile[2]={0,0};
    write_bytes(path,shortFile,sizeof shortFile);
    assert(valuedisplay::load(path)==valuedisplay::Default);
    const unsigned longFile[2]={0,0};
    write_bytes(path,longFile,sizeof longFile);
    assert(valuedisplay::load(path)==valuedisplay::Default);

    // Colored values off draws every number white; no reading stays grey.
    for(int band=0;band<=5;++band) assert(valuedisplay::band(band)==band);
    valuedisplay::current()=valuedisplay::ShowStale;
    assert(valuedisplay::showStale() && !valuedisplay::colored());
    assert(valuedisplay::band(0)==0);
    for(int band=1;band<=5;++band) assert(valuedisplay::band(band)==5);
    valuedisplay::current()=valuedisplay::ColoredValues;
    assert(!valuedisplay::showStale() && valuedisplay::colored() && valuedisplay::band(4)==4);

    unlink(path);
    rmdir(dir);
    puts("PASS: Show STALE and Colored values persist and pick the colour of a number");
    return 0;
}
