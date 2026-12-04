// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY VI (Pixel Remaster): the module's build gate (the whole 32-byte build ID of update v458752) and two
// samples on a host without the game: one with no game loaded (the waiting page) and one with a small synthetic save,
// one party member, laid out in fake guest memory with the module's own offsets (the status page).

#include "0100AA001415E000.cpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <string>
#include <vector>

// The largest single heap request since the last reset. Requests over 256 MiB fail as bad_alloc, so a reader that asks
// for gigabytes from a damaged file shows up here instead of zero-filling them.
static size_t g_largest_alloc = 0;
void* operator new(size_t n) {
    if (n > g_largest_alloc) g_largest_alloc = n;
    if (n > (size_t{256} << 20)) throw std::bad_alloc();
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"  // GCC sees malloc behind the inlined new above, not a mismatch
#endif
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace {

int failures = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                 \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (0)

constexpr const char* Build = "E77331AA7883B5886F853491D38D61EF00000000000000000000000000000000";
constexpr uint64_t MainBase = 0x80000000;
constexpr uint64_t HeapBase = 0x10000000;

// Sparse guest memory: 4 KiB pages, unmapped reads fail.
struct Guest {
    std::map<uint64_t, std::vector<uint8_t>> pages;
    uint64_t next = HeapBase;

    uint8_t* At(uint64_t address) {
        auto& page = pages[address & ~UINT64_C(0xFFF)];
        if (page.empty()) page.resize(0x1000);
        return page.data() + (address & 0xFFF);
    }
    bool Read(uint64_t address, void* out, size_t size) const {
        auto* dst = static_cast<uint8_t*>(out);
        for (size_t i = 0; i < size; ++i) {
            const auto it = pages.find((address + i) & ~UINT64_C(0xFFF));
            if (it == pages.end()) return false;
            dst[i] = it->second[(address + i) & 0xFFF];
        }
        return true;
    }
    template <typename T> void Put(uint64_t address, T value) {
        for (size_t i = 0; i < sizeof(T); ++i) *At(address + i) = reinterpret_cast<const uint8_t*>(&value)[i];
    }
    uint64_t Alloc(uint64_t size) {
        const uint64_t at = next;
        next += (size + 0xF) & ~UINT64_C(0xF);
        for (uint64_t a = at; a < at + size; ++a) *At(a) = 0;
        return at;
    }
    // A managed string: length at +0x10, UTF-16 units from +0x14.
    uint64_t String(const char* text) {
        const auto n = static_cast<int32_t>(std::strlen(text));
        const uint64_t s = Alloc(kStringChars + 2u * n + 2);
        Put<int32_t>(s + kStringLength, n);
        for (int32_t i = 0; i < n; ++i) Put<uint16_t>(s + kStringChars + 2u * i, static_cast<uint8_t>(text[i]));
        return s;
    }
    // A List<T> of object pointers: _items (T[], elements from +0x20) and _size.
    uint64_t List(const std::vector<uint64_t>& items) {
        const uint64_t array = Alloc(kArrayFirst + 8u * items.size());
        Put<int32_t>(array + kArrayLength, static_cast<int32_t>(items.size()));
        for (size_t i = 0; i < items.size(); ++i) Put<uint64_t>(array + kArrayFirst + 8u * i, items[i]);
        const uint64_t list = Alloc(0x20);
        Put<uint64_t>(list + kListItems, array);
        Put<int32_t>(list + kListSize, static_cast<int32_t>(items.size()));
        return list;
    }
    // The singleton behind a main-relative class slot: slot -> class -> static fields -> instance.
    void Singleton(uint64_t slot, uint64_t instance) {
        const uint64_t cls = Alloc(kClassStaticFields + 8);
        const uint64_t statics = Alloc(8);
        Put<uint64_t>(MainBase + slot, cls);
        Put<uint64_t>(cls + kClassStaticFields, statics);
        Put<uint64_t>(statics, instance);
    }
};

Guest guest;
std::map<std::string, int64_t> ints;
std::map<std::string, std::string> texts;

EdenDsmodBool ReadMemory(void*, uint64_t address, void* out, size_t size) {
    return guest.Read(address, out, size) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}
EdenDsmodBool IsMapped(void*, uint64_t address, uint64_t size) {
    uint8_t b = 0;
    return size && guest.Read(address, &b, 1) && guest.Read(address + size - 1, &b, 1) ? EDEN_DSMOD_TRUE
                                                                                        : EDEN_DSMOD_FALSE;
}
const uint8_t* NoPointer(void*, uint64_t, size_t) { return nullptr; }
EdenDsmodBool NoWrite(void*, uint64_t, const void*, size_t) { return EDEN_DSMOD_FALSE; }
size_t NoRomfs(void*, const char*, uint64_t, void*, size_t) { return 0; }
uint64_t Zero(void*) { return 0; }
void Log(void*, uint32_t, const char*) {}
void PubI64(void*, const char* name, int64_t v) {
    if (name) ints[name] = v;
}
void PubF64(void*, const char*, double) {}
void PubText(void*, const char* name, const char* v) {
    if (name) texts[name] = v ? v : "";
}
void PubAddress(void*, const char*, uint64_t) {}
int64_t GetI64(void*, const char*, int64_t fallback) { return fallback; }
double GetF64(void*, const char*, double fallback) { return fallback; }
const char* GetText(void*, const char*) { return ""; }

EdenDsmodHostApi MakeHost() {
    EdenDsmodHostApi h{};
    h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    h.struct_size = sizeof(EdenDsmodHostApi);
    h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    h.title_id = kTitleId;
    std::memcpy(h.build_id, kBuildId, sizeof(kBuildId));
    h.main_base = MainBase;
    h.main_size = 0x8000000;
    h.get_tick = Zero;
    h.get_heap_begin = Zero;
    h.get_heap_end = Zero;
    h.is_mapped = IsMapped;
    h.read_memory = ReadMemory;
    h.get_read_pointer = NoPointer;
    h.write_memory = NoWrite;
    h.read_romfs = NoRomfs;
    h.log = Log;
    h.publish_i64 = PubI64;
    h.publish_f64 = PubF64;
    h.publish_text = PubText;
    h.publish_address = PubAddress;
    h.get_i64 = GetI64;
    h.get_f64 = GetF64;
    h.get_text = GetText;
    return h;
}

int64_t Int(const char* name) {
    const auto it = ints.find(name);
    return it == ints.end() ? -999 : it->second;
}
std::string Text(const char* name) {
    const auto it = texts.find(name);
    return it == texts.end() ? "<none>" : it->second;
}

// A loaded save: 12345 gil, 1:02:03 played, 678 steps, and one party member, Terra (character 1, back row,
// level 12, HP 30 of 200, MP 40 of 50).
void LoadSyntheticGame() {
    const uint64_t name = guest.String("Terra");
    const uint64_t char_save = guest.Alloc(0x30);
    guest.Put<int32_t>(char_save + kCharSaveId, 1);
    guest.Put<uint64_t>(char_save + kCharSaveName, name);
    const uint64_t param = guest.Alloc(0x200);
    guest.Put<int32_t>(param + kParamLevel, 12);
    guest.Put<int32_t>(param + kParamHp, 30);
    guest.Put<int32_t>(param + kParamMp, 40);
    guest.Put<int32_t>(param + kParamBaseMaxHp, 200);
    guest.Put<int32_t>(param + kParamBaseMaxMp, 50);
    const uint64_t character = guest.Alloc(0xA0);
    guest.Put<uint64_t>(character + kCharParameter, param);
    guest.Put<uint64_t>(character + kCharSaveData, char_save);

    const uint64_t corps_save = guest.Alloc(0x20);
    guest.Put<int32_t>(corps_save + kCorpsRow, 1);
    guest.Put<int32_t>(corps_save + kCorpsCharacterId, 1);
    const uint64_t corps = guest.Alloc(0x20);
    guest.Put<uint64_t>(corps + kCorpsSaveData, corps_save);

    const uint64_t save = guest.Alloc(0x100);
    guest.Put<int32_t>(save + kSaveGil, 12345);
    guest.Put<double>(save + kSavePlayTime, 3723.5);
    guest.Put<int32_t>(save + kSaveSteps, 678);
    const uint64_t udm = guest.Alloc(0xC0);
    guest.Put<uint64_t>(udm + kUdmOwnedCharacterList, guest.List({character}));
    guest.Put<uint64_t>(udm + kUdmCorpsList, guest.List({corps}));
    guest.Put<uint64_t>(udm + kUdmSaveData, save);
    guest.Singleton(kUserDataManagerClassSlot, udm);
}

// ---- The waiting page's picture: a synthetic bundle in the game's layout (no game data) ----

struct Bytes {
    std::vector<uint8_t> v;
    void Be(uint64_t x, int k) {
        for (int i = k - 1; i >= 0; --i) v.push_back(static_cast<uint8_t>(x >> (8 * i)));
    }
    void Le(uint64_t x, int k) {
        for (int i = 0; i < k; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i)));
    }
    void Zeros(size_t k) { v.insert(v.end(), k, 0); }
    void Str(const char* t) { v.insert(v.end(), t, t + std::strlen(t) + 1); }
    void Raw(const std::vector<uint8_t>& b) { v.insert(v.end(), b.begin(), b.end()); }
    void Align(size_t a) {
        while (v.size() % a) v.push_back(0);
    }
    void AStr(const std::string& t) {
        Le(t.size(), 4);
        v.insert(v.end(), t.begin(), t.end());
        Align(4);
    }
};

