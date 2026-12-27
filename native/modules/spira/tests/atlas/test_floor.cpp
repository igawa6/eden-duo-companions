#include "synthetic_floor.h"

namespace {
using namespace synthetic_floor;
using spira::atlas::FloorPoint;
using spira::atlas::FloorPlan;

void rectangle(bool sequel, int room, int event, bool walk) {
    Disk disk(sequel,event,geometry(walk));
    FloorPlan plan;
    assert(FloorPlan::can_load(sequel,room));
    assert(plan.load(&disk.host,sequel,room) && plan.count==2 && plan.authored!=walk);
    const unsigned reads = disk.reads;
    assert(plan.load(&disk.host,sequel,room) && disk.reads==reads);
    assert(plan.triangles[0].edges==3 && plan.triangles[1].edges==6);
    const auto& t=plan.triangles[0];
    assert(t.a.x==0 && t.a.y==750 && t.b.x==1000 && t.b.y==750);
    assert(t.c.x==1000 && t.c.y==250);
    FloorPoint point{};
    assert(plan.project(40,0,point) && point.x==500 && point.y==500);
    assert(plan.project(-40,40,point) && point.x==0 && point.y==250);
    assert(!plan.project(INFINITY,0,point) && !plan.project(0,NAN,point));
    assert(!plan.project(1000,0,point) && point.x==0 && point.y==250);
    disk.mounted=false;
    assert(!plan.load(&disk.host,sequel,room) && disk.reads==reads);
    assert(!plan.count && !plan.project(40,0,point));
    disk.mounted=true;
    assert(plan.load(&disk.host,sequel,room) && disk.reads>reads);
    assert(!plan.load(nullptr,sequel,room) && !plan.count);
}
void doorways() {
    for (bool sequel : {false,true}) {
        const int event = sequel ? 156 : 17;
        const int room = sequel ? 184 : 17;
        Disk disk(sequel,event,geometry(false),false,false,event_file(),room);
        FloorPlan plan;
        assert(plan.load(&disk.host,sequel,room) && plan.destination(2)==99);
        assert(plan.destination(-1)==-1 && plan.destination(INT_MAX)==-1 && plan.destination(3)==-1);
        assert(!plan.load(&disk.host,sequel,0) && plan.destination(2)==-1);
        for (const auto offset : {0u,4u,16u+44,16u+48,16u+52,16u+64,16u+104,
                                  16u+112,16u+116,16u+120,16u+144,16u+152,
                                  16u+168,16u+176,16u+224,16u+232,16u+265,
                                  16u+267,16u+270,16u+273}) {
            auto script = event_file();
            put(script,offset,UINT_MAX);
            Disk broken(sequel,event,geometry(false),false,false,script,room);
            plan.reset();
            assert(plan.load(&broken.host,sequel,room));
            assert(plan.destination(2)==-1 && plan.count==2);
        }
        auto branch = event_file();
        branch[16+264]=0xb1;
        Disk variable(sequel,event,geometry(false),false,false,branch,room);
        assert(plan.load(&variable.host,sequel,room) && plan.destination(2)==-1);
        if (sequel) {
            // A similarly named event with the right floor is still the
            // wrong source for door identities on an opening visit.
            Disk other(true,event,geometry(false),false,false,event_file(),event);
            assert(plan.load(&other.host,true,room) && plan.destination(2)==-1);
        }
    }
}

void counters() {
    FloorPlan plan;
    for (bool fixed : {true,false}) {
        const int room=fixed?210:133;
        Disk d(!fixed,room,geometry(false),false,false,counter_event(fixed),room);
        assert(plan.load(&d.host,!fixed,room));
        assert(plan.shop_worker(2) && plan.inn_worker(2)==fixed);
        assert(!plan.shop_worker(-1) && !plan.inn_worker(1));
        assert(plan.service_trigger_count()==int(fixed));
        assert(plan.service_trigger(0)==(fixed?2:-1));
        assert(plan.service_trigger(-1)==-1 && plan.service_trigger(1)==-1);
        assert(!plan.load(nullptr,!fixed,room) && !plan.shop_worker(2) &&
               !plan.inn_worker(2) && !plan.service_trigger_count());
    }
    for (int field : {0,1,2,3,4}) {
        auto event=counter_event(true);
        if (field==0) put(event,16+232,0x40100000); // unrelated menu
        if (field==1) put(event,16+264+13+4,0,2); // missing price setup
        if (field==2) put(event,16+264+10,0,2); // missing point
        if (field==3) put(event,16+264+13+19,0,2); // missing MP recovery
        if (field==4) put(event,16+264+13+7,1,2); // invalid constant index
        const int id=field==3?60:144;
        Disk d(false,id,geometry(false),false,false,event,id);
        plan.reset();
        assert(plan.load(&d.host,false,id));
        assert(!plan.inn_worker(2));
        assert(plan.shop_worker(2)==(field==3));
        assert(plan.service_trigger_count()==(field==3?1:0));
    }
    Disk no_bed(false,68,geometry(false),false,false,counter_event(true),68);
    plan.reset();
    assert(plan.load(&no_bed.host,false,68) && !plan.inn_worker(2));
}

// A 24 by 24 artificial grid exercises a larger walk surface. One face is
// marked as player-blocked. Both optional planes are the invented rectangle.
void opening() {
    rectangle(false,368,368,false);
    rectangle(false,371,371,true);
    for (int room : {48,50,52,74,380}) rectangle(false,room,room,false);
    rectangle(true,207,207,false);
    assert(!FloorPlan::can_load(false,370) && !FloorPlan::can_load(true,311));
    assert(!FloorPlan::can_load(false,49) && !FloorPlan::can_load(false,63));
    assert(!FloorPlan::can_load(true,179) && !FloorPlan::can_load(true,210));

    constexpr unsigned cells = 24, stride = cells+1, vertices = stride*stride;
    constexpr unsigned faces = 2*cells*cells, first = (32+vertices*8+15)&~15u;
    constexpr unsigned group = first+16*faces, aux = 128+group+16;
    auto b = geometry(true);
    b.resize(aux+256);
    put(b,138,vertices,2);
    put(b,156,group);
    put(b,128+group+8,faces,2);
    put(b,128+group+12,first);
    for (unsigned i=0; i<vertices; ++i) {
        put(b,160+i*8,i%stride,2);
        put(b,162+i*8,0,2);
        put(b,164+i*8,i/stride,2);
    }
    for (unsigned i=0; i<faces; ++i) {
        const unsigned base=i/2/cells*stride+i/2%cells, at=128+first+16*i;
        put(b,at,base,2);
        put(b,at+2,base+(i%2?stride+1:1),2);
        put(b,at+4,base+(i%2?stride:stride+1),2);
        put(b,at+12,i==0?14:0);
    }
    auto small=geometry(true);
    for (auto offset : {aux,aux+128})
        std::memcpy(&b[offset],&small[128],112);
    FloorPlan plan;
    auto accepts=[&](int room, const Bytes& mesh, bool allowed) {
        Disk disk(false,room,mesh);
        plan.reset();
        assert(plan.load(&disk.host,false,room)==allowed);
        assert(!plan.authored);
        assert(plan.count==(allowed?int(faces)-1:0));
        assert(plan.triangles.size()==std::size_t(plan.count));
        FloorPoint p{};
        assert(plan.project(24,24,p)==allowed);
        if (allowed) assert(p.x==500 && p.y==500);
    };
    accepts(376,b,true);
    accepts(371,b,false); // Ordinary walk rooms retain the smaller limit.
    accepts(389,b,false);
    put(b,52,aux+128);
    accepts(367,b,true);
    put(b,48,aux);
    accepts(389,b,true);
    accepts(366,b,true);
    accepts(376,b,false); // Unverified second plane
    for (unsigned offset : {28u,48u,52u,aux+34,aux+64,aux+128+66,128+first+16*(faces-1)}) {
        auto bad=b;
        put(bad,offset,UINT_MAX);
        accepts(389,bad,false);
    }
    put(b,52,aux);
    accepts(389,b,false);
}
} // namespace

