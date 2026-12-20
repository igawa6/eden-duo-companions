// SPDX-License-Identifier: GPL-3.0-or-later
// Desktop test, no game data: a made-up game memory with the same links as 1.25.3 read through the
// host API, made-up text tables in made-up zips, and made-up map pieces.
#include "ddv_reader.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {
using u8 = std::uint8_t;
std::map<std::uint64_t, std::vector<u8>> mem; // block start -> bytes
std::map<std::string, double> nums;
std::map<std::string, std::string> texts;
int failures = 0;
std::vector<u8>* Block(std::uint64_t at, std::size_t n, std::uint64_t& o) {
    for (auto& [b, v] : mem)
        if (at >= b && at + n <= b + v.size()) {
            o = at - b;
            return &v;
        }
    return nullptr;
}
EdenDsmodBool Mapped(void*, std::uint64_t at, std::uint64_t n) {
    std::uint64_t o;
    return Block(at, n, o) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}
EdenDsmodBool ReadM(void*, std::uint64_t at, void* out, std::size_t n) {
    std::uint64_t o;
    auto* v = Block(at, n, o);
    if (!v)
        return EDEN_DSMOD_FALSE;
    std::memcpy(out, v->data() + o, n);
    return EDEN_DSMOD_TRUE;
}
void PubI(void*, const char* k, std::int64_t v) {
    nums[k] = static_cast<double>(v);
}
void PubF(void*, const char* k, double v) {
    nums[k] = v;
}
void PubT(void*, const char* k, const char* v) {
    texts[k] = v;
}
template <class T> void Put(std::uint64_t at, T v) {
    std::uint64_t o;
    auto* b = Block(at, sizeof v, o);
    if (!b) {
        std::printf("bad put %llx\n", static_cast<unsigned long long>(at));
        std::abort();
    }
    std::memcpy(b->data() + o, &v, sizeof v);
}
void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}
bool Near(double a, double b, double e = 0.01) {
    return std::abs(a - b) <= e;
}

// ---- made-up files ----
void Le(std::vector<u8>& b, std::uint64_t v, int n) {
    for (int i = 0; i < n; ++i)
        b.push_back(static_cast<u8>(v >> (8 * i)));
}
void Str(std::vector<u8>& b, std::string_view s) {
    b.insert(b.end(), s.begin(), s.end());
}
void Varint(std::vector<u8>& b, std::uint64_t v) {
    for (; v >= 0x80; v >>= 7)
        b.push_back(static_cast<u8>(v | 0x80));
    b.push_back(static_cast<u8>(v));
}
std::vector<u8> Field(int f, const std::vector<u8>& body) {
    std::vector<u8> b;
    Varint(b, static_cast<std::uint64_t>(f) << 3 | 2);
    Varint(b, body.size());
    b.insert(b.end(), body.begin(), body.end());
    return b;
}
std::vector<u8> Bytes(std::string_view s) {
    return {s.begin(), s.end()};
}
// The text table: a stray entry, then the eight area keys named "Area 0" .. "Area 7".
std::vector<u8> LocBin() {
    std::vector<u8> t;
    auto entry = [&](std::string_view k, std::string_view v) {
        auto e = Field(1, Bytes(k));
        const auto val = Field(2, Bytes(v));
        e.insert(e.end(), val.begin(), val.end());
        const auto f = Field(1, e);
        t.insert(t.end(), f.begin(), f.end());
    };
    entry("other_key", "Not this");
    for (int i = 0; i < ddv::AreaCount; ++i)
        entry(ddv::AreaKeys[static_cast<std::size_t>(i)], "Area " + std::to_string(i));
    return t;
}
// LocBin() deflated (zlib level 9, raw).
const std::vector<u8> LocBinDeflated{
    0x75, 0xce, 0x39, 0x0e, 0xc2, 0x30, 0x14, 0x84, 0xe1, 0x0e, 0xc1, 0x2b, 0x23, 0x21, 0xb1, 0x34,
    0x11, 0x4b, 0x43, 0xc5, 0x4e, 0xcd, 0x05, 0xb8, 0x82, 0x35, 0x49, 0x5e, 0xb0, 0x15, 0xc7, 0x96,
    0x6c, 0x27, 0x11, 0xb7, 0x87, 0xc2, 0x74, 0x4e, 0x37, 0xc5, 0x27, 0xcd, 0x4f, 0x73, 0x9a, 0xd9,
    0x20, 0xd9, 0x89, 0x86, 0x3f, 0xd9, 0xf4, 0x65, 0x43, 0x1e, 0xa4, 0xf2, 0xb4, 0xa1, 0x85, 0x46,
    0xc1, 0x5a, 0xf4, 0x4a, 0x6b, 0xbc, 0x59, 0xc0, 0x31, 0x44, 0xc1, 0x28, 0x65, 0x36, 0x79, 0xfe,
    0x76, 0x7e, 0xa4, 0x1d, 0xad, 0x12, 0x66, 0xe0, 0xa0, 0x61, 0xaa, 0xa8, 0x4e, 0xb4, 0xa5, 0x65,
    0x42, 0xb5, 0x8c, 0xca, 0x0e, 0x11, 0x9d, 0x47, 0xee, 0x3a, 0x57, 0xc0, 0x44, 0x73, 0xa1, 0x3d,
    0xad, 0x13, 0xc6, 0xa3, 0x87, 0x31, 0xf8, 0x57, 0x5d, 0x47, 0xfe, 0x6a, 0xeb, 0xd8, 0x87, 0x88,
    0x6e, 0x74, 0xa0, 0x3c, 0x81, 0x2a, 0xb8, 0xa6, 0xb5, 0x9d, 0x09, 0x50, 0xc6, 0x47, 0x7b, 0x1f,
    0x69, 0x2b, 0xb5, 0xaa, 0xeb, 0x68, 0x1e, 0x5f};
