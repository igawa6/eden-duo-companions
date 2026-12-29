// SPDX-License-Identifier: GPL-3.0-or-later
#include "ot1_files.h"

#include <cctype>
#include <algorithm>
#include <climits>
#include <cstring>

#include "bc_decoder.h"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "third_party/stb_image.h"  // its zlib inflate
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace ot1 {

size_t NameHash::operator()(const std::string& s) const {
    uint64_t h = 0xcbf29ce484222325;
    for (unsigned char c : s) h = (h ^ uint64_t(std::tolower(c))) * 0x100000001b3;
    return size_t(h);
}
bool NameSame::operator()(const std::string& a, const std::string& b) const {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}
namespace {

const char* const kContent = "Kingship/Content/";

// Bounded little endian cursor: a read past the end clears ok and gives zeros.
struct Cursor {
    const uint8_t* b;
    size_t n, p = 0;
    bool ok = true;
    Cursor(const uint8_t* data, size_t size) : b(data), n(size) {}
    explicit Cursor(const std::vector<uint8_t>& v) : b(v.data()), n(v.size()) {}
    bool Need(size_t k) { return ok = ok && k <= n && p <= n - k; }
    template <class T> T Get() {
        T v{};
        if (Need(sizeof v)) std::memcpy(&v, b + p, sizeof v), p += sizeof v;
        return v;
    }
    void Skip(size_t k) { if (Need(k)) p += k; }
    // FString (int32 length with its zero, negative = UTF-16) as UTF-8
    std::string Str() {
        const int32_t len = Get<int32_t>();
        std::string s;
        if (len == 0 || len == INT32_MIN) return s;
        if (len > 0) {
            if (!Need(size_t(len))) return s;
            s.assign(reinterpret_cast<const char*>(b + p), size_t(len) - 1), p += size_t(len);
            return s;
        }
        const size_t units = size_t(-int64_t(len));
        if (units > n || !Need(units * 2)) { ok = false; return s; }
        for (size_t i = 0; i + 1 < units; ++i) {
            uint32_t c = uint32_t(b[p + 2 * i] | b[p + 2 * i + 1] << 8);
            if (c >= 0xD800 && c < 0xDC00 && i + 2 < units) {
                const uint32_t lo = uint32_t(b[p + 2 * i + 2] | b[p + 2 * i + 3] << 8);
                if (lo >= 0xDC00 && lo < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00), ++i;
            }
            if (c < 0x80) s += char(c);
            else if (c < 0x800) s += char(0xC0 | c >> 6), s += char(0x80 | (c & 63));
            else if (c < 0x10000) s += char(0xE0 | c >> 12), s += char(0x80 | (c >> 6 & 63)), s += char(0x80 | (c & 63));
            else s += char(0xF0 | c >> 18), s += char(0x80 | (c >> 12 & 63)), s += char(0x80 | (c >> 6 & 63)), s += char(0x80 | (c & 63));
        }
        p += units * 2;
        return s;
    }
};

bool Inflate(const uint8_t* src, size_t n, uint8_t* dst, size_t raw) {
    if (n > INT_MAX || raw > INT_MAX) return false;
    return stbi_zlib_decode_buffer(reinterpret_cast<char*>(dst), int(raw), reinterpret_cast<const char*>(src), int(n)) == int(raw);
}

// The part of the pak the companion reads: 14,000 of 103,000 names.
bool Wanted(const std::string& path) {
    for (const char* part : {"UI/", "/Database/", "GameParam/", "/EnmTX_"})
        if (path.find(part) != std::string::npos) return true;
    return false;
}

// FName table, object imports and exports of a cooked UE 4.18 package header.
struct Package {
    struct Export { int32_t cls, outer; std::string name; int64_t size, offset; };  // offset: in the .uexp
    std::vector<std::string> names, imports;
    int32_t header = 0, export_count = 0, export_off = 0;
    bool Parse(const std::vector<uint8_t>& ua) {
        Cursor c(ua);
        if (c.Get<uint32_t>() != 0x9E2A83C1) return false;
        c.Skip(8 + 8);  // legacy version, UE3 version, UE4 version, licensee version
        const int32_t custom = c.Get<int32_t>();
        if (custom < 0 || custom > 4096) return false;
        c.Skip(size_t(custom) * 20);
        header = c.Get<int32_t>();
        c.Str();    // folder name
        c.Skip(4);  // package flags
        const int32_t name_count = c.Get<int32_t>(), name_off = c.Get<int32_t>();
        c.Skip(8);  // gatherable texts
        export_count = c.Get<int32_t>(), export_off = c.Get<int32_t>();
        const int32_t import_count = c.Get<int32_t>(), import_off = c.Get<int32_t>();
        if (!c.ok || name_count < 0 || name_count > 200000 || name_off < 0 || import_count < 0 || import_count > 200000 || import_off < 0) return false;
        c.p = size_t(name_off);
        for (int32_t i = 0; i < name_count && c.ok; ++i) names.push_back(c.Str()), c.Skip(4);
        c.p = size_t(import_off);
        for (int32_t i = 0; i < import_count && c.ok; ++i) c.Skip(8 + 8 + 4), imports.push_back(Name(c));
        return c.ok;
    }
    bool Exports(const std::vector<uint8_t>& ua, std::vector<Export>& out) const {
        Cursor c(ua);
        if (export_count < 0 || export_count > 200000 || export_off < 0) return false;
        c.p = size_t(export_off);
        for (int32_t i = 0; i < export_count && c.ok; ++i) {
            Export e;
            e.cls = c.Get<int32_t>();
            c.Skip(8);  // super, template
            e.outer = c.Get<int32_t>(), e.name = Name(c);
            c.Skip(4);  // flags
            e.size = c.Get<int64_t>(), e.offset = c.Get<int64_t>() - header;
            c.Skip(60);
            out.push_back(std::move(e));
        }
        return c.ok;
    }
    std::string Name(Cursor& c) const {
        const int32_t index = c.Get<int32_t>(), number = c.Get<int32_t>();
        if (index < 0 || size_t(index) >= names.size()) { c.ok = false; return {}; }
        return number > 0 ? names[size_t(index)] + "_" + std::to_string(number - 1) : names[size_t(index)];
    }
};

bool ReadStruct(const Package& k, Cursor& c, Value& out, int depth);

Value Whole(int64_t v) { Value o; o.kind = Value::Kind::Int, o.i = v; return o; }
Value Real(double v) { Value o; o.kind = Value::Kind::Real, o.f = v; return o; }
Value Text(std::string v) { Value o; o.kind = Value::Kind::Text, o.s = std::move(v); return o; }

// One value. size: the tag's payload (an array's item: the payload divided by the count); info: the struct or enum name.
Value ReadValue(const Package& k, Cursor& c, const std::string& type, size_t size, const std::string& info, bool item, int depth) {
    if (type == "IntProperty") return Whole(c.Get<int32_t>());
    if (type == "UInt32Property") return Whole(c.Get<uint32_t>());
    if (type == "UInt16Property") return Whole(c.Get<uint16_t>());
    if (type == "Int64Property") return Whole(c.Get<int64_t>());
    if (type == "FloatProperty") return Real(c.Get<float>());
    if (type == "BoolProperty") return Whole(c.Get<uint8_t>() != 0);
    if (type == "NameProperty" || type == "EnumProperty") return Text(k.Name(c));
    if (type == "StrProperty") return Text(c.Str());
    if (type == "ByteProperty") return (item && size == 1) || (!item && info == "None") ? Whole(c.Get<uint8_t>()) : Text(k.Name(c));
    if (type == "ObjectProperty" || type == "ClassProperty") {
        const int32_t i = c.Get<int32_t>();
        if (i > 0) return Whole(i);  // (an object of the same package)
        return i < 0 && size_t(-int64_t(i)) <= k.imports.size() ? Text(k.imports[size_t(-int64_t(i)) - 1]) : Text({});
    }
    if (type == "SoftObjectProperty" || type == "AssetObjectProperty" || type == "SoftClassProperty" || type == "AssetClassProperty") {
        std::string path = k.Name(c);
        c.Str();
        return Text(std::move(path));
    }
    if (type == "TextProperty") {
        c.Skip(4);  // flags
        if (c.Get<int8_t>() != 0) return Text({});  // (no history: an empty text)
        c.Str(), c.Str();                           // namespace, key
        return Text(c.Str());
    }
    if (type == "StructProperty") {
        Value v;
        size_t floats = 0;
        for (const auto& [name, count] : {std::pair{"Vector", 3}, {"Rotator", 3}, {"Vector2D", 2}, {"LinearColor", 4}, {"Vector4", 4}, {"Quat", 4}})
            if (info == name) floats = size_t(count);
        if (floats) {
            v.kind = Value::Kind::List;
            for (size_t i = 0; i < floats; ++i) v.list.push_back(Real(c.Get<float>()));
            return v;
        }
        if (info == "SoftObjectPath" || info == "StringAssetReference") {
            std::string path = k.Name(c);
            c.Str();
            return Text(std::move(path));
        }
        if (info == "Color" || info == "Guid" || info == "IntPoint") { c.Skip(info == "Guid" ? 16 : info == "IntPoint" ? 8 : 4); return v; }
        if (depth < 16) ReadStruct(k, c, v, depth + 1);
        else c.ok = false;
        return v;
    }
    return {};  // (a type the companion does not read: the tag's size skips it)
}

bool ReadStruct(const Package& k, Cursor& c, Value& out, int depth) {
    out.kind = Value::Kind::Struct;
    for (;;) {
        std::string name = k.Name(c);
        if (!c.ok) return false;
        if (name == "None") return true;
        const std::string type = k.Name(c);
        const int32_t size = c.Get<int32_t>();
        c.Skip(4);  // array index
        std::string info;
        bool flag = false;
        if (type == "StructProperty") info = k.Name(c), c.Skip(16);
        else if (type == "ByteProperty" || type == "EnumProperty" || type == "ArrayProperty" || type == "SetProperty") info = k.Name(c);
        else if (type == "MapProperty") k.Name(c), k.Name(c);
        else if (type == "BoolProperty") flag = c.Get<uint8_t>() != 0;
        if (c.Get<uint8_t>()) c.Skip(16);  // property guid
        if (!c.ok || size < 0 || !c.Need(size_t(size))) return false;
        Cursor in(c.b + c.p, size_t(size));
        c.p += size_t(size);
        Value v;
        if (type == "BoolProperty") {
            v = Whole(flag);
        } else if (type == "ArrayProperty") {
            const int32_t count = in.Get<int32_t>();
            std::string inner;
            if (info == "StructProperty") {
                k.Name(in), k.Name(in), in.Skip(8), inner = k.Name(in), in.Skip(16);
                if (in.Get<uint8_t>()) in.Skip(16);
            }
            v.kind = Value::Kind::List;
            const size_t each = count > 0 ? (size_t(size) - 4) / size_t(count) : 0;
            for (int32_t i = 0; i < count && in.ok && in.p < in.n; ++i) v.list.push_back(ReadValue(k, in, info, each, inner, true, depth));
        } else if (type != "MapProperty" && type != "SetProperty") {
            v = ReadValue(k, in, type, size_t(size), info, false, depth);
        }
        out.fields.emplace_back(PlainName(name), std::move(v));
    }
}

const Value kEmpty;

} // namespace

const Value& Value::operator[](const char* name) const {
    for (const auto& f : fields)
        if (f.first == name) return f.second;
    return kEmpty;
}
const Value& Value::at(size_t n) const { return n < list.size() ? list[n] : kEmpty; }

std::string PlainName(const std::string& n) {
    if (n.size() < 36) return n;
    const size_t guid = n.size() - 32;
    if (n[guid - 1] != '_') return n;
    for (size_t i = guid; i < n.size(); ++i)
        if (!((n[i] >= '0' && n[i] <= '9') || (n[i] >= 'A' && n[i] <= 'F'))) return n;
    size_t digits = guid - 1;
    while (digits > 0 && n[digits - 1] >= '0' && n[digits - 1] <= '9') --digits;
    return digits > 1 && digits < guid - 1 && n[digits - 1] == '_' ? n.substr(0, digits - 1) : n;
}

bool ParseTable(const std::vector<uint8_t>& uasset, const std::vector<uint8_t>& uexp, Table& out) {
    Package k;
    if (!k.Parse(uasset)) return false;
    Cursor c(uexp);
    Value self;
    if (!ReadStruct(k, c, self, 0)) return false;  // the UDataTable's own properties (RowStruct)
    c.Skip(4);                                     // no object guid
    const int32_t rows = c.Get<int32_t>();
    if (!c.ok || rows < 0 || rows > 200000) return false;
    out.clear();
    out.reserve(size_t(rows));
    for (int32_t i = 0; i < rows; ++i) {
        std::string name = k.Name(c);
        Value row;
        if (!c.ok || !ReadStruct(k, c, row, 0)) return false;
        out.emplace_back(std::move(name), std::move(row));
    }
    return true;
}

bool ParseObjects(const std::vector<uint8_t>& uasset, const std::vector<uint8_t>& uexp, const std::vector<std::string>& classes, std::vector<PackageObject>& out) {
    Package k;
    std::vector<Package::Export> exports;
    out.clear();
    if (!k.Parse(uasset) || !k.Exports(uasset, exports)) return false;
    for (size_t i = 0; i < exports.size(); ++i) {
        const Package::Export& e = exports[i];
        const int64_t import = -int64_t(e.cls) - 1;
        if (import < 0 || size_t(import) >= k.imports.size() || std::find(classes.begin(), classes.end(), k.imports[size_t(import)]) == classes.end()) continue;
        if (e.size < 0 || e.offset < 0 || uint64_t(e.offset) > uexp.size() || uint64_t(e.size) > uexp.size() - uint64_t(e.offset)) return false;
        PackageObject o{k.imports[size_t(import)], e.name, int(i) + 1, e.outer, {}};
        Cursor c(uexp.data() + e.offset, size_t(e.size));
        if (!ReadStruct(k, c, o.fields, 0)) return false;
        out.push_back(std::move(o));
    }
    return true;
}

// The surface goes on 64 KiB pages when it is larger than one both ways: its rows are then padded to whole pages. A smaller one
// keeps the tightest pitch, in the block height NVN picks for its height. (Checked against the stored size of 2,332 textures.)
Tiling TilingOf(uint32_t width_blocks, uint32_t height_blocks, uint32_t bytes_per_block) {
    const uint32_t row = width_blocks * bytes_per_block;
    const bool block = bytes_per_block >= 8;
    const uint32_t page_w = block ? 1024 : 512, page_h = block ? 64 : 128;
    if (row > page_w && height_blocks > page_h) return {(row + page_w - 1) / page_w * page_w, block ? 8u : 16u};
    const uint32_t q = height_blocks + height_blocks / 2;
    return {(row + 63) / 64 * 64, q >= 128 ? 16u : q >= 64 ? 8u : q >= 32 ? 4u : q >= 16 ? 2u : 1u};
}

namespace {
std::vector<uint8_t> Detile(const uint8_t* src, size_t n, uint32_t bw, uint32_t bh, uint32_t bpb) {
    const Tiling t = TilingOf(bw, bh, bpb);
    std::vector<uint8_t> out(size_t(bw) * bh * bpb);
    const uint32_t gobs = t.stride / 64, block = t.block_height;
    for (uint32_t y = 0; y < bh; ++y)
        for (uint32_t x = 0; x < bw; ++x) {
            const uint32_t xb = x * bpb;
            const size_t at = size_t(y / (8 * block)) * 512 * block * gobs + size_t(xb / 64) * 512 * block + size_t(y % (8 * block) / 8) * 512 +
                              (xb % 64) / 32 * 256 + (y % 8) / 2 * 64 + (xb % 32) / 16 * 32 + (y % 2) * 16 + xb % 16;
            if (at + bpb <= n) std::memcpy(&out[(size_t(y) * bw + x) * bpb], src + at, bpb);
        }
    return out;
}
} // namespace

bool ParseTexture(const std::vector<uint8_t>& b, const std::vector<uint8_t>& ubulk, Image& out) {
    // FTexturePlatformData: SizeX, SizeY, NumSlices, the pixel format's name, the first mip's index, the mips
    size_t at = 0;
    uint32_t w = 0, h = 0;
    std::string format;
    for (size_t i = 16; i + 8 < b.size() && !at; ++i) {
        if (std::memcmp(&b[i], "PF_", 3) != 0) continue;
        uint32_t v[4];  // SizeX, SizeY, NumSlices, the string's length
        std::memcpy(v, &b[i - 16], sizeof v);
        if (!v[0] || !v[1] || v[0] > 8192 || v[1] > 8192 || (v[2] & 0x7fffffff) != 1 || v[3] < 5 || v[3] > 32 || i + v[3] > b.size()) continue;
        w = v[0], h = v[1], format.assign(reinterpret_cast<const char*>(&b[i]), v[3] - 1), at = i + v[3];
    }
    if (!at) return false;
    Cursor c(b);
    c.p = at;
    c.Skip(4);
    if (c.Get<int32_t>() < 1) return false;
    c.Skip(4);  // cooked
    const uint32_t flags = c.Get<uint32_t>();
    c.Skip(4);
    const uint32_t size = c.Get<uint32_t>();
    c.Skip(8);
    const bool inline_data = (flags & 0x40) != 0 || (c.ok && size <= b.size() - c.p);
    const uint8_t* src = inline_data ? b.data() + c.p : ubulk.data();
    const size_t have = inline_data ? (c.ok ? b.size() - c.p : 0) : ubulk.size();
    if (!c.ok || have < size || !size) return false;
    out.w = int(w), out.h = int(h);
    out.rgba.assign(size_t(w) * h * 4, 0);
    if (format == "PF_B8G8R8A8") {
        const std::vector<uint8_t> px = Detile(src, size, w, h, 4);
        for (size_t i = 0; i < px.size(); i += 4) out.rgba[i] = px[i + 2], out.rgba[i + 1] = px[i + 1], out.rgba[i + 2] = px[i], out.rgba[i + 3] = px[i + 3];
        return true;
    }
    if (format == "PF_G8") {
        const std::vector<uint8_t> px = Detile(src, size, w, h, 1);
        for (size_t i = 0; i < px.size(); ++i) out.rgba[4 * i] = out.rgba[4 * i + 1] = out.rgba[4 * i + 2] = px[i], out.rgba[4 * i + 3] = 255;
        return true;
    }
    const bool dxt1 = format == "PF_DXT1";
    if (!dxt1 && format != "PF_DXT5") return false;
    const uint32_t bw = (w + 3) / 4, bh = (h + 3) / 4, bpb = dxt1 ? 8 : 16;
    const std::vector<uint8_t> px = Detile(src, size, bw, bh, bpb);
    // (decoded into whole blocks, then cut to the picture)
    const size_t pw = size_t(bw) * 4;
    std::vector<uint8_t> row(pw * 4 * 4);
    for (uint32_t y = 0; y < bh; ++y) {
        for (uint32_t x = 0; x < bw; ++x) {
            const uint8_t* s = &px[(size_t(y) * bw + x) * bpb];
            uint8_t* d = &row[size_t(x) * 16];
            if (dxt1) bcn::DecodeBc1(s, d, 0, 0, pw, 4);
            else bcn::DecodeBc3(s, d, 0, 0, pw, 4);
        }
        for (uint32_t j = 0; j < 4 && y * 4 + j < h; ++j) std::memcpy(&out.rgba[(size_t(y) * 4 + j) * w * 4], &row[j * pw * 4], size_t(w) * 4);
    }
    return true;
}

bool GameFiles::OpenPak(const std::string& path, uint8_t pak, std::string& err) {
    const size_t total = read_(path.c_str(), 0, nullptr, 0);
    uint8_t foot[44];
    if (total < sizeof foot || read_(path.c_str(), total - sizeof foot, foot, sizeof foot) != sizeof foot) { err = path + ": not found"; return false; }
    Cursor f(foot, sizeof foot);
    const uint32_t magic = f.Get<uint32_t>(), version = f.Get<uint32_t>();
    const uint64_t off = f.Get<uint64_t>(), size = f.Get<uint64_t>();
    if (magic != 0x5A6F12E1 || version != 4 || off > total || size > total - off || size > (64u << 20)) { err = path + ": unexpected pak format"; return false; }
    std::vector<uint8_t> index(static_cast<size_t>(size));
    if (read_(path.c_str(), off, index.data(), index.size()) != index.size()) { err = path + ": index read failed"; return false; }
    Cursor c(index);
    std::string mount = c.Str();
    const size_t up = mount.rfind("../");
    if (up != std::string::npos) mount = mount.substr(up + 3);
    const int32_t count = c.Get<int32_t>();
    if (!c.ok || count < 0) { err = path + ": bad index"; return false; }
    for (int32_t i = 0; i < count && c.ok; ++i) {
        std::string name = mount + c.Str();
        Entry e{};
        e.pak = pak;
        e.off = c.Get<uint64_t>();
        c.Skip(8);
        e.size = c.Get<uint64_t>();
        const uint32_t method = c.Get<uint32_t>();
        c.Skip(20);
        e.zlib = method == 1;
        e.first = uint32_t(blocks_.size());
        if (method) e.blocks = c.Get<uint32_t>();
        const bool want = name.rfind(kContent, 0) == 0 && Wanted(name);
        for (uint32_t k = 0; k < e.blocks && c.ok; ++k) {
            const uint64_t a = c.Get<uint64_t>(), z = c.Get<uint64_t>();
            if (want) blocks_.emplace_back(a, z);
        }
        const bool encrypted = c.Get<uint8_t>() != 0;
        e.block_size = c.Get<uint32_t>();
        if (want && !encrypted && method <= 1) files_[name.substr(std::strlen(kContent))] = e;
    }
    if (!c.ok) err = path + ": bad index";
    return c.ok;
}

bool GameFiles::Open(const RomRead& read, std::string& err) {
    read_ = read;
    files_.clear(), blocks_.clear();
    paks_ = {"Kingship/Content/Paks/Kingship-Switch.pak", "Kingship/Content/Paks/Kingship-Switch_0_P.pak"};
    if (!OpenPak(paks_[0], 0, err)) { files_.clear(); return false; }
    std::string none;  // (a game without its update has no patch pak)
    OpenPak(paks_[1], 1, none);
    return true;
}

bool GameFiles::Read(const std::string& path, std::vector<uint8_t>& out) const {
    auto it = files_.find(path);
    if (it == files_.end()) return false;
    const Entry& e = it->second;
    const char* pak = paks_[e.pak].c_str();
    if (e.size > (256u << 20)) return false;
    out.resize(size_t(e.size));
    if (!e.zlib) return read_(pak, e.off + 53, out.data(), out.size()) == out.size();  // (53: the entry's copy before its data)
    std::vector<uint8_t> in;
    size_t at = 0;
    for (uint32_t i = 0; i < e.blocks; ++i) {
        const auto [a, z] = blocks_[e.first + i];
        const size_t raw = std::min<size_t>(e.block_size, out.size() - at);
        if (z <= a || z - a > (16u << 20)) return false;
        in.resize(size_t(z - a));
        if (read_(pak, a, in.data(), in.size()) != in.size() || !Inflate(in.data(), in.size(), out.data() + at, raw)) return false;
        at += raw;
    }
    return at == out.size();
}

bool GameFiles::ReadTable(const std::string& path, Table& out) const {
    std::vector<uint8_t> a, x;
    return Read(path + ".uasset", a) && Read(path + ".uexp", x) && ParseTable(a, x, out);
}

bool GameFiles::ReadObjects(const std::string& path, const std::vector<std::string>& classes, std::vector<PackageObject>& out) const {
    std::vector<uint8_t> a, x;
    return Read(path + ".uasset", a) && Read(path + ".uexp", x) && ParseObjects(a, x, classes, out);
}

bool GameFiles::ReadTexture(const std::string& path, Image& out) const {
    std::vector<uint8_t> x, bulk;
    if (!Read(path + ".uexp", x)) return false;
    if (Has(path + ".ubulk")) Read(path + ".ubulk", bulk);
    return ParseTexture(x, bulk, out);
}

bool GameFiles::ReadTexts(const std::string& path, ByName<std::string>& out) const {
    Table t;
    if (!ReadTable(path, t)) return false;
    out.clear();
    out.reserve(t.size());
    for (auto& [label, row] : t) out[label] = row["Text"].s;
    return !out.empty();
}

} // namespace ot1
