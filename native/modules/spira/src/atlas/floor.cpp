#include "floor.h"

#include "icons/archive.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>

namespace spira::atlas {
namespace {
using Byte = std::uint8_t;
using Blob = icons::Blob;
using Archive = icons::Archive;

// Only statically checked field visits. No generated floors, puzzle rooms,
// fog, or ambiguous levels. A few event variants explicitly share a field.
// Keys here are the public decimal room IDs from the two atlas tables.
struct Visit { int event; bool walk, road = false; };
Visit visit(bool sequel, int room) {
    static constexpr int x[] = {
        16,17,18,19,20,21,22,41,42,43,46,47,48,50,52,53,58,59,60,64,65,67,68,69,70,
        71,72,73,74,75,76,77,78,79,81,82,83,84,85,86,87,88,89,92,93,95,96,97,98,
        100,104,105,106,107,109,112,120,123,127,129,133,140,141,142,144,145,
        146,147,149,150,151,152,154,155,156,157,158,160,161,162,163,164,167,
        168,169,170,171,172,173,174,175,176,177,178,179,185,187,188,189,190,
        194,208,210,215,217,220,221,223,225,243,255,256,259,261,267,268,273,
        274,285,288,293,294,307,311,312,313,329,361,362,363,368,374,380
    };
    static constexpr int x2[] = {
        33,35,36,39,40,41,42,44,45,47,48,49,50,51,52,57,58,60,61,65,66,68,
        69,70,71,73,75,76,82,83,84,85,86,89,91,94,95,96,98,99,100,110,111,
        112,115,116,120,121,122,123,124,125,126,127,128,129,131,132,133,134,
        135,137,138,141,142,145,154,156,157,158,159,160,161,162,164,165,166,
        167,169,170,171,173,180,181,183,207,225,227,231,232,244,253,257
    };
    if (sequel) {
        if (room >= 184 && room <= 187) return {room - 28, false};
        if (room >= 275 && room <= 280) return {room - 119, false};
        switch (room) {
        case 267: case 296: return {169, false};
        case 281: case 294: return {166, false};
        case 282: case 295: return {167, false};
        case 288: return {156, false};
        case 308: return {74, false};
        case 182: case 193: case 194: case 206: case 211: case 219:
        case 220: case 241: case 242: case 243: case 251: case 259:
            return {room, true};
        }
        if (std::binary_search(std::begin(x2), std::end(x2), room)) return {room, false};
    } else {
        switch (room) {
        case 330: return {208, false};
        case 331: return {164, false};
        case 332: return {162, false};
        case 391: return {107, false};
        case 199: case 200: case 201: case 371: case 377: return {room, true};
        case 366: case 367: case 376: case 389: return {room, true, true};
        }
        if (std::binary_search(std::begin(x), std::end(x), room)) return {room, false};
    }
    return {-1, false};
}

unsigned u16(const Byte* p) { return unsigned(p[0]) | (unsigned(p[1]) << 8); }
int i16(const Byte* p) { return int(u16(p) ^ 32768) - 32768; }
unsigned u32(const Byte* p) { return u16(p) | (u16(p + 2) << 16); }
float real(const Byte* p) {
    auto bits = u32(p);
    float v;
    std::memcpy(&v, &bits, 4);
    return v;
}

bool inside(std::size_t size, std::size_t pos, std::size_t n) {
    return pos <= size && n <= size - pos;
}

// Index the active archive once. The loader keeps only the exact member
// hint for a verified event. Every access rechecks its path in member().
const char* root(bool x2) {
    return x2 ? "ffx_ps2/ffx2/master/jppc/map/" : "ffx_ps2/ffx/master/jppc/map/";
}

const char* scripts(bool x2) {
    return x2 ? "ffx_ps2/ffx2/master/jppc/event/obj/" : "ffx_ps2/ffx/master/jppc/event/obj/";
}

bool identifier(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

struct Directory {
    struct Row { char stem[7], file[17]; unsigned slot; };
    struct Script { char key[8]; unsigned slot; };
    bool x2;
    Script workers[1024]{};
    unsigned scripts_found = 0;
    Row fields[512]{};
    unsigned count = 0, index = 0;
    char events[256]{};

    static bool collect(void* user, std::uint32_t slot, const char* path) {
        auto& dir = *static_cast<Directory*>(user);
        std::string_view name(path);
        const auto last = name.substr(name.find_last_of('/') + 1);
        if (last == "eventid.bin") {
            if (*dir.events || name.size() >= sizeof(dir.events)) return false;
            std::memcpy(dir.events, path, name.size()+1);
            dir.index = slot;
            return true;
        }
        const std::string_view script(scripts(dir.x2));
        if (name.substr(0,script.size()) == script) {
            name.remove_prefix(script.size());
            if (name.size() != 24 || name[2] != '/' || name[11] != '/' ||
                name.substr(0,2) != name.substr(3,2) || name.substr(3,8) != name.substr(12,8) ||
                name.substr(20) != ".ebp" || dir.scripts_found == std::size(dir.workers)) return true;
            auto& row = dir.workers[dir.scripts_found++];
            std::memcpy(row.key, name.data()+3, sizeof(row.key));
            row.slot = slot;
            return true;
        }
        const std::string_view prefix(root(dir.x2));
        if (name.substr(0,prefix.size()) != prefix || last.size() < 10 || last.size() > 16 ||
            last.substr(0,6) != "mapout" || last.substr(last.size()-4) != ".vpa") return true;
        name.remove_prefix(prefix.size());
        if (name.size() != 16 + last.size() || name[4] != '/' ||
            name.substr(11,5) != "/bin/" || name.substr(0,4) != name.substr(5,4) ||
            !std::all_of(name.begin()+5, name.begin()+11, identifier)) return true;
        if (dir.count == std::size(dir.fields)) return false;
        auto& row = dir.fields[dir.count++];
        std::memcpy(row.stem, name.data()+5, 6);
        std::memcpy(row.file, last.data(), last.size());
        row.slot = slot;
        return true;
    }
};

template<typename Keys>
bool read_keys(const Archive& file, bool x2, Keys& keys) {
    Directory dir{x2};
    if (!file.visit(&dir, Directory::collect) || !*dir.events || !dir.count) return false;
    auto list = file.member(dir.index, dir.events);
    const Byte* p = list.bytes.get();
    if (!p || list.size < 8 || list.size > 128 * 1024) return false;
    const auto start = u32(p);
    if (start < 8 || (start & 7) || start > list.size) return false;
    const auto n = std::min<std::size_t>(start / 8, keys.size());
    for (std::size_t i = 1; i < n; ++i) {
        const auto v = visit(x2, int(i));
        if (v.event <= 0 || std::size_t(v.event) >= n) continue;
        const auto at = u32(p + v.event * 8), len = u32(p + v.event * 8 + 4);
        if (at < start || !inside(list.size, at, len) || len < 8) continue;
        if (len > 8 && p[at+8] != 0) continue;
        if (!std::all_of(p + at, p + at + 8, identifier)) continue;
        // Only the audited events use this directory naming rule.
        const Directory::Row* match = nullptr;
        for (unsigned j = 0; j < dir.count; ++j) {
            const auto& r = dir.fields[j];
            if (std::memcmp(r.stem, p + at, 6)) continue;
            if (match) { match = nullptr; break; }
            match = &r;
        }
        if (!match) continue;
        auto& key = keys[i];
        std::memcpy(key.stem, match->stem, sizeof(key.stem));
        std::memcpy(key.file, match->file, sizeof(key.file));
        key.slot = match->slot;
        // Variants can share geometry but have entirely different events.
        const auto raw = u32(p + i*8), bytes = u32(p + i*8 + 4);
        if (raw < start || bytes < 8 || !inside(list.size, raw, bytes) ||
            (bytes > 8 && p[raw+8]) || !std::all_of(p+raw,p+raw+8,identifier)) continue;
        for (unsigned k = 0; k < dir.scripts_found; ++k) {
            const auto& script = dir.workers[k];
            if (std::memcmp(script.key, p + raw, 8)) continue;
            if (key.event[0]) { key.event[0] = 0; break; }
            std::memcpy(key.event, script.key, 8);
            key.script = script.slot;
        }
    }
    return true;
}

struct Mesh {
    const Byte* vertices;
    const Byte* faces;
    int num_vertices, num_faces;
    double unit;
    bool guide;
    const Byte* point(unsigned i) const { return vertices + i * (guide ? 6 : 8); }
    const Byte* face(int i) const { return faces + i * (guide ? 20 : 16); }
};

// See the public MAP1 field and OMD format notes. Walk-page offsets are
// relative to the page, and its triangle table ends at its group record.
bool walk_mesh(const Byte* p, std::size_t bytes, Mesh& mesh) {
    if (bytes < 32 || u32(p) || (u16(p+4) != 0x1203 && u16(p+4) != 0x723) ||
        u16(p+6) != 1 || u32(p+24) != 32) return false;
    const auto vertices = u16(p+10), group = u32(p+28);
    const double units = real(p+12);
    if (vertices < 3 || vertices >= 32768 || !std::isfinite(units) ||
        !(units > 0) || !inside(bytes, group, 16)) return false;
    const auto faces = u16(p+group+8), first = u32(p+group+12);
    if (!faces || faces >= 32768 || first != ((32 + vertices * 8 + 15) & ~15u) ||
        first + faces * 16 != group) return false;
    mesh = {p + 32, p + first, int(vertices), int(faces), 10.0 / units, false};
    return true;
}

bool guide_mesh(const Byte* p, std::size_t bytes, Mesh& mesh) {
    // One and only one YNGM in this section. Reject compound scenes and
    // alternate projections until the current layer can be identified.
    if (bytes < 48 || std::memcmp(p, "YNDT", 4) || std::memcmp(p+16, "YNGM", 4) ||
        u16(p+26)) return false;
    const auto units = u32(p+20);
    if (units < 21 || units > (bytes - 48) / 16 || units > 4096) return false;
    const unsigned body = units * 16;
    if (std::memcmp(p+32+body, "YNED", 4)) return false;
    const unsigned size = u32(p+36);
    if (size < 64 || size != body - 304) return false;
    const Byte* omd = p+40;
    const auto first = u32(omd+8), faces = u16(omd+16), vertices = u16(omd+18);
    if (u32(omd+4) != 32 || vertices < 3 || vertices > 1024 || !faces ||
        faces > 1024 || omd[33] || u16(omd+34) != faces ||
        first != ((64 + faces * 20 + 15) & ~15u) ||
        size != ((first + vertices * 6 + 15) & ~15u) ||
        u16(omd+48+faces*20) != 65535) return false;
    // Verified matrices are diagonal. Retain the actual field scale for
    // placing live actors. A guide vertex is already in actor units after
    // this transform. The walk page uses a separate scale above.
    const auto* matrix = omd + size + 0xa0;
    for (int i = 0; i < 16; ++i) {
        const auto f = real(matrix + 4 * i);
        if (!std::isfinite(f) || (i % 5 == 0 ? f <= 0 : f != 0)) return false;
    }
    if (real(matrix) != real(matrix+40)) return false;
    mesh = {omd + first, omd + 60, int(vertices), int(faces), real(matrix), true};
    return true;
}

// A four-corner plane has no independent navigable detail. Check that
// both faces really do cover four coplanar vertices, sharing one edge.
bool plane(const Mesh& m) {
    if (m.num_vertices != 4 || m.num_faces != 2) return false;
    unsigned used = 0;
    for (int i=0; i<2; ++i) {
        const auto* f = m.face(i);
        unsigned mask = 0;
        for (int j=0; j<3; ++j) {
            const auto a = u16(f+2*j);
            if (a >= 4 || (mask & (1u<<a)) ||
                i16(m.point(a)+2) != i16(m.vertices+2)) return false;
            mask |= 1u << a;
        }
        const auto* a = m.point(u16(f));
        const auto* b = m.point(u16(f+2));
        const auto* c = m.point(u16(f+4));
        if (std::int64_t(i16(b)-i16(a)) * (i16(c+4)-i16(a+4)) ==
            std::int64_t(i16(c)-i16(a)) * (i16(b+4)-i16(a+4))) return false;
        used |= mask;
    }
    return used == 15;
}

bool decode(const Blob& file, Visit visit, Mesh& result) {
    const bool walk = visit.walk;
    auto* b = file.bytes.get();
    if (!b || file.size < 128 || std::memcmp(b, "MAP1", 4)) return false;
    const auto page = u32(b+24), guide = u32(b+60);
    if (page < 128 || page >= file.size || (walk ? guide != 0 : guide < 128 || guide >= file.size))
        return false;
    for (int i = 3; i <= 7; ++i)
        if (u32(b+16+4*i)) return false;
    // The two visits to the same main road have a second flat auxiliary
    // plane. Only the primary page describes the road and all entrances.
    // Never merge these planes into the displayed silhouette.
    const bool main_road = visit.road && (visit.event == 389 || visit.event == 366);
    if ((u32(b+48) != 0) != main_road ||
        (main_road && (!u32(b+52) || u32(b+52) == u32(b+48)))) return false;
    for (int i = 8; i <= 9; ++i) {
        const auto extra = u32(b+16+4*i);
        if (!extra) continue;
        Mesh stub{};
        if (extra == page || extra < 128 || extra >= file.size ||
            !walk_mesh(b+extra, file.size-extra, stub) ||
            !plane(stub)) return false;
    }
    if (!walk_mesh(b+page, file.size-page, result)) return false;
    if (visit.road)
        return result.num_faces > 2 && result.num_faces <= FloorPlan::capacity &&
               result.num_vertices > 4 && result.num_vertices <= 3072;
    if (walk) return result.num_faces <= 511 && result.num_vertices <= 1024;
    return guide_mesh(b+guide, file.size-guide, result);
}

struct Edge { unsigned short a, b, index; };
static_assert(3*FloorPlan::capacity < 65536);

bool build(FloorPlan& plan, Mesh m, double& ox, double& oz, double& scale) {
    int xmin = 32767, xmax = -32768, zmin = 32767, zmax = -32768;
    for (int i = 0; i < m.num_vertices; ++i) {
        const auto* p = m.point(i);
        if (m.guide && i16(p+2) != i16(m.vertices+2)) return false;
        const auto x = i16(p), z = i16(p+4);
        xmin = std::min(xmin,x); xmax = std::max(xmax,x);
        zmin = std::min(zmin,z); zmax = std::max(zmax,z);
    }
    if (xmin == xmax || zmin == zmax || m.unit < 1e-9 || m.unit > 1e6) return false;
    const double k = 1000.0 / std::max(xmax-xmin, zmax-zmin);
    const auto point = [&](unsigned i) {
        const auto* p = m.point(i);
        return FloorPoint{int(std::lround(500 + (i16(p)   - (xmin+xmax)*.5) * k)),
                          int(std::lround(500 - (i16(p+4) - (zmin+zmax)*.5) * k))};
    };
    if (m.num_faces > FloorPlan::capacity) return false;
    std::vector<Edge> edges;
    edges.reserve(3*m.num_faces);
    plan.triangles.reserve(m.num_faces);
    int count = 0;
    for (int i = 0; i < m.num_faces; ++i) {
        const auto* f = m.face(i);
        const unsigned idx[] = {u16(f),u16(f+2),u16(f+4)};
        for (auto v : idx) if (v >= unsigned(m.num_vertices)) return false;
        if (!m.guide && (u32(f+12) & 15)) continue;
        FloorTriangle t{point(idx[0]), point(idx[1]), point(idx[2]), 0};
        if ((t.b.x-t.a.x)*(t.c.y-t.a.y) == (t.b.y-t.a.y)*(t.c.x-t.a.x)) continue;
        plan.triangles.push_back(t);
        for (int side = 0; side < 3; ++side) {
            const auto a = idx[side], b = idx[(side+1)%3];
            edges.push_back({std::uint16_t(std::min(a,b)), std::uint16_t(std::max(a,b)),
                             std::uint16_t(count*3+side)});
        }
        ++count;
    }
    if (!count) return false;
    const int n = int(edges.size());
    std::sort(edges.begin(),edges.end(),[](Edge a, Edge b){ return a.a == b.a ? a.b < b.b : a.a < b.a; });
    for (int i = 0; i < n;) {
        int j = i+1;
        while (j < n && edges[j].a == edges[i].a && edges[j].b == edges[i].b) ++j;
        const int id = edges[i].index;
        if (j == i+1) plan.triangles[id/3].edges |= 1u << (id%3);
        i = j;
    }
    ox = (xmin+xmax)*.5*m.unit;
    oz = (zmin+zmax)*.5*m.unit;
    scale = k / m.unit;
    plan.count = count;
    plan.authored = m.guide;
    return true;
}

// Bounds for one handler in an event's worker table. Only inspect data.
// No jumps are followed, scripts evaluated, or guest functions requested.
struct Worker {
    const Byte* code = nullptr;
    const Byte* ints = nullptr;
    const Byte* entries = nullptr;
    unsigned length = 0, type = 0, values = 0, count = 0;

    bool open(const Byte* b, std::size_t size, unsigned id) {
        const auto num = u16(b+52), start = u32(b+48);
        length = u32(b);
        if (id >= num || !inside(size,56,4*num) || !inside(size,start,length)) return false;
        const auto w = u32(b+56+4*id);
        if (w < 56+4*num || !inside(size,w,52)) return false;
        type = u16(b+w);
        count = u16(b+w+8);
        values = u16(b+w+4);
        const auto table = u32(b+w+32), constants = u32(b+w+24);
        if (!count || count > 256 || !inside(size,table,4*count) ||
            !inside(size,constants,4*values)) return false;
        code = b+start;
        entries = b+table;
        ints = b+constants;
        return true;
    }

    struct Entry {
        const Byte* pc = nullptr;
        unsigned remaining = 0;
        bool next(unsigned& op, unsigned& operand) {
            if (!remaining) return false;
            op = *pc++;
            --remaining;
            operand = 0;
            if (op & 0x80) {
                if (remaining < 2) return false;
                operand = u16(pc);
                pc += 2;
                remaining -= 2;
            }
            return true;
        }
    };
    Entry entry(unsigned index) const {
        if (index >= count) return {};
        const auto start = u32(entries+4*index);
        unsigned limit = length;
        for (unsigned i=0; i<count; ++i) {
            const auto at = u32(entries+4*i);
            if (at > start && at < limit) limit = at;
        }
        return start < limit ? Entry{code+start,limit-start} : Entry{};
    }
};

bool returns(unsigned op) {
    return op == 0x34 || (op >= 0x3c && op <= 0x40) || op == 0x54;
}

// Only a direct transfer from an edge/zone's touch entry. Require two
// constant arguments, a single transition and no branch.
int transfer(const Worker& w) {
    if (w.type != 2 && w.type != 3) return -1;
    auto entry = w.entry(4);
    int result = -1, room = -1, entrance = -1;
    unsigned op, arg;
    for (int i=0; i<96 && entry.next(op,arg); ++i) {
        if (returns(op)) return result;
        if ((op >= 0xb0 && op <= 0xb3) || (op >= 0xd5 && op <= 0xd7)) return -1;
        if (op == 0xad || op == 0xae) {
            if (op == 0xad && arg >= w.values) return -1;
            const auto value = op == 0xad ? u32(w.ints+4*arg) : arg;
            room = entrance;
            entrance = value < 32768 ? int(value) : -1;
            continue;
        }
        if (op == 0xb5 || op == 0xd8) {
            if (arg == 0x00ab || arg == 0x010c) return -1;
            if (arg == 0x0011) {
                if (room <= 0 || room >= 400 || entrance < 0 || entrance > 255 || result >= 0)
                    return -1;
                result = room;
            }
        }
        room = entrance = -1;
    }
    return -1;
}

// Roles describe what the worker's interaction can do. The live field
// reader still has to establish that this worker is enabled right now.
struct Role {
    bool counter = false, retail = false, rest = false;
};

Role inspect(const Worker& w, unsigned index, unsigned& budget) {
    auto entry = w.entry(index);
    unsigned op, arg, constant = 0;
    bool price = false, hp = false, mp = false, fade_in = false, fade_out = false;
    Role result{};
    for (int i=0; i<8192 && budget && entry.next(op,arg); ++i) {
        --budget;
        if (returns(op)) {
            result.rest = hp && mp && fade_in && fade_out;
            return result;
        }
        if (op == 0xad) {
            if (arg >= w.values) return {};
            constant = u32(w.ints + 4*arg);
            continue;
        }
        if (op == 0xb5 || op == 0xd8) {
            // Both price setup and an immediately literal shop-menu mode
            // must occur in this handler. An ordinary menu is insufficient.
            const auto mode = constant & 0xffff0000u;
            if (price && arg == 0x401d && (mode == 0x40020000u || mode == 0x40040000u))
                result.retail = true;
            price |= arg == 0x0225;
            result.counter |= arg == 0x0057;
            hp |= arg == 0x0171;
            mp |= arg == 0x0172;
            fade_in |= arg == 0x4003 || arg == 0x4004;
            fade_out |= arg == 0x4005 || arg == 0x4006 || arg == 0x4007;
        }
        constant = 0;
    }
    return {};
}

bool lodging(int room) {
    switch (room) {
    case 60: case 171: case 210: case 215: case 243: return true;
    default: return false;
    }
}
} // namespace

void FloorPlan::read_event(const Byte* file, std::size_t bytes) {
    if (!file || bytes < 8 || file[0] != 'E' || file[1] != 'V') return;
    const auto start = u32(file+4);
    if (start < 8 || !inside(bytes,start,56)) return;
    const Byte* b = file+start;
    const auto size = bytes-start;
    // Save spheres also heal. Restrict rest counters to a stationary
    // interaction in a documented lodging area, never a passing actor.
    const auto num = u16(b+52);
    if (!num || num > 512 || !inside(size,56,4*num)) return;
    unsigned budget = 256*1024;
    for (unsigned id=0; id<num && budget; ++id) {
        Worker w;
        if (!w.open(b,size,id) || (w.type != 1 && w.type != 3)) continue;
        const bool fixed = w.type == 3;
        if (fixed && !inspect(w,0,budget).counter) continue;
        bool shop = false, rest = false;
        const auto limit = std::min(w.count, sequel_ && cached_ == 83 ? 10u : 3u);
        for (unsigned j=1; j<limit; ++j) {
            auto role = inspect(w,j,budget);
            shop |= role.retail;
            rest |= role.rest && fixed && !sequel_ && lodging(cached_);
        }
        if (!shop && !rest) continue;
        if (service_count_ >= int(std::size(services_))) { service_count_ = 0; break; }
        services_[service_count_++] = {int(id),fixed,shop,rest};
    }
    const auto aux = u32(b+44);
    if (!aux || !inside(size,aux,28)) return;
    const auto rows = u32(b+aux+24);
    if (!rows || !inside(size,rows,4)) return;
    const auto count = u32(b+rows);
    if (count > std::size(doors_) || !inside(size,rows+4,count*8)) return;
    for (unsigned i=0; i<count; ++i) {
        const auto* row = b+rows+4+i*8;
        if (u32(row) != 0x102 || u16(row+6)) continue;
        const auto id = u16(row+4);
        Worker w;
        if (!w.open(b,size,id)) continue;
        const auto target = transfer(w);
        if (target > 0 && target != cached_) doors_[door_count_++] = {int(id),target};
    }
}

int FloorPlan::destination(int worker) const {
    if (count && worker >= 0)
        for (int i=0; i<door_count_; ++i)
            if (doors_[i].worker == worker) return doors_[i].room;
    return -1;
}

bool FloorPlan::shop_worker(int id) const {
    for (int i=0; i<service_count_; ++i) if (services_[i].worker == id) return services_[i].shop;
    return false;
}

bool FloorPlan::inn_worker(int id) const {
    for (int i=0; i<service_count_; ++i) if (services_[i].worker == id) return services_[i].rest;
    return false;
}

int FloorPlan::service_trigger_count() const {
    int n = 0;
    for (int i=0; i<service_count_; ++i) n += services_[i].fixed;
    return n;
}

int FloorPlan::service_trigger(int index) const {
    if (index < 0) return -1;
    for (int i=0; i<service_count_; ++i)
        if (services_[i].fixed && index-- == 0) return services_[i].worker;
    return -1;
}

bool FloorPlan::can_load(bool x2, int room) {
    return visit(x2,room).event > 0;
}

void FloorPlan::reset() {
    std::vector<FloorTriangle>().swap(triangles);
    count = door_count_ = service_count_ = 0;
    authored = indexed_ = false;
    cached_ = -1;
    keys_ = {};
    reader_ = nullptr;
    owner_ = nullptr;
}

bool FloorPlan::load(const EdenDsmodHostApi* host, bool x2, int room) {
    if (!host || !host->read_romfs || (host->get_i64 &&
        !host->get_i64(host->userdata, x2 ? "__source:aoc" : "__source:romfs", -1))) {
        reset();
        return false;
    }
    if (reader_ != host->read_romfs || owner_ != host->userdata || sequel_ != x2) {
        reset();
        reader_ = host->read_romfs;
        owner_ = host->userdata;
        sequel_ = x2;
    }
    if (room == cached_) return count > 0;
    triangles.clear();
    count = door_count_ = service_count_ = 0;
    authored = false;
    cached_ = room;
    const auto v = visit(x2, room);
    if (v.event <= 0 || v.event >= int(keys_.size())) return false;
    Archive archive(*host, x2 ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf");
    if (!indexed_) indexed_ = read_keys(archive, x2, keys_);
    if (!indexed_) return false;
    const auto& key = keys_[room];
    if (!key.stem[0]) return false;
    char path[128];
    const int length = std::snprintf(path, sizeof(path), "%s%.4s/%s/bin/%s",
                                     root(x2), key.stem, key.stem, key.file);
    if (length <= 0 || length >= int(sizeof(path))) return false;
    {
        auto data = archive.member(key.slot, path);
        Mesh m{};
        if (!decode(data, v, m) || !build(*this,m,center_x_,center_z_,scale_)) {
            triangles.clear();
            return false;
        }
    }
    if (key.event[0]) {
        const int len = std::snprintf(path,sizeof(path),"%s%.2s/%s/%s.ebp",
                                      scripts(x2),key.event,key.event,key.event);
        if (len > 0 && len < int(sizeof(path))) {
            const auto event = archive.member(key.script,path);
            read_event(event.bytes.get(),event.size);
        }
    }
    return true;
}

bool FloorPlan::project(float x, float z, FloorPoint& out) const {
    if (!count || !std::isfinite(x) || !std::isfinite(z)) return false;
    double u = 500 + (x-center_x_)*scale_, v = 500 - (z-center_z_)*scale_;
    if (u <= -0.5 || u >= 1000.5 || v <= -0.5 || v >= 1000.5) return false;
    out = {int(std::lround(u)), int(std::lround(v))};
    return true;
}

} // namespace spira::atlas
