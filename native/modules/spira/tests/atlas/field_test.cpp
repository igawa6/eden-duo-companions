// Synthetic observations for the two distinct guest program layouts.
#include "atlas/field.h"
#include "atlas/workers.h"
#include "x/reader.h"
#include "x2/reader.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <map>

namespace {
using namespace spira;
using namespace spira::atlas;
using Addr=std::uint64_t;
using Byte=std::uint8_t;
constexpr Addr start=0x7110000000ull;
struct GameView {
    std::map<Addr,Byte> bytes;
    EdenDsmodHostApi host{};
    NroData program;
    Frame frame;
    bool sequel;
    Addr rw,end,ctx,base,room,script,xyz;
    unsigned reads=0,byte_count=0;
    Addr unstable=0,disable_after=0,heap=0,heap_end=0,mapped_end=0;
    void put(Addr a,Addr v,int n=4){
        assert(a>=start&&a+unsigned(n)<=end);
        for(int i=0;i<n;++i)bytes[a+i]=Byte(v>>(8*i));
    }
    void real(Addr at,float f){
        std::uint32_t u;
        std::memcpy(&u,&f,4);
        put(at,u);
    }
    void ptr(Addr address,Addr value){
        put(address,sequel?value:(value-rw)|0x80000000u,sequel?8:4);
    }
    Addr row(int id)const{return base+id*(sequel?0xdb0:0xbd8);}
    explicit GameView(bool x2game):sequel(x2game){
        const Addr size=sequel?x2::detail::kImageSize:x::image_size;
        rw=start+0x2000;
        end=rw+(sequel?x2::detail::kWritableSize:x::data_size);
        ctx=rw+(sequel?0x38db5e50:0x38c84038);
        room=rw+(sequel?x2::detail::kLiveHealth-x2::detail::kHealth:x::live_offset);
        script=rw+0x8000;
        base=rw+0x20000;
        xyz=sequel?0x6f0:0x5cc;
        put(start+0x10,0x304f524e);
        put(start+0x18,size);
        put(start+0x24,0x1000);put(start+0x28,0x1000);put(start+0x2c,0x1000);
        put(start+0x30,rw-start);put(start+0x34,size-(rw-start));
        put(start+0x38,end-(start+size));
        for(int i=0;i<32;++i)bytes[start+0x40+i]=sequel?x2::detail::kModuleBuild[i]:x::program_id[i];
        host.main_base=start-0x4000000;
        host.main_size=0x10000;
        host.userdata=this;
        host.is_mapped=[](void* user,Addr a,Addr n)->EdenDsmodBool{
            const auto& m=*static_cast<GameView*>(user);
            return (a>=start&&a<m.end&&n<=m.end-a)||
                (m.heap&&a>=m.heap&&a<m.mapped_end&&n<=m.mapped_end-a);
        };
        host.read_memory=[](void* user,Addr a,void* dst,size_t n)->EdenDsmodBool{
            auto& m=*static_cast<GameView*>(user);
            assert(n<=512);
            if(!m.host.is_mapped(user,a,n))return false;
            ++m.reads;m.byte_count+=unsigned(n);
            for(size_t k=0;k<n;k++){
                const auto found=m.bytes.find(a+k);
                static_cast<Byte*>(dst)[k]=found==m.bytes.end()?0:found->second;
            }
            if(m.unstable==a)m.put(m.room,9999,2);
            if(m.disable_after==a)m.put(m.ctx+(m.sequel?0x288:0x208),0,1);
            return true;
        };
        const auto& id=sequel?x2::detail::kModuleBuild:x::program_id;
        for(int i=0;i<59 && !program.begin();++i)program.sample(host,id);
        assert(program.begin()==rw&&program.end()==end);
        put(rw+0x15c1c8,rw,8);
        frame.game=sequel?Game::X2:Game::X;
        frame.mode=Mode::Field;frame.count=1;frame.location=sequel?127:17;
        put(room,frame.location,2);
        put(ctx,1,1);put(ctx+2,128,1);put(ctx+10,1,2);
        put(ctx+12,5,2);put(ctx+16,8,2);
        ptr(ctx+(sequel?32:28),base);put(ctx+(sequel?112:80),script,8);
        put(script+44,0x200);put(script+0x218,0x300);
        put(script+0x300,4);
        for(int i=0;i<4;++i){
            put(script+0x304+8*i,i==0?0x603:i==1?0x107:i==2?0x102:0x3201);
            put(script+0x308+8*i,i+1,2);
        }
        auto talk=ctx+(sequel?0x288:0x208);
        put(talk,1,1);put(talk+4,0,2);
        for(int i=0;i<5;i++){
            auto address=row(i);
            ptr(address,script+0x400+i);
            put(script+0x400+i,i==3?2:1,1);
            put(address+(sequel?0x5a:0x2e),i,2);
            put(address+(sequel?0x60:0x34),(1u<<27)|0x82u);
            real(address+xyz,4.5f+i);real(address+xyz+8,-7.f);
            real(address+xyz+52,-1.58f);
        }
        // A talkable resident and a green door spanning two endpoints.
        const auto who=base+(sequel?0xf8:0xc0);
        put(who-24,base,8);put(who,18,2);put(who+2,1,1);put(who+3,1,1);
        real(row(3)+xyz+48,12.5f);real(row(3)+xyz+56,17.f);
    }
};

void exercise(bool sequel){
    GameView vm(sequel);
    Scene now;
    Field field;
    auto sample=[&]{vm.reads=vm.byte_count=0;return field.sample(vm.host,vm.program,vm.frame,now);};
    assert(sample()&&now.valid(vm.frame.location,sequel));
    assert(now.player.id==1&&now.player.x==5.5f&&now.player.z==-7&&now.yaw==-1.58f);
    assert(now.count==3&&now.points[0].sign==Sign::Save&&now.points[1].sign==Sign::Door);
    assert(now.points[1].x==10&&now.points[1].z==5);
    assert(now.points[2].sign==Sign::Talk&&now.points[2].id==0);
    assert(vm.reads<60&&vm.byte_count<4800);
    // During Luca's opening chase, bit 3 stays set on the controlled
    // actor and all its neighbours, even as the coordinates change.
    for(int id:{0,1,2,3})vm.put(vm.row(id)+(sequel?0x60:0x34),(1u<<27)|0x8au);
    vm.put(vm.row(0)+(sequel?0x6c:0x40),UINT32_MAX);
    const auto position=vm.row(1)+vm.xyz;
    vm.real(position,-31.25f);vm.real(position+52,0);
    assert(sample()&&now.player.x==-31.25f&&now.yaw==0&&now.count==3);
    // Recheck the two door/save markers and current interaction on a fast tick.
    assert(vm.reads<44&&vm.byte_count<3400);
    vm.put(vm.ctx+(sequel?0x288:0x208),0,1);
    assert(sample()&&now.count==3&&now.points[2].sign==Sign::Person);
    vm.put(vm.row(1)+(sequel?0x60:0x34),8);
    assert(!sample()&&!now.valid(vm.frame.location,sequel));
    vm.put(vm.row(1)+(sequel?0x60:0x34),1u<<27);
    vm.put(vm.ctx+(sequel?0x28c:0x20c),0xffff,2);
    assert(sample()&&now.points[2].sign==Sign::Person);
    vm.put(vm.row(2)+(sequel?0x110:0xd8),0x80000000u);
    vm.put(vm.row(3)+(sequel?0x60:0x34),0);
    field.reset();assert(sample()&&now.count==1&&now.points[0].sign==Sign::Person);
    vm.real(position+8,NAN);assert(!sample()&&now.location<0&&now.count==0);
    vm.real(position+8,45);vm.real(position+52,INFINITY);assert(!sample());
    vm.real(position+52,2.5);assert(sample());
    vm.put(vm.ctx+2,0,1);assert(!sample());
    vm.put(vm.ctx+2,128,1);vm.put(vm.ctx+12,600,2);assert(!sample());
    vm.put(vm.ctx+12,5,2);vm.put(vm.ctx+20,99,2);assert(!sample());
    vm.put(vm.ctx+20,0,2);assert(sample());
    vm.frame.mode=Mode::Battle;assert(!sample()&&vm.reads==0);
    vm.frame.mode=Mode::Field;
    vm.unstable=position;
    assert(!sample()&&now.location<0);
    vm.unstable=0;vm.put(vm.room,vm.frame.location,2);assert(sample());
    vm.put(start+0x40+31,1,1);assert(!sample()&&vm.reads==1);
    vm.put(start+0x40+31,0,1);
    vm.put(vm.ctx+(sequel?32:28),UINT64_MAX,sequel?8:4);assert(!sample());
}
void point_counters(bool sequel){
    GameView vm(sequel);
    Scene now;
    Field field;
    Markers layout;
    layout.location=vm.frame.location;
    layout.sequel=sequel;
    layout.trigger_count=4;
    layout.triggers[0]=4;
    layout.triggers[1]=4; // duplicate
    layout.triggers[2]=1; // the player
    layout.triggers[3]=999;
    const auto kind=vm.script+0x404,zone=vm.row(4);
    const auto on=zone+(sequel?0xfb:0xc3),flags=zone+(sequel?0x60:0x34);
    const auto hidden=zone+(sequel?0x110:0xd8);
    const auto active=vm.ctx+(sequel?0x288:0x208);
    auto shown=[&]{
        assert(field.sample(vm.host,vm.program,vm.frame,now,&layout));
        int n=0;
        for(int k=0;k<now.count;++k)if(now.points[k].stationary){
            assert(now.points[k].id==4&&now.points[k].x==8.5f&&now.points[k].z==-7.f);
            ++n;
        }
        assert(n<=1);
        return n>0;
    };
    vm.put(kind,3,1);vm.put(flags,0x82);
    assert(!shown());
    vm.put(on,1,1);assert(shown());
    vm.disable_after=zone+vm.xyz;
    assert(!shown()&&now.count==2);
    vm.disable_after=0;vm.put(active,1,1);assert(shown());
    vm.put(on,0,1);assert(!shown());
    vm.put(on,1,1);vm.put(hidden,0x80000000u);assert(!shown());
    vm.put(hidden,0);vm.put(flags,8);assert(!shown());
    vm.put(flags,0x8a);vm.put(kind,1,1);assert(!shown());
    vm.put(kind,3,1);assert(shown());
    vm.put(active,0,1);assert(shown());
    vm.put(flags,0x0a);assert(!shown());
    vm.put(flags,0x88);assert(!shown());
    vm.put(flags,0x8a);vm.put(active,2,1);assert(!shown());
    vm.put(active,1,1);assert(shown());
    layout.sequel=!sequel;assert(!shown());
    layout.sequel=sequel;layout.location++;assert(!shown());
    layout.location--;layout.trigger_count=17;assert(!shown());
    layout.trigger_count=0;assert(!shown());
}
void extended_heap(bool sequel){
    GameView vm(sequel);
    vm.heap=0x5100000000ull;
    vm.mapped_end=vm.heap+0xc5000000ull;
    vm.heap_end=vm.mapped_end+0x40000000ull;
    vm.host.get_heap_begin=[](void* user){return static_cast<GameView*>(user)->heap;};
    vm.host.get_heap_end=[](void* user){return static_cast<GameView*>(user)->heap_end;};
    const auto table=vm.heap+0x1000;
    for(const auto& it:vm.bytes){
        if(it.first>=vm.base&&it.first<vm.row(5))
            vm.bytes[table+(it.first-vm.base)]=it.second;
    }
    if(sequel)vm.ptr(vm.ctx+32,table);
    else{
        vm.put(vm.rw+0x15c1d8,vm.heap,8);
        vm.put(vm.ctx+28,0xc0001000);
    }
    Field field;
    Scene now;
    auto sample=[&]{return field.sample(vm.host,vm.program,vm.frame,now);};
    assert(sample()&&now.count==3&&now.player.x==5.5f);
    // The event and player stay the same, but the actor table moves.
    // The new resident must appear before the next discovery pass.
    vm.put(vm.ctx+(sequel?0x28c:0x20c),0xffff,2);
    const auto actor=vm.row(4)+(sequel?0xf8:0xc0);
    vm.put(actor-24,vm.base,8);vm.put(actor,0x5001,2);
    vm.put(actor+2,1,1);vm.put(actor+3,1,1);
    vm.ptr(vm.ctx+(sequel?32:28),vm.base);
    assert(sample()&&now.count==4&&now.points[3].sign==Sign::Save);
    vm.put(actor+3,0,1);
    assert(sample()&&now.count==3);
    if(sequel)vm.ptr(vm.ctx+32,table);
    else vm.put(vm.ctx+28,0xc0001000);
    vm.mapped_end=table+32;
    assert(!sample()&&now.count==0&&!now.valid(vm.frame.location,sequel));
    vm.mapped_end=table+0x9000;
    assert(sample());
    vm.heap_end=UINT64_MAX;
    assert(!sample());
    vm.heap_end=vm.heap-1;
    assert(!sample());
    vm.heap_end=vm.heap+0x105000000ull;
    assert(sample());
}
void mixed_rows(bool sequel){
    GameView vm(sequel);
    const auto b=vm.row(2);
    const auto c=b+(sequel?0x6f0u:0x5ccu);
    const auto d=c+(sequel?0x750u:0x62cu);
    vm.put(vm.ctx+20,1,2);vm.put(vm.ctx+22,1,2);vm.put(vm.ctx+24,1,2);
    field::Workers w(vm.host,vm.rw,vm.end,sequel);
    assert(w.open()&&w.row(2)==b&&w.row(3)==c&&w.row(4)==d);
    assert(!w.row(-1)&&!w.row(5)&&!w.stride(99));
    Actor a;
    assert(!w.position(2,a));
    for(int i:{3,4}){
        const auto row=w.row(i),ptr=vm.script+0x500+i;
        vm.ptr(row,ptr);vm.put(ptr,i==3?3:5,1);
        vm.put(row+(sequel?0x5a:0x2e),i,2);
        vm.put(row+(sequel?0x60:0x34),1u<<27);
        vm.put(row+(sequel?0x110:0xd8),0);
        const auto pos=row+(i==3?vm.xyz:(sequel?0x388:0x2f8));
        vm.real(pos,26);vm.real(pos+8,-41);vm.real(pos+48,-10);vm.real(pos+56,63);
        assert(w.position(i,a));
        assert(a.id==i&&a.x==(i==3?26:8)&&a.z==(i==3?-41:11));
        vm.put(ptr,4,1);assert(!w.position(i,a));
    }
    vm.put(vm.ctx+22,0,2);assert(!w.unchanged());
}
void hit_testing(){
    Markers p;
    p.items[0]={{715,290},31,Sign::Player};
    p.items[1]={{755,320},22,Sign::Person};
    p.count=2;
    assert(p.index(-1)==-1&&p.index(22)==1);
    assert(p.step(-1,1)==22&&p.step(22,1)==31&&p.step(31,-1)==22);
    assert(p.pick((INT64_C(715)<<32)|290,{})==31);
    assert(p.pick((INT64_C(620)<<32)|240,{4,600,260})==22);
    assert(p.pick(0,{})==-1&&p.pick(-1,{})==-1);
    Markers packed;
    for(auto sign:{Sign::Player,Sign::Door,Sign::Person,Sign::Shop,Sign::Save,Sign::Talk,Sign::Inn}){
        const int id=packed.count++;
        packed.items[id]={{580,268},id,sign};
    }
    packed.arrange();
    assert(!packed.items[0].lifted());
    auto copy=packed;
    packed.arrange();
    for(int i=0;i<packed.count;i++){
        auto item=packed.items[i];
        assert(item.origin.x==580&&item.origin.y==268);
        assert(item.lifted()==bool(i));
        assert(item.center.x==copy.items[i].center.x&&item.center.y==copy.items[i].center.y);
        assert(packed.pick((std::int64_t(item.center.x)<<32)|item.center.y,{})==i);
        for(int k=0;k<i;++k){
            auto p=packed.items[k].center;
            assert(std::hypot(p.x-item.center.x,p.y-item.center.y)>=32);
        }
    }
}
} // namespace
int main(){
    for(bool sequel:{false,true}){exercise(sequel);point_counters(sequel);mixed_rows(sequel);extended_heap(sequel);}
    hit_testing();
}
