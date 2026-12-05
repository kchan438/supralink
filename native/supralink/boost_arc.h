#ifndef SUPRALINK_BOOST_ARC_H
#define SUPRALINK_BOOST_ARC_H
#include "readout.h"

namespace boost_arc {
enum { WIDTH=358, HEIGHT=337, STRIDE=WIDTH+1, CX=179, CY=168, RADIUS=153, OUTER=164, INNER=142 };
static const unsigned char palette[]={0,0,0, 0,169,250};
// sin(degrees) * 16384 for a quadrant. No trigonometry on the UI thread.
static const unsigned short sine[]={
    0,286,572,857,1143,1428,1713,1997,2280,2563,2845,3126,
    3406,3686,3964,4240,4516,4790,5063,5334,5604,5872,6138,6402,
    6664,6924,7182,7438,7692,7943,8192,8438,8682,8923,9162,9397,
    9630,9860,10087,10311,10531,10749,10963,11174,11381,11585,11786,11982,
    12176,12365,12551,12733,12911,13085,13255,13421,13583,13741,13894,14044,
    14189,14330,14466,14598,14726,14849,14968,15082,15191,15296,15396,15491,
    15582,15668,15749,15826,15897,15964,16026,16083,16135,16182,16225,16262,
    16294,16322,16344,16362,16374,16382,16384
};

struct Renderer {
    unsigned char raw[STRIDE*HEIGHT], png[STRIDE*HEIGHT+256];
private:
    short outerX[OUTER+1], innerX[OUTER+1];
    int lastDegree;
    static void span(unsigned char *row,int left,int right) {
        if(left<=right) memset(row+CX+left,1,right-left+1);
    }
    void cap(int x,int y) {
        static const unsigned char halfWidth[]={10,9,9,9,9,8,8,7,6,4,0};
        for(int dy=-10;dy<=10;++dy) {
            int width=halfWidth[dy<0?-dy:dy];
            memset(raw+(y+dy)*STRIDE+1+x-width,1,2*width+1);
        }
    }
public:
    Renderer():lastDegree(-2) {
        int outer=OUTER, inner=INNER;
        for(int y=0;y<=OUTER;++y) {
            while(outer*outer+y*y>OUTER*OUTER) --outer;
            while(inner>=0 && inner*inner+y*y>=INNER*INNER) --inner;
            outerX[y]=outer;
            innerX[y]=inner;
        }
    }
    bool render(int degree) {
        if(degree==lastDegree) return false;
        lastDegree=degree;
        memset(raw,0,sizeof raw);
        if(degree<0 || degree>270) return true;
        // Mirror the vacuum arc below the horizontal zero line. In either
        // half, intersect each annulus scanline with the endpoint ray.
        int sweep=degree<90?90-degree:degree-90;
        int quadrantAngle=sweep>90?180-sweep:sweep;
        int dx=sweep>90?sine[90-quadrantAngle]:-int(sine[90-quadrantAngle]);
        int dy=sine[quadrantAngle], side=degree<90?1:-1;
        if(sweep) {
            for(int y=0;y<=OUTER;++y) {
                int edge=outerX[y];
                int right=dy?y*dx/dy:edge;
                if(right>edge) right=edge;
                unsigned char *row=raw+(CY+side*y)*STRIDE+1;
                int hole=innerX[y];
                if(hole<0) span(row,-edge,right);
                else {
                    span(row,-edge,right< -hole-1?right:-hole-1);
                    span(row,hole+1,right);
                }
            }
        }
        cap(CX-RADIUS,CY);
        int endX=(RADIUS*dx+(dx<0?-8192:8192))/16384;
        int endY=(RADIUS*dy+8192)/16384;
        cap(CX+endX,CY+side*endY);
        return true;
    }
    unsigned encode() {
        static const unsigned char signature[]={137,80,78,71,13,10,26,10};
        unsigned char header[13]={0},alpha=0;
        readout::word(header,WIDTH); readout::word(header+4,HEIGHT);
        header[8]=8; header[9]=3;
        memcpy(png,signature,sizeof signature);
        unsigned char *p=readout::chunk(png+8,"IHDR",header,sizeof header);
        p=readout::chunk(p,"PLTE",palette,sizeof palette);
        p=readout::chunk(p,"tRNS",&alpha,1);
        unsigned long capacity=sizeof png-(p-png)-24;
        if(compress2(p+8,&capacity,raw,sizeof raw,1)) return 0;
        p=readout::chunk(p,"IDAT",p+8,capacity);
        return readout::chunk(p,"IEND",0,0)-png;
    }
};
}
#endif
