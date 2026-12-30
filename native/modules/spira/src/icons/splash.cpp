#include "splash.h"
#include "archive.h"
#include "surface.h"
#include <algorithm>
#include <cstring>
#include <utility>

namespace spira::icons {
bool splash(const EdenDsmodHostApi& host,Covers& result) {
    constexpr unsigned header=4974, atlas=header+4096*2048*4;
    constexpr const char* name="metamenu/gamedata/ps3data/menumetamenu/us/1080p/nvn/metamenusprites.ags.phyre";
    Archive data(host,"data/metamenu.vbf");
    auto read=[&](unsigned offset,unsigned n){return data.slice(14,name,atlas,offset,n);};
    const auto info=read(0,header);
    const auto* p=info.bytes.get();
    if(!p||std::memcmp(p,"RYHP",4)||std::memcmp(p+13,"NVN",3)||
       std::memcmp(p+4285,"back.dds",9)||std::memcmp(p+4745,"\0\x10\0\0\0\x08\0\0",8))return false;

    // The back is upside down. Leave out the collection's menu, embedded
    // wordmark and the sloped join between the two illustrations.
    constexpr struct {int x,y,w,h;} crop[]={{752,584,538,472},{864,0,736,524}};
    Covers found;
    for(int game=0;game<2;game++){
        auto r=crop[game];
        auto& photo=found[game];
        photo.resize(r.w,r.h);
        // Block-linear RGBA8 groups are 16 pixels across, 128 rows high.
        // Fetch just the groups under this crop, at most 368 KiB at once.
        int pitch=(r.w+15)&~15;
        for(int y=r.y&~127;y<r.y+r.h;y+=128){
            auto band=read(header+4*(4096*y+r.x*128),pitch*128*4);
            Surface view(band.bytes.get(),band.size,pitch,128,Format::RGBA8,16);
            if(!view)return false;
            for(int row=std::max(y,r.y);row<std::min(y+128,r.y+r.h);++row){
                auto* dst=photo.pixels.data()+(r.y+r.h-row-1)*r.w;
                for(int x=0;x<r.w;x++)dst[x]=view.pixel(x,row-y);
            }
        }
    }
    result=std::move(found);
    return true;
}
}
