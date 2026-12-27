#pragma once
// Small, completely invented records for parser and end-to-end UI tests.
#include "atlas/floor.h"

#include <cassert>
#include <climits>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace synthetic_floor {
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;

inline void put(Bytes& b, unsigned at, unsigned value, int n = 4) {
    for (int j = 0; j < n; ++j) b.at(at+j) = Byte(value >> (j*8));
}
inline void tag(Bytes& b, unsigned at, const char* s) {
    std::memcpy(&b.at(at), s, std::strlen(s));
}
inline void value(Bytes& b, unsigned at, float v) {
    unsigned bits;
    std::memcpy(&bits, &v, 4);
    put(b,at,bits);
}

// Invented rectangle with a diagonal between two triangles. The guide has
// an independent vertex scale. All records and coordinates are synthetic.
constexpr unsigned guide = 256;
constexpr unsigned model = guide + 40;
constexpr unsigned payload = 144;
constexpr unsigned transform = model + payload + 0xa0;

inline Bytes geometry(bool walk) {
    Bytes b(768);
    tag(b,0,"MAP1"); put(b,24,128);
    put(b,132,0x1203,2); put(b,134,1,2); put(b,138,4,2); value(b,140,5);
    put(b,152,32); put(b,156,96); put(b,232,2,2); put(b,236,64);
    constexpr int points[][2]{{-20,-20},{60,-20},{60,20},{-20,20}};
    for (unsigned i=0; i<4; ++i) {
        put(b,160+i*8,points[i][0],2); put(b,164+i*8,points[i][1],2);
    }
    constexpr unsigned tris[][3]{{0,1,2},{0,2,3}};
    for (unsigned i=0; i<2; ++i)
        for (unsigned j=0; j<3; ++j) put(b,192+16*i+j*2,tris[i][j],2);
    if (walk) return b;
    put(b,60,guide);
    tag(b,guide,"YNDT"); tag(b,guide+16,"YNGM");
    put(b,guide+20,(payload+304)/16); put(b,guide+36,payload);
    tag(b,guide+32+payload+304,"YNED");
    put(b,model+4,32); put(b,model+8,112);
    put(b,model+16,2,2); put(b,model+18,4,2); put(b,model+34,2,2);
    put(b,model+88,65535,2);
    for (unsigned i=0; i<2; ++i)
        for (unsigned j=0; j<3; ++j) put(b,model+60+20*i+j*2,tris[i][j],2);
    for (unsigned i=0; i<4; ++i) {
        put(b,model+112+i*6,points[i][0],2); put(b,model+116+i*6,points[i][1],2);
        value(b,transform+20*i,i==3?1.0f:2.0f);
    }
    return b;
}

struct Disk {
    EdenDsmodHostApi host{};
    Bytes bytes;
    unsigned reads = 0;
    bool mounted = true, sequel;

