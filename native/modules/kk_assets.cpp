// Kakarot companion asset reader. Everything it returns is decoded from the player's own game
// files at run time: the package ships no game art, fonts or text.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kk_assets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

// The implementations are in sz_stb.cpp.
#include "third_party/stb_truetype.h"
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "third_party/stb_image.h"
#include "bc_decoder.h"

namespace kk {
namespace {

uint32_t U32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
uint64_t U64(const uint8_t* p) { uint64_t v; std::memcpy(&v, p, 8); return v; }

std::string Lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// A bounds-checked cursor over a byte buffer.
struct Cur {
    const uint8_t* b; size_t n, p = 0; bool bad = false;
    Cur(const uint8_t* d, size_t s) : b(d), n(s) {}
    bool Need(size_t k) { if (bad || p + k > n || p + k < p) { bad = true; return false; } return true; }
    uint32_t u32() { if (!Need(4)) return 0; uint32_t v = U32(b + p); p += 4; return v; }
    int32_t s32() { return int32_t(u32()); }
    uint64_t u64() { if (!Need(8)) return 0; uint64_t v = U64(b + p); p += 8; return v; }
    uint8_t u8() { if (!Need(1)) return 0; return b[p++]; }
    void skip(size_t k) { if (Need(k)) p += k; }
    // UE FString: int32 length (negative = UTF-16), includes the terminator.
    std::string str() {
        int32_t len = s32();
        if (bad || len == 0) return {};
        if (len > 0) {
            if (len > (1 << 20) || !Need(size_t(len))) { bad = true; return {}; }
            std::string s(reinterpret_cast<const char*>(b + p), size_t(len) - 1);
            p += size_t(len);
            return s;
        }
        if (len < -(1 << 20)) { bad = true; return {}; }
        const size_t chars = size_t(-int64_t(len));
        if (!Need(chars * 2)) return {};
        std::string s;
        for (size_t i = 0; i + 1 < chars; ++i) {
            uint32_t c = uint32_t(b[p + 2 * i]) | uint32_t(b[p + 2 * i + 1]) << 8;
            if (c >= 0xD800 && c < 0xDC00 && i + 2 < chars) {
                uint32_t d = uint32_t(b[p + 2 * i + 2]) | uint32_t(b[p + 2 * i + 3]) << 8;
                if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); ++i; }
            }
            if (c < 0x80) s += char(c);
            else if (c < 0x800) { s += char(0xC0 | c >> 6); s += char(0x80 | (c & 63)); }
            else if (c < 0x10000) { s += char(0xE0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
            else { s += char(0xF0 | c >> 18); s += char(0x80 | (c >> 12 & 63)); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
        }
        p += chars * 2;
        return s;
    }
};

std::vector<uint32_t> Utf8(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]);
        int n = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
        uint32_t v = n == 0 ? c : n == 1 ? c & 31 : n == 2 ? c & 15 : c & 7;
        ++i;
        for (int k = 0; k < n && i < s.size(); ++k, ++i) v = v << 6 | (uint8_t(s[i]) & 63);
        out.push_back(v);
    }
    return out;
}

}  // namespace

// ---------------------------------------------------------------- pak (UE4 pak v8, plain index)
bool Pak::Open(const Reader& read, const std::string& path, std::string* why) {
    path_ = path;
    const size_t size = read(path, 0, nullptr, 0);
    if (size < 4096) { if (why) *why = "missing"; return false; }
    std::vector<uint8_t> tail(512);
    if (read(path, size - tail.size(), tail.data(), tail.size()) != tail.size()) { if (why) *why = "tail"; return false; }
    size_t k = std::string::npos;
    for (size_t i = tail.size() - 24; i-- > 0;)
        if (U32(tail.data() + i) == 0x5A6F12E1u) { k = i; break; }
    if (k == std::string::npos) { if (why) *why = "no pak magic"; return false; }
    const uint32_t version = U32(tail.data() + k + 4);
    const uint64_t io = U64(tail.data() + k + 8), il = U64(tail.data() + k + 16);
    if (k > 0 && tail[k - 1] != 0) { if (why) *why = "encrypted index"; return false; }
    if (version < 3 || version > 9 || il == 0 || il > (64u << 20) || io > size || il > size - io) {
        if (why) *why = "unsupported pak v" + std::to_string(version);
        return false;
    }
    std::vector<uint8_t> idx(il);
    if (read(path, io, idx.data(), il) != il) { if (why) *why = "index read"; return false; }
    Cur c(idx.data(), idx.size());
    std::string mount = c.str();
    while (mount.rfind("../", 0) == 0) mount.erase(0, 3);
    const uint32_t count = c.u32();
    for (uint32_t j = 0; j < count && !c.bad; ++j) {
        std::string name = c.str();
        const size_t begin = c.p;
        PakEntry e;
        e.offset = c.u64(); e.csize = c.u64(); e.usize = c.u64(); e.method = c.u32();
        c.skip(20);  // SHA-1
        if (e.method) {
            const uint32_t n = c.u32();
            if (n > (1u << 20)) { c.bad = true; break; }
            for (uint32_t i = 0; i < n; ++i) { uint64_t a = c.u64(), b = c.u64(); e.blocks.emplace_back(a, b); }
        }
        const uint8_t flags = c.u8();
        c.skip(4);  // compression block size
        e.header = uint32_t(c.p - begin);
        if (flags & 1) continue;  // encrypted entry: not used by the UI assets
        if (e.offset > size || e.csize > size - e.offset || e.header > size - e.offset - e.csize) continue;
        entries_[Lower(mount + name)] = std::move(e);
    }
    if (c.bad) { if (why) *why = "index parse"; return false; }
    if (why) *why = std::to_string(entries_.size()) + " entries, v" + std::to_string(version);
    return !entries_.empty();
}

