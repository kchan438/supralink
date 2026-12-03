#ifndef SUPRALINK_READOUT_H
#define SUPRALINK_READOUT_H
extern "C" {
void *memcpy(void*,const void*,__SIZE_TYPE__);
void *memset(void*,int,__SIZE_TYPE__);
unsigned long crc32(unsigned long,const unsigned char*,unsigned);
int compress2(unsigned char*,unsigned long*,const unsigned char*,unsigned long,int);
}
namespace readout {
struct Row { unsigned width,height,align,face; };
struct Glyph { unsigned offset,width; };
#include "readout_atlas.inc"
static const char symbols[]="0123456789-.^FCPSI %OLDWARMEU";
static const unsigned colors[]={0x97aab4,0x00a9fa,0x00f53a,0xffc51b,0xff393e,0xfafafa};
static void word(unsigned char *p,unsigned v) {
    p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v;
}
static unsigned char *chunk(unsigned char *p,const char *name,const unsigned char *data,unsigned size) {
    word(p,size); memcpy(p+4,name,4);
    if(size && data!=p+8) memcpy(p+8,data,size);
    word(p+8+size,crc32(0,p+4,size+4));
    return p+12+size;
}
struct Renderer {
    unsigned char pixels[20000], png[21000];
    unsigned rasterize(unsigned index,const char *text,unsigned band) {
        const Row& row=rows[index];
        const unsigned stride=row.width+1, length=stride*row.height;
        if(length>sizeof pixels || band>=sizeof colors/sizeof colors[0]) return 0;
        unsigned glyph_ids[16], count=0, width=0;
        for(;*text;++text) {
            unsigned g=0;
            while(symbols[g] && symbols[g]!=*text) ++g;
            if(!symbols[g] || !glyphs[row.face][g].width || count>=16) return 0;
            glyph_ids[count++]=g;
            width+=glyphs[row.face][g].width;
        }
        if(width>row.width) return 0;
        unsigned x=(row.width-width)*row.align/2;
        memset(pixels,0,length);
        for(unsigned i=0;i<count;++i) {
            const Glyph& g=glyphs[row.face][glyph_ids[i]];
            for(unsigned y=0;y<row.height;++y)
                memcpy(pixels+y*stride+1+x,masks+g.offset+y*g.width,g.width);
            x+=g.width;
        }
        return length;
    }
    unsigned encode(unsigned index,unsigned length,unsigned band) {
        const Row& row=rows[index];
        // An indexed PNG uses the same antialiased font mask for every temperature color.
        unsigned char header[13]={0}, palette[768],alpha[256];
        word(header,row.width); word(header+4,row.height); header[8]=8; header[9]=3;
        unsigned color=colors[band];
        for(unsigned shade=0;shade<256;++shade) {
            alpha[shade]=shade;
            for(unsigned channel=0;channel<3;++channel)
                palette[shade*3+channel]=color>>(16-channel*8);
        }
        static const unsigned char signature[]={137,80,78,71,13,10,26,10};
        memcpy(png,signature,8);
        unsigned char *p=chunk(png+8,"IHDR",header,13);
        p=chunk(p,"PLTE",palette,sizeof palette);
        p=chunk(p,"tRNS",alpha,sizeof alpha);
        unsigned long capacity=sizeof png-(p-png)-24;
        if(compress2(p+8,&capacity,pixels,length,1)!=0) return 0;
        p=chunk(p,"IDAT",p+8,capacity);
        return chunk(p,"IEND",0,0)-png;
    }
    unsigned draw(unsigned index,const char *text,unsigned band) {
        const unsigned length=rasterize(index,text,band);
        return length?encode(index,length,band):0;
    }
};
}
#endif
