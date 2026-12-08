#ifndef SUPRALINK_HOME_PEAKS_H
#define SUPRALINK_HOME_PEAKS_H
#include "readout.h"
#include "value_limits.h"
extern "C" int uncompress(unsigned char*,unsigned long*,const unsigned char*,unsigned long);

// Drive peaks on the oil, coolant and gearbox bars on Home (Options > Peak
// markers). The bars are prerendered frames (resources.py). With a peak the
// plugin unpacks the current frame, draws a small pointer above the track at
// the tick column of the peak's own frame and sends that image, only when the
// frame or the column changes. Home keeps its 60 components.
namespace homepeaks {
enum { WIDTH=213, HEIGHT=20, ROW=WIDTH*4+1, BYTES=ROW*HEIGHT, FRAMES=44 };

inline unsigned steps(double v,double low,double high,unsigned count) {
    if(v<=low) return 0;
    if(v>=high) return count;
    return unsigned((v-low)*count/(high-low)+.5);
}
// Frame of a fluid temperature in Celsius: 1-10 cold, 11-33 normal, 34-43 hot.
inline unsigned frame(double c,double hot) {
    const unsigned band=limits::fluid(c,hot);
    return band==1?1+steps(c,limits::COLD_SCALE_C,limits::COLD_C,9):
           band==2?11+steps(c,limits::COLD_C,hot,22):34+steps(c,hot,hot+limits::HOT_SPAN_C,9);
}
// Centre column of the white tick in a frame, as resources.py draws it, or
// -1 for frame 0 (no reading).
inline int tick(unsigned f) {
    if(f==0 || f>=FRAMES) return -1;
    if(f<=10) { const int end=2+int(88*(f-1)+9)/18; return end<5?5:end; }
    if(f<=33) return 48+int(236*(f-11)+22)/44;
    return 168+int(84*(f-34)+9)/18;
}
// The pointer above the 12 px track (rows 4-15): rows 0-3, 7, 5, 3 and 1 px
// wide, in the grey of the pointers on the detail pages. It covers the top of
// the tick when the reading is at its peak.
inline void mark(unsigned char* rows,int cx) {
    for(int j=0;j<4;++j)
        for(int x=cx-3+j;x<=cx+3-j;++x) {
            if(x<0 || x>=WIDTH) continue;
            unsigned char* p=rows+j*ROW+1+4*x;
            p[0]=0xb7; p[1]=0xca; p[2]=0xd9; p[3]=255;
        }
}

// One bar as unfiltered RGBA rows, each with its PNG filter byte.
struct Bar {
    unsigned char rows[BYTES], png[BYTES+256];
    // A prerendered frame: signature, IHDR and the IDAT header (41 bytes),
    // the zlib stream, then the IDAT CRC and IEND (16 bytes).
    bool unpack(const unsigned char* sprite,unsigned length) {
        if(length<=57) return false;
        unsigned long size=BYTES;
        return !uncompress(rows,&size,sprite+41,length-57) && size==BYTES;
    }
    unsigned encode() {
        unsigned char header[13]={0};
        readout::word(header,WIDTH); readout::word(header+4,HEIGHT); header[8]=8; header[9]=6;
        static const unsigned char signature[]={137,80,78,71,13,10,26,10};
        memcpy(png,signature,8);
        unsigned char* p=readout::chunk(png+8,"IHDR",header,13);
        unsigned long capacity=sizeof png-(p-png)-24;
        if(compress2(p+8,&capacity,rows,BYTES,6)) return 0;
        p=readout::chunk(p,"IDAT",p+8,capacity);
        return readout::chunk(p,"IEND",0,0)-png;
    }
};
}
#endif