const PakEntry* Pak::Find(const std::string& path) const {
    auto it = entries_.find(Lower(path));
    return it == entries_.end() ? nullptr : &it->second;
}

bool Pak::Read(const Reader& read, const PakEntry& e, std::vector<uint8_t>& out) const {
    if (e.usize > (256u << 20)) return false;
    out.assign(size_t(e.usize), 0);
    if (e.method == 0) {
        return read(path_, e.offset + e.header, out.data(), out.size()) == out.size();
    }
    if (e.method != 1) return false;  // only zlib is used by this game
    size_t at = 0;
    std::vector<uint8_t> comp;
    for (const auto& [b, en] : e.blocks) {
        if (en <= b || en - b > (16u << 20)) return false;
        comp.resize(size_t(en - b));
        if (read(path_, e.offset + b, comp.data(), comp.size()) != comp.size()) return false;
        const int got = stbi_zlib_decode_buffer(reinterpret_cast<char*>(out.data() + at), int(out.size() - at),
                                                reinterpret_cast<const char*>(comp.data()), int(comp.size()));
        if (got < 0) return false;
        at += size_t(got);
    }
    return at == out.size();
}

// ---------------------------------------------------------------- textures
// UTexture2D export (cooked for Switch): "PF_<fmt>" with size before it, then the first mip inline,
// block-linear swizzled (Tegra GOBs, 64 x 8 bytes).
bool DecodeTexture(const std::vector<uint8_t>& b, Image& out, std::string* why) {
    auto fail = [&](const char* s) { if (why) *why = s; return false; };
    size_t p = std::string::npos;
    for (size_t i = 16; i + 3 < b.size(); ++i)
        if (b[i] == 'P' && b[i + 1] == 'F' && b[i + 2] == '_') { p = i; break; }
    if (p == std::string::npos) return fail("no pixel format");
    const uint32_t w = U32(&b[p - 16]), h = U32(&b[p - 12]), l = U32(&b[p - 4]);
    if (w == 0 || h == 0 || w > 4096 || h > 4096 || l < 4 || l > 40 || p + l > b.size()) return fail("bad header");
    const std::string fmt(reinterpret_cast<const char*>(&b[p + 3]), l - 4);
    const size_t j = p + l;
    if (j + 32 > b.size()) return fail("short");
    const size_t n = U32(&b[j + 16]);
    if (j + 32 + n > b.size()) return fail("mip outside export (bulk data)");
    const uint8_t* raw = &b[j + 32];
    int kind;  // 1..7 BCn, 8 = BGRA8, 9 = G8
    size_t block;
    if (fmt == "DXT1") { kind = 1; block = 8; }
    else if (fmt == "DXT3") { kind = 2; block = 16; }
    else if (fmt == "DXT5") { kind = 3; block = 16; }
    else if (fmt == "BC4") { kind = 4; block = 8; }
    else if (fmt == "BC5") { kind = 5; block = 16; }
    else if (fmt == "BC7") { kind = 7; block = 16; }
    else if (fmt == "B8G8R8A8") { kind = 8; block = 4; }
    else if (fmt == "G8") { kind = 9; block = 1; }
    else return fail("unsupported format");
    const size_t bwide = kind >= 8 ? w : (w + 3) / 4, bhigh = kind >= 8 ? h : (h + 3) / 4;
    size_t pitch = (bwide * block + 63) / 64;
    size_t gob = 8;
    while (gob > 1 && bhigh <= gob * 5) gob /= 2;
    const size_t sy = 8 * gob;
    if (bhigh > 64) pitch = n / (64 * sy * ((bhigh + sy - 1) / sy));
    std::vector<uint8_t> linear(bwide * bhigh * block);
    for (size_t y = 0; y < bhigh; ++y) {
        for (size_t bx = 0; bx < bwide; ++bx) {
            const size_t x = bx * block;
            const size_t a = (y / sy * pitch + x / 64) * sy * 64 + y % sy / 8 * 512 + x % 64 / 32 * 256 +
                             y % 8 / 2 * 64 + x % 32 / 16 * 32 + y % 2 * 16 + x % 16;
            if (a + block > n) return fail("swizzle out of range");
            std::memcpy(&linear[(y * bwide + bx) * block], raw + a, block);
        }
    }
    out.w = int(w); out.h = int(h);
    out.rgba.assign(size_t(w) * h * 4, 255);
    if (kind == 8) {
        for (size_t i = 0; i < size_t(w) * h; ++i) {
            out.rgba[i * 4] = linear[i * 4 + 2]; out.rgba[i * 4 + 1] = linear[i * 4 + 1];
            out.rgba[i * 4 + 2] = linear[i * 4]; out.rgba[i * 4 + 3] = linear[i * 4 + 3];
        }
        return true;
    }
    if (kind == 9) {
        for (size_t i = 0; i < size_t(w) * h; ++i) out.rgba[i * 4] = out.rgba[i * 4 + 1] = out.rgba[i * 4 + 2] = linear[i];
        return true;
    }
    const size_t bpp = kind == 4 ? 1 : kind == 5 ? 2 : 4;
    std::vector<uint8_t> dst(size_t(w) * h * bpp);
    for (size_t by = 0; by < bhigh; ++by) {
        for (size_t bx = 0; bx < bwide; ++bx) {
            const uint8_t* s = &linear[(by * bwide + bx) * block];
            // The decoder writes one 4x4 block at d; x / y / size only clip the edges.
            uint8_t* d = dst.data() + (by * 4 * size_t(w) + bx * 4) * bpp;
            switch (kind) {
                case 1: bcn::DecodeBc1(s, d, bx * 4, by * 4, w, h); break;
                case 2: bcn::DecodeBc2(s, d, bx * 4, by * 4, w, h); break;
                case 3: bcn::DecodeBc3(s, d, bx * 4, by * 4, w, h); break;
                case 4: bcn::DecodeBc4(s, d, bx * 4, by * 4, w, h, false); break;
                case 5: bcn::DecodeBc5(s, d, bx * 4, by * 4, w, h, false); break;
                default: bcn::DecodeBc7(s, d, bx * 4, by * 4, w, h);
            }
        }
    }
    for (size_t i = 0; i < size_t(w) * h; ++i) {
        if (bpp == 4) std::memcpy(&out.rgba[i * 4], &dst[i * 4], 4);
        else if (bpp == 1) out.rgba[i * 4] = out.rgba[i * 4 + 1] = out.rgba[i * 4 + 2] = dst[i];
        else { out.rgba[i * 4] = dst[i * 2]; out.rgba[i * 4 + 1] = dst[i * 2 + 1]; out.rgba[i * 4 + 2] = 0; }
    }
    return true;
}