    static std::size_t read(void* user, const char* file, std::uint64_t off, void* dst, std::size_t n) {
        auto& d = *static_cast<Disk*>(user);
        assert(!std::strcmp(file,d.sequel ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf"));
        assert(d.mounted);
        ++d.reads;
        if (!dst) return d.bytes.size();
        assert(n<=65536 && off<=d.bytes.size() && n<=d.bytes.size()-off);
        std::memcpy(dst,d.bytes.data()+off,n);
        return n;
    }
    static std::int64_t query(void* user, const char* key, std::int64_t) {
        auto& d = *static_cast<Disk*>(user);
        assert(!std::strcmp(key,d.sequel?"__source:aoc":"__source:romfs"));
        return d.mounted;
    }

    Disk(bool x2, int event, const Bytes& mesh, bool duplicate = false, bool broken = false,
         const Bytes& script = {}, int source = -1) : sequel(x2) {
        host.userdata=this; host.read_romfs=read; host.get_i64=query;
        const std::string folder = x2 ? "ffx_ps2/ffx2/" : "ffx_ps2/ffx/";
        const auto key = folder+"master/jppc/map/demo/demo42/bin/mapout.vpa";
        std::vector<std::string> paths{folder+"eventid.bin",key};
        if (duplicate) paths.push_back(key);
        Bytes table(400*8 + 18);
        if (!script.empty()) {
            if (source == event) {
                paths.push_back(folder+"master/jppc/event/obj/de/demo4201/demo4201.ebp");
            } else {
                paths.push_back(folder+"master/jppc/event/obj/si/side3200/side3200.ebp");
                put(table,source*8,3209); put(table,source*8+4,9); tag(table,3209,"side3200");
            }
        }
        put(table,0,3200); put(table,event*8,broken ? UINT_MAX : 3200);
        put(table,event*8+4,9); tag(table,3200,"demo4201");
        const unsigned count = unsigned(paths.size()), first = 16 + 64*count;
        bytes.resize(first+4); tag(bytes,0,"SRYK"); put(bytes,8,count);
        for (unsigned i=0; i<count; ++i) {
            put(bytes,16+32*(count+i)+24,unsigned(bytes.size()-first-4));
            bytes.insert(bytes.end(),paths[i].begin(),paths[i].end()); bytes.push_back(0);
        }
        const auto blocks = unsigned(bytes.size());
        put(bytes,first,blocks-first); bytes.resize(blocks+2*count); put(bytes,4,unsigned(bytes.size()));
        for (unsigned i=0; i<count; ++i) {
            const auto& member = !i ? table : (i==1 || duplicate ? mesh : script);
            const unsigned row = 16+32*(count+i);
            put(bytes,row,i); put(bytes,row+8,unsigned(member.size()));
            put(bytes,row+16,unsigned(bytes.size())); put(bytes,blocks+i*2,unsigned(member.size()),2);
            bytes.insert(bytes.end(), member.begin(),member.end());
        }
    }
};

// A fabricated turnstile with a trigger worker, a touch entry and a single
// literal transition. The target uses a constant table and a direct index.
inline Bytes event_file() {
    Bytes b(320);
    tag(b,0,"EV01");
    const unsigned base=16;
    put(b,4,base);
    put(b,base,10);
    put(b,base+44,80);
    put(b,base+48,264);
    put(b,base+52,3,2);
    put(b,base+56+8,144);
    put(b,base+80+24,112);
    put(b,base+112,1);
    put(b,base+116,0x102);
    put(b,base+120,2);
    put(b,base+144,2,2);
    put(b,base+148,1,2);
    put(b,base+152,5,2);
    put(b,base+168,232);
    put(b,base+176,208);
    put(b,base+232,99);
    put(b,base+264,0xad,1);
    put(b,base+267,0xae,1);
    put(b,base+268,3,2);
    put(b,base+270,0xd8,1);
    put(b,base+271,0x11,2);
    put(b,base+273,0x3c,1);
    return b;
}

inline Bytes counter_event(bool fixed) {
    auto b=event_file();
    b.resize(400);
    constexpr unsigned p=16, code=p+264;
    put(b,p+112,0);             // No door table is needed for shop workers.
    put(b,p+144,fixed?3:1,2);
    put(b,p+232,0x40020005);   // Synthetic retail menu.
    unsigned pos=code;
    auto emit=[&](unsigned op,unsigned arg) {
        b.at(pos++)=Byte(op);
        put(b,pos,arg,2);
        pos+=2;
    };
    if (fixed) {
        emit(0xae,1); emit(0xae,2); emit(0xae,3);
        emit(0xd8,0x0057);
    }
    b.at(pos++)=0x3c;
    put(b,p+212,pos-code);
    emit(0xae,100);
    emit(0xd8,0x0225);
    emit(0xad,0);
    emit(0xd8,0x401d);
    emit(0xd8,0x4005);
    emit(0xd8,0x0171);
    emit(0xd8,0x0172);
    emit(0xd8,0x4004);
    b.at(pos++)=0x3c;
    put(b,p,pos-code);
    return b;
}
} // namespace synthetic_floor