struct Member {
    std::string name;
    int method;
    std::vector<u8> packed;
    std::size_t plain;
};
std::vector<u8> Zip(const std::vector<Member>& members) {
    std::vector<u8> z, dir;
    for (const auto& m : members) {
        const std::size_t at = z.size();
        Le(z, 0x04034b50, 4), Le(z, 20, 2), Le(z, 0, 2), Le(z, m.method, 2), Le(z, 0, 4), Le(z, 0, 4);
        Le(z, m.packed.size(), 4), Le(z, m.plain, 4), Le(z, m.name.size(), 2), Le(z, 3, 2);
        Str(z, m.name), Str(z, "xyz");
        z.insert(z.end(), m.packed.begin(), m.packed.end());
        Le(dir, 0x02014b50, 4), Le(dir, 20, 2), Le(dir, 20, 2), Le(dir, 0, 2), Le(dir, m.method, 2);
        Le(dir, 0, 4), Le(dir, 0, 4), Le(dir, m.packed.size(), 4), Le(dir, m.plain, 4);
        Le(dir, m.name.size(), 2), Le(dir, 0, 2), Le(dir, 0, 2), Le(dir, 0, 2), Le(dir, 0, 2), Le(dir, 0, 4);
        Le(dir, at, 4), Str(dir, m.name);
    }
    const std::size_t dir_at = z.size();
    z.insert(z.end(), dir.begin(), dir.end());
    Le(z, 0x06054b50, 4), Le(z, 0, 4), Le(z, members.size(), 2), Le(z, members.size(), 2);
    Le(z, dir.size(), 4), Le(z, dir_at, 4), Le(z, 0, 2);
    return z;
}
ce_unity::RangeReader Files(std::map<std::string, std::vector<u8>> files) {
    auto shared = std::make_shared<std::map<std::string, std::vector<u8>>>(std::move(files));
    ce_unity::RangeReader r;
    r.size = [shared](std::string_view p) -> std::optional<std::uint64_t> {
        const auto it = shared->find(std::string{p});
        if (it == shared->end())
            return std::nullopt;
        return it->second.size();
    };
    r.read = [shared](std::string_view p, std::uint64_t at, u8* out, std::size_t n) {
        const auto it = shared->find(std::string{p});
        if (it == shared->end() || at > it->second.size() || n > it->second.size() - at)
            return false;
        std::memcpy(out, it->second.data() + at, n);
        return true;
    };
    return r;
}
// A Texture2D object laid out as Unity 6000.0 writes it (no type trees).
std::vector<u8> Texture2D(std::string_view name, int w, int h, std::uint32_t stream_size, bool trailing = false) {
    std::vector<u8> b;
    auto align = [&] {
        while (b.size() % 4)
            b.push_back(0);
    };
    Le(b, name.size(), 4), Str(b, name), align();
    Le(b, 0, 4), Le(b, w, 4), Le(b, h, 4), Le(b, stream_size, 4), Le(b, 0, 4), Le(b, 50, 4), Le(b, 1, 4);
    Le(b, 0x00010000, 4); // readable, preprocessed, ignore mipmap limit
    Le(b, 0, 4);          // mipmap limit group name
    for (int v : {1, 0, 1, 2, 1, 1, 0, 1, 1, 1, 6, 1})
        Le(b, static_cast<std::uint64_t>(v), 4);
    Le(b, 92, 4);
    for (int i = 0; i < 23; ++i)
        Le(b, i == 2 ? 3u : 0u, 4); // platform blob: block height 1 << 3
    Le(b, 0, 4);                     // image data (streamed instead)
    Le(b, 0x8c60, 8), Le(b, stream_size, 4);
    const std::string path = "archive:/CAB-0/CAB-0.resS";
    Le(b, path.size(), 4), Str(b, path), align();
    if (trailing)
        Le(b, 0, 4);
    return b;
}
ce_unity::Image Solid(std::uint32_t w, std::uint32_t h, u8 r, u8 g, u8 bl, u8 a) {
    ce_unity::Image im{w, h, {}};
    for (std::uint32_t i = 0; i < w * h; ++i)
        im.rgba.insert(im.rgba.end(), {r, g, bl, a});
    return im;
}
} // namespace