// ---------------------------------------------------------------- game text (messageData)
// L10N/<lang>/Message/PLAT_S/<locale>/messageData: a DataTable of rows with tagged string
// properties ("Message", "SpeakerID", ...). Names come from the .uasset name map.
void LoadMessages(const std::vector<uint8_t>& asset, const std::vector<uint8_t>& exp,
                  std::map<std::string, std::string>& out) {
    static const uint8_t kNone[5] = {'N', 'o', 'n', 'e', 0};
    const auto it = std::search(asset.begin(), asset.end(), kNone, kNone + 5);
    if (it == asset.end()) return;
    Cur h(asset.data(), asset.size());
    h.p = size_t(it - asset.begin()) + 5;
    h.skip(4);  // package flags
    const uint32_t count = h.u32(), at = h.u32();
    if (h.bad || count > 1000000 || at >= asset.size()) return;
    std::vector<std::string> names;
    names.reserve(count);
    h.p = at;
    for (uint32_t i = 0; i < count && !h.bad; ++i) { names.push_back(h.str()); h.skip(4); }
    if (h.bad) return;
    Cur c(exp.data(), exp.size());
    auto name = [&]() -> const std::string* {
        const uint32_t i = c.u32(); c.skip(4);
        return i < names.size() ? &names[i] : nullptr;
    };
    // Returns the "Message" string of one tagged property list (until "None").
    auto props = [&](std::string* message) {
        for (int guard = 0; guard < 64 && !c.bad; ++guard) {
            const std::string* n = name();
            if (!n) { c.bad = true; return; }
            if (*n == "None") return;
            const std::string* type = name();
            if (!type) { c.bad = true; return; }
            const int32_t size = c.s32(); c.skip(4);
            if (*type == "StructProperty") c.skip(24);
            else if (*type == "ByteProperty" || *type == "EnumProperty" || *type == "ArrayProperty" || *type == "SetProperty") c.skip(8);
            else if (*type == "MapProperty") c.skip(16);
            else if (*type == "BoolProperty") c.skip(1);
            c.skip(1);  // property guid flag
            if (size < 0 || !c.Need(size_t(size))) { c.bad = true; return; }
            const size_t end = c.p + size_t(size);
            if (*type == "StrProperty" && message && *n == "Message") *message = c.str();
            c.p = end;
        }
    };
    props(nullptr);
    c.skip(4);  // object guid flag
    const int32_t rows = c.s32();
    for (int32_t r = 0; r < rows && !c.bad; ++r) {
        const uint32_t i = c.u32(), number = c.u32();
        std::string value;
        props(&value);
        if (c.bad || i >= names.size()) break;
        out.emplace(number ? names[i] + "_" + std::to_string(number - 1) : names[i], std::move(value));
    }
}

// ---------------------------------------------------------------- library
struct Library::Font {
    std::vector<uint8_t> data;
    stbtt_fontinfo info{};
};

