// PC test of the asset layer: pak v8 reader, cooked texture parser, block-linear deswizzle, BGRA8 / DXT1 / DXT5 decoders, resampler,
// font validation and the Art class (index, icon match, keys), with synthetic and hostile input. Everything is built here from layout
// constants (art_fixtures.h); no game data is read unless MCD_DUMP names a dump folder (the optional real-data section at the end,
// which compares decoded textures with PNG references the art probe made).
//
//   build and run: the CMake test dsmod-mcd-art; exit code 0 = every check passed
#include <array>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>

#include "01006C100EC08000_art_fixtures.h"
#include "mcd_art.h"

using namespace McdArt;
using fx::Bytes;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("FAIL line %d: %s\n", __LINE__, #cond);              \
        }                                                                    \
    } while (0)

using Px = std::array<std::uint8_t, 4>;

// ---------------------------------------------------------------------------------------------------- pak: footer
static void TestFooter() {
    Bytes b;
    fx::PZ(b, 300);
    fx::Footer(b, 100, 50);
    const std::uint64_t fsize = b.size();
    const Bytes tail(b.end() - 189, b.end());
    PakFooter f;
    CHECK(ParseFooter(tail.data(), tail.size(), fsize, f)); // the bare 189 byte footer is enough
    // the reader hands over min(file size, 512) bytes
    const Bytes t512(b.end() - std::min<std::size_t>(b.size(), 512), b.end());
    CHECK(ParseFooter(t512.data(), t512.size(), fsize, f));
    CHECK(f.version == 8 && f.index_offset == 100 && f.index_size == 50 && !f.encrypted);
    auto make = [&](std::uint64_t io, std::uint64_t is, std::uint32_t ver, std::uint8_t enc, std::uint32_t magic, std::size_t pre = 300) {
        Bytes x;
        fx::PZ(x, pre);
        fx::Footer(x, io, is, ver, enc, magic);
        PakFooter g;
        const Bytes t(x.end() - std::min<std::size_t>(x.size(), 512), x.end());
        return ParseFooter(t.data(), t.size(), x.size(), g);
    };
    CHECK(make(100, 50, 8, 0, 0x5A6F12E1u));
    CHECK(!make(100, 50, 8, 0, 0x5A6F12E2u));            // wrong magic
    CHECK(!make(100, 50, 7, 0, 0x5A6F12E1u));            // version 7
    CHECK(!make(100, 50, 9, 0, 0x5A6F12E1u));            // version 9
    CHECK(!make(100, 50, 8, 1, 0x5A6F12E1u));            // encrypted index
    CHECK(!make(100, 0, 8, 0, 0x5A6F12E1u));             // empty index
    CHECK(!make(0xFFFFFFFFFFFFFFF0ull, 50, 8, 0, 0x5A6F12E1u)); // offset past EOF
    CHECK(!make(100, 0xFFFFFFFFFFFFFFF0ull, 8, 0, 0x5A6F12E1u)); // size past EOF
    CHECK(!make(100, 100ull << 20, 8, 0, 0x5A6F12E1u));  // over the 64 MiB cap
    CHECK(!make(250, 100, 8, 0, 0x5A6F12E1u));           // index runs into the footer
    CHECK(!make(0, 0xFFFFFFFFFFFFFFFFull, 8, 0, 0x5A6F12E1u)); // 64-bit wrap
    CHECK(!ParseFooter(nullptr, 0, 0, f));
    const Bytes tiny(10, 0);
    CHECK(!ParseFooter(tiny.data(), tiny.size(), 10, f));
    CHECK(!ParseFooter(t512.data(), t512.size(), 100, f)); // file smaller than the tail it claims
}

// ---------------------------------------------------------------------------------------------------- pak: index
static bool Idx(const Bytes& idx, std::uint64_t data_end, IndexStats& st, PakIndex& into, KeepFn keep = nullptr) {
    const std::uint32_t id = into.AddPakName("t.pak");
    return ParseIndex(idx.data(), idx.size(), data_end, id, keep, into, st);
}

static Bytes IndexOf(const std::vector<std::tuple<std::string, std::uint64_t, std::uint64_t, std::uint64_t, std::uint8_t>>& es, const std::string& mount = "../../../") {
    Bytes idx;
    fx::PStr(idx, mount);
    fx::P32(idx, static_cast<std::uint32_t>(es.size()));
    for (const auto& e : es)
        fx::IndexEntry(idx, std::get<0>(e), std::get<1>(e), std::get<2>(e), std::get<3>(e), std::get<4>(e));
    return idx;
}

static void TestIndex() {
    IndexStats st;
    {
        PakIndex p;
        const Bytes idx = IndexOf({{"Dungeons/Content/A/B.uexp", 0, 100, 100, 0}, {"Dungeons/Content/C.uexp", 150, 20, 20, 0}});
        CHECK(Idx(idx, 1000, st, p));
        CHECK(st.declared == 2 && st.kept == 2 && st.rejected == 0 && p.size() == 2);
        CHECK(p.Find("dungeons/content/a/b.uexp") && p.Find("DUNGEONS/CONTENT/A/B.UEXP") && p.Find("../../../Dungeons/Content/A/B.uexp"));
        CHECK(!p.Find("dungeons/content/a/b") && !p.Find(""));
    }
    {   // the mount point may be empty; the entry name then carries the whole path
        PakIndex p;
        CHECK(Idx(IndexOf({{"../../../Dungeons/Content/X.uexp", 0, 10, 10, 0}}, ""), 1000, st, p) && p.Find("dungeons/content/x.uexp"));
    }
    {   // entries whose bytes would not lie before the index are refused one by one, the pak stays usable
        PakIndex p;
        const Bytes idx = IndexOf({{"a", 960, 100, 100, 0},                      // runs past data_end
                                   {"b", 5000, 10, 10, 0},                        // starts past data_end
                                   {"c", 0, 10, 20, 0},                           // csz != usz for an uncompressed entry
                                   {"d", 0xFFFFFFFFFFFFFFF0ull, 100, 100, 0},    // offset near 2^64
                                   {"e", 900, 0xFFFFFFFFFFFFFFF0ull, 0xFFFFFFFFFFFFFFF0ull, 0}, // size near 2^64
                                   {"f", 0, 10, 10, 0}});
        CHECK(Idx(idx, 1000, st, p));
        CHECK(st.declared == 6 && st.rejected == 5 && st.kept == 1 && p.Find("f") && !p.Find("a") && !p.Find("b") && !p.Find("c") && !p.Find("d") && !p.Find("e"));
    }
    {   // an entry that overlaps the index (data_end is where the index starts)
        PakIndex p;
        CHECK(Idx(IndexOf({{"x", 951, 0, 0, 0}, {"y", 950, 0, 0, 0}}), 1000, st, p));
        CHECK(!p.Find("x") && p.Find("y")); // 50 byte record: offset 950 fits exactly, 951 does not
    }
    {   // compressed entries are listed but never readable
        PakIndex p;
        CHECK(Idx(IndexOf({{"z", 10, 30, 90, 1}}), 1000, st, p) && p.Find("z") && p.Find("z")->compressed);
        fx::Files fl;
        const PakEntry* e = p.Find("z");
        Bytes out;
        CHECK(!p.Read(fl.Fn(), *e, out));
    }
    {   // hostile blobs
        PakIndex p;
        Bytes good = IndexOf({{"a", 0, 10, 10, 0}, {"b", 20, 10, 10, 0}});
        CHECK(Idx(good, 1000, st, p));
        for (std::size_t cut = 0; cut + 1 < good.size(); ++cut) { // every truncation fails closed and adds nothing
            PakIndex q;
            const Bytes t(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(cut));
            CHECK(!Idx(t, 1000, st, q) && q.size() == 0);
        }
        Bytes extra = good;
        extra.push_back(0);                                   // trailing byte: the blob must be consumed exactly
        PakIndex q1;
        CHECK(!Idx(extra, 1000, st, q1) && q1.size() == 0);
        Bytes huge = good;                                    // count field = 0xFFFFFFFF (offset 4 + len of the mount FString)
        huge[14] = 0xFF; huge[15] = 0xFF; huge[16] = 0xFF; huge[17] = 0xFF;
        PakIndex q2;
        CHECK(!Idx(huge, 1000, st, q2) && q2.size() == 0);
        Bytes many = good;                                    // count = 1000000 (within the cap) but the blob holds two
        many[14] = 0x40; many[15] = 0x42; many[16] = 0x0F; many[17] = 0;
        PakIndex q3;
        CHECK(!Idx(many, 1000, st, q3) && q3.size() == 0);
        PakIndex q4;
        CHECK(!Idx(Bytes{}, 1000, st, q4));
        CHECK(!Idx(Bytes(7, 0), 1000, st, q4));
        // an entry name of 100000 bytes, no NUL, a negative (UTF-16) length, a zero length
        Bytes longname;
        fx::PStr(longname, "../../../");
        fx::P32(longname, 1);
        fx::P32(longname, 100000);
        longname.insert(longname.end(), 100000, 'a');
        PakIndex q5;
        CHECK(!Idx(longname, 1000, st, q5));
        Bytes nonul;
        fx::PStr(nonul, "../../../");
        fx::P32(nonul, 1);
        fx::P32(nonul, 3);
        nonul.insert(nonul.end(), {'a', 'b', 'c'});
        fx::PZ(nonul, 60);
        PakIndex q6;
        CHECK(!Idx(nonul, 1000, st, q6));
        Bytes u16;
        fx::PStr(u16, "../../../");
        fx::P32(u16, 1);
        fx::P32(u16, static_cast<std::uint32_t>(-3)); // 3 UTF-16 units: 'a' 'b' NUL
        u16.insert(u16.end(), {'a', 0, 'b', 0, 0, 0});
        fx::P64(u16, 0); fx::P64(u16, 5); fx::P64(u16, 5); fx::P8(u16, 0); fx::PZ(u16, 20); fx::P8(u16, 0); fx::P32(u16, 0);
        PakIndex q7;
        CHECK(Idx(u16, 1000, st, q7) && q7.Find("ab"));
        Bytes blocks;                                         // a compressed entry declaring 4 billion blocks
        fx::PStr(blocks, "");
        fx::P32(blocks, 1);
        fx::PStr(blocks, "x");
        fx::P64(blocks, 0); fx::P64(blocks, 5); fx::P64(blocks, 5); fx::P8(blocks, 1); fx::PZ(blocks, 20); fx::P32(blocks, 0xFFFFFFFFu);
        fx::PZ(blocks, 64);
        PakIndex q8;
        CHECK(!Idx(blocks, 1000, st, q8) && q8.size() == 0);
    }
    {   // the keep filter, and the first pak wins
        PakIndex p;
        auto keep = +[](std::string_view s) { return s.find("keepme") != std::string_view::npos; };
        CHECK(Idx(IndexOf({{"keepme1", 0, 5, 5, 0}, {"drop", 10, 5, 5, 0}}), 1000, st, p, keep));
        CHECK(st.declared == 2 && st.kept == 1 && p.Find("keepme1") && !p.Find("drop"));
        PakIndex a;
        Bytes i1 = IndexOf({{"same", 0, 5, 5, 0}}), i2 = IndexOf({{"same", 100, 7, 7, 0}});
        CHECK(Idx(i1, 1000, st, a) && Idx(i2, 1000, st, a));
        CHECK(a.size() == 1 && a.Find("same")->offset == 0 && a.Find("same")->pak == 0);
    }
    {   // the cap on kept entries
        PakIndex p;
        std::vector<std::tuple<std::string, std::uint64_t, std::uint64_t, std::uint64_t, std::uint8_t>> es;
        for (int i = 0; i < 10; ++i)
            es.emplace_back("n" + std::to_string(i), 0, 1, 1, 0);
        CHECK(Idx(IndexOf(es), 1000, st, p) && p.size() == 10);
    }
}