// A one-colour BC3 block.
void Bc3Solid(Bytes& b, uint8_t alpha, uint16_t rgb565) {
    b.Le(alpha, 1), b.Le(alpha, 1), b.Le(0, 6), b.Le(rgb565, 2), b.Le(rgb565, 2), b.Le(0, 4);
}

// An 8 x 8 BC3 Texture2D, block-linear with one-GOB blocks, in a UnityFS bundle of two nodes: the serialized file
// (stored) and its .resS (LZ4). Its left four columns are transparent red; of the right four, Unity's first block
// row (the picture's bottom) is green and the second blue.
std::vector<uint8_t> MakeArtBundle() {
    Bytes pixels;  // 8 block rows (one block of GOBs) x 64 bytes: (0,0) at 0, (0,1) at 16, (1,0) at 32, (1,1) at 48
    pixels.v.assign(512, 0);
    Bytes red, green, blue;
    Bc3Solid(red, 0, 0xF800);
    Bc3Solid(green, 255, 0x07E0);
    Bc3Solid(blue, 255, 0x001F);
    std::memcpy(&pixels.v[0], red.v.data(), 16);
    std::memcpy(&pixels.v[16], red.v.data(), 16);
    std::memcpy(&pixels.v[32], green.v.data(), 16);
    std::memcpy(&pixels.v[48], blue.v.data(), 16);

    Bytes tex;
    tex.AStr("gallery_test");
    tex.Le(0, 4), tex.Le(0, 1), tex.Le(0, 1), tex.Align(4);
    tex.Le(8, 4), tex.Le(8, 4), tex.Le(512, 4), tex.Le(0, 4), tex.Le(12, 4), tex.Le(1, 4);
    tex.Le(0, 4), tex.Align(4);
    tex.Zeros(12 + 24 + 8);  // streaming priority, image count, dimension; texture settings; lightmap format, colour space
    tex.Le(12, 4), tex.Le(0, 4), tex.Le(32, 4), tex.Le(0, 4);  // m_PlatformBlob: block height 2^0 GOBs
    tex.Le(0, 4);                                             // no inline image data
    tex.Le(0, 8), tex.Le(512, 4), tex.AStr("archive:/CAB-t/CAB-t.resS");

    Bytes meta;  // little-endian, after a 48-byte big-endian header
    meta.Str("2020.3.37f1");
    meta.Le(38, 4), meta.Le(0, 1), meta.Le(1, 4);
    meta.Le(28, 4), meta.Le(0, 1), meta.Le(0xFFFF, 2), meta.Zeros(16);
    meta.Le(1, 4);
    Bytes ser;
    const size_t meta_at = 48;
    size_t objects_at = meta_at + meta.v.size();
    objects_at = (objects_at + 3) / 4 * 4;
    const size_t data_at = (objects_at + 24 + 15) / 16 * 16;
    ser.Be(0, 4), ser.Be(0, 4), ser.Be(22, 4), ser.Be(0, 4), ser.Le(0, 4);
    ser.Be(data_at - meta_at, 4), ser.Be(data_at + tex.v.size(), 8), ser.Be(data_at, 8), ser.Be(0, 8);
    ser.Raw(meta.v), ser.Align(4);
    ser.Le(0x1234, 8), ser.Le(0, 8), ser.Le(tex.v.size(), 4), ser.Le(0, 4);
    ser.Align(16), ser.Raw(tex.v);

    Bytes lz4;  // one literal-only sequence
    lz4.Le(0xF0, 1), lz4.Le(255, 1), lz4.Le(512 - 15 - 255, 1), lz4.Raw(pixels.v);

    Bytes info;
    info.Le(0, 8), info.Le(0, 8);
    info.Be(2, 4);
    info.Be(ser.v.size(), 4), info.Be(ser.v.size(), 4), info.Be(0, 2);
    info.Be(512, 4), info.Be(lz4.v.size(), 4), info.Be(3, 2);
    info.Be(2, 4);
    info.Be(0, 8), info.Be(ser.v.size(), 8), info.Be(4, 4), info.Str("CAB-t");
    info.Be(ser.v.size(), 8), info.Be(512, 8), info.Be(0, 4), info.Str("CAB-t.resS");

    Bytes b;
    b.Str("UnityFS"), b.Be(7, 4), b.Str("5.x.x"), b.Str("2020.3.37f1");
    const size_t total_at = b.v.size();
    b.Be(0, 8), b.Be(info.v.size(), 4), b.Be(info.v.size(), 4), b.Be(0x240, 4);
    b.Align(16), b.Raw(info.v), b.Align(16), b.Raw(ser.v), b.Raw(lz4.v);
    for (int i = 0; i < 8; ++i) b.v[total_at + i] = static_cast<uint8_t>(uint64_t{b.v.size()} >> (8 * (7 - i)));
    return b.v;
}

