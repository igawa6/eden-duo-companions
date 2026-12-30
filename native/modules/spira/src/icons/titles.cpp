#include "splash.h"
#include "archive.h"
#include "surface.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

namespace spira::icons {
namespace {
// The opening animations store the illustration, lettering and rules as
// separate sprites. These are layout coordinates, all pixels come from
// the mounted game. A failed lookup discards the incomplete composition.
struct Rect {int x,y,w,h;};
struct Sheet {
    const char* file;
    unsigned entry,header;
    int width,height;
};
constexpr Sheet x[]={
    {"11776_19_0_0_512_512",11293,3173,2048,2048},
    {"13312_19_0_0_128_128",11297,3173,512,512},
    {"13376_19_0_0_128_128",11298,3173,512,512},
    {"13440_19_0_0_128_128",11299,3173,512,512},
    {"13504_19_0_0_128_128",11300,3173,512,512},
    {"13568_19_0_0_128_128",11301,3173,512,512}
};
constexpr Sheet x2[]={
    {"14720_19_0_0_256_256",24840,3173,1024,1024},
    {"14976_19_0_0_512_128",24775,3181,2048,512}
};

uint32_t word(const uint8_t* p){
    return p[0]|p[1]<<8|p[2]<<16|uint32_t(p[3])<<24;
}
Blob sprite(const Archive& data,const Sheet& s,bool sequel){
    std::string path=sequel?"ffx-2_data/gamedata/ps3data/magic/magic_0353/":
                            "ffx_data/gamedata/ps3data/magic/magic_0662/";
    path+=(s.entry==24775?"tex_us/nvn/":"tex/nvn/")+std::string(s.file)+".dds.phyre";
    auto bytes=data.member(s.entry,path.c_str());
    auto p=bytes.bytes.get();
    const unsigned size=s.width*s.height;
    if(!p||bytes.size!=s.header+size||std::memcmp(p,"RYHP",4)||
       std::memcmp(p+13,"NVN",3)||word(p+80)!=size||
       std::memcmp(p+s.header-42,"DXT5",4)||
       word(p+s.header-173)!=unsigned(s.width)||word(p+s.header-169)!=unsigned(s.height))return {};
    return bytes;
}

// Store premultiplied coverage. Filtering the layer after compositing all
// the strokes keeps dark letters sharp against both the wings and the sky.
void stamp(Photo& out,const Surface& s,int height,Rect src,Rect dest){
    for(int y=0;y<dest.h;y++){
        const int v=height-1-src.y-(2*y+1)*src.h/(2*dest.h);
        auto row=out.pixels.data()+(dest.y+y)*out.width+dest.x;
        for(int i=0;i<dest.w;i++){
            const auto p=s.pixel(src.x+(2*i+1)*src.w/(2*dest.w),v);
            const unsigned a=p>>24;
            if(!a)continue;
            if(a==255){row[i]=p;continue;}
            unsigned under=row[i];
            unsigned mixed=(a+(under>>24)*(255-a)/255)<<24;
            for(int shift:{0,8,16})
                mixed|=((((p>>shift)&255)*a+((under>>shift)&255)*(255-a)+127)/255)<<shift;
            row[i]=mixed;
        }
    }
}

struct Letter {char id;int sheet;Rect src;};
constexpr Letter lx[]={
    {'A',1,{74,48,99,254}}, {'F',1,{330,48,104,254}},
    {'I',2,{95,48,64,254}}, {'L',2,{332,48,96,254}},
    {'Y',3,{77,48,99,254}}, {'N',3,{328,48,105,254}},
    {'S',4,{83,45,91,260}}, {'T',4,{332,48,98,254}},
    {'X',5,{43,48,173,254}}
};
constexpr Letter ly[]={
    {'I',0,{19,4,33,180}}, {'L',0,{89,4,55,179}}, {'F',0,{184,3,60,180}},
    {'N',0,{279,3,61,181}}, {'T',0,{378,4,58,180}}, {'A',0,{467,3,61,181}},
    {'Y',0,{794,167,58,182}}, {'S',0,{800,354,52,182}},
    {'X',0,{866,178,138,269}}, {'-',0,{774,630,50,21}}, {'2',0,{864,462,105,272}}
};

template<size_t N>
void lettering(Photo& out,const Surface& surface,int height,int sheet,
               const Letter (&alphabet)[N],bool sequel){
    const char* name=sequel?"FINAL FANTASY X-2":"FINAL FANTASY X";
    int pos=sequel?15:186;
    const int end=sequel?899:911;
    const int baseline=sequel?490:352;
    int width=0;
    const auto advance=[&](char ch){
        if(ch==' ')return 28;
        for(const auto& l:alphabet)if(l.id==ch)
            return 13+(l.src.w*(sequel?126:123))/(sequel?180:254);
        return 0;
    };
    for(auto i=name;*i;i++)width+=advance(*i);
    const int span=end-pos,origin=pos;
    int pen=0;
    for(auto i=name;*i;i++){
        const int step=advance(*i);
        for(const auto& l:alphabet)if(l.id==*i&&l.sheet==sheet){
            const int tall=l.src.h*(sequel?126:123)/(sequel?180:254);
            const int top=baseline-tall+(*i=='S'?2:0)-(*i=='-'?58:0);
            const int right=origin+(pen+step-10)*span/width;
            stamp(out,surface,height,l.src,{pos,top,right-pos,tall});
        }
        pen+=step;
        pos=origin+pen*span/width;
    }
    // The fine underline is a separate rule in the title animation.
    if(!sheet)for(int j=baseline+6;j<=baseline+15;j++)
        std::fill(out.pixels.begin()+j*out.width+origin,out.pixels.begin()+j*out.width+end-5,
                  j==baseline+6||j==baseline+15?0xffffffffu:0xff000000u);
}
} // namespace

bool title_art(const EdenDsmodHostApi& host,bool sequel,Photo& out){
    Archive data(host,sequel?"aoc:data/FFX2_Data.vbf":"data/FFX_Data.vbf");
    Photo local;
    local.resize(920,604);
    for(int k=0;k<(sequel?2:6);++k){
        const auto& sheet=sequel?x2[k]:x[k];
        auto source=sprite(data,sheet,sequel);
        if(!source.bytes)return false;
        Surface pixels(source.bytes.get()+sheet.header,source.size-sheet.header,
                       sheet.width,sheet.height,Format::BC3,16);
        if(!pixels)return false;
        if(sequel){
            if(!k)stamp(local,pixels,1024,{0,207,760,814},{56,0,530,554});
            else stamp(local,pixels,512,{174,374,805,42},{0,556,920,48});
            lettering(local,pixels,sheet.height,k,ly,true);
        }else{
            if(!k)stamp(local,pixels,2048,{90,170,1854,1218},{0,0,920,604});
            lettering(local,pixels,sheet.height,k,lx,false);
        }
    }
    out=std::move(local);
    return true;
}
} // namespace spira::icons
