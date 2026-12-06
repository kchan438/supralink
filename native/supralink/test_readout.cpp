#include <cassert>
#include <cstdio>
#include <cstring>
#include "readout.h"
#include "dashboard_preferences.h"

int main() {
    readout::Renderer r;
    char rounded[]="-0.00", genuine[]="-0.01";
    assert(!strcmp(readout::unsignedZero(rounded),"0.00"));
    assert(!strcmp(readout::unsignedZero(genuine),"-0.01"));
    DashboardPreferences prefs;
    prefs.bits|=DashboardPreferences::Fullscreen;
    prefs.setMetric(true);
    assert(prefs.fullscreen() && prefs.metric() && (prefs.bits & 0x7fe)==0x7fe);
    prefs.setMetric(false);
    assert(prefs.fullscreen() && !prefs.metric() && !(prefs.bits & 0x7fe));
    for(unsigned i=0;i<16;++i) {
        assert(r.draw(i,"19.9",4,true));
        const readout::Row& row=readout::rows[i];
        unsigned ink=0;
        for(unsigned y=row.height-14;y<row.height;++y)
            for(unsigned x=0;x<row.width;++x) ink+=r.pixels[y*(row.width+1)+1+x]!=0;
        assert(ink>=100);
    }
    // The PSI context has its own caption, including an empty Off state.
    assert(sizeof readout::rows / sizeof readout::rows[0] == 20);
    const char* contexts[]={"","COLD PSI","WARMED UP PSI"};
    for (unsigned i=0;i<sizeof contexts/sizeof contexts[0];++i)
        assert(r.draw(19,contexts[i],5));
    const char* samples[]={"14.2","14.2","--","148^F","72^F","221^F","208^F","189^F",
        "35.0 PSI","113^F","35.3 PSI","140^F","35.6 PSI","122^F","35.9 PSI","158^F","99.9%","950.5","100%"};
    for(unsigned i=0;i<sizeof samples/sizeof samples[0];++i) {
        const readout::Row& row=readout::rows[i];
        for(unsigned band=0;band<6;++band) {
            assert(r.draw(i,samples[i],band)>0);
            // The first PLTE entry must match the color used by the fullscreen renderer.
            unsigned rgb=(unsigned(r.png[41])<<16)|(unsigned(r.png[42])<<8)|r.png[43];
            assert(rgb==readout::colors[band]);
            unsigned left=row.width,right=0;
            for(unsigned y=0;y<row.height;++y) {
                for(unsigned x=0;x<row.width;++x) {
                    if(r.pixels[y*(row.width+1)+x+1]<96) continue;
                    if(x<left) left=x;
                    if(x>right) right=x;
                }
            }
            assert(left<=right);
            int offset=(int)(left+right)-(int)(row.width-1);
            if(row.align==1) assert(offset>=-9 && offset<=9);
            else if(row.align==2) assert(right+6>=row.width);
            else assert(left<=6);
        }
    }
    assert(r.draw(0,"-14.7",5) && r.draw(5,"392^F",4));
    assert(r.draw(10,"-- PSI",0) && r.draw(11,"--^C",0));
    assert(r.draw(16,"",5) && r.draw(16,"--",5) && r.draw(16,"100.0%",4) && r.draw(18,"0%",1));
    assert(!r.draw(0,"?",0) && !r.draw(0,"0",6));
    std::puts("PASS: native PNG generation, value alignment, temperature bands and unavailable glyphs");
}