int Library::Open(const Reader& read, std::string* log) {
    read_ = read;
    paks_.clear();
    names_.clear();
    static const char* kDir = "AT/Content/Paks/";
    std::vector<std::string> cands;
    for (int i = 0; i < 4; ++i) {
        const std::string c = "pakchunk" + std::to_string(i);
        for (int k = 9; k >= 0; --k) cands.push_back(c + "_" + std::to_string(k) + "_P-Switch.pak");
        cands.push_back(c + "-Switch_P.pak");
        cands.push_back(c + "_P-Switch.pak");
    }
    for (int i = 0; i < 4; ++i) cands.push_back("pakchunk" + std::to_string(i) + "-Switch.pak");
    for (const auto& name : cands) {
        auto pak = std::make_unique<Pak>();
        std::string why;
        const bool ok = pak->Open(read, kDir + name, &why);
        if (why != "missing" && log) *log += name + ": " + why + "\n";
        if (ok) paks_.push_back(std::move(pak));
    }
    // Asset names for short texture keys. Earlier paks (patches) win.
    for (const auto& pak : paks_) {
        for (const auto& [path, e] : pak->Entries()) {
            if (path.size() < 6 || path.compare(path.size() - 5, 5, ".uexp") != 0) continue;
            const size_t slash = path.rfind('/');
            const std::string base = path.substr(slash + 1, path.size() - slash - 6);
            const std::string stem = path.substr(0, path.size() - 5);
            // Localised art: English only. Then prefer UI art over identically named world textures.
            if (stem.find("/l10n/") != std::string::npos && stem.find("/l10n/en/") == std::string::npos) continue;
            auto rank = [](const std::string& s) {
                return s.find("/l10n/en/") != std::string::npos ? 2 : s.find("/art/ui/") != std::string::npos ? 1 : 0;
            };
            auto it = names_.find(base);
            if (it == names_.end() || rank(stem) > rank(it->second)) names_[base] = stem;
        }
    }
    return int(paks_.size());
}

bool Library::ReadFile(const std::string& path, std::vector<uint8_t>& out) const {
    for (const auto& pak : paks_)
        if (const PakEntry* e = pak->Find(path)) return pak->Read(read_, *e, out);
    return false;
}

bool Library::Has(const std::string& name) const { return names_.count(Lower(name)) != 0; }

bool Library::Texture(const std::string& name, Image& out) const {
    std::string stem = Lower(name);
    if (stem.find('/') == std::string::npos) {
        auto it = names_.find(stem);
        if (it == names_.end()) return false;
        stem = it->second;
    }
    std::vector<uint8_t> b;
    return ReadFile(stem + ".uexp", b) && DecodeTexture(b, out);
}

std::string Library::Text(const std::string& key) {
    if (!text_loaded_) {
        text_loaded_ = true;
        std::vector<uint8_t> a, b;
        const std::string base = "AT/Content/L10N/en/Message/PLAT_S/en_US/messageData";
        if (ReadFile(base + ".uasset", a) && ReadFile(base + ".uexp", b)) LoadMessages(a, b, text_);
    }
    auto it = text_.find(key);
    if (it != text_.end()) return it->second;
    // "<row>~<row>": the second one is what the first leaves open ("Head toward <var 1> on the World Map!").
    if (const auto at = key.find('~'); at != std::string::npos) {
        std::string text = Text(key.substr(0, at));
        const std::string place = Text(key.substr(at + 1));
        for (size_t from = text.find("<var 1"); from != std::string::npos; from = text.find("<var 1", from + place.size())) {
            const size_t to = text.find('>', from);
            if (to == std::string::npos) break;
            text.replace(from, to + 1 - from, place);
        }
        return text;
    }
    return key == "Minimap_Mapicon_Bonfire" ? "Campfire" : std::string();   // no name in every version
}

bool Library::Fonts() {
    if (!fonts_.empty()) return true;
    // The game's Latin UI face, then its full UI face for anything Latin lacks.
    for (const char* p : {"AT/Content/Art/UI/Xcmn_Font/EU/CC2-RocknRollLatin-DB.ufont",
                          "AT/Content/Art/UI/Xcmn_Font/CMN/FOT-RodinNTLGPro-B.ufont",
                          "AT/Content/Art/UI/Xcmn_Font/CMN/FOT-RodinNTLGPro-EB.ufont"}) {
        auto f = std::make_shared<Font>();
        if (!ReadFile(p, f->data) || f->data.size() < 1024) continue;
        const int off = stbtt_GetFontOffsetForIndex(f->data.data(), 0);
        if (off < 0 || !stbtt_InitFont(&f->info, f->data.data(), off)) continue;
        fonts_.push_back(f);
    }
    return !fonts_.empty();
}

namespace {
uint32_t Hex(const std::string& s, uint32_t def) {
    if (s.size() != 6 && s.size() != 8) return def;
    char* end = nullptr;
    const unsigned long v = std::strtoul(s.c_str(), &end, 16);
    if (*end) return def;
    return s.size() == 6 ? uint32_t(v) << 8 | 0xFF : uint32_t(v);  // RRGGBBAA
}
std::vector<std::string> Split(const std::string& s, char sep, size_t max) {
    std::vector<std::string> out;
    size_t a = 0;
    while (out.size() + 1 < max) {
        const size_t b = s.find(sep, a);
        if (b == std::string::npos) break;
        out.push_back(s.substr(a, b - a));
        a = b + 1;
    }
    out.push_back(s.substr(a));
    return out;
}
void Blend(Image& img, int x, int y, uint32_t rgba, float cover) {
    if (x < 0 || y < 0 || x >= img.w || y >= img.h || cover <= 0) return;
    uint8_t* d = &img.rgba[(size_t(y) * img.w + x) * 4];
    const float a = std::min(1.f, cover) * float(rgba & 255) / 255.f;
    const float da = d[3] / 255.f, oa = a + da * (1 - a);
    if (oa <= 0) return;
    const float src[3] = {float(rgba >> 24), float(rgba >> 16 & 255), float(rgba >> 8 & 255)};
    for (int k = 0; k < 3; ++k) d[k] = uint8_t(std::lround((src[k] * a + d[k] * da * (1 - a)) / oa));
    d[3] = uint8_t(std::lround(oa * 255));
}
}  // namespace

