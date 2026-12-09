// Replay collector pipe frames with an independent 33 ms display timer.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "reading_hold.h"

int main(int argc,char** argv) {
    assert(argc==4);
    unsigned page=std::atoi(argv[1]);
    const unsigned destination=std::atoi(argv[2]);
    const uint64_t switchAt=100000u+std::atoi(argv[3]);
    uint64_t tick=100000,acquired=0;
    ReadingHold hold;
    snapshot latest={},s;
    bool selected=false;
    while(std::fread(&s,sizeof s,1,stdin)==1) {
        while(tick<s.time) {
            if(!selected && tick>=switchAt) {
                hold.selectPage(destination,tick);
                page=destination;
                acquired&=page_channels(page);
                selected=true;
            }
            snapshot out=latest;
            const uint64_t stale=hold.display(out,tick);
            assert((out.valid & acquired)==acquired);
            // During an ordinary Overview visit the observed cadence
            // should keep all healthy values fresh between replies.
            if(page==OVERVIEW_PAGE && !selected) assert(!(stale & acquired));
            tick+=33;
        }
        if(s.page==page) {
            hold.observe(s);
            uint64_t monitored=page==OVERVIEW_PAGE ? page_channels(page) : BIT(PRESSURE);
            acquired|=s.valid & s.updated & monitored;
        } else {
            hold.observeOutgoing(s);
        }
        latest=s;
    }
    assert(selected && latest.page==destination && (acquired & BIT(PRESSURE)));
}