int main() {
    using namespace ddv;
    // ---- the text table: stored and deflated zips, a member that is not there ----
    const auto table = LocBin();
    const auto names = ParseLocBin(table, AreaKeys);
    Check(names[0] == "Area 0" && names[3] == "Area 3" && names[7] == "Area 7", "text table keys");
    const auto stored = Zip({{"other.locbin", 0, Bytes("abc"), 3}, {"menu.locbin", 0, table, table.size()}});
    const auto deflated = Zip({{"menu.locbin", 8, LocBinDeflated, table.size()}});
    const auto files = Files({{"stored.zip", stored}, {std::string{TextZip}, deflated}});
    const auto a = ReadZipMember(files, "stored.zip", "menu.locbin");
    const auto b = ReadZipMember(files, TextZip, "menu.locbin");
    Check(a && *a == table, "stored zip member");
    Check(b && *b == table, "deflated zip member");
    Check(!ReadZipMember(files, "stored.zip", "nope.locbin") && !ReadZipMember(files, "missing.zip", "menu.locbin"),
          "missing member or zip");
    auto cut = stored;
    cut.resize(cut.size() - 30);
    Check(!ReadZipMember(Files({{"cut.zip", cut}}), "cut.zip", "menu.locbin"), "truncated zip");
    Check(ParseLocBin(std::vector<u8>{0x0a, 0x7f, 0x01}, AreaKeys)[0].empty(), "broken text table");

    // ---- Texture2D objects ----
    const auto tex = ParseTexture2D(Texture2D("bg_map_part_test", 588, 352, 102400));
    Check(tex && tex->name == "bg_map_part_test" && tex->width == 588 && tex->height == 352 && tex->format == 50,
          "texture header");
    Check(tex && tex->stream_offset == 0x8c60 && tex->stream_size == 102400 &&
              tex->stream_path == "archive:/CAB-0/CAB-0.resS" && tex->image_data.empty(),
          "texture stream");
    Check(tex && tex->platform_blob.size() == 92 && tex->platform_blob[8] == 3, "texture platform blob");
    Check(!ParseTexture2D(Texture2D("x", 4, 4, 16, true)), "trailing bytes rejected");
    auto short_tex = Texture2D("x", 4, 4, 16);
    short_tex.resize(short_tex.size() - 8);
    Check(!ParseTexture2D(short_tex), "short object rejected");
    Check(!ParseTexture2D(Texture2D("x", 0, 4, 16)), "empty texture rejected");

    // ---- resizing and the composite sizes ----
    const auto half = Resize(Solid(64, 32, 200, 100, 50, 255), 32, 16);
    Check(half.width == 32 && half.height == 16 && half.rgba.size() == 32 * 16 * 4, "resize size");
    Check(half.rgba[0] == 200 && half.rgba[1] == 100 && half.rgba[2] == 50 && half.rgba[3] == 255, "resize keeps a flat colour");
    const auto clear = Resize(Solid(10, 10, 255, 0, 0, 0), 7, 7);
    Check(clear.rgba[3] == 0 && clear.rgba[(3 * 7 + 3) * 4 + 3] == 0, "resize keeps clear clear");
    Check(ScaledSide(1304) == 913 && ScaledSide(2040) == 1428 && ScaledSide(352) == 246, "composite sizes");

    // ---- the area grid from where the pieces are opaque ----
    Art art{files};
    Check(art.AreaAt(-1062, -1055) == -1 && !art.AreaName(0), "nothing known before the pieces load");
    Check(art.LoadNames() && std::string{art.AreaName(3)} == "Area 3" && !art.AreaName(8) && !art.AreaName(-1),
          "names from the game's text table");
    for (std::size_t i = 0; i < Pieces.size(); ++i)
        art.AddCoverage(i, Solid(8, 8, 0, 0, 0, 255));
    Check(art.AreaAt(-1062, -1300) == 1 && art.AreaAt(1900, -1500) == 0 && art.AreaAt(2140, -1640) == -1, "area lookup");
    Check(art.AreaAt(39.5, 936.8) == 3 && art.AreaAt(-32, -538) == 2, "later pieces lie on top");
    Check(art.AreaAt(-5000, 0) == -1 && art.AreaAt(0, 1651) == -1, "outside the map");
    Art holes{files};
    holes.AddCoverage(1, Solid(8, 8, 0, 0, 0, 100)); // see-through beach: no area
    Check(holes.AreaAt(1900, -1500) == -1, "see-through pixels are not an area");
    Check(!holes.LoadImage("module:ddv:map/beach") && !holes.LoadImage("module:ddv:map/nope") &&
              !holes.LoadImage("composite:valley"),
          "no map bundle: no image");
    Check(holes.MissingArt() && !art.MissingArt(), "a piece that could not be read is reported");

    // ---- the player in a made-up game ----
    const std::uint64_t main_base = 0x7a00000000, klass = 0x4000001000, name = 0x4000002000,
                        statics = 0x4000003000, root = 0x4000004000, avatar = 0x4000005000,
                        tr = 0x4000006000, native = 0x4000007000, hier = 0x4000008000,
                        local = 0x4000009000, parents = 0x400000a000, stack = 0x400000b000,
                        list = 0x400000c000;
    mem[main_base] = std::vector<u8>(0xC000000);
    for (std::uint64_t blk : {klass, name, statics, root, avatar, tr, native, hier, local, parents, stack, list})
        mem[blk] = std::vector<u8>(0x1000);
    Put(main_base + off::SystemRootClassVar, klass);
    std::memcpy(mem[name].data(), "SystemRoot", 11);
    Put(klass + off::ClassName, name);
    Put(klass + off::ClassStatics, statics);
    Put(statics, root);
    Put(root + off::RootAvatar, avatar);
    Put(avatar + off::AvatarTransform, tr);
    Put(root + off::RootSceneStack, stack);
    Put(stack + off::SceneStackList, list);
    Put(list + off::ListSize, std::int32_t{1});
    Put(tr + off::ObjectNative, native);
    Put(native + off::TransformHierarchy, hier);
    Put(native + off::TransformIndex, std::int32_t{2});
    Put(hier + off::HierarchyLocal, local);
    Put(hier + off::HierarchyParents, parents);
    // index 0: scene root (identity); index 2: the player at (-10.6, 9.0, 33.1), turned 90 degrees
    // about y (facing +x, so map-right: heading 90).
    const float s = std::sqrt(0.5f);
    const float root_t[12]{0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0};
    const float me_t[12]{-10.6f, 9.0f, 33.0968f, 0, 0, s, 0, s, 1, 1, 1, 0};
    std::memcpy(mem[local].data(), root_t, sizeof root_t);
    std::memcpy(mem[local].data() + 2 * off::LocalStride, me_t, sizeof me_t);
    Put(parents, std::int32_t{-1});
    Put(parents + 8, std::int32_t{0});
    Put(avatar + off::AvatarArea, std::uint64_t{0x0000000300000001}); // has value, 3

    EdenDsmodHostApi h{};
    h.main_base = main_base;
    h.is_mapped = Mapped;
    h.read_memory = ReadM;
    h.publish_i64 = PubI;
    h.publish_f64 = PubF;
    h.publish_text = PubT;
    Pose p;
    Check(ReadPose(h, p), "reads the player");
    Check(p.has_area && p.area == 3, "the game's area");
    Check(Near(p.x, -10.6) && Near(p.z, 33.0968), "position");
    Check(Near(p.heading, 90, 0.5), "heading 90");
    Reader r{&art};
    r.Sample(h);
    Check(nums["ddv.ready"] == 1 && nums["map.on"] == 1 && nums["map.off"] == 0 && nums["map.noart"] == 0, "map on");
    // the third calibration point: the game's own marker sat at (-109.515, 354.385)
    Check(Near(nums["map.me_x"], -109.515, 0.05) && Near(nums["map.me_y"], 354.385, 0.05), "map position");
    Check(texts["map.area"] == "Area 3", "area name from the game's text");
    // the host clears published values every tick: a tick inside the read interval sends them again
    nums.clear();
    texts.clear();
    r.Sample(h);
    Check(nums["ddv.ready"] == 1 && nums["map.on"] == 1 && texts["map.area"] == "Area 3", "republished every tick");
    Reader no_art;
    no_art.Sample(h);
    Check(nums["map.on"] == 1 && texts["map.area"] == "Dreamlight Valley", "no names read: the game's name");
    Reader no_pictures{&holes};
    no_pictures.Sample(h);
    Check(nums["map.noart"] == 1, "missing pictures published");

    // the arrow follows the direction of travel once the player moves: two steps west
    float west_t[12]{-10.6f, 9.0f, 33.0968f, 0, 0, s, 0, s, 1, 1, 1, 0};
    for (int step = 1; step <= 2; ++step) {
        west_t[0] = -10.6f - static_cast<float>(step);
        std::memcpy(mem[local].data() + 2 * off::LocalStride, west_t, sizeof west_t);
        std::this_thread::sleep_for(std::chrono::milliseconds(110));
        r.Sample(h);
    }
    Check(Near(nums["map.heading"], 270, 0.5), "arrow follows travel (west)");
    std::memcpy(mem[local].data() + 2 * off::LocalStride, me_t, sizeof me_t);

    // a parent that moves and turns the player
    Put(native + off::TransformIndex, std::int32_t{3});
    const float par_t[12]{100, 0, 50, 0, 0, s, 0, s, 2, 2, 2, 0}; // at (100, 0, 50), turned 90 degrees, scale 2
    const float kid_t[12]{0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0};    // one unit ahead of it
    std::memcpy(mem[local].data() + 1 * off::LocalStride, par_t, sizeof par_t);
    std::memcpy(mem[local].data() + 3 * off::LocalStride, kid_t, sizeof kid_t);
    Put(parents + 4, std::int32_t{0});
    Put(parents + 12, std::int32_t{1});
    Check(ReadPose(h, p) && Near(p.x, 102) && Near(p.z, 50) && Near(p.heading, 90, 0.5), "parent transform");

    // just loaded: the game has not named the area yet, the map does (the top piece here)
    Put(native + off::TransformIndex, std::int32_t{2});
    Put(avatar + off::AvatarArea, std::uint64_t{0});
    Reader r1{&art};
    r1.Sample(h);
    Check(nums["map.on"] == 1 && texts["map.area"] == "Area " + std::to_string(art.AreaAt(-109.515, 354.385)),
          "area from the map before the game names it");
    // an area the valley map does not have (a realm's own type): no marker
    Put(avatar + off::AvatarArea, std::uint64_t{0x0000000900000001});
    Reader r4{&art};
    r4.Sample(h);
    Check(nums["map.on"] == 0 && nums["map.off"] == 1, "unknown area: marker hidden");
    Put(avatar + off::AvatarArea, std::uint64_t{0});
    // indoors: a second scene on the stack (the house's own coordinates would land in the meadow)
    Put(list + off::ListSize, std::int32_t{2});
    Reader r2{&art};
    r2.Sample(h);
    Check(nums["map.on"] == 0 && nums["map.off"] == 1 && std::isnan(nums["map.me_x"]), "marker hides indoors");
    Put(list + off::ListSize, std::int32_t{1});
    // title screen: no avatar yet
    Put(root + off::RootAvatar, std::uint64_t{0});
    Reader r3{&art};
    r3.Sample(h);
    Check(nums["ddv.ready"] == 0 && nums["map.on"] == 0 && nums["map.off"] == 0, "waits for a save");
    // a wrong class at the fixed place: never read further
    std::memcpy(mem[name].data(), "Something", 10);
    Check(!ReadPose(h, p), "other class rejected");
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