// "W:H:px:align:fill:fx:text"
//   align l / c / r; fill RRGGBB[AA]; fx "-" none, "s<color>" drop shadow, "o<color>" 3 px outline,
//   "O<color>" outline plus shadow. Text is UTF-8; "\n" is not supported (one line, shrunk to fit).
bool Library::RenderText(const std::string& spec, Image& out) {
    const auto f = Split(spec, ':', 7);
    if (f.size() != 7 || !Fonts()) return false;
    const int W = std::atoi(f[0].c_str()), H = std::atoi(f[1].c_str());
    float px = float(std::atof(f[2].c_str()));
    if (W <= 0 || H <= 0 || W > 2048 || H > 512 || px < 4 || px > 400) return false;
    const char align = f[3].empty() ? 'l' : f[3][0];
    const uint32_t fill = Hex(f[4], 0xFFFFFFFF);
    const char fx = f[5].empty() ? '-' : f[5][0];
    const uint32_t fxc = Hex(f[5].size() > 1 ? f[5].substr(1) : "", 0x1A0C04FF);
    const auto cps = Utf8(f[6]);
    out.w = W; out.h = H;
    out.rgba.assign(size_t(W) * H * 4, 0);
    // 'G<colour>' is the lettering of the game's menu titles: a gradient, a cream and a dark edge.
    const int pad = fx == '-' ? 0 : fx == 'G' ? int(px*.2f) : 4;
    // 'n' is a centred tab name with a large first letter, gold unless the tab is selected.
    struct G { Font* font; int glyph; bool accent=false; float size=1; };
    std::vector<G> glyphs;
    // 'q' is a left-aligned quest title with the game's highlighted keywords.
    bool accent=false,tag=false,first=false;
    std::vector<uint8_t> gold;
    if(align=='q'||(align=='n'&&(fill>>8)==0xFFF9EAu))gold.resize(size_t(W)*H);
    for (uint32_t cp : cps) {
        if(align=='q'){
            if(cp=='<'){tag=first=true;continue;}
            if(tag){
                if(first)accent=cp!='/';
                first=false;
                if(cp=='>')tag=false;
                continue;
            }
        }
        G g{fonts_[0].get(), 0};
        for (auto& font : fonts_) {
            const int gi = stbtt_FindGlyphIndex(&font->info, int(cp));
            if (gi) { g = {font.get(), gi}; break; }
        }
        g.accent=accent||(!gold.empty()&&align=='n'&&glyphs.empty());
        if(align=='n'&&glyphs.empty())g.size=1.26f;
        glyphs.push_back(g);
    }
    // Measure in units of the primary font's em, then shrink to fit the width.
    auto measure = [&](float size) {
        float x = 0;
        for (size_t i = 0; i < glyphs.size(); ++i) {
            const float sc = stbtt_ScaleForMappingEmToPixels(&glyphs[i].font->info, size*glyphs[i].size);
            int adv, lsb;
            stbtt_GetGlyphHMetrics(&glyphs[i].font->info, glyphs[i].glyph, &adv, &lsb);
            x += adv * sc;
            if (i + 1 < glyphs.size() && glyphs[i].font == glyphs[i + 1].font)
                x += sc * stbtt_GetGlyphKernAdvance(&glyphs[i].font->info, glyphs[i].glyph, glyphs[i + 1].glyph);
        }
        return x;
    };
    float width = measure(px);
    // Far too long for its box: two lines read better than tiny letters.
    if (align != 'q' && align != 'n' && fx != 'G' && width > (W - 2 * pad) * 1.3f && H >= px * 1.6f) {
        const std::string& t = f[6];
        size_t cut = std::string::npos;
        for (size_t i = t.find(' '); i != std::string::npos; i = t.find(' ', i + 1))
            if (cut == std::string::npos || std::abs(int(2 * i) - int(t.size())) < std::abs(int(2 * cut) - int(t.size()))) cut = i;
        if (cut != std::string::npos) {
            const int size = std::min(int(px * .8f), int(H * .44f)), line = int(size * 1.12f), box = size * 3 / 2 + 2 * pad;
            Image half[2];
            for (int k = 0; k < 2; ++k)
                if (!RenderText(f[0] + ":" + std::to_string(box) + ":" + std::to_string(size) + ":" + f[3] + ":" + f[4] + ":" + f[5] + ":" + (k ? t.substr(cut + 1) : t.substr(0, cut)), half[k])) return false;
            for (int k = 0; k < 2; ++k) {
                const int top = H / 2 - box / 2 + (k ? line - line / 2 : -(line / 2));
                for (int y = 0; y < box; ++y) for (int x = 0; x < W; ++x) {
                    const uint8_t* q = &half[k].rgba[(size_t(y) * W + x) * 4];
                    if (q[3]) Blend(out, x, top + y, uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3], 1.f);
                }
            }
            return true;
        }
    }
    if (width > W - 2 * pad && width > 0) { px *= (W - 2 * pad) / width; width = measure(px); }
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&fonts_[0]->info, &asc, &desc, &gap);
    const float sc0 = stbtt_ScaleForMappingEmToPixels(&fonts_[0]->info, px);
    const float baseline = H / 2.f + (asc + desc) * sc0 / 2.f;
    float x = align == 'c' || align == 'n' ? (W - width) / 2.f : align == 'r' ? W - pad - width : float(pad);
    // Coverage mask of the whole line, then paint effects under the fill.
    std::vector<float> mask(size_t(W) * H, 0.f);
    for (size_t i = 0; i < glyphs.size(); ++i) {
        const auto& g = glyphs[i];
        const float sc = stbtt_ScaleForMappingEmToPixels(&g.font->info, px*g.size);
        int adv, lsb;
        stbtt_GetGlyphHMetrics(&g.font->info, g.glyph, &adv, &lsb);
        const float sx = x - std::floor(x);
        int x0, y0, x1, y1;
        stbtt_GetGlyphBitmapBoxSubpixel(&g.font->info, g.glyph, sc, sc, sx, 0, &x0, &y0, &x1, &y1);
        const int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0 && gw < 1024 && gh < 1024) {
            std::vector<uint8_t> bm(size_t(gw) * gh);
            stbtt_MakeGlyphBitmapSubpixel(&g.font->info, bm.data(), gw, gh, gw, sc, sc, sx, 0, g.glyph);
            const int ox = int(std::floor(x)) + x0, oy = int(std::lround(baseline)) + y0;
            for (int yy = 0; yy < gh; ++yy)
                for (int xx = 0; xx < gw; ++xx) {
                    const int X = ox + xx, Y = oy + yy;
                    if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
                    if(g.accent && bm[size_t(yy)*gw+xx])gold[size_t(Y)*W+X]=1;
                    float& m = mask[size_t(Y) * W + X];
                    m = std::min(1.f, m + bm[size_t(yy) * gw + xx] / 255.f);
                }
        }
        x += adv * sc;
        if (i + 1 < glyphs.size() && g.font == glyphs[i + 1].font)
            x += sc * stbtt_GetGlyphKernAdvance(&g.font->info, g.glyph, glyphs[i + 1].glyph);
    }
    auto paint = [&](int dx, int dy, int grow, uint32_t color) {
        for (int y = 0; y < H; ++y)
            for (int xx = 0; xx < W; ++xx) {
                float m = 0;
                for (int oy = -grow; oy <= grow && m < 1; ++oy)
                    for (int ox = -grow; ox <= grow && m < 1; ++ox) {
                        if (ox * ox + oy * oy > grow * grow + grow) continue;
                        const int X = xx - dx + ox, Y = y - dy + oy;
                        if (X >= 0 && Y >= 0 && X < W && Y < H) m = std::max(m, mask[size_t(Y) * W + X]);
                    }
                Blend(out, xx, y, !gold.empty() && !dx && !dy && !grow && gold[size_t(y)*W+xx] ? (align=='n'?0xFFD91FFFu:0xFFBF30FFu) : color, m);
            }
    };
    const int ring = std::max(2, int(px / 14));
    if (fx == 'G') {
        paint(0, 0, std::max(3, int(px * .15f)), fxc);
        paint(0, 0, std::max(2, int(px * .06f)), 0xFFF1CFFFu);
        const uint32_t stop[] = {0xA32A08FFu, 0xF0702AFFu, 0xFFC98CFFu};
        for (int y = 0; y < H; ++y) for (int xx = 0; xx < W; ++xx) if (const float m = mask[size_t(y) * W + xx]; m > 0) {
            float t = std::clamp((float(xx) - pad + (y - H / 2.f) * .25f) / std::max(1.f, width), 0.f, 1.f);
            const int k = t < .42f ? 0 : 1; t = k ? (t - .42f) / .58f : t / .42f;
            uint32_t c = 255;
            for (int b = 8; b < 32; b += 8) c |= uint32_t(std::lround(float(stop[k] >> b & 255) + t * (float(stop[k + 1] >> b & 255) - float(stop[k] >> b & 255)))) << b;
            Blend(out, xx, y, c, m);
        }
        return true;
    }
    if (fx == 'O' || fx == 's') paint(std::max(1, int(px / 18)), std::max(2, int(px / 13)), fx == 'O' ? ring : 0, fxc);
    if (fx == 'o' || fx == 'O') paint(0, 0, ring, fxc);
    paint(0, 0, 0, fill);
    return true;
}

