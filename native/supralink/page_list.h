#ifndef SUPRALINK_PAGE_LIST_H
#define SUPRALINK_PAGE_LIST_H
#include "dashboard.h"

// The footer's page list: the five dashboard pages, then the tuning page
// (MHD+, Bootmod3 or MG Flasher) when the installer turned it on (tuning_option.h) and
// Head unit stats when Options shows it. MHD_PAGE and the MHD list bit stand
// for the tuning page with either suite. Page numbers are fixed: button 350+page, focus event 2500+page
// and rotary selection 2480+page belong to a page wherever its tab sits.
namespace pagelist {
enum { MHD_PAGE=::MHD_PAGE, STATS_PAGE=MHD_PAGE+1, MAX_TABS=STATS_PAGE+1, BASE_TABS=LAST_PAGE+1 };
// The optional pages a list holds. The value also numbers the footer image
// set: 52000+10*list+slot (resources.py, stats_footer.py). Bootmod3 and MG
// Flasher replace the tuning page's own image: BM3_FOOTER or MG_FOOTER for six
// tabs, one more for seven.
enum { STATS=1, MHD=2, LISTS=4, BM3_FOOTER=52040, MG_FOOTER=52042 };
inline unsigned list(bool mhd,bool stats) { return (stats?unsigned(STATS):0u)|(mhd?unsigned(MHD):0u); }
inline bool shown(int page,unsigned list) {
    return page>=0 && (page<=LAST_PAGE || (page==MHD_PAGE && (list&MHD)) || (page==STATS_PAGE && (list&STATS)));
}
inline int tabs(unsigned list) { return BASE_TABS+((list&MHD)?1:0)+((list&STATS)?1:0); }
// The tab position of a shown page, counted from the left.
inline int slot(int page,unsigned list) { return page==STATS_PAGE && !(list&MHD)?int(MHD_PAGE):page; }
inline int last(unsigned list) { return (list&STATS)?int(STATS_PAGE):(list&MHD)?int(MHD_PAGE):int(LAST_PAGE); }
// The next shown page in a direction, or the page itself at either end.
inline int step(int page,int direction,unsigned list) {
    for(int p=page+direction;p>=0 && p<MAX_TABS;p+=direction)
        if(shown(p,list)) return p;
    return page;
}
// A selection the list no longer holds becomes the shown page before it.
inline int keep(int page,unsigned list) {
    if(page>=MAX_TABS) page=MAX_TABS-1;
    while(page>0 && !shown(page,list)) --page;
    return page<0?0:page;
}
}
#endif
