#pragma once
#include "scene.h"
#include "contacts.h"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace spira::atlas::field {
using Addr=std::uint64_t;
using Byte=std::uint8_t;

inline unsigned half(const Byte* p){return p[0]+(unsigned(p[1])<<8);}
inline unsigned word(const Byte* p){return half(p)|(half(p+2)<<16);}
inline Addr wide(const Byte* p){return word(p)|(Addr(word(p+4))<<32);}
inline float real(const Byte* p){
    auto bits=word(p);
    float f;
    std::memcpy(&f,&bits,sizeof f);
    return f;
}

struct Workers {
    const EdenDsmodHostApi& host;
    const Addr begin,end;
    const bool sequel;
    const Addr state;
    int count=0,player=-1;

    Workers(const EdenDsmodHostApi& h,Addr first,Addr last,bool x2)
        :host(h),begin(first),end(last),sequel(x2),
         state(first+(x2?0x38db5e50u:0x38c84038u)){}
    bool contains(Addr source,std::size_t n)const{
        auto inside=[&](Addr lo,Addr hi){return lo&&lo<=source&&source<hi&&n<=hi-source;};
        return n&&(inside(begin,end)||inside(low,high));
    }
    bool read(Addr source,void* out,std::size_t n)const{
        if(!host.read_memory||!out||!contains(source,n))return false;
        return host.read_memory(host.userdata,source,out,n);
    }
    Addr pointer(Addr source)const{
        Byte buf[8]{};
        return read(source,buf,sequel?8:4)?address(buf):0;
    }
    unsigned stride(int index)const{
        const auto* group=section(index);
        return group?group->size:0;
    }
    Addr row(int index)const{
        const auto* g=section(index);
        return g?g->base+g->size*unsigned(index-g->start):0;
    }
    bool open(){
        if(!begin||begin>=end||end>UINT64_MAX-(1ull<<32)||
           state<begin||state>=end||end-state<sizeof ctx)return false;
        if(host.get_heap_begin&&host.get_heap_end){
            auto l=host.get_heap_begin(host.userdata),h=host.get_heap_end(host.userdata);
            // HeapHigh includes up to 1 GiB of headroom beyond the
            // committed 4 GiB profile. Each actual read still goes through
            // read_memory and the host's mapped-range check.
            constexpr Addr reserve=(4ull+1)<<30;
            if(l&&h>l&&h-l<=reserve&&h<=UINT64_MAX-(1ull<<32)){
                low=l;high=h;
            }
        }
        if(!read(state,ctx,sizeof ctx)||!(ctx[0]&1)||!(ctx[2]&128))return false;
        if(!sequel){
            Byte ptrs[24];
            if(!read(begin+0x15c1c8,ptrs,sizeof ptrs))return false;
            bases[1]=wide(ptrs+8);
            bases[2]=wide(ptrs);
            bases[3]=wide(ptrs+16);
        }
        player=int(half(ctx+10));
        count=int(half(ctx+12));
        const int all=int(half(ctx+16));
        if(count<=0||count>512||count>all||all>2048||player>=count)return false;
        // The header counts the two middle groups in the opposite order
        // from their layout in memory. Skip the trailing script-only rows.
        const int b=int(half(ctx+22)),c=int(half(ctx+20)),d=int(half(ctx+24));
        int front=count-b-c-d;
        if(front<=0||player>=front)return false;
        int start=0;
        auto base=address(ctx+(sequel?32:28));
        auto append=[&](Group& q,int n,unsigned width){
            if(n&&!contains(base,unsigned(n)*width))return false;
            q={base,width,start,start+n};
            start+=n;base+=width*unsigned(n);
            return true;
        };
        if(!append(groups[0],front,sequel?0xdb0:0xbd8)||
           !append(groups[1],b,sequel?0x6f0:0x5cc)||
           !append(groups[2],c,sequel?0x750:0x62c)||
           !append(groups[3],d,sequel?0x3f0:0x360))return false;
        script=wide(ctx+(sequel?0x70:0x50));
        return contains(script,48);
    }
    bool unchanged() const {
        Byte check[sizeof ctx];
        if(!read(state,check,sizeof check)||!(check[0]&1)||!(check[2]&128))return false;
        return !std::memcmp(check+10,ctx+10,16)&&
            address(check+(sequel?32:28))==groups[0].base&&
            wide(check+(sequel?0x70:0x50))==script;
    }
    Addr root()const{return script;}
    Addr shape()const{
        // Include all group boundaries. The same script can install a
        // different worker layout at the very same table address.
        return half(ctx+12)|(Addr(half(ctx+20))<<16)|
               (Addr(half(ctx+22))<<32)|(Addr(half(ctx+24))<<48);
    }
    // Position is in field units. For a doorway represented by a segment
    // the in-game guide takes the midpoint instead of one of its ends.
    bool position(int id,Actor& out,float* heading=nullptr,bool guide=true,
                  bool stationary=false)const{
        auto base=row(id);
        if(!base)return false;
        const bool edge=section(id)==&groups[3];
        const unsigned xyz=sequel?(edge?0x388:0x6f0):(edge?0x2f8:0x5cc);
        if(stride(id)<xyz+60)return false;
        const unsigned name=sequel?0x5a:0x2e,flags=sequel?0x60:0x34,hide=sequel?0x110:0xd8;
        Byte data[0x114];
        if(!read(base,data,hide+4)||half(data+name)!=unsigned(id))return false;
        // A script can accept signals (bit 3) while its actor is moving
        // on the map. The guide checks bit 27. Interaction checks are
        // separate from displaying the player and scripted guide icons.
        const auto mask=word(data+flags);
        if(guide ? !(mask&(1u<<27)) : !contact_detail::enabled(mask,stationary))return false;
        if(!heading&&(word(data+hide)&0x80000000u))return false;
        Byte type;
        if(!read(address(data),&type,1)||type==4||edge!=(type==5||type==6))return false;
        if(!guide&&(type!=(stationary?3:1)||!(data[sequel?0xfb:0xc3]&1)))return false;
        const bool line=type==2||type==5;
        if(heading&&(line||type==3||type==6))return false;
        Byte coords[60];
        if(!read(base+xyz,coords,sizeof coords))return false;
        auto axis=[&](int offset){
            const auto v=real(coords+offset);
            return line?(v+real(coords+48+offset))*.5f:v;
        };
        const auto x=axis(0),z=axis(8);
        if(!std::isfinite(x)||!std::isfinite(z)||std::fabs(x)>1e6f||std::fabs(z)>1e6f)return false;
        if(heading){
            const float angle=real(coords+52);
            if(!std::isfinite(angle)||std::fabs(angle)>32)return false;
            *heading=angle;
        }
        out.id=id;out.x=x;out.z=z;out.stationary=stationary;
        return true;
    }
    void guide_points(Scene& scene)const{
        // Read only the markers active on the current event script. A
        // zero palette, storyline target or hidden worker is not a POI.
        auto relative=[&](unsigned from){
            Byte raw[4];
            if(from>(8u<<20)||!read(script+from,raw,4))return 0u;
            const auto off=word(raw);
            return off>=16&&off<(8u<<20)&&!(off&3)?off:0u;
        };
        const auto guide=relative(44);
        if(!guide)return;
        const auto table=relative(guide+24);
        if(!table)return;
        Byte raw[4];
        if(!read(script+table,raw,4))return;
        const auto n=word(raw);
        Byte entries[64*8];
        if(!n||n>64||!read(script+table+4,entries,n*8))return;
        for(unsigned i=0;i<n;++i){
            const auto entry=entries+8*i;
            const unsigned kind=word(entry);
            const int actor=int(half(entry+4));
            if(actor==player||(kind!=0x102&&kind!=0x107))continue;
            Actor point;
            point.sign=kind==0x107?Sign::Save:Sign::Door;
            if(position(actor,point))scene.insert(point);
        }
    }
private:
    struct Group {Addr base;unsigned size;int start,limit;};
    Group groups[4]{};
    Byte ctx[0x78]{};
    Addr bases[4]{},low=0,high=0,script=0;
    const Group* section(int id)const{
        if(id>=0&&id<count)for(auto& g:groups)if(id>=g.start&&id<g.limit)return &g;
        return nullptr;
    }
    Addr address(const Byte* src)const{
        Addr value;
        if(sequel)value=wide(src);
        else{
            // X uses four 1 GiB windows. The high bits select the base;
            // the sequel uses direct 64-bit field pointers.
            const auto raw=word(src);
            auto base=bases[raw>>30];
            if(!raw||((raw>>30)&&!base)||base>UINT64_MAX-0x3fffffff)return 0;
            value=base+(raw&0x3fffffff);
        }
        return contains(value,1)?value:0;
    }
};
} // namespace spira::atlas::field