namespace {
void Crop(Image& img, int x, int y, int w, int h) {
    x = std::clamp(x, 0, img.w); y = std::clamp(y, 0, img.h);
    w = std::clamp(w, 0, img.w - x); h = std::clamp(h, 0, img.h - y);
    Image o; o.w = w; o.h = h; o.rgba.resize(size_t(w) * h * 4);
    for (int r = 0; r < h; ++r) std::memcpy(&o.rgba[size_t(r) * w * 4], &img.rgba[((size_t(y) + r) * img.w + x) * 4], size_t(w) * 4);
    img = std::move(o);
}
// Turn clockwise by deg about the centre, same canvas size (bilinear, premultiplied).
void Rotate(Image& img, int deg) {
    if (deg % 360 == 0 || img.Empty()) return;
    const double t = deg * 3.14159265358979 / 180, c = std::cos(t), s = std::sin(t);
    const double cx = img.w / 2.0, cy = img.h / 2.0;
    Image o; o.w = img.w; o.h = img.h; o.rgba.assign(img.rgba.size(), 0);
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x) {
            const double dx = x + .5 - cx, dy = y + .5 - cy;
            const double sx = c * dx + s * dy + cx - .5, sy = -s * dx + c * dy + cy - .5;
            const int ix = int(std::floor(sx)), iy = int(std::floor(sy));
            const double ax = sx - ix, ay = sy - iy;
            double acc[4] = {0, 0, 0, 0};
            for (int k = 0; k < 4; ++k) {
                const int px = ix + (k & 1), py = iy + (k >> 1);
                if (px < 0 || py < 0 || px >= img.w || py >= img.h) continue;
                const double wgt = ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay);
                const uint8_t* p = &img.rgba[(size_t(py) * img.w + px) * 4];
                const double a = p[3] / 255.0 * wgt;
                for (int ch = 0; ch < 3; ++ch) acc[ch] += p[ch] * a;
                acc[3] += a;
            }
            uint8_t* d = &o.rgba[(size_t(y) * img.w + x) * 4];
            if (acc[3] > 0) for (int ch = 0; ch < 3; ++ch) d[ch] = uint8_t(std::clamp(acc[ch] / acc[3], 0.0, 255.0));
            d[3] = uint8_t(std::clamp(acc[3] * 255, 0.0, 255.0));
        }
    img = std::move(o);
}
// Box-filtered resize (area average when shrinking, bilinear when growing), premultiplied.
void Resize(Image& img, int w, int h) {
    if (img.Empty() || w <= 0 || h <= 0 || (w == img.w && h == img.h)) return;
    Image o; o.w = w; o.h = h; o.rgba.assign(size_t(w) * h * 4, 0);
    const float fx = float(img.w) / w, fy = float(img.h) / h;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float acc[4] = {0, 0, 0, 0}, wt = 0;
            const float x0 = x * fx, x1 = (x + 1) * fx, y0 = y * fy, y1 = (y + 1) * fy;
            if (fx <= 1 && fy <= 1) {  // bilinear
                const float sx = std::clamp((x + .5f) * fx - .5f, 0.f, img.w - 1.f), sy = std::clamp((y + .5f) * fy - .5f, 0.f, img.h - 1.f);
                const int ix = int(sx), iy = int(sy), jx = std::min(ix + 1, img.w - 1), jy = std::min(iy + 1, img.h - 1);
                const float ax = sx - ix, ay = sy - iy;
                const int px[4][2] = {{ix, iy}, {jx, iy}, {ix, jy}, {jx, jy}};
                const float pw[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
                for (int k = 0; k < 4; ++k) {
                    const uint8_t* s = &img.rgba[(size_t(px[k][1]) * img.w + px[k][0]) * 4];
                    const float a = s[3] / 255.f * pw[k];
                    for (int c = 0; c < 3; ++c) acc[c] += s[c] * a;
                    acc[3] += a; wt += pw[k];
                }
            } else {
                for (int sy = int(y0); sy < std::min(img.h, int(std::ceil(y1))); ++sy)
                    for (int sx = int(x0); sx < std::min(img.w, int(std::ceil(x1))); ++sx) {
                        const float cw = (std::min(x1, sx + 1.f) - std::max(x0, float(sx))) * (std::min(y1, sy + 1.f) - std::max(y0, float(sy)));
                        if (cw <= 0) continue;
                        const uint8_t* s = &img.rgba[(size_t(sy) * img.w + sx) * 4];
                        const float a = s[3] / 255.f * cw;
                        for (int c = 0; c < 3; ++c) acc[c] += s[c] * a;
                        acc[3] += a; wt += cw;
                    }
            }
            uint8_t* d = &o.rgba[(size_t(y) * w + x) * 4];
            if (acc[3] > 0) for (int c = 0; c < 3; ++c) d[c] = uint8_t(std::clamp(acc[c] / acc[3], 0.f, 255.f));
            d[3] = uint8_t(std::clamp(wt > 0 ? acc[3] / wt * 255.f : 0.f, 0.f, 255.f));
        }
    img = std::move(o);
}
}  // namespace