std::vector<uint8_t> romfs;
size_t FakeRomfs(void*, const char* path, uint64_t offset, void* out, size_t size) {
    if (!path || std::strcmp(path, kArtBundle) != 0) return 0;
    if (!out) return romfs.size();
    if (offset >= romfs.size()) return 0;
    const size_t n = size < romfs.size() - offset ? size : static_cast<size_t>(romfs.size() - offset);
    std::memcpy(out, romfs.data() + offset, n);
    return n;
}

struct Picture {
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgba;
};
void Sink(void* r, uint32_t w, uint32_t h, const uint8_t* p, size_t n) {
    auto* pic = static_cast<Picture*>(r);
    pic->w = w, pic->h = h;
    pic->rgba.assign(p, p + n);
}

bool Pixel(const Picture& pic, uint32_t x, uint32_t y, uint8_t r, uint8_t g, uint8_t b) {
    const uint8_t* p = pic.rgba.data() + (size_t{y} * pic.w + x) * 4;
    return p[0] == r && p[1] == g && p[2] == b && p[3] == 255;
}

} // namespace

int main() {
    const auto* m = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    if (!m) {
        std::fprintf(stderr, "no module table\n");
        return 1;
    }
    CHECK(m->title_id == UINT64_C(0x0100AA001415E000));
    CHECK(m->supports_build && m->create && m->destroy && m->sample && m->tick);

    // supports_build: only the whole 64-digit ID of update v458752
    CHECK(m->supports_build(Build) != 0);
    CHECK(m->supports_build(nullptr) == 0);
    CHECK(m->supports_build("") == 0);
    CHECK(m->supports_build("E77331AA7883B588") == 0);
    CHECK(m->supports_build("E77331AA7883B5886F853491D38D61EF") == 0);
    CHECK(m->supports_build("E77331AA7883B588000000000000000000000000000000000000000000000000") == 0);
    CHECK(m->supports_build("E77331AA7883B5886F853491D38D61EF00000000000000000000000000000001") == 0);
    CHECK(m->supports_build("e77331aa7883b5886f853491d38d61ef00000000000000000000000000000000") == 0);

    // create: every byte of the 32-byte build ID counts, as do the title and the ABI
    for (const int i : {0, 7, 8, 15, 16, 31}) {
        auto host = MakeHost();
        host.build_id[i] ^= 1;
        CHECK(m->create(&host, "{}") == nullptr);
    }
    auto host = MakeHost();
    host.title_id ^= 1;
    CHECK(m->create(&host, "{}") == nullptr);
    host = MakeHost();
    host.abi_hash ^= 1;
    CHECK(m->create(&host, "{}") == nullptr);
    CHECK(m->create(nullptr, "{}") == nullptr);

    // The Unity readers: an LZ4 back reference that overlaps its own output, and the Tegra block-linear order.
    {
        const uint8_t src[] = {0x35, 'a', 'b', 'c', 3, 0, 0x00};
        uint8_t out[12] = {};
        CHECK(ff6_unity::Lz4Block(src, sizeof(src), out, sizeof(out)) && std::memcmp(out, "abcabcabcabc", 12) == 0);
        CHECK(!ff6_unity::Lz4Block(src, sizeof(src), out, 11));         // longer than the room
        const uint8_t bad[] = {0x15, 'a', 9, 0};                          // reaches back before the start
        CHECK(!ff6_unity::Lz4Block(bad, sizeof(bad), out, sizeof(out)));
        CHECK(ff6_unity::BlockLinear(16, 0, 108, 4) == 32);
        CHECK(ff6_unity::BlockLinear(0, 1, 108, 4) == 16);
        CHECK(ff6_unity::BlockLinear(64, 0, 108, 4) == 16 * 512);         // the next GOB column is a block of 16 GOBs on
        CHECK(ff6_unity::BlockLinear(0, 8, 108, 4) == 512);
        CHECK(ff6_unity::BlockLinear(0, 128, 108, 4) == 16 * 108 * 512);  // the next row of blocks
    }

    // The picture from a synthetic bundle: transparent columns cut off, rows turned top-down.
    romfs = MakeArtBundle();
    host = MakeHost();
    host.read_romfs = FakeRomfs;
    {
        std::vector<uint8_t> art;
        uint32_t w = 0, h = 0;
        CHECK(LoadArt(&host, art, w, h) && w == 4 && h == 8 && art.size() == 4u * 8 * 4);
        const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
        CHECK(ext && ext->load_image);
        Picture pic;
        Instance probe{};
        CHECK(ext && ext->load_image(&probe, &host, "module:ff6art:1", &pic, Sink) && pic.w == 4 && pic.h == 8);
        CHECK(pic.rgba.size() == 4u * 8 * 4 && Pixel(pic, 0, 0, 0, 0, 255) && Pixel(pic, 3, 3, 0, 0, 255) &&
              Pixel(pic, 0, 4, 0, 255, 0) && Pixel(pic, 3, 7, 0, 255, 0));
        auto cut = romfs;  // a short or damaged bundle gives no picture (and no read past its end)
        romfs.resize(romfs.size() - 100);
        CHECK(!LoadArt(&host, art, w, h));
        romfs = cut;
        auto none = MakeHost();
        CHECK(!LoadArt(&none, art, w, h));
        CHECK(!ext || !ext->load_image(&probe, &none, "module:ff6art:1", &pic, Sink));

        // A block entry with a 4 GiB compressed size (block info after the 64-byte header: 16-byte hash, count, then
        // u32 u, u32 c, u16 flags per block, big-endian) is refused before any buffer of that size is asked for.
        CHECK(romfs.size() > 110 && romfs[64 + 16 + 3] == 2);
        for (const size_t c_at : {size_t{64 + 20 + 4}, size_t{64 + 20 + 10 + 4}}) {
            romfs = cut;
            for (int i = 0; i < 4; ++i) romfs[c_at + i] = 0xFF;
            g_largest_alloc = 0;
            bool loaded = true;
            try {
                loaded = LoadArt(&host, art, w, h);
            } catch (const std::bad_alloc&) {  // what an unguarded reader gets here (the cap above)
            }
            CHECK(!loaded);
            CHECK(g_largest_alloc < (size_t{1} << 20));
        }
        romfs = cut;
    }

    void* inst = m->create(&host, "{}");
    CHECK(inst != nullptr);
    if (!inst) return 1;

    // No game loaded: the manifest keeps the waiting page (ff6.ready 0), with the gallery picture (ff6.art 1).
    m->sample(inst, &host);
    CHECK(Int("ff6.ready") == 0);
    CHECK(Int("ff6.art") == 1);
    CHECK(Int("party.count") == 0);
    CHECK(Int("ff6.in_battle") == 0);

    // The bundle is there but does not decode (another layout): the page falls back to the 1.0.0 card (ff6.art 0).
    {
        const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
        const auto good = romfs;
        romfs.resize(romfs.size() - 100);
        Picture pic;
        CHECK(ext && !ext->load_image(inst, &host, "module:ff6art:1", &pic, Sink));
        m->sample(inst, &host);
        CHECK(Int("ff6.art") == 0);
        romfs = good;
        // A new session starts clean: it looks for the bundle again (even after an earlier session spent its probes
        // before the romfs mounted) and shows the picture.
        static_cast<Instance*>(inst)->art = false;
        static_cast<Instance*>(inst)->art_probes = 1800;
        m->destroy(inst);
        CHECK(m->create(&host, "{}") == inst);
        m->sample(inst, &host);
        CHECK(Int("ff6.art") == 1);
    }

    // A synthetic save: the status page's values.
    LoadSyntheticGame();
    ints.clear();
    texts.clear();
    m->sample(inst, &host);
    CHECK(Int("ff6.ready") == 1);
    CHECK(Int("ff6.in_battle") == 0);
    CHECK(Int("gil") == 12345);
    CHECK(Int("steps") == 678);
    CHECK(Int("play.seconds") == 3723);
    CHECK(Text("play.text") == "1:02:03");
    CHECK(Int("party.count") == 1);
    CHECK(Int("party0.present") == 1);
    CHECK(Text("party0.name") == "Terra");
    CHECK(Int("party0.id") == 1);
    CHECK(Int("party0.row") == 1);
    CHECK(Int("party0.level") == 12);
    CHECK(Int("party0.hp") == 30);
    CHECK(Int("party0.max_hp") == 200);
    CHECK(Int("party0.hp_state") == 2); // a quarter or less: red
    CHECK(Int("party0.mp") == 40);
    CHECK(Int("party0.max_mp") == 50);
    CHECK(Int("party0.has_mp") == 1);
    CHECK(Int("party0.l3") == 1);
    CHECK(Int("party0.l4") == 0);
    CHECK(Int("party1.present") == 0);
    CHECK(Int("loc.valid") == 0);

    m->destroy(inst);
    if (failures == 0) std::puts("dsmod-ff6: ok");
    return failures == 0 ? 0 : 1;
}