static void TestPakRead() {
    fx::Files fl;
    Bytes payload;
    for (int i = 0; i < 200; ++i)
        payload.push_back(static_cast<std::uint8_t>(i * 3));
    fl.f["a.pak"] = fx::MakePak({{"Dungeons/Content/One.uexp", payload}, {"Dungeons/Content/Empty.uexp", {}}, {"Dungeons/Content/Two.uexp", Bytes(10, 7)}});
    PakIndex p;
    std::string err;
    IndexStats st;
    CHECK(p.AddPak(fl.Fn(), "a.pak", nullptr, &err, &st) && st.kept == 3 && p.paks().size() == 1);
    const PakEntry* e = p.Find("dungeons/content/one.uexp");
    Bytes out;
    CHECK(e && p.Read(fl.Fn(), *e, out) && out == payload);
    CHECK(p.Read(fl.Fn(), *p.Find("dungeons/content/empty.uexp"), out) && out.empty());
    CHECK(p.Read(fl.Fn(), *p.Find("dungeons/content/two.uexp"), out) && out == Bytes(10, 7));
    CHECK(e && p.Read(fl.Fn(), *e, out, 100) == false && out.empty()); // over the caller's cap
    CHECK(p.ReadRange(fl.Fn(), *e, 10, 20, out) && out == Bytes(payload.begin() + 10, payload.begin() + 30));
    CHECK(!p.ReadRange(fl.Fn(), *e, 201, 0, out) && !p.ReadRange(fl.Fn(), *e, 0, 201, out) && !p.ReadRange(fl.Fn(), *e, 100, 101, out));
    CHECK(p.ReadRange(fl.Fn(), *e, 200, 0, out) && out.empty());
    CHECK(!p.ReadRange(fl.Fn(), *e, ~0ull, 1, out) && !p.ReadRange(fl.Fn(), *e, 1, ~std::size_t{0}, out));
    // a short read from the host fails the entry
    McdArt::ReadFn shortread = [&](const std::string& path, std::uint64_t off, void* o, std::size_t n) -> std::size_t {
        const std::size_t r = fl.Fn()(path, off, o, n);
        return (o && n > 60) ? r - 1 : r;
    };
    CHECK(e && !p.Read(shortread, *e, out));
    // the in-file record disagrees with the index (a size edited in the file)
    Bytes bad = fl.f["a.pak"];
    bad[8] ^= 1; // first record: csz
    fx::Files fl2;
    fl2.f["a.pak"] = bad;
    PakIndex p2;
    CHECK(p2.AddPak(fl2.Fn(), "a.pak", nullptr, &err) && !p2.Read(fl2.Fn(), *p2.Find("dungeons/content/one.uexp"), out));
    Bytes bad2 = fl.f["a.pak"];
    bad2[24] = 1; // the record says compressed
    fl2.f["a.pak"] = bad2;
    PakIndex p3;
    CHECK(p3.AddPak(fl2.Fn(), "a.pak", nullptr, &err) && !p3.Read(fl2.Fn(), *p3.Find("dungeons/content/one.uexp"), out));
    // unusable paks
    PakIndex p4;
    CHECK(!p4.AddPak(fl.Fn(), "missing.pak", nullptr, &err) && err.find("missing.pak") != std::string::npos);
    fl.f["tiny.pak"] = Bytes(100, 0);
    CHECK(!p4.AddPak(fl.Fn(), "tiny.pak", nullptr, &err));
    Bytes trunc = fl.f["a.pak"];
    trunc.resize(trunc.size() - 20);
    fl.f["trunc.pak"] = trunc;
    CHECK(!p4.AddPak(fl.Fn(), "trunc.pak", nullptr, &err));
    Bytes flip = fl.f["a.pak"];
    flip[flip.size() - 100] ^= 0xFF; // damages the index offset field region
    fl.f["flip.pak"] = flip;
    PakIndex p5;
    p5.AddPak(fl.Fn(), "flip.pak", nullptr, &err); // either result is fine; it must not crash and must not leave half an index
    CHECK(p5.size() == 0 || p5.paks().size() == 1);
    CHECK(p4.size() == 0 && p4.paks().empty());
    // priority across paks
    fl.f["b.pak"] = fx::MakePak({{"Dungeons/Content/One.uexp", Bytes(5, 9)}, {"Dungeons/Content/Three.uexp", Bytes(3, 1)}});
    PakIndex p6;
    CHECK(p6.AddPak(fl.Fn(), "b.pak", nullptr, &err) && p6.AddPak(fl.Fn(), "a.pak", nullptr, &err));
    CHECK(p6.Read(fl.Fn(), *p6.Find("dungeons/content/one.uexp"), out) && out == Bytes(5, 9));
    CHECK(p6.Read(fl.Fn(), *p6.Find("dungeons/content/two.uexp"), out) && out == Bytes(10, 7));
    PakIndex::Located l;
    CHECK(p6.Locate("dungeons/content/three.uexp", l) && l.pak_path == "b.pak" && !p6.Locate("nope", l));
}

// ---------------------------------------------------------------------------------------------------- deswizzle
static void TestDeswizzle() {
    // one GOB of 4-byte pixels: 16 x 8
    Bytes src(512);
    for (std::size_t i = 0; i < src.size(); ++i)
        src[i] = static_cast<std::uint8_t>((i * 7 + 3) & 0xFF);
    Bytes out;
    CHECK(Deswizzle(src.data(), src.size(), 16, 8, 4, 16, out) && out.size() == 16 * 4 * 8);
    // hand computed GOB addresses: x byte, y row -> offset
    auto at = [&](int x, int y) { return out[static_cast<std::size_t>(y) * 64 + static_cast<std::size_t>(x)]; };
    CHECK(at(0, 0) == src[0] && at(16, 0) == src[32] && at(0, 1) == src[16] && at(0, 2) == src[64] && at(32, 0) == src[256]);
    CHECK(at(16, 1) == src[48] && at(15, 0) == src[15] && at(63, 7) == src[511] && at(33, 3) == src[256 + 64 + 16 + 1]);
    // two gob columns, block height 2: 32 pixels x 16 rows of 4 bytes
    Bytes s2(2048);
    for (std::size_t i = 0; i < s2.size(); ++i)
        s2[i] = static_cast<std::uint8_t>((i * 13 + 5) & 0xFF);
    CHECK(Deswizzle(s2.data(), s2.size(), 32, 16, 4, 16, out) && out.size() == 128 * 16);
    auto at2 = [&](int x, int y) { return out[static_cast<std::size_t>(y) * 128 + static_cast<std::size_t>(x)]; };
    CHECK(at2(0, 0) == s2[0] && at2(64, 0) == s2[1024] && at2(0, 8) == s2[512] && at2(64, 8) == s2[1536]);
    // round trip through the fixture's swizzler for several shapes and both caps
    for (std::uint32_t cap : {16u, 8u})
        for (std::uint32_t bpb : {4u, 8u, 16u})
            for (std::uint32_t w : {1u, 3u, 16u, 17u, 40u})
                for (std::uint32_t h : {1u, 5u, 8u, 9u, 33u, 130u}) {
                    Bytes lin(static_cast<std::size_t>(w) * h * bpb);
                    for (std::size_t i = 0; i < lin.size(); ++i)
                        lin[i] = static_cast<std::uint8_t>((i * 31 + w + h) & 0xFF);
                    const Bytes sw = fx::Swizzle(lin, w, h, bpb, cap);
                    Bytes back;
                    CHECK(Deswizzle(sw.data(), sw.size(), w, h, bpb, cap, back) && back == lin);
                }
    // the real textures' block heights, measured on their pictures (70 x 84 dungeon_door: 8; 40 x 40 T_Buff_Wither_Icon: 4; 55 x 66 Power_on_track: 8; 82 x 82: 8; 60 x 71: 8; 34 x 34: 4;
    // 118 rows: 16; 18 rows: 2; 24 rows: 4). The fixture swizzles with the stated block height (the address formula), the decoder has to pick the same one from the size alone. The
    // earlier rule (next power of two of the GOB count) gave 16, 8, 16, 16, 16, 8, 16, 4, 4 and tore the first seven.
    struct Real {
        std::uint32_t w, h, bh;
    };
    for (const Real& r : {Real{70, 84, 8}, Real{40, 40, 4}, Real{55, 66, 8}, Real{82, 82, 8}, Real{60, 71, 8}, Real{34, 34, 4}, Real{84, 118, 16}, Real{44, 18, 2}, Real{39, 24, 4}, Real{64, 64, 8}, Real{50, 50, 8}}) {
        Bytes lin(static_cast<std::size_t>(r.w) * r.h * 4);
        for (std::size_t i = 0; i < lin.size(); ++i)
            lin[i] = static_cast<std::uint8_t>((i * 29 + r.w * 3 + r.h) & 0xFF);
        const Bytes sw = fx::SwizzleBh(lin, r.w, r.h, 4, r.bh);
        Bytes back;
        CHECK(Deswizzle(sw.data(), sw.size(), r.w, r.h, 4, 16, back) && back == lin);
    }
    // failures
    CHECK(!Deswizzle(src.data(), 511, 16, 8, 4, 16, out) && out.empty());          // not a whole number of GOBs
    CHECK(!Deswizzle(src.data(), 0, 16, 8, 4, 16, out));
    CHECK(!Deswizzle(src.data(), 512, 0, 8, 4, 16, out) && !Deswizzle(src.data(), 512, 16, 0, 4, 16, out));
    CHECK(!Deswizzle(src.data(), 512, 16, 8, 0, 16, out) && !Deswizzle(src.data(), 512, 16, 8, 4, 0, out));
    CHECK(!Deswizzle(src.data(), 512, 17, 8, 4, 16, out));                          // wider than the bytes hold
    CHECK(!Deswizzle(src.data(), 512, 100000, 8, 4, 16, out) && !Deswizzle(src.data(), 512, 16, 100000, 4, 16, out));
    CHECK(!Deswizzle(nullptr, 512, 16, 8, 4, 16, out));
    CHECK(!Deswizzle(src.data(), 512, 65536, 65536, 16, 8, out));                   // 64 GiB output refused
    CHECK(!Deswizzle(src.data(), 512, 4294967295u, 4294967295u, 16, 8, out));
}

