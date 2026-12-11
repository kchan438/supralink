#ifndef SUPRALINK_STATS_SCREEN_H
#define SUPRALINK_STATS_SCREEN_H
// Head unit stats: the values and bars on the backplate from stats_art.py
// (artwork/page-5.png). The page repaints only when its View changes, at most
// once per sample.
namespace topics {
namespace statspage {
// Shared with stats_art.py; test_stats_art.py checks that they agree.
enum { ValueX=200, ValueW=190, BarX=400, BarW=156, BarH=14,
       ValueSize=21, RowPitch=34, SystemTop=52, StorageTop=212, GpuTop=328,
       CpuX=830, CpuW=130, MemoryX=980, MemoryW=156,
       WorkerTop=52, WorkerPitch=30,
       NetX=790, NetW=346, NetTop=228, NetPitch=32,
       CaptionBase=19, StatusRight=556, StatusBase=42 };
}
inline void Screen::paintStats(const hustats::View& v) {
    using namespace statspage;
    const int top=CaptionBase-baseRow(ValueSize);
    const int statusSize=15;
    label(StatusRight-measure(v.status,statusSize),StatusBase-baseRow(statusSize),statusSize,
          v.statusBand,v.status,StatusRight-ValueX,v.statusBand?16:12);
    const char* const system[]={v.cpu,v.memory,v.uptime};
    const unsigned char bars[]={v.cpuBar,v.memoryBar,hustats::NO_BAR};
    const unsigned char bands[]={v.cpuBand,v.memoryBand,0};
    for(int i=0;i<3;++i) {
        const int y=SystemTop+RowPitch*i;
        label(ValueX,y+top,ValueSize,0,system[i],ValueW);
        statsBar(y,bars[i],bands[i]);
    }
    label(ValueX,StorageTop+top,ValueSize,0,v.disk,ValueW);
    statsBar(StorageTop,v.diskBar,v.diskBand);
    label(ValueX,StorageTop+RowPitch+top,ValueSize,0,v.volume,BarX+BarW-ValueX);
    label(ValueX,GpuTop+top,ValueSize,0,v.gpu,BarX+BarW-ValueX);
    const int right=MemoryX+MemoryW;
    for(int w=0;w<hustats::WORKERS;++w) {
        const int y=WorkerTop+WorkerPitch*w+top;
        // "Not running" and other states without a size span both columns.
        if(v.space[w][0]) {
            label(CpuX,y,ValueSize,0,v.cpuShare[w],CpuW);
            label(MemoryX,y,ValueSize,0,v.space[w],MemoryW);
        } else label(CpuX,y,ValueSize,0,v.cpuShare[w],right-CpuX);
    }
    label(CpuX,WorkerTop+WorkerPitch*hustats::WORKERS+top,ValueSize,0,v.impact,right-CpuX);
    const char* const network[]={v.interfaces[0],v.interfaces[1],v.route,v.enet,v.link};
    for(int i=0;i<5;++i) label(NetX,NetTop+NetPitch*i+top,ValueSize,0,network[i],NetW);
}
// A filled bar on a track, aligned with the row's caption.
inline void Screen::statsBar(int row,unsigned char filled,unsigned char band) {
    using namespace statspage;
    if(filled==hustats::NO_BAR) return;
    const int y=row+6;
    pill(BarX,y,BarW,BarH,TRACK_INDEX);
    const int w=filled>=200?int(BarW):int(filled)*BarW/200;
    if(w>=4) pill(BarX,y,w,BarH,ink(band));
    else if(w>0) rect(BarX,y+2,w,BarH-4,ink(band));
}
}
#endif