int main() {
    opening();
    doorways();
    counters();
    rectangle(false,17,17,false);
    rectangle(true,127,127,false);
    rectangle(true,184,156,false);
    rectangle(true,182,182,true);
    rectangle(false,377,377,true);
    assert(!FloorPlan::can_load(false,258) && !FloorPlan::can_load(true,269));
    FloorPlan plan;
    for (bool x2 : {false,true}) {
        Disk clean(x2,x2?127:17,geometry(false));
        for (int bad : {INT_MIN,-1,0,23,348,349,65535,INT_MAX}) {
            assert(!FloorPlan::can_load(x2,bad));
            assert(!plan.load(&clean.host,x2,bad) && !plan.count && !clean.reads);
        }
        const int room=x2?127:17;
        for (unsigned off : {0u,24u,28u,52u,60u,132u,134u,138u,140u,152u,156u,
                             236u,guide,guide+16,guide+20,guide+26,guide+36,
                             model+4,model+8,model+16,model+18,model+33,model+34,
                             model+60,model+88,model+114,transform,transform+4,
                             guide+32+payload+304}) {
            assert(plan.load(&clean.host,x2,room));
            auto b=geometry(false);
            put(b,off,off == model + 88 ? 0u : UINT_MAX);
            Disk bad(x2,room,b);
            assert(!plan.load(&bad.host,x2,room) && !plan.count);
            const auto calls=bad.reads;
            assert(!plan.load(&bad.host,x2,room) && calls==bad.reads);
        }
        Disk duplicate(x2,room,geometry(false),true), broken(x2,room,geometry(false),false,true);
        assert(!plan.load(&duplicate.host,x2,room) && !plan.count);
        assert(!plan.load(&broken.host,x2,room) && !plan.count);
    }
}