// ---------------------------------------------------------------------------------------------------- decoders
static void TestDecoders() {
    Image im;
    // BGRA8 -> RGBA8
    const std::uint8_t bgra[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    CHECK(DecodeBgra8(bgra, 8, 2, 1, im) && im.w == 2 && im.h == 1 && im.rgba[0] == 30 && im.rgba[1] == 20 && im.rgba[2] == 10 && im.rgba[3] == 40 && im.rgba[4] == 70);
    CHECK(!DecodeBgra8(bgra, 7, 2, 1, im) && !DecodeBgra8(bgra, 8, 0, 1, im) && !DecodeBgra8(nullptr, 8, 2, 1, im));
    CHECK(!DecodeBgra8(bgra, 8, 5000, 5000, im) && !DecodeBgra8(bgra, 8, 0xFFFFFFFFu, 0xFFFFFFFFu, im));
    // DXT1: c0 = pure red (0xF800), c1 = pure blue (0x001F), indices: p0 = 0, p1 = 1, p2 = 2, p3 = 3
    std::uint8_t d1[8] = {0x00, 0xF8, 0x1F, 0x00, 0, 0, 0, 0};
    const std::uint32_t bits = 0u | 1u << 2 | 2u << 4 | 3u << 6;
    for (int k = 0; k < 4; ++k)
        d1[4 + k] = static_cast<std::uint8_t>(bits >> (8 * k));
    CHECK(DecodeDxt1(d1, 8, 4, 4, im) && im.w == 4 && im.h == 4);
    CHECK(im.rgba[0] == 255 && im.rgba[1] == 0 && im.rgba[2] == 0 && im.rgba[3] == 255);                 // index 0: c0
    CHECK(im.rgba[4] == 0 && im.rgba[5] == 0 && im.rgba[6] == 255 && im.rgba[7] == 255);                 // index 1: c1
    CHECK(im.rgba[8] == 170 && im.rgba[10] == 85 && im.rgba[11] == 255);                                 // index 2: (2 c0 + c1) / 3
    CHECK(im.rgba[12] == 85 && im.rgba[14] == 170);                                                      // index 3: (c0 + 2 c1) / 3
    // DXT1 3-colour mode (c0 <= c1): index 3 is transparent black
    std::uint8_t d1b[8] = {0x1F, 0x00, 0x00, 0xF8, 0xC0, 0, 0, 0}; // c0 = blue < c1 = red; p3 = 3
    CHECK(DecodeDxt1(d1b, 8, 4, 4, im) && im.rgba[12 + 3] == 0 && im.rgba[3] == 255);
    CHECK(!DecodeDxt1(d1, 7, 4, 4, im) && !DecodeDxt1(d1, 8, 5, 4, im)); // 5 wide needs two blocks
    CHECK(DecodeDxt1(d1, 8, 3, 2, im) && im.w == 3 && im.h == 2);        // partial blocks are cropped
    // DXT5: a0 = 200 > a1 = 100 (8-step ramp); alpha indices p0 = 0, p1 = 1, p2 = 2; colour block all c0 = green
    std::uint8_t d5[16] = {200, 100, 0, 0, 0, 0, 0, 0, 0xE0, 0x07, 0x00, 0x00, 0, 0, 0, 0};
    const std::uint64_t ab = 0ull | 1ull << 3 | 2ull << 6;
    for (int k = 0; k < 6; ++k)
        d5[2 + k] = static_cast<std::uint8_t>(ab >> (8 * k));
    CHECK(DecodeDxt5(d5, 16, 4, 4, im) && im.rgba[3] == 200 && im.rgba[7] == 100 && im.rgba[11] == (6 * 200 + 100) / 7);
    CHECK(im.rgba[0] == 0 && im.rgba[1] == 255 && im.rgba[2] == 0);
    d5[0] = 50; d5[1] = 100; // a0 <= a1: 6-step ramp plus 0 and 255
    const std::uint64_t ab2 = 6ull | 7ull << 3 | 2ull << 6;
    for (int k = 0; k < 6; ++k)
        d5[2 + k] = static_cast<std::uint8_t>(ab2 >> (8 * k));
    CHECK(DecodeDxt5(d5, 16, 4, 4, im) && im.rgba[3] == 0 && im.rgba[7] == 255 && im.rgba[11] == (4 * 50 + 1 * 100) / 5);
    CHECK(!DecodeDxt5(d5, 15, 4, 4, im) && !DecodeDxt5(d5, 16, 0, 4, im) && !DecodeDxt5(d5, 16, 4096, 4096, im) && !DecodeDxt5(nullptr, 16, 4, 4, im));
}

static void TestResample() {
    Image a, o;
    a.w = 2;
    a.h = 2;
    a.rgba = {255, 0, 0, 255, 0, 0, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(BoxResample(a, 1, 1, o) && o.w == 1 && o.h == 1);
    CHECK(std::abs(int(o.rgba[0]) - 128) <= 1 && o.rgba[1] == 0 && std::abs(int(o.rgba[2]) - 128) <= 1 && std::abs(int(o.rgba[3]) - 128) <= 1); // alpha weighted, not darkened
    CHECK(BoxResample(a, 2, 2, o) && o.rgba == a.rgba);                                  // same size: identity
    CHECK(BoxResample(a, 4, 4, o) && o.w == 4 && o.rgba[0] == 255 && o.rgba[3] == 255 && o.rgba[(3 * 4 + 3) * 4 + 3] == 0);
    CHECK(BoxResample(a, 3, 1, o) && o.w == 3);                                          // non-integer ratio
    CHECK(!BoxResample(a, 0, 1, o) && !BoxResample(a, 1, 0, o) && !BoxResample(a, 4097, 1, o) && !BoxResample(a, 1, 4097, o));
    Image bad;
    bad.w = 3;
    bad.h = 3;
    bad.rgba.resize(5);
    CHECK(!BoxResample(bad, 1, 1, o) && !BoxResample(Image{}, 1, 1, o));
    Image big;
    big.w = 1000;
    big.h = 1000;
    big.rgba.assign(std::size_t(1000) * 1000 * 4, 200);
    CHECK(BoxResample(big, 7, 9, o) && o.rgba[0] == 200 && o.rgba[3] == 200); // flat stays flat
}


// The dock draws every picture 1:1, so the resampler is the one place that decides how soft an edge looks: alpha edges, odd
// ratios, 1 x 1, huge ratios in both directions, the output cap and the two stage path, and the grey look (GreyDim).
static Image Flat(std::uint32_t w, std::uint32_t h, Px p) {
    Image im;
    im.w = w;
    im.h = h;
    im.rgba.resize(std::size_t(w) * h * 4);
    for (std::size_t i = 0; i < std::size_t(w) * h; ++i)
        for (int k = 0; k < 4; ++k)
            im.rgba[i * 4 + k] = p[k];
    return im;
}

static void TestResampleMore() {
    Image o;
    // alpha edge: an opaque red texel next to a transparent texel whose (meaningless) colour is green must not tint the result
    Image e;
    e.w = 2;
    e.h = 1;
    e.rgba = {255, 0, 0, 255, 0, 255, 0, 0};
    CHECK(BoxResample(e, 1, 1, o) && o.rgba[0] == 255 && o.rgba[1] == 0 && o.rgba[2] == 0 && std::abs(int(o.rgba[3]) - 128) <= 1);
    // a fully transparent area stays fully transparent (and black), a half transparent flat colour keeps its colour
    CHECK(BoxResample(Flat(8, 8, {9, 9, 9, 0}), 3, 3, o) && o.rgba[0] == 0 && o.rgba[1] == 0 && o.rgba[2] == 0 && o.rgba[3] == 0);
    CHECK(BoxResample(Flat(8, 8, {40, 80, 120, 100}), 3, 5, o) && o.rgba[0] == 40 && o.rgba[1] == 80 && o.rgba[2] == 120 && o.rgba[3] == 100);
    // an opaque edge between two flat halves: the middle output texel mixes both in proportion to the covered area
    Image h;
    h.w = 4;
    h.h = 1;
    h.rgba = {0, 0, 0, 255, 0, 0, 0, 255, 200, 200, 200, 255, 200, 200, 200, 255};
    CHECK(BoxResample(h, 3, 1, o) && o.rgba[0] == 0 && std::abs(int(o.rgba[4]) - 100) <= 1 && o.rgba[8] == 200 && o.rgba[3] == 255 && o.rgba[7] == 255);
    // odd sizes: the mean is the mean
    Image r5;
    r5.w = 5;
    r5.h = 1;
    for (int i = 0; i < 5; ++i)
        r5.rgba.insert(r5.rgba.end(), {std::uint8_t(i * 50), std::uint8_t(i * 50), std::uint8_t(i * 50), 255});
    CHECK(BoxResample(r5, 1, 1, o) && o.rgba[0] == 100 && o.rgba[3] == 255);
    CHECK(BoxResample(Flat(7, 5, {10, 20, 30, 255}), 3, 2, o) && o.w == 3 && o.h == 2 && o.rgba[0] == 10 && o.rgba[(5) * 4 + 2] == 30);
    // 1 x 1: identity, and any upscale of it is flat
    CHECK(BoxResample(Flat(1, 1, {1, 2, 3, 4}), 1, 1, o) && o.rgba == std::vector<std::uint8_t>({1, 2, 3, 4}));
    CHECK(BoxResample(Flat(1, 1, {10, 20, 30, 255}), 64, 33, o) && o.w == 64 && o.h == 33 && o.rgba[(32 * 64 + 63) * 4 + 1] == 20);
    // huge ratios: 4096 x 1 down to 1 x 1, 1 x 1 up to 4096 x 1 and to the output cap exactly (4096 x 1024), one row past it fails
    CHECK(BoxResample(Flat(4096, 1, {7, 8, 9, 255}), 1, 1, o) && o.rgba[0] == 7 && o.rgba[2] == 9);
    CHECK(BoxResample(Flat(1, 1, {7, 8, 9, 255}), 4096, 1, o) && o.w == 4096 && o.rgba[(4095) * 4 + 1] == 8);
    CHECK(BoxResample(Flat(1, 1, {7, 8, 9, 255}), 4096, 1024, o) && o.w == 4096 && o.h == 1024 && o.rgba.size() == std::size_t(4096) * 1024 * 4);
    CHECK(!BoxResample(Flat(1, 1, {7, 8, 9, 255}), 4096, 1025, o) && o.rgba.empty() && !BoxResample(Flat(1, 1, {7, 8, 9, 255}), 4096, 4096, o));
    // the two stage path: a tall source scaled up wide (w * src.h over the cap) gives the same flat result as the direct path
    CHECK(BoxResample(Flat(2, 2048, {50, 60, 70, 255}), 2048, 1024, o) && o.w == 2048 && o.h == 1024 && o.rgba[0] == 50 && o.rgba[(1023 * 2048 + 2047) * 4 + 2] == 70);
    // a gradient survives the two stage path in order
    Image g;
    g.w = 2;
    g.h = 2048;
    for (int y = 0; y < 2048; ++y)
        for (int x = 0; x < 2; ++x)
            g.rgba.insert(g.rgba.end(), {std::uint8_t(y * 255 / 2047), 0, 0, 255});
    CHECK(BoxResample(g, 2048, 1024, o) && o.rgba[0] < 3 && o.rgba[(1023 * 2048) * 4] > 252 && o.rgba[(512 * 2048) * 4] > o.rgba[(256 * 2048) * 4]);
    // an exact size is idempotent
    Image once;
    CHECK(BoxResample(Flat(37, 29, {5, 6, 7, 255}), 23, 17, once) && BoxResample(once, 23, 17, o) && o.rgba == once.rgba);
}

static void TestGrey() {
    Image im = Flat(3, 1, {200, 100, 50, 180});
    GreyDim(im, 100);
    const unsigned luma = (77u * 200 + 150u * 100 + 29u * 50 + 128u) >> 8;
    CHECK(im.rgba[0] == luma && im.rgba[1] == luma && im.rgba[2] == luma && im.rgba[3] == 180);
    im = Flat(3, 1, {200, 100, 50, 180});
    GreyDim(im, 55);
    CHECK(im.rgba[0] == luma * 55 / 100 && im.rgba[0] == im.rgba[1] && im.rgba[1] == im.rgba[2] && im.rgba[3] == 180);
    im = Flat(1, 1, {255, 255, 255, 255});
    GreyDim(im, 0);
    CHECK(im.rgba[0] == 2 && im.rgba[3] == 255);        // clamped to 1 percent, not black-out and not a divide by zero
    im = Flat(1, 1, {255, 255, 255, 255});
    GreyDim(im, 1000);
    CHECK(im.rgba[0] == 255 && im.rgba[3] == 255);      // clamped to 100 percent
    Image none;
    GreyDim(none, 50);                                  // an invalid image is left alone
    CHECK(!none.Valid());
    Image bad;
    bad.w = 2;
    bad.h = 2;
    bad.rgba.resize(3);
    GreyDim(bad, 50);
    CHECK(bad.rgba.size() == 3);
}

// ---------------------------------------------------------------------------------------------------- cooked textures
static Bytes Dxt5Texture(std::uint32_t w, std::uint32_t h, std::uint8_t fill) {
    Bytes lin;
    for (std::uint32_t i = 0; i < (w / 4) * (h / 4); ++i) {
        const std::uint8_t blk[16] = {fill, fill, 0, 0, 0, 0, 0, 0, 0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0}; // alpha = fill, colour = red
        lin.insert(lin.end(), blk, blk + 16);
    }
    return fx::MakeTexture("PF_DXT5", w, h, {{w, h, fx::Swizzle(lin, w / 4, h / 4, 16, 8)}});
}

static void TestTextures() {
    CookedTexture t;
    std::string why;
    auto px = [](std::uint32_t x, std::uint32_t y) { return Px{static_cast<std::uint8_t>(x * 10), static_cast<std::uint8_t>(y * 10), 7, 200}; };
    const Bytes bg = fx::BgraTexture(5, 3, px);
    CHECK(ParseCooked(bg.data(), bg.size(), t, &why) && t.format == PixelFormat::BGRA8 && t.w == 5 && t.h == 3 && t.mips.size() == 1 && t.mips[0].inline_data);
    Image im;
    CHECK(DecodeMip(bg.data(), bg.size(), t, 0, im, &why) && im.w == 5 && im.h == 3);
    CHECK(im.rgba[(2 * 5 + 4) * 4 + 0] == 40 && im.rgba[(2 * 5 + 4) * 4 + 1] == 20 && im.rgba[(2 * 5 + 4) * 4 + 2] == 7 && im.rgba[(2 * 5 + 4) * 4 + 3] == 200);
    CHECK(!DecodeMip(bg.data(), bg.size(), t, 1, im, &why) && why == "no such mip");
    // DXT5, 16 x 8
    const Bytes d5 = Dxt5Texture(16, 8, 180);
    CHECK(ParseCooked(d5.data(), d5.size(), t) && t.format == PixelFormat::DXT5 && DecodeMip(d5.data(), d5.size(), t, 0, im));
    CHECK(im.w == 16 && im.h == 8 && im.rgba[0] == 255 && im.rgba[1] == 0 && im.rgba[3] == 180 && im.rgba[(7 * 16 + 15) * 4 + 3] == 180);
    // two mips; PickMip chooses the smallest covering one, else the biggest
    {
        Bytes l0, l1;
        for (int i = 0; i < 8 * 8; ++i) { l0.insert(l0.end(), {1, 2, 3, 255}); }
        for (int i = 0; i < 4 * 4; ++i) { l1.insert(l1.end(), {9, 8, 7, 255}); }
        const Bytes two = fx::MakeTexture("PF_B8G8R8A8", 8, 8, {{8, 8, fx::Swizzle(l0, 8, 8, 4, 16)}, {4, 4, fx::Swizzle(l1, 4, 4, 4, 16)}});
        CHECK(ParseCooked(two.data(), two.size(), t) && t.mips.size() == 2);
        CHECK(PickMip(t, 4, 4) == 1 && PickMip(t, 5, 5) == 0 && PickMip(t, 8, 8) == 0 && PickMip(t, 100, 100) == 0 && PickMip(t, 1, 1) == 1);
        CHECK(DecodeMip(two.data(), two.size(), t, 1, im) && im.w == 4 && im.rgba[0] == 7 && im.rgba[2] == 9);
    }
    // ASTC is recognised and refused
    {
        const Bytes astc = fx::MakeTexture("PF_ASTC_6x6", 12, 12, {{12, 12, Bytes(2048, 1)}});
        CHECK(ParseCooked(astc.data(), astc.size(), t) && t.format == PixelFormat::ASTC6x6 && !DecodeMip(astc.data(), astc.size(), t, 0, im, &why) && why.find("ASTC") != std::string::npos);
        CHECK(PickMip(t, 1, 1) == -1);
    }
    // an unknown format parses and does not decode
    {
        const Bytes odd = fx::MakeTexture("PF_FloatRGBA", 4, 4, {{4, 4, Bytes(512, 1)}});
        CHECK(ParseCooked(odd.data(), odd.size(), t) && t.format == PixelFormat::Unknown && !DecodeMip(odd.data(), odd.size(), t, 0, im, &why) && PickMip(t, 1, 1) == -1);
    }
    // mip bytes stored elsewhere are not served
    {
        const Bytes ext = fx::MakeTexture("PF_B8G8R8A8", 4, 4, {{4, 4, Bytes(512, 1)}}, false);
        CHECK(ParseCooked(ext.data(), ext.size(), t) && !t.mips[0].inline_data && !DecodeMip(ext.data(), ext.size(), t, 0, im, &why) && PickMip(t, 1, 1) == -1);
    }
    // hostile files
    CHECK(!ParseCooked(nullptr, 0, t, &why) && why == "too small");
    CHECK(!ParseCooked(bg.data(), 10, t) && !ParseCooked(bg.data(), 63, t));
    CHECK(!ParseCooked(Bytes(4000, 'A').data(), 4000, t, &why) && why == "no pixel format");
    for (std::size_t cut = 0; cut < bg.size(); ++cut) { // every truncation: parse or decode fails, nothing reads past the end (ASan)
        CookedTexture tt;
        if (ParseCooked(bg.data(), cut, tt)) {
            Image x;
            DecodeMip(bg.data(), cut, tt, 0, x);
        }
    }
    auto patch32 = [&](Bytes b, std::size_t at, std::uint32_t v) {
        for (int i = 0; i < 4; ++i)
            b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
        return b;
    };
    // layout of MakeTexture: 20 pad, w h packed (12), len(4), "PF_B8G8R8A8\0" (12), first(4), nmips(4), mip header 24, data, w h z
    const std::size_t o_len = 32, o_first = o_len + 4 + 12, o_nm = o_first + 4, o_mip = o_nm + 4;
    CHECK(ParseCooked(bg.data(), bg.size(), t));
    CHECK(!ParseCooked(patch32(bg, o_nm, 0).data(), bg.size(), t));                  // no mips
    CHECK(!ParseCooked(patch32(bg, o_nm, 17).data(), bg.size(), t));                 // over the mip cap
    CHECK(!ParseCooked(patch32(bg, o_nm, 0xFFFFFFFFu).data(), bg.size(), t));
    CHECK(!ParseCooked(patch32(bg, o_first, 0xFFFFFFFFu).data(), bg.size(), t));
    CHECK(!ParseCooked(patch32(bg, o_mip + 8, 0xFFFFFFFFu).data(), bg.size(), t));   // element count past the end
    CHECK(!ParseCooked(patch32(bg, o_mip + 8, 0x7FFFFFFFu).data(), bg.size(), t));
    {
        const std::size_t dims = o_mip + 24 + 512; // the swizzled bytes of 5 x 3 pixels (one GOB), then w
        CHECK(!ParseCooked(patch32(bg, dims, 0).data(), bg.size(), t));              // zero width
        CHECK(!ParseCooked(patch32(bg, dims + 4, 0).data(), bg.size(), t));          // zero height
        CHECK(!ParseCooked(patch32(bg, dims, 5000).data(), bg.size(), t));           // over the side cap
        CHECK(!ParseCooked(patch32(bg, dims, 0xFFFFFFFFu).data(), bg.size(), t));
        // dimensions that parse but do not match the bytes: decode refuses (layout check), never reads out of range
        CHECK(ParseCooked(patch32(bg, dims, 4096).data(), bg.size(), t) && !DecodeMip(patch32(bg, dims, 4096).data(), bg.size(), t, 0, im));
        CHECK(ParseCooked(patch32(patch32(bg, dims, 4096), dims + 4, 4096).data(), bg.size(), t) &&
              !DecodeMip(patch32(patch32(bg, dims, 4096), dims + 4, 4096).data(), bg.size(), t, 0, im)); // 16 Mi pixels: over the pixel cap
    }
    {
        Bytes noz = bg;                         // the format string without its NUL
        noz[o_len + 4 + 11] = 'X';
        CHECK(!ParseCooked(noz.data(), noz.size(), t));
        Bytes lenbad = patch32(bg, o_len, 4000); // a length past the buffer
        CHECK(!ParseCooked(lenbad.data(), lenbad.size(), t));
        Bytes sx0 = patch32(bg, 20, 0);
        CHECK(!ParseCooked(sx0.data(), sx0.size(), t));
        Bytes sxh = patch32(bg, 20, 100000);
        CHECK(!ParseCooked(sxh.data(), sxh.size(), t));
    }
}

// ---------------------------------------------------------------------------------------------------- font
static Bytes Sfnt(std::uint16_t tables, const std::vector<std::array<std::uint32_t, 3>>& dir, std::size_t total, std::uint32_t tag = 0x4F54544Fu) {
    static const char* const kTags[] = {"cmap", "head", "CFF ", "hhea", "maxp", "hmtx"};
    std::size_t ti = 0;
    Bytes b;
    for (int i = 3; i >= 0; --i)
        fx::P8(b, static_cast<std::uint8_t>(tag >> (8 * i)));
    fx::P8(b, static_cast<std::uint8_t>(tables >> 8));
    fx::P8(b, static_cast<std::uint8_t>(tables));
    fx::PZ(b, 6);
    for (const auto& d : dir) {
        const char* t = kTags[ti++ % 6];
        b.insert(b.end(), t, t + 4);
        fx::PZ(b, 4); // checksum
        for (int s : {24, 16, 8, 0}) fx::P8(b, static_cast<std::uint8_t>(d[1] >> s));
        for (int s : {24, 16, 8, 0}) fx::P8(b, static_cast<std::uint8_t>(d[2] >> s));
    }
    b.resize(std::max(b.size(), total), 0);
    return b;
}

static void TestFont() {
    FontAtlas a;
    std::string why;
    CHECK(!ValidateSfnt(nullptr, 0) && !ValidateSfnt(Bytes(11, 0).data(), 11));
    Bytes ok = Sfnt(4, {{0, 12 + 64, 20}, {0, 100, 20}, {0, 120, 20}, {0, 140, 20}}, 200);
    CHECK(ValidateSfnt(ok.data(), ok.size()));
    CHECK(!ValidateSfnt(Sfnt(4, {{0, 100000, 20}, {0, 100, 20}, {0, 120, 20}, {0, 140, 20}}, 200).data(), 200));                 // table offset past the file
    CHECK(!ValidateSfnt(Sfnt(4, {{0, 100, 0xFFFFFFFFu}, {0, 100, 20}, {0, 120, 20}, {0, 140, 20}}, 200).data(), 200));           // length 4 Gi
    CHECK(!ValidateSfnt(Sfnt(4, {{0, 0xFFFFFFF0u, 0x20}, {0, 100, 20}, {0, 120, 20}, {0, 140, 20}}, 200).data(), 200));          // offset + length wraps in 32 bits
    CHECK(!ValidateSfnt(Sfnt(60, {{0, 100, 20}}, 200).data(), 200));                  // more tables than the directory holds
    CHECK(!ValidateSfnt(Sfnt(4, {{0, 100, 20}, {0, 100, 20}, {0, 120, 20}, {0, 140, 20}}, 200, 0x12345678u).data(), 200));       // not an sfnt tag
    CHECK(!RasteriseFont(nullptr, 0, a, 2, &why));
    CHECK(!RasteriseFont(ok.data(), ok.size(), a, 2, &why));                           // valid directory, no usable tables
    Bytes noise(5000);
    for (std::size_t i = 0; i < noise.size(); ++i)
        noise[i] = static_cast<std::uint8_t>(i * 131 + 7);
    CHECK(!RasteriseFont(noise.data(), noise.size(), a, 2, &why));
    CHECK(!RasteriseFont(Sfnt(4, {{0, 100000, 20}, {0, 100, 20}, {0, 120, 20}, {0, 140, 20}}, 200).data(), 200, a, 2, &why));
    Bytes big(40u << 20, 0);
    CHECK(!RasteriseFont(big.data(), big.size(), a, 2, &why));                          // over the size cap (or not a font)
    CHECK(!RasteriseFont(ok.data(), ok.size(), a, 0, &why) && !RasteriseFont(ok.data(), ok.size(), a, 9999, &why));
    // page conversion
    FontAtlas f;
    f.pages.emplace_back(std::size_t{FontAtlas::kPageW} * FontAtlas::kPageH, 0);
    f.pages[0][5] = 77;
    std::vector<std::uint8_t> rgba;
    PageToRgba(f, 0, rgba);
    CHECK(rgba.size() == std::size_t{FontAtlas::kPageW} * FontAtlas::kPageH * 4 && rgba[5 * 4] == 255 && rgba[5 * 4 + 3] == 77 && rgba[3] == 0);
    PageToRgba(f, 3, rgba);
    CHECK(rgba.size() == std::size_t{FontAtlas::kPageW} * FontAtlas::kPageH * 4 && rgba[3] == 255); // no such page: a defined buffer
    static_assert(sizeof(AtlasGlyph) == 14, "glyph record");
}

// ---------------------------------------------------------------------------------------------------- the Art class
static const char* kSlot = "Dungeons/Content/UI/Materials/HotBar2/SlotBig/bigslot.uexp";
static std::string Hud(const char* tail) { return std::string("Dungeons/Content/UI/Materials/HotBar/") + tail; }

static Bytes GradientIcon(std::uint32_t side, int mips) {
    std::vector<fx::MipIn> ms;
    for (int m = 0; m < mips; ++m) {
        const std::uint32_t s = side >> m;
        Bytes lin;
        for (std::uint32_t i = 0; i < s * s; ++i)
            lin.insert(lin.end(), {static_cast<std::uint8_t>(m * 50), 30, 20, 255}); // B G R A: R = 20, mip m has B = 50 m
        ms.push_back({s, s, fx::Swizzle(lin, s, s, 4, 16)});
    }
    return fx::MakeTexture("PF_B8G8R8A8", side, side, ms);
}

static fx::Files MakeGame() {
    fx::Files fl;
    auto gradient = [](std::uint32_t x, std::uint32_t y) { return Px{static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), 9, 255}; };
    fl.f["Dungeons/Content/Paks/pakchunk0-Switch.pak"] = fx::MakePak({
        {kSlot, fx::BgraTexture(20, 10, gradient)},
        {Hud("heart_frame.uexp"), fx::BgraTexture(8, 8, gradient)},
        {Hud("heart_color.uexp"), fx::BgraTexture(8, 8, gradient)},
        {"Dungeons/Content/UI/Materials/GamePad/_switch/SWITCH-256xGridCoreUIPw2.uexp", Dxt5Texture(16, 16, 255)},
        {"Dungeons/Content/Actors/Items/SoulHealer/T_SoulHealer_Icon.uexp", GradientIcon(16, 3)},
        {"Dungeons/Content/Actors/Items/SoulHealer/T_SoulHealer_GearIcon.uexp", fx::BgraTexture(4, 4, gradient)},
        {"Dungeons/Content/Actors/Items/FireworksArrow/T_FireworksArrowItem_Icon.uexp", GradientIcon(8, 1)},
        {"Dungeons/Content/Actors/Items/Arrow/T_Arrow_Icon.uexp", GradientIcon(8, 1)},
        {"Dungeons/Content/Actors/Items/Boots/T_BootsOfSwiftness_GearIcon.uexp", fx::BgraTexture(4, 4, gradient)},
        {"Dungeons/Content/Other/Unrelated.uexp", Bytes(100, 1)},
        {"Dungeons/Content/Fonts/MinecraftTen.ufont", Bytes(600, 0)},
    });
    return fl;
}

static void TestKeep() {
    CHECK(KeepEntry("dungeons/content/ui/materials/hotbar2/slotbig/bigslot.uexp") && KeepEntry("dungeons/content/ui/materials/hotbar/heart_color.uexp"));
    CHECK(KeepEntry("dungeons/content/ui/materials/gamepad/_switch/switch-256xgridcoreuipw2.uexp"));
    CHECK(KeepEntry("dungeons/content/actors/items/x/t_x_icon.uexp") && KeepEntry("dungeons/content/actors/items/x/t_x_gearicon.uexp"));
    CHECK(KeepEntry("dungeons/content/fonts/minecraftten.ufont"));
    CHECK(!KeepEntry("dungeons/content/ui/materials/hotbar/heart_color.uasset") && !KeepEntry("dungeons/content/other/unrelated.uexp") && !KeepEntry("dungeons/content/x/fonts.ufont") &&
          !KeepEntry("") && !KeepEntry("dungeons/content/ui/materials/hotbar/x.ubulk"));
    CHECK(NormaliseItemId("Fireworks_Arrow-2") == "fireworksarrow2" && NormaliseItemId("").empty() && NormaliseItemId("__--").empty() && NormaliseItemId(std::string(500, 'A')).size() == 128);
    CHECK(NormaliseItemId(std::string("a\0b", 3)) == "ab" && NormaliseItemId("\xC3\xA9x") == "x");
}

static void TestArt() {
    fx::Files fl = MakeGame();
    Art art(fl.Fn());
    CHECK(!art.IndexReady() && art.n_entries == 0 && !art.HudArtPresent());
    CHECK(art.EnsureIndex() && art.IndexReady() && art.n_paks_ok == 1 && art.n_paks_failed == 5 && art.n_entries == 10 && art.n_icons == 4);
    CHECK(art.HudArtPresent() && art.HasTexture("UI/Materials/HotBar/heart_frame") && !art.HasTexture("UI/Materials/HotBar/nothing") && !art.HasTexture("../x"));
    CHECK(art.IndexReport().find("paks 1 ok 5 failed") != std::string::npos);
    // the titles and the face order on a game whose font files are not fonts (the fixture's MinecraftTen is 600 zero bytes): nothing is served, nothing breaks
    {
        std::uint32_t tw = 0, th = 0;
        CHECK(Art::TitleSize(0, tw, th) && tw == 600 && th == 48 && Art::TitleSize(1, tw, th) && tw == 140 && Art::TitleSize(2, tw, th) && tw == 280 && th == 38 && Art::TitleSize(3, tw, th) && tw == 320 && th == 72 && !Art::TitleSize(4, tw, th) && !Art::TitleSize(-1, tw, th));
        CHECK(art.TitleFontPresent());
        Image t;
        CHECK(!art.LoadKey("module:mcd:title:0", t) && !art.LoadKey("module:mcd:title:7", t) && !art.LoadKey("module:mcd:title:", t));
        CHECK(art.FontFace().empty() && art.Font() == nullptr && art.FontFace().empty());
    }
    const int reads = fl.reads;
    CHECK(art.EnsureIndex() && fl.reads == reads); // parsed once, kept in memory
    // keys
    Image im;
    CHECK(art.LoadKey("module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot", im) && im.w == 20 && im.h == 10 && im.rgba[(3 * 20 + 7) * 4] == 7 && im.rgba[(3 * 20 + 7) * 4 + 1] == 3);
    CHECK(art.LoadKey("module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:m0", im) && im.w == 20);
    CHECK(art.LoadKey("module:mcd:tex:ui/materials/hotbar2/slotbig/BIGSLOT:s10x5", im) && im.w == 10 && im.h == 5);
    CHECK(art.LoadKey("module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:s40x30", im) && im.w == 40 && im.h == 30);
    CHECK(art.LoadKey("module:mcd:crop:UI/Materials/HotBar2/SlotBig/bigslot:5:2:6:4", im) && im.w == 6 && im.h == 4 && im.rgba[0] == 5 && im.rgba[1] == 2);
    CHECK(art.LoadKey("module:mcd:crop:UI/Materials/HotBar2/SlotBig/bigslot:5:2:6:4:12:8", im) && im.w == 12 && im.h == 8);
    CHECK(art.LoadKey("module:mcd:crop:UI/Materials/GamePad/_switch/SWITCH-256xGridCoreUIPw2:0:0:16:16:8:8", im) && im.w == 8 && im.rgba[3] == 255);
    // icons: the large icon's smallest covering mip, area averaged to the size asked for
    CHECK(art.LoadKey("module:mcd:icon:soulhealer:4", im) && im.w == 4 && im.h == 4 && im.rgba[2] == 100 && im.rgba[0] == 20); // mip 2 (4 x 4): B = 100
    CHECK(art.LoadKey("module:mcd:icon:soulhealer:16", im) && im.w == 16 && im.rgba[2] == 0);                                      // mip 0
    CHECK(art.LoadKey("module:mcd:icon:soulhealer:8", im) && im.w == 8 && im.rgba[2] == 50);                                       // mip 1
    CHECK(art.LoadKey("module:mcd:icon:soulhealer:6", im) && im.w == 6);                                                           // mip 1, resampled
    CHECK(art.LoadKey("module:mcd:icon:bootsofswiftness:18", im) && im.w == 18 && im.rgba[(9 * 18 + 9) * 4 + 3] == 255 && im.rgba[3] == 0); // gear icon (4 x 4): 4x scale, centred on a transparent square
    CHECK(art.LoadKey("module:mcd:icon:bootsofswiftness:9", im) && im.w == 9 && im.rgba[3] == 255 && im.rgba[(8 * 9 + 8) * 4 + 3] == 0);  // 2x, 8 of 9 pixels covered
    CHECK(!art.LoadKey("module:mcd:icon:bootsofswiftness:3", im));
    // the grey suffix ":g<percent>": the same picture, desaturated and dimmed, alpha untouched; works on every key kind
    {
        Image n, gimg, g100;
        CHECK(art.LoadKey("module:mcd:icon:bootsofswiftness:18", n) && art.LoadKey("module:mcd:icon:bootsofswiftness:18:g55", gimg) && art.LoadKey("module:mcd:icon:bootsofswiftness:18:g100", g100));
        CHECK(gimg.w == n.w && gimg.h == n.h && gimg.rgba.size() == n.rgba.size());
        bool same_alpha = true, grey = true, dimmer = true, full_ok = true;
        for (std::size_t i = 0; i < n.rgba.size(); i += 4) {
            same_alpha = same_alpha && gimg.rgba[i + 3] == n.rgba[i + 3] && g100.rgba[i + 3] == n.rgba[i + 3];
            grey = grey && gimg.rgba[i] == gimg.rgba[i + 1] && gimg.rgba[i + 1] == gimg.rgba[i + 2];
            dimmer = dimmer && gimg.rgba[i] <= g100.rgba[i];
            full_ok = full_ok && g100.rgba[i] == g100.rgba[i + 1];
        }
        CHECK(same_alpha && grey && dimmer && full_ok);
        CHECK(art.LoadKey("module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:s10x5:g55", gimg) && gimg.w == 10 && gimg.h == 5 && gimg.rgba[0] == gimg.rgba[1]);
        CHECK(art.LoadKey("module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:g55", gimg) && gimg.w == 20 && gimg.rgba[0] == gimg.rgba[2]);
        CHECK(art.LoadKey("module:mcd:crop:UI/Materials/HotBar2/SlotBig/bigslot:5:2:6:4:12:8:g30", gimg) && gimg.w == 12 && gimg.h == 8 && gimg.rgba[0] == gimg.rgba[1] && gimg.rgba[1] == gimg.rgba[2]);
        CHECK(art.LoadKey("module:mcd:crop:UI/Materials/HotBar2/SlotBig/bigslot:5:2:6:4:g30", gimg) && gimg.w == 6 && gimg.rgba[0] == gimg.rgba[2]);
        const char* badg[] = {"module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:g0", "module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:g101",
                              "module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:g", "module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:gg5",
                              "module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:g5:g5", "module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot:g-5",
                              "module:mcd:icon:soulhealer:g55", "module:mcd:fontpage:0:g55", "module:mcd:tex:g55"};
        for (const char* k : badg)
            CHECK(!art.LoadKey(k, gimg) && !gimg.Valid());
    }
    // hostile keys
    const std::uint32_t failed0 = art.images_failed;
    const char* bad[] = {"", "module:", "module:mcd:", "module:mcd:tex", "module:mcd:tex:", "module:mcd:tex:../x", "module:mcd:tex:a//../b", "module:mcd:tex:/abs",
                         "module:mcd:tex:UI/Materials/HotBar/nothing", "module:mcd:tex:UI/Materials/HotBar/heart_frame:m9", "module:mcd:tex:UI/Materials/HotBar/heart_frame:m99",
                         "module:mcd:tex:UI/Materials/HotBar/heart_frame:m", "module:mcd:tex:UI/Materials/HotBar/heart_frame:s", "module:mcd:tex:UI/Materials/HotBar/heart_frame:s0x0",
                         "module:mcd:tex:UI/Materials/HotBar/heart_frame:s0x5", "module:mcd:tex:UI/Materials/HotBar/heart_frame:s99999x1", "module:mcd:tex:UI/Materials/HotBar/heart_frame:s4097x1",
                         "module:mcd:tex:UI/Materials/HotBar/heart_frame:s5xx5", "module:mcd:tex:UI/Materials/HotBar/heart_frame:q1", "module:mcd:tex:a:b:c:d:e",
                         "module:mcd:crop:UI/Materials/HotBar/heart_frame:0:0:0:0", "module:mcd:crop:UI/Materials/HotBar/heart_frame:0:0:9:9", "module:mcd:crop:UI/Materials/HotBar/heart_frame:7:7:2:2",
                         "module:mcd:crop:UI/Materials/HotBar/heart_frame:8:0:1:1", "module:mcd:crop:UI/Materials/HotBar/heart_frame:0:0:8", "module:mcd:crop:UI/Materials/HotBar/heart_frame:0:0:8:8:0:0",
                         "module:mcd:crop:UI/Materials/HotBar/heart_frame:4294967295:0:1:1", "module:mcd:crop:UI/Materials/HotBar/heart_frame:-1:0:1:1", "module:mcd:crop:UI/Materials/HotBar/heart_frame:0:0:8:8:5000:1",
                         "module:mcd:icon:", "module:mcd:icon:nothing:8", "module:mcd:icon:soulhealer", "module:mcd:icon:soulhealer:0", "module:mcd:icon:soulhealer:3", "module:mcd:icon:soulhealer:257",
                         "module:mcd:icon:soulhealer:-8", "module:mcd:icon:soulhealer:8:8", "module:mcd:fontpage:0", "module:mcd:fontpage:99", "module:mcd:fontpage:x", "module:mcd:fontpage:-1",
                         "module:mcd:nonsense:1", "other:mcd:tex:x", "mcd:tex:x", "module:fli:tex:x"};
    for (const char* k : bad)
        CHECK(!art.LoadKey(k, im) && !im.Valid());
    CHECK(!art.LoadKey(std::string(5000, 'a'), im) && !art.LoadKey("module:mcd:tex:" + std::string(300, 'a'), im));
    CHECK(!art.LoadKey(std::string("module:mcd:tex:UI/\0x", 20), im));
    CHECK(art.images_failed >= failed0 + sizeof bad / sizeof bad[0]);
    // the art layer is not fooled by a texture whose entry is not a texture
    CHECK(!art.LoadKey("module:mcd:tex:Other/Unrelated", im));
    // item icons by id
    auto m = [&](const char* id) { return art.MatchIcon(id); };
    CHECK(m("SoulHealer").key == "soulhealer" && m("SoulHealer").how == "exact" && m("SOUL_HEALER").key == "soulhealer" && m("soul healer").key == "soulhealer");
    CHECK(m("ItemSoulHealer").key == "soulhealer" && m("ItemSoulHealer").how == "prefix" && m("ArtifactSoulHealer").key == "soulhealer");
    CHECK(m("FireworksArrow").key == "fireworksarrowitem" && m("FireworksArrow").how == "suffix-item");
    CHECK(m("BootsOfSwiftness").key == "bootsofswiftness");                     // only a gear icon
    CHECK(m("Arrow").key == "arrow" && m("Arrow").how == "exact");
    CHECK(m("FlamingArrow").key.empty() && m("FlamingArrow").how == "none");     // "arrow" is a weak tail: no match
    CHECK(m("").key.empty() && m("   ").key.empty() && m("Nothing").key.empty() && m("Soul").key.empty());
    CHECK(art.MatchIcon("SoulHealer", false).key == "soulhealer");
    // the fonts here are not fonts: no atlas, no pages, and the page keeps the built-in face
    CHECK(art.Font() == nullptr && !art.FontReady() && !art.FontPage(0, im) && !art.last_error().empty());
}


static void TestKeysAndConfig() {
    CHECK(IconKey("soulhealer", 74) == "module:mcd:icon:soulhealer:74" && IconKey("", 9) == "module:mcd:icon::9");
    CHECK(GreyKey("module:mcd:icon:a:74", 55) == "module:mcd:icon:a:74:g55" && GreyKey("", 55).empty());
    // what the diagnostics say about an item id: the potion slot is drawn with the game's own HUD bottle, which is not an item icon
    CHECK(IconDiagText("art1", "AnItem", "", "none") == "id AnItem has no icon");
    CHECK(IconDiagText("potion", "HealthPotion", "", "none") == "id HealthPotion has no item icon of its own, the page draws the game HUD bottle potion empty");
    CHECK(IconDiagText("art2", "Bow", "icons/bow", "exact") == "id Bow icon icons/bow by exact" && IconDiagText("potion", "X", "icons/x", "fuzzy") == "id X icon icons/x by fuzzy");
    const char* j = "{\"a\": 1, \"mcd_icon_px\": 74,\n \"b\":2}";
    CHECK(UintFromJson(j, "mcd_icon_px", 16, 256, 88) == 74 && UintFromJson(j, "a", 0, 9, 5) == 1 && UintFromJson(j, "b", 0, 9, 5) == 2);
    CHECK(UintFromJson(j, "missing", 16, 256, 88) == 88 && UintFromJson(nullptr, "a", 0, 9, 7) == 7 && UintFromJson(j, nullptr, 0, 9, 7) == 7);
    CHECK(UintFromJson("{\"mcd_icon_px\":4}", "mcd_icon_px", 16, 256, 88) == 16 && UintFromJson("{\"mcd_icon_px\":9999}", "mcd_icon_px", 16, 256, 88) == 256); // clamped
    CHECK(UintFromJson("{\"mcd_icon_px\":\"74\"}", "mcd_icon_px", 16, 256, 88) == 88 && UintFromJson("{\"mcd_icon_px\":-5}", "mcd_icon_px", 16, 256, 88) == 88);
    CHECK(UintFromJson("{\"mcd_icon_px\":99999999999999}", "mcd_icon_px", 16, 256, 88) == 256 && UintFromJson("{\"mcd_icon_px\"", "mcd_icon_px", 16, 256, 88) == 88);
    CHECK(UintFromJson("", "x", 0, 9, 3) == 3);
}

static void TestArtMissing() {
    fx::Files none;
    Art art(none.Fn());
    Image im;
    CHECK(!art.EnsureIndex() && !art.IndexReady() && !art.HudArtPresent());
    CHECK(!art.LoadKey("module:mcd:tex:UI/Materials/HotBar/heart_frame", im) && !art.LoadKey("module:mcd:icon:x:8", im) && !art.LoadKey("module:mcd:fontpage:0", im));
    CHECK(art.MatchIcon("Anything").key.empty() && art.Font() == nullptr && art.images_failed == 3);
    // an update pak over a base pak: the update's entry wins, the base fills what the update lacks (the "base:/" source)
    fx::Files fl;
    auto px1 = [](std::uint32_t, std::uint32_t) { return Px{1, 1, 1, 255}; };
    auto px2 = [](std::uint32_t, std::uint32_t) { return Px{2, 2, 2, 255}; };
    fl.f["Dungeons/Content/Paks/pakchunk0-Switch.pak"] = fx::MakePak({{kSlot, fx::BgraTexture(4, 4, px2)}});
    fl.f["base:/Dungeons/Content/Paks/pakchunk0-Switch.pak"] = fx::MakePak({{kSlot, fx::BgraTexture(4, 4, px1)}, {Hud("heart_color.uexp"), fx::BgraTexture(4, 4, px1)}});
    Art a2(fl.Fn());
    CHECK(a2.EnsureIndex() && a2.LoadKey("module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot", im) && im.rgba[0] == 2);
    CHECK(a2.LoadKey("module:mcd:tex:UI/Materials/HotBar/heart_color", im) && im.rgba[0] == 1); // a miss reads the base paks
    // a corrupt pak among good ones is skipped
    fl.f["Dungeons/Content/Paks/pakchunk4-Switch.pak"] = Bytes(1000, 0xAB);
    Art a3(fl.Fn());
    CHECK(a3.EnsureIndex() && a3.n_paks_ok == 1 && a3.n_paks_failed == 5 && a3.LoadKey("module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot", im));
}

// ---------------------------------------------------------------------------------------------------- optional: real data
// MCD_DUMP = the dump folder (base/romfs, updates/<version>/romfs); MCD_REFS = a folder of art probe PNGs. Skipped when unset.
// A minimal PNG reader (8-bit RGBA, no interlace) with its own inflate, so the references need no library.
namespace {
struct Bits {
    const std::uint8_t* p;
    std::size_t n, at = 0;
    int bit = 0;
    bool ok = true;
    unsigned Get(int k) {
        unsigned v = 0;
        for (int i = 0; i < k; ++i) {
            if (at >= n) { ok = false; return v; }
            v |= unsigned((p[at] >> bit) & 1) << i;
            if (++bit == 8) { bit = 0; ++at; }
        }
        return v;
    }
};
struct Huff {
    std::vector<int> count, sym;
    void Build(const std::vector<int>& len) {
        count.assign(16, 0);
        for (int l : len) ++count[l];
        count[0] = 0;
        std::vector<int> offs(16, 0);
        for (int i = 1; i < 16; ++i) offs[i] = offs[i - 1] + count[i - 1];
        sym.assign(len.size(), 0);
        for (std::size_t s = 0; s < len.size(); ++s)
            if (len[s]) sym[std::size_t(offs[len[s]]++)] = int(s);
    }
    int Decode(Bits& b) const {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l < 16; ++l) {
            code |= int(b.Get(1));
            const int c = count[l];
            if (code - c < first) return sym[std::size_t(index + (code - first))];
            index += c; first += c; first <<= 1; code <<= 1;
            if (!b.ok) return -1;
        }
        return -1;
    }
};
bool Inflate(const std::uint8_t* d, std::size_t n, Bytes& out) {
    Bits b{d + 2, n - 2};
    static const int lb[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int le[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const int db[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const int de[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        const unsigned last = b.Get(1), type = b.Get(2);
        if (!b.ok) return false;
        if (type == 0) {
            if (b.bit) { b.bit = 0; ++b.at; }
            if (b.at + 4 > b.n) return false;
            const std::size_t len = b.p[b.at] | b.p[b.at + 1] << 8;
            b.at += 4;
            if (b.at + len > b.n) return false;
            out.insert(out.end(), b.p + b.at, b.p + b.at + len);
            b.at += len;
        } else if (type == 1 || type == 2) {
            Huff lit, dist;
            if (type == 1) {
                std::vector<int> l(288, 8);
                for (int i = 144; i < 256; ++i) l[std::size_t(i)] = 9;
                for (int i = 256; i < 280; ++i) l[std::size_t(i)] = 7;
                lit.Build(l);
                dist.Build(std::vector<int>(30, 5));
            } else {
                const int nl = int(b.Get(5)) + 257, nd = int(b.Get(5)) + 1, nc = int(b.Get(4)) + 4;
                static const int ord[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                std::vector<int> cl(19, 0);
                for (int i = 0; i < nc; ++i) cl[std::size_t(ord[i])] = int(b.Get(3));
                Huff ch;
                ch.Build(cl);
                std::vector<int> lens;
                while (int(lens.size()) < nl + nd) {
                    const int s = ch.Decode(b);
                    if (s < 0) return false;
                    if (s < 16) lens.push_back(s);
                    else {
                        int rep, v = 0;
                        if (s == 16) { if (lens.empty()) return false; v = lens.back(); rep = 3 + int(b.Get(2)); }
                        else if (s == 17) rep = 3 + int(b.Get(3));
                        else rep = 11 + int(b.Get(7));
                        lens.insert(lens.end(), std::size_t(rep), v);
                    }
                }
                lit.Build(std::vector<int>(lens.begin(), lens.begin() + nl));
                dist.Build(std::vector<int>(lens.begin() + nl, lens.begin() + nl + nd));
            }
            for (;;) {
                const int s = lit.Decode(b);
                if (s < 0) return false;
                if (s < 256) out.push_back(std::uint8_t(s));
                else if (s == 256) break;
                else {
                    const int li = s - 257;
                    if (li > 28) return false;
                    const int len = lb[li] + int(b.Get(le[li]));
                    const int ds = dist.Decode(b);
                    if (ds < 0 || ds > 29) return false;
                    const std::size_t dd = std::size_t(db[ds]) + b.Get(de[ds]);
                    if (dd > out.size()) return false;
                    for (int i = 0; i < len; ++i) out.push_back(out[out.size() - dd]);
                }
            }
        } else {
            return false;
        }
        if (last) return b.ok;
    }
}
bool ReadPng(const std::string& path, Image& im) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    Bytes all;
    std::uint8_t buf[4096];
    for (std::size_t k; (k = std::fread(buf, 1, sizeof buf, f)) > 0;) all.insert(all.end(), buf, buf + k);
    std::fclose(f);
    if (all.size() < 33 || std::memcmp(all.data(), "\x89PNG", 4) != 0) return false;
    std::uint32_t w = 0, h = 0;
    Bytes z;
    for (std::size_t p = 8; p + 12 <= all.size();) {
        const std::uint32_t len = all[p] << 24 | all[p + 1] << 16 | all[p + 2] << 8 | all[p + 3];
        const std::string tag(reinterpret_cast<const char*>(&all[p + 4]), 4);
        if (p + 12 + len > all.size()) return false;
        if (tag == "IHDR") {
            w = all[p + 8] << 24 | all[p + 9] << 16 | all[p + 10] << 8 | all[p + 11];
            h = all[p + 12] << 24 | all[p + 13] << 16 | all[p + 14] << 8 | all[p + 15];
            if (all[p + 16] != 8 || all[p + 17] != 6 || all[p + 20] != 0) return false;
        } else if (tag == "IDAT") {
            z.insert(z.end(), all.begin() + std::ptrdiff_t(p + 8), all.begin() + std::ptrdiff_t(p + 8 + len));
        }
        p += 12 + len;
    }
    Bytes raw;
    if (!w || !h || !Inflate(z.data(), z.size(), raw) || raw.size() != std::size_t(h) * (w * 4 + 1)) return false;
    im.w = w;
    im.h = h;
    im.rgba.assign(std::size_t(w) * h * 4, 0);
    for (std::uint32_t y = 0; y < h; ++y) {
        const std::uint8_t ft = raw[std::size_t(y) * (w * 4 + 1)];
        const std::uint8_t* s = &raw[std::size_t(y) * (w * 4 + 1) + 1];
        std::uint8_t* o = &im.rgba[std::size_t(y) * w * 4];
        const std::uint8_t* up = y ? o - w * 4 : nullptr;
        for (std::uint32_t x = 0; x < w * 4; ++x) {
            const int a = x >= 4 ? o[x - 4] : 0, b = up ? up[x] : 0, c = (up && x >= 4) ? up[x - 4] : 0;
            int pr = 0;
            if (ft == 1) pr = a; else if (ft == 2) pr = b; else if (ft == 3) pr = (a + b) / 2;
            else if (ft == 4) { const int p0 = a + b - c, pa = std::abs(p0 - a), pb = std::abs(p0 - b), pc = std::abs(p0 - c); pr = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); }
            o[x] = std::uint8_t(s[x] + pr);
        }
    }
    return true;
}
} // namespace

static void TestReal() {
    const char* dump = std::getenv("MCD_DUMP");
    const char* refs = std::getenv("MCD_REFS");
    if (!dump || !*dump) {
        std::printf("real-data section skipped (MCD_DUMP not set)\n");
        return;
    }
    // the dump folder as a host: update romfs first for bare paths, the base romfs for "base:/"
    const std::string root = dump;
    McdArt::ReadFn read = [&](const std::string& path, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
        std::string full;
        if (path.rfind("base:/", 0) == 0)
            full = root + "/base/romfs/" + path.substr(6);
        else
            full = root + "/updates/1769472/romfs/" + path;
        std::FILE* f = std::fopen(full.c_str(), "rb");
        if (!f) return 0;
        std::size_t r = 0;
        if (!out) {
            std::fseek(f, 0, SEEK_END);
            r = static_cast<std::size_t>(std::ftell(f));
        } else if (std::fseek(f, static_cast<long>(off), SEEK_SET) == 0) {
            r = std::fread(out, 1, n, f);
        }
        std::fclose(f);
        return r;
    };
    Art art(read);
    CHECK(art.EnsureIndex(true) && art.n_entries > 500 && art.n_icons > 300 && art.HudArtPresent());
    Image im;
    CHECK(art.LoadKey("module:mcd:tex:UI/Materials/HotBar/heart_frame", im) && im.w == 361 && im.h == 321);
    CHECK(art.LoadKey("module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslot", im) && im.w == 184 && im.h == 184);
    CHECK(art.LoadKey("module:mcd:icon:soulhealer:96", im) && im.w == 96);
    CHECK(art.MatchIcon("SoulHealer").key == "soulhealer");
    // the game logo of the loading screen, read at run time (the crop that leaves the opaque black padding out, resampled to 480 x 120): timed, and its corners are transparent
    {
        const auto t0 = std::chrono::steady_clock::now();
        Image lg;
        CHECK(art.LoadKey("module:mcd:crop:UI/Materials/Menu/logo_mainscreen:0:0:961:241:480:120", lg) && lg.w == 480 && lg.h == 120);
        const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::size_t clear = 0, solid = 0;
        const std::size_t npx = static_cast<std::size_t>(lg.w) * lg.h;
        for (std::size_t i = 0; i < npx; ++i) {
            clear += lg.rgba[i * 4 + 3] == 0;
            solid += lg.rgba[i * 4 + 3] == 255;
        }
        std::printf("logo: 480x120 read and decoded in %.1f ms (transparent %zu of %zu, opaque %zu)\n", ms, clear, npx, solid);
        CHECK(clear > npx / 10 && solid > npx / 4);
        CHECK(lg.rgba[3] == 0 && lg.rgba[(npx - 1) * 4 + 3] < 255); // the corners: transparent (the padding is gone)
        CHECK(art.HasTexture("UI/Materials/Menu/logo_mainscreen"));
    }
    // every title image measured against the player's font file. LOADING came out 40 px high and 205 px wide where the page expects 60 and 320, because the rasteriser
    // clamped the pixel size to 4 and the title asked for 6. So: the rasteriser must give the size that was asked (px_per_design_px == atlas_px, capitals 10 design px high), the letters
    // of the image must measure what the font says (the sum of the advances, less the last glyph's side bearing), and each image must fit its canvas with room.
    {
        std::vector<std::uint8_t> ten;
        CHECK(art.ReadEntry("dungeons/content/fonts/minecraftten.ufont", ten));
        for (int id = 0; id < 4; ++id) {
            const char* text = nullptr;
            int px = 0;
            std::uint32_t cw = 0, ch = 0;
            CHECK(Art::TitleSpecOf(id, text, px) && Art::TitleSize(id, cw, ch));
            FontAtlas fa;
            CHECK(RasteriseFont(ten.data(), ten.size(), fa, px, nullptr, false) && fa.px_per_design_px == px && fa.line_height == static_cast<std::uint32_t>(10 * px));
            Image t;
            CHECK(art.Title(id, t) && t.w == cw && t.h == ch);
            int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
            for (std::uint32_t y = 0; y < t.h; ++y)
                for (std::uint32_t x = 0; x < t.w; ++x)
                    if (t.rgba[(static_cast<std::size_t>(y) * t.w + x) * 4 + 3]) {
                        x0 = std::min(x0, static_cast<int>(x));
                        x1 = std::max(x1, static_cast<int>(x));
                        y0 = std::min(y0, static_cast<int>(y));
                        y1 = std::max(y1, static_cast<int>(y));
                    }
            int adv = 0, left = 0, right_bearing = 0;
            bool first = true;
            for (const char* c = text; *c; ++c) {
                const AtlasGlyph& g = fa.glyphs[static_cast<std::uint8_t>(*c) - fa.first_codepoint];
                if (first && g.w) {
                    left = g.bearing_x;
                    first = false;
                }
                right_bearing = g.w ? static_cast<int>(g.advance) - (g.bearing_x + static_cast<int>(g.w)) : static_cast<int>(g.advance);
                adv += g.advance;
            }
            const int expect_w = adv - left - right_bearing; // from the first ink to the last
            const int ink_w = x1 - x0 + 1, ink_h = y1 - y0 + 1;
            std::printf("title %d '%s': atlas %d, canvas %ux%u, ink x %d..%d y %d..%d = %d x %d (the font: %d wide, capitals %d high)\n", id, text, px, cw, ch, x0, x1, y0, y1, ink_w, ink_h, expect_w, fa.line_height);
            CHECK(x1 >= 0 && std::abs(ink_w - expect_w) <= 1);         // as wide as the font says (to a pixel: the last glyph's edge)
            CHECK(ink_h >= static_cast<int>(fa.line_height) && ink_h <= static_cast<int>(fa.line_height) + 2 * px); // capitals (some glyphs reach a little above or below)
            CHECK(x0 >= 0 && x1 < static_cast<int>(cw) - 2 && y0 >= 0 && y1 < static_cast<int>(ch) - 2); // fits, with room (nothing cut at the canvas edge)
        }
        // the loading screen's title: capitals 60 px, the word 312 wide at the layout's place (mcd_loading_art.h / gen_manifest.py)
        Image t3;
        CHECK(art.Title(3, t3));
        int xmax = -1, ymax = -1, ymin = 1 << 20;
        for (std::uint32_t y = 0; y < t3.h; ++y)
            for (std::uint32_t x = 0; x < t3.w; ++x)
                if (t3.rgba[(static_cast<std::size_t>(y) * t3.w + x) * 4 + 3]) {
                    xmax = std::max(xmax, static_cast<int>(x));
                    ymax = std::max(ymax, static_cast<int>(y));
                    ymin = std::min(ymin, static_cast<int>(y));
                }
        CHECK(ymax - ymin + 1 >= 60 && xmax + 1 >= 300 && xmax + 1 <= 320);
    }
    const auto font = art.Font();
    // the page face is NotoSans-Bold, smooth, capital 40 px (the pixel-grid guess would take its capital H for a 17-pixel grid)
    CHECK(font && font->smooth && font->px_per_design_px == 0 && font->line_height == 40 && font->present > 200 && font->pages.size() >= 1);
    CHECK(art.FontFace().find("NotoSans-Bold (smooth, capital 40 px)") == 0 && art.FontFace().find("fallback") == std::string::npos);
    Image page;
    CHECK(art.FontPage(0, page) && page.w == 512 && page.h == 512);
    if (font) {
        const AtlasGlyph& h = font->glyphs['H' - font->first_codepoint];
        CHECK(h.w > 0 && h.h >= 38 && h.h <= 42 && h.advance > 0);
        std::size_t px = 0;
        for (const auto& pg : font->pages)
            px += pg.size();
        std::printf("font atlas: %zu pages, %zu coverage bytes (%zu glyphs, %u present), as RGBA pages %zu bytes\n", font->pages.size(), px, font->glyphs.size(), font->present, px * 4);
        // lower case is there and taller than half the capital (a mixed-case page needs it)
        const AtlasGlyph& x = font->glyphs['x' - font->first_codepoint];
        CHECK(x.h >= 20 && x.advance > 10);
    }
    // the map pins the page and the map draw, from the UPDATE's paks alone (no base game): the door and the two higher chests live in pakchunk10
    {
        Art upd(read);
        CHECK(upd.EnsureIndex(false));
        for (const char* t : {"UI/Materials/Map/Pins/mapicon_chest", "UI/Materials/Map/Pins/mapicon_chest_lev2", "UI/Materials/Map/Pins/mapicon_chest_lev3", "UI/Materials/Map/Pins/dungeon_door",
                              "UI/Materials/Map/Pins/questmarker", "UI/Materials/Map/treasuremarker"})
            CHECK(upd.HasTexture(t));
        Image dim;
        CHECK(upd.LoadKey("module:mcd:tex:UI/Materials/Map/Pins/dungeon_door:s26x32", dim) && dim.w == 26 && dim.h == 32);
        // the other pins' pictures (the textures of the pin widgets UMG_MysteryTokenMapPin ... UMG_PointOfInterest), update paks only (chunks 0, 4 and 50): found, decoded, drawn
        // in the sizes the map asks for, with some opaque pixels and some transparent ones
        {
            struct T {
                const char* path;
                std::uint32_t w, h;
            };
            for (const T& t : {T{"Actors/Items/Tokens/MysteryToken/mapicon_mystery", 30, 30}, T{"Actors/Items/Tokens/DifficultyToken/mapicon_raidcaptain", 30, 30}, T{"Actors/Items/Tokens/DifficultyToken/mapicon_dificulty", 30, 30},
                               T{"UI/Materials/MissionSelectMap/legend/Marker_merchant", 30, 28}, T{"UI/Materials/MissionSelectMap/legend/Marker_TowerSavePoint", 30, 28},
                               T{"Effects/Materials/Bubbles/mapicon_Bubble", 26, 26}, T{"UI/Materials/Notification/node_event_inline", 24, 24}, T{"UI/Materials/Hints/objective_marker", 64, 64}, T{"UI/Materials/Hints/objective_marker", 28, 28}, T{"UI/Materials/Hints/objective_marker", 128, 128}, T{"UI/Materials/Map/mini-icon_secrets_found", 28, 26}}) {
                Image pic;
                CHECK(upd.HasTexture(t.path));
                const bool ok = upd.LoadKey(std::string("module:mcd:tex:") + t.path + ":s" + std::to_string(t.w) + "x" + std::to_string(t.h), pic) && pic.w == t.w && pic.h == t.h;
                CHECK(ok);
                if (ok && std::getenv("MCD_PIN_RAW")) { // a look at the picture: raw RGBA, w x h in the name (scratch, not a check)
                    std::string n = t.path;
                    n = std::string(std::getenv("MCD_PIN_RAW")) + "/" + n.substr(n.find_last_of('/') + 1) + "_" + std::to_string(t.w) + "x" + std::to_string(t.h) + ".rgba";
                    if (FILE* f = std::fopen(n.c_str(), "wb")) {
                        std::fwrite(pic.rgba.data(), 1, pic.rgba.size(), f);
                        std::fclose(f);
                    }
                }
                std::size_t opaque_px = 0;
                if (ok)
                    for (std::size_t i = 3; i < pic.rgba.size(); i += 4)
                        opaque_px += pic.rgba[i] > 128;
                std::printf("pin texture %s: %zu of %u pixels opaque\n", t.path, opaque_px, t.w * t.h);
                CHECK(opaque_px > 40); // the difficulty token's texture is a full square (DXT1), the others have a shape
            }
        }
        // the door is one symmetric picture (an arch with a lit slit, transparent corners). With the earlier block height (16 for its 84 rows; the file has 8) it came out in pieces: an arch on
        // the left and a speck at the top right. The two halves of the alpha channel mirror each other, and the lit slit (yellow) is in the middle columns.
        Image full;
        CHECK(upd.LoadKey("module:mcd:tex:UI/Materials/Map/Pins/dungeon_door", full) && full.w == 70 && full.h == 84);
        if (full.w == 70 && full.h == 84) {
            std::size_t asym = 0, opaque = 0;
            for (std::uint32_t y = 0; y < full.h; ++y)
                for (std::uint32_t x = 0; x < full.w / 2; ++x) {
                    const bool a = full.rgba[(std::size_t{y} * full.w + x) * 4 + 3] > 0, b = full.rgba[(std::size_t{y} * full.w + (full.w - 1 - x)) * 4 + 3] > 0;
                    asym += a != b;
                    opaque += a || b;
                }
            std::size_t yellow_mid = 0;
            for (std::uint32_t y = 0; y < full.h; ++y)
                for (std::uint32_t x = 20; x < 50; ++x) {
                    const std::uint8_t* q = &full.rgba[(std::size_t{y} * full.w + x) * 4];
                    yellow_mid += q[3] > 0 && q[0] > 200 && q[1] > 150 && q[2] < 140;
                }
            std::printf("dungeon_door: %zu of %zu alpha pairs differ, %zu gold pixels in the middle columns\n", asym, opaque, yellow_mid);
            CHECK(opaque > 1500 && asym * 20 < opaque && yellow_mid > 100);
        }
    }
    // the titles in MinecraftTen
    {
        CHECK(art.TitleFontPresent());
        std::size_t bytes = 0;
        for (int id = 0; id < 4; ++id) {
            Image t;
            std::uint32_t w = 0, h = 0;
            CHECK(Art::TitleSize(id, w, h) && art.LoadKey("module:mcd:title:" + std::to_string(id), t) && t.w == w && t.h == h && t.rgba.size() == std::size_t{w} * h * 4);
            std::size_t lit = 0;
            std::uint32_t maxx = 0;
            for (std::uint32_t y = 0; y < t.h; ++y)
                for (std::uint32_t x = 0; x < t.w; ++x)
                    if (t.rgba[(std::size_t{y} * t.w + x) * 4 + 3]) {
                        ++lit;
                        maxx = std::max(maxx, x);
                    }
            CHECK(lit > 100 && maxx + 8 < t.w); // drawn, and the text fits the canvas with room
            std::printf("title %d: canvas %ux%u, text ends at x=%u, %zu lit pixels\n", id, t.w, t.h, maxx, lit);
            bytes += t.rgba.size();
        }
        std::printf("titles: %zu RGBA bytes in all\n", bytes);
        Image bad;
        CHECK(!art.LoadKey("module:mcd:title:4", bad) && !art.LoadKey("module:mcd:title:x", bad));
    }
    // the explicit smooth rule against the guess: MinecraftTen is a pixel face by the grid guess and smooth when told so; NotoSans-Bold is smooth by the guess too (NotoSans-Regular is the one the guess misreads)
    {
        std::vector<std::uint8_t> ten, noto;
        FontAtlas pa, sa, na, ng;
        CHECK(art.ReadEntry("dungeons/content/fonts/minecraftten.ufont", ten) && art.ReadEntry("dungeons/content/fonts/notosans-bold.ufont", noto));
        CHECK(RasteriseFont(ten.data(), ten.size(), pa, 2) && !pa.smooth && pa.px_per_design_px == 2 && pa.line_height == 20);
        CHECK(RasteriseFont(ten.data(), ten.size(), sa, 20, nullptr, true) && sa.smooth && sa.px_per_design_px == 0 && sa.line_height == 20);
        CHECK(RasteriseFont(noto.data(), noto.size(), na, 40, nullptr, true) && na.smooth && na.line_height == 40);
        CHECK(RasteriseFont(noto.data(), noto.size(), ng, 40) && !ng.smooth); // the guess agrees on this file
        std::printf("noto by guess: px_per_design_px %d line_height %u; explicit smooth: line_height %u\n", ng.px_per_design_px, ng.line_height, na.line_height);
    }
    // NotoSans-Bold unreadable: MinecraftTen follows (pixel, capital 20) and the face line says why
    {
        Art probe(read);
        CHECK(probe.EnsureIndex(true));
        const PakEntry* noto = probe.pak().Find("dungeons/content/fonts/notosans-bold.ufont");
        CHECK(noto != nullptr);
        if (noto) {
            const std::uint64_t lo = noto->offset, hi = noto->offset + noto->size + 64;
            McdArt::ReadFn blocked = [&](const std::string& path, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
                const std::string& pk = probe.pak().paks()[noto->pak];
                if (out && path.find(pk) != std::string::npos && off + n > lo && off < hi)
                    return 0;
                return read(path, off, out, n);
            };
            Art art2(blocked);
            const auto f2 = art2.Font();
            CHECK(f2 && !f2->smooth && f2->line_height == 20);
            CHECK(art2.FontFace().find("MinecraftTen (pixel, capital 20 px); fallback after: NotoSans-Bold") == 0);
            std::printf("fallback face line: %s\n", art2.FontFace().c_str());
        }
    }
    // the dock's art at the exact sizes the page asks for: every key loads, at that size, and greyed twins keep alpha
    {
        struct K { const char* key; unsigned w, h; };
        const K dock[] = {
            {"module:mcd:tex:UI/Materials/HotBar2/SlotBig/bigslotframe:s101x101", 101, 101},
            {"module:mcd:tex:UI/Materials/HotBar2/SlotBig/cooldown_divider:s88x3", 88, 3},
            {"module:mcd:tex:UI/Materials/HotBar2/HotBarBackgroundLeft:s56x80", 56, 80},
            {"module:mcd:crop:UI/Materials/HotBar2/HotBarBackgroundMiddle:10:0:8:148:1010:80", 1010, 80},
            {"module:mcd:crop:UI/Materials/HotBar2/Heart/heart_main:0:0:310:270:170:148", 170, 148},
            {"module:mcd:tex:UI/Materials/HotBar2/Heart/filled_heart:s141x111", 141, 111},
            {"module:mcd:tex:UI/Materials/HotBar2/ExperienceMeter:s287x6", 287, 6},
            {"module:mcd:crop:UI/Materials/HotBar2/Icons/v2_icon_map:1:1:78:78:43:43", 43, 43},
            {"module:mcd:tex:UI/Materials/HotBar/potion_empty:s58x58:g55", 58, 58},
            {"module:mcd:crop:UI/Materials/GamePad/_switch/SWITCH-256xGridCoreUIPw2:690:17:154:154:31:31", 31, 31},
            {"module:mcd:tex:UI/Materials/HotBar2/SlotArrow/arrow_slot:s90x103", 90, 103},
            {"module:mcd:crop:UI/Materials/HotBar/arrow:0:0:80:165:14:29", 14, 29},
            {"module:mcd:icon:soulhealer:74", 74, 74},
            {"module:mcd:icon:soulhealer:74:g55", 74, 74},
        };
        for (const K& k : dock) {
            const bool ok = art.LoadKey(k.key, im) && im.w == k.w && im.h == k.h;
            CHECK(ok);
            if (!ok)
                std::printf("dock key failed: %s\n", k.key);
        }
        std::printf("healing potion icon match: '%s' (%s)\n", art.MatchIcon("HealthPotion").key.c_str(), art.MatchIcon("HealthPotion").how.c_str());
    }
    // the map tab's marker pictures, by the exact names the map view requests (mcd_mapview.cpp FetchArt), from the real paks. The index kept only the HUD and icon folders in earlier versions, so
    // all three were "entry not found" on the device. The reason text tells "not in the index" from "found but unreadable".
    {
        struct M { const char* tex; unsigned w, h; };
        const M marks[] = {{"UI/Materials/Map/Pins/questmarker", 28, 28}, {"UI/Materials/Map/treasuremarker", 28, 28}, {"UI/Materials/Map/Pins/player_dot", 16, 16}};
        for (const M& m : marks) {
            std::string why;
            const bool ok = art.LoadTexture(m.tex, -1, m.w, m.h, im, &why) && im.w == m.w && im.h == m.h && im.Valid();
            std::size_t lit = 0;
            for (std::size_t i = 3; ok && i < im.rgba.size(); i += 4)
                lit += im.rgba[i] > 16;
            CHECK(ok && lit > 20); // some opaque pixels: a picture, not an empty decode
            std::printf("map marker %s: %s%s, %zu opaque pixels\n", m.tex, ok ? "loads at " : "FAILED: ", ok ? (std::to_string(im.w) + "x" + std::to_string(im.h)).c_str() : why.c_str(), lit);
        }
        std::string why;
        CHECK(!art.LoadTexture("UI/Materials/Map/Pins/no_such_marker", -1, 8, 8, im, &why) && why == "not in the index");
    }
    if (!refs || !*refs) {
        std::printf("reference comparison skipped (MCD_REFS not set)\n");
        return;
    }
    struct Ref { const char* png; const char* key; };
    const Ref list[] = {
        {"arrow.png", "module:mcd:tex:UI/Materials/HotBar/arrow"},
        {"heart_damage.png", "module:mcd:tex:UI/Materials/HotBar/heart_damage"},
        {"switch_glyph_sheet.png", "module:mcd:tex:UI/Materials/GamePad/_switch/SWITCH-256xGridCoreUIPw2"},
    };
    for (const Ref& r : list) {
        Image ref, got;
        const bool have = ReadPng(std::string(refs) + "/" + r.png, ref);
        CHECK(have);
        if (!have) continue;
        const bool loaded = art.LoadKey(r.key, got);
        CHECK(loaded);
        if (loaded && got.w == ref.w * 2 && got.h == ref.h * 2) {
            // The probe sample of the glyph sheet is a 2x reduction of the 1024 DXT5 decode: compare the mean error of a box reduction.
            std::size_t total = 0;
            for (unsigned y = 0; y < ref.h; ++y)
                for (unsigned x = 0; x < ref.w; ++x)
                    for (unsigned c = 0; c < 4; ++c) {
                        unsigned sum = 0;
                        for (unsigned k = 0; k < 4; ++k)
                            sum += got.rgba[((2 * y + (k >> 1)) * got.w + 2 * x + (k & 1)) * 4 + c];
                        total += static_cast<std::size_t>(std::abs(int(sum / 4) - int(ref.rgba[(y * ref.w + x) * 4 + c])));
                    }
            const double mean = static_cast<double>(total) / (static_cast<double>(ref.w) * ref.h * 4);
            std::printf("reference %s: decode is 2x the sample, mean error after box reduction %.2f\n", r.png, mean);
            CHECK(mean < 8.0);
            continue;
        }
        CHECK(loaded && got.w == ref.w && got.h == ref.h);
        std::size_t diff = 0, maxd = 0;
        for (std::size_t i = 0; i < ref.rgba.size() && i < got.rgba.size(); ++i) {
            // fully transparent pixels carry no colour: compare colour only where alpha is non-zero
            if (ref.rgba[i | 3] == 0 && got.rgba[i | 3] == 0 && (i & 3) != 3) continue;
            const std::size_t d = static_cast<std::size_t>(std::abs(int(ref.rgba[i]) - int(got.rgba[i])));
            if (d) { ++diff; maxd = std::max(maxd, d); }
        }
        std::printf("reference %s: %zu differing channel values, largest %zu\n", r.png, diff, maxd);
        CHECK(diff == 0);
    }
}

int main() {
    TestFooter();
    TestIndex();
    TestPakRead();
    TestDeswizzle();
    TestDecoders();
    TestResample();
    TestResampleMore();
    TestGrey();
    TestTextures();
    TestFont();
    TestKeep();
    TestArt();
    TestKeysAndConfig();
    TestArtMissing();
    TestReal();
    std::printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