// kk:x:<name>[:@x,y,w,h][:=W,H] game texture, optionally cropped, then fitted into W x H
// (aspect kept, centred). kk:t:<spec> game-font text (RenderText). kk:s:<key> localised string as
// text: kk:s:W:H:px:align:fill:fx:<message row name>. Markup tags (<span ...>, </>) are dropped.
bool Library::Load(const std::string& key, Image& out) {
    if (key.rfind("kk:t:", 0) == 0) return RenderText(key.substr(5), out);
    // kk:q:<dy>:<key> another picture on a square transparent canvas (side = its larger edge),
    // centred across and dy px from the top: map markers are drawn square.
    // kk:Q:<side>:<scale%>:<key> a picture scaled by scale% and centred on a square canvas of side px.
    if (key.rfind("kk:Q:", 0) == 0) {
        int side = 0, pct = 0, used = 0;
        if (std::sscanf(key.c_str() + 5, "%d:%d:%n", &side, &pct, &used) != 2 || side < 8 || side > 1024 || pct < 1 || pct > 400) return false;
        Image in;
        if (!Load(key.substr(5 + size_t(used)), in)) return false;
        const int w = std::clamp(int(std::lround(in.w * pct / 100.0)), 1, side), h = std::clamp(int(std::lround(in.h * pct / 100.0)), 1, side);
        Resize(in, w, h);
        out.w = out.h = side;
        out.rgba.assign(size_t(side) * side * 4, 0);
        const int ox = (side - w) / 2, oy = (side - h) / 2;
        for (int r = 0; r < h; ++r)
            std::memcpy(&out.rgba[((size_t(oy) + r) * side + ox) * 4], &in.rgba[size_t(r) * w * 4], size_t(w) * 4);
        return true;
    }
    if (key.rfind("kk:q:", 0) == 0) {
        const size_t c = key.find(':', 5);
        if (c == std::string::npos) return false;
        const int dy = std::atoi(key.substr(5, c - 5).c_str());
        Image in;
        if (!Load(key.substr(c + 1), in)) return false;
        const int n = std::max(in.w, in.h);
        out.w = out.h = n;
        out.rgba.assign(size_t(n) * n * 4, 0);
        const int ox = (n - in.w) / 2, oy = std::clamp(dy, 0, n - in.h);
        for (int r = 0; r < in.h; ++r)
            std::memcpy(&out.rgba[((size_t(oy) + r) * n + ox) * 4], &in.rgba[size_t(r) * in.w * 4], size_t(in.w) * 4);
        return true;
    }
    if (key.rfind("kk:s:", 0) == 0) {
        const auto f = Split(key.substr(5), ':', 7);
        if (f.size() != 7) return false;
        // "<row>|<suffix>": the game's words followed by the companion's own (a distance).
        const size_t bar = f[6].find('|');
        const std::string row = f[6].substr(0, bar), suffix = bar == std::string::npos ? "" : f[6].substr(bar + 1);
        std::string text, plain;
        bool tag = false;
        // 'q' paints the words the game marks in gold. A text for two lines goes without: that is plain text.
        for (char ch : Text(row) + suffix) {
            if (ch == '<') tag = true;
            else if (ch == '>') tag = false;
            else if (!tag) plain += ch;
        }
        if (plain.empty()) return false;
        const bool marked = f[3] == "q" && plain.size() * std::atof(f[2].c_str()) * .5 < std::atof(f[0].c_str()) * 1.3;
        text = marked ? Text(row) + suffix : plain;
        std::string spec;
        for (int i = 0; i < 6; ++i) spec += (i == 3 && !marked && f[3] == "q" ? "l" : f[size_t(i)]) + ":";
        return RenderText(spec + text, out);
    }
    if (key.rfind("kk:x:", 0) != 0) return false;
    const auto f = Split(key.substr(5), ':', 8);
    if (!Texture(f[0], out)) return false;
    for (size_t i = 1; i < f.size(); ++i) {
        int a[4] = {0, 0, 0, 0};
        if (f[i].size() < 2) continue;
        const int n = std::sscanf(f[i].c_str() + 1, "%d,%d,%d,%d", &a[0], &a[1], &a[2], &a[3]);
        if (f[i][0] == '@' && n == 4) {
            Crop(out, a[0], a[1], a[2], a[3]);
            if (out.Empty()) return false;  // a crop off the sheet: the steps below need pixels
        }
        else if (f[i][0] == 'r' && n >= 1) Rotate(out, a[0]);
        else if (f[i]=="h2" && out.w<=1200 && out.h<=1200){
            // Bounded 2x resampling with a small luminance edge boost.
            // No additional assets are shipped or invented.
            double scale=std::min(2.0,1920.0/std::max(out.w,out.h));
            Resize(out,int(scale*out.w),int(scale*out.h));
            std::vector<uint8_t> prev(out.w*4),curr(out.w*4);
            auto* data=out.rgba.data();int stride=4*out.w;
            std::copy_n(data,stride,prev.begin());
            for(int y=1;y<out.h-1;++y){
                auto row=data+y*stride;
                std::copy_n(row,stride,curr.begin());
                for(int x=4;x<stride-4;x+=4)if(row[x+3]>245){
                    int d=4*curr[x+1]-prev[x+1]-row[stride+x+1]-curr[x-3]-curr[x+5];
                    int gain=std::clamp(d/4,-16,16);
                    for(int k=0;k<3;++k)row[x+k]=uint8_t(std::clamp(int(curr[x+k])+gain,0,255));
                }
                prev.swap(curr);
            }
        }
        else if (f[i][0] == '=' && n == 2 && a[0] > 0 && a[1] > 0 && a[0] <= 4096 && a[1] <= 4096) {
            const float s = std::min(float(a[0]) / out.w, float(a[1]) / out.h);
            const int w = std::max(1, int(std::lround(out.w * s))), h = std::max(1, int(std::lround(out.h * s)));
            Resize(out, w, h);
            Image box; box.w = a[0]; box.h = a[1]; box.rgba.assign(size_t(a[0]) * a[1] * 4, 0);
            const int ox = (a[0] - w) / 2, oy = (a[1] - h) / 2;
            for (int r = 0; r < h; ++r) std::memcpy(&box.rgba[((size_t(oy) + r) * a[0] + ox) * 4], &out.rgba[size_t(r) * w * 4], size_t(w) * 4);
            out = std::move(box);
        }
    }
    return !out.Empty();
}

}  // namespace kk
