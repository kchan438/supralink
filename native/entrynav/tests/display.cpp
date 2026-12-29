#include "../display.h"
#include <assert.h>

int main() {
    CdsFallback cds;
    Label label;
    reading sample={100, 12.25};
    formatReading(label,gauges[0],sample,cds,100);
    assert(!strcmp(label,"12.2 psi") || !strcmp(label,"12.3 psi"));
    formatReading(label,gauges[0],sample,cds,99);
    assert(!strcmp(label,"--"));
    formatReading(label,gauges[0],sample,cds,800);
    assert(!strcmp(label,"--"));
    cds.apply(CdsFallback::ENGINE_RPM,"{\"RPMSpeed\":750}",200);
    formatReading(label,gauges[1],sample,cds,210);
    assert(!strcmp(label,"12 rpm"));
    formatReading(label,gauges[1],sample,cds,800);
    assert(!strcmp(label,"750 rpm (CDS)"));
    cds.apply(CdsFallback::ENGINE_RPM,"{\"RPMSpeed\":65535}",810);
    formatReading(label,gauges[1],sample,cds,810);
    assert(!strcmp(label,"--"));
    sample.stamp=0;
    cds.apply(CdsFallback::TEMPERATURE,"{\"engine\":86,\"oil\":0}",820);
    formatReading(label,gauges[4],sample,cds,820);
    assert(!strcmp(label,"--"));
    formatReading(label,gauges[5],sample,cds,820);
    assert(!strcmp(label,"86 C (CDS)"));
    cds.reset();
    formatReading(label,gauges[5],sample,cds,830);
    assert(!strcmp(label,"--"));
    puts("PASS: freshness, CDS fallback, sentinels and session reset");
}
