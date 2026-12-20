// SPDX-License-Identifier: GPL-3.0-or-later
#include "ddv_art.h"
#include "dread_mapgen_util.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ddv {
namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
constexpr std::size_t MaxText = 32u << 20;     // a zip member or a directory read at once
constexpr std::int32_t ClassTexture2D = 28;

// Little-endian cursor over one object; any short read clears ok.
struct Cursor {
    std::span<const u8> b;
    std::size_t p = 0;
    bool ok = true;
    bool Has(std::size_t n) {
        if (!ok || p > b.size() || n > b.size() - p)
            ok = false;
        return ok;
    }
    template <class T> T Get() {
        T v{};
        if (Has(sizeof v))
            std::memcpy(&v, b.data() + p, sizeof v), p += sizeof v;
        return v;
    }
    void Skip(std::size_t n) {
        if (Has(n))
            p += n;
    }
    void Align() {
        Skip((4 - p % 4) % 4);
    }
    std::span<const u8> Bytes(u32 max) {
        const u32 n = Get<u32>();
        if (!ok || n > max || !Has(n)) {
            ok = false;
            return {};
        }
        const auto s = b.subspan(p, n);
        p += n;
        Align();
        return s;
    }
};

u16 Le16(const u8* p) {
    return static_cast<u16>(p[0] | p[1] << 8);
}
u32 Le32(const u8* p) {
    return u32{p[0]} | u32{p[1]} << 8 | u32{p[2]} << 16 | u32{p[3]} << 24;
}

bool Varint(std::span<const u8> b, std::size_t& p, u64& v) {
    v = 0;
    for (int shift = 0; shift < 64 && p < b.size(); shift += 7) {
        const u8 c = b[p++];
        v |= u64{c & 0x7Fu} << shift;
        if (c < 0x80)
            return true;
    }
    return false;
}
// Walks the fields of one protobuf message: fn(field number, bytes) for length-delimited ones.
template <class Fn> bool Fields(std::span<const u8> b, Fn&& fn) {
    std::size_t p = 0;
    while (p < b.size()) {
        u64 tag, n;
        if (!Varint(b, p, tag))
            return false;
        switch (tag & 7) {
        case 0:
            if (!Varint(b, p, n))
                return false;
            break;
        case 1:
            if (b.size() - p < 8)
                return false;
            p += 8;
            break;
        case 5:
            if (b.size() - p < 4)
                return false;
            p += 4;
            break;
        case 2:
            if (!Varint(b, p, n) || n > b.size() - p)
                return false;
            fn(tag >> 3, b.subspan(p, static_cast<std::size_t>(n)));
            p += static_cast<std::size_t>(n);
            break;
        default:
            return false;
        }
    }
    return true;
}

double Sinc(double x) {
    if (x == 0)
        return 1;
    x *= 3.14159265358979323846;
    return std::sin(x) / x;
}
double Lanczos3(double x) {
    return x > -3 && x < 3 ? Sinc(x) * Sinc(x / 3) : 0;
}
// Per output pixel: the first input pixel and the normalised weights (Pillow's ImagingResample).
struct Taps {
    std::vector<std::uint32_t> first, count;
    std::vector<float> w;
    std::size_t width = 0; // weights per output pixel
};
Taps MakeTaps(std::uint32_t in, std::uint32_t out) {
    Taps t;
    const double scale = static_cast<double>(in) / out, fs = std::max(scale, 1.0), support = 3 * fs;
    t.width = static_cast<std::size_t>(std::ceil(support)) * 2 + 1;
    t.first.resize(out), t.count.resize(out), t.w.assign(out * t.width, 0.f);
    for (std::uint32_t i = 0; i < out; ++i) {
        const double centre = (i + 0.5) * scale;
        const int lo = std::max(static_cast<int>(centre - support + 0.5), 0);
        const int hi = std::min(static_cast<int>(centre + support + 0.5), static_cast<int>(in));
        double sum = 0;
        std::vector<double> k;
        for (int x = lo; x < hi; ++x)
            k.push_back(Lanczos3((x - centre + 0.5) / fs)), sum += k.back();
        t.first[i] = static_cast<std::uint32_t>(lo);
        t.count[i] = static_cast<std::uint32_t>(std::min(k.size(), t.width));
        for (std::size_t j = 0; j < t.count[i]; ++j)
            t.w[i * t.width + j] = static_cast<float>(sum != 0 ? k[j] / sum : 0);
    }
    return t;
}
u8 Clip(float v) {
    return static_cast<u8>(std::clamp(std::floor(v + 0.5f), 0.f, 255.f));
}
} // namespace

std::optional<ce_unity::TextureInfo> ParseTexture2D(std::span<const std::uint8_t> object) {
    Cursor c{object};
    ce_unity::TextureInfo t;
    const auto name = c.Bytes(1024);
    t.name.assign(name.begin(), name.end());
    c.Skip(4); // m_ForcedFallbackFormat
    t.width = c.Get<std::int32_t>();
    t.height = c.Get<std::int32_t>();
    c.Skip(4 + 4); // m_CompleteImageSize, m_MipsStripped
    t.format = c.Get<std::int32_t>();
    c.Skip(4 + 4); // m_MipCount; m_IsReadable, m_IsPreProcessed, m_IgnoreMipmapLimit (aligned)
    c.Bytes(1024); // m_MipmapLimitGroupName
    // m_StreamingMipmaps (aligned), m_StreamingMipmapsPriority, m_ImageCount, m_TextureDimension,
    // m_TextureSettings (6 x 4), m_LightmapFormat, m_ColorSpace
    c.Skip(48);
    const auto blob = c.Bytes(4096);
    t.platform_blob.assign(blob.begin(), blob.end());
    const auto data = c.Bytes(static_cast<u32>(ce_unity::MaxAlloc));
    t.image_data.assign(data.begin(), data.end());
    t.stream_offset = c.Get<u64>();
    t.stream_size = c.Get<u32>();
    const auto path = c.Bytes(1024);
    t.stream_path.assign(path.begin(), path.end());
    if (!c.ok || c.p != object.size() || t.width <= 0 || t.height <= 0 || t.width > 16384 ||
        t.height > 16384)
        return std::nullopt;
    return t;
}

std::optional<std::vector<std::uint8_t>> ReadZipMember(const ce_unity::RangeReader& reader,
                                                       std::string_view zip,
                                                       std::string_view member) {
    try {
        if (!reader)
            return std::nullopt;
        const auto size = reader.size(zip);
        if (!size || *size < 22)
            return std::nullopt;
        // End of central directory: the last 22 bytes, or up to 64 KiB earlier with a comment.
        const u64 tail = std::min<u64>(*size, 22 + 0xFFFF);
        std::vector<u8> end(static_cast<std::size_t>(tail));
        if (!reader.read(zip, *size - tail, end.data(), end.size()))
            return std::nullopt;
        std::size_t e = end.size() - 22 + 1;
        do {
            --e;
        } while (e > 0 && Le32(&end[e]) != 0x06054b50u);
        if (Le32(&end[e]) != 0x06054b50u)
            return std::nullopt;
        const u32 dir_size = Le32(&end[e + 12]), dir_at = Le32(&end[e + 16]);
        if (dir_size > MaxText || u64{dir_at} + dir_size > *size)
            return std::nullopt;
        std::vector<u8> dir(dir_size);
        if (!reader.read(zip, dir_at, dir.data(), dir.size()))
            return std::nullopt;
        for (std::size_t p = 0; p + 46 <= dir.size();) {
            const u8* d = &dir[p];
            if (Le32(d) != 0x02014b50u)
                return std::nullopt;
            const u16 flags = Le16(d + 8), method = Le16(d + 10);
            const u32 packed = Le32(d + 20), plain = Le32(d + 24), local = Le32(d + 42);
            const std::size_t n = Le16(d + 28), extra = Le16(d + 30), note = Le16(d + 32);
            if (p + 46 + n > dir.size())
                return std::nullopt;
            const std::string_view name{reinterpret_cast<const char*>(d + 46), n};
            p += 46 + n + extra + note;
            if (name != member)
                continue;
            if ((flags & 1) || (method != 0 && method != 8) || packed > MaxText || plain > MaxText)
                return std::nullopt;
            u8 head[30];
            if (!reader.read(zip, local, head, sizeof head) || Le32(head) != 0x04034b50u)
                return std::nullopt;
            const u64 at = u64{local} + 30 + Le16(head + 26) + Le16(head + 28);
            if (at + packed > *size)
                return std::nullopt;
            std::vector<u8> raw(packed);
            if (!reader.read(zip, at, raw.data(), raw.size()))
                return std::nullopt;
            if (method == 0)
                return plain == packed ? std::optional{std::move(raw)} : std::nullopt;
            std::vector<u8> out;
            out.reserve(plain);
            if (!dread_mapgen::Inflate(raw, out, plain) || out.size() != plain)
                return std::nullopt;
            return out;
        }
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

std::array<std::string, AreaCount> ParseLocBin(std::span<const std::uint8_t> table,
                                               const std::array<std::string_view, AreaCount>& keys) {
    std::array<std::string, AreaCount> out;
    Fields(table, [&](u64 field, std::span<const u8> entry) {
        if (field != 1)
            return;
        std::string_view key, text;
        Fields(entry, [&](u64 f, std::span<const u8> s) {
            const std::string_view v{reinterpret_cast<const char*>(s.data()), s.size()};
            if (f == 1)
                key = v;
            else if (f == 2)
                text = v;
        });
        for (std::size_t i = 0; i < keys.size(); ++i)
            if (key == keys[i] && out[i].empty())
                out[i] = std::string{text.substr(0, 64)};
    });
    return out;
}

ce_unity::Image Resize(const ce_unity::Image& in, std::uint32_t w, std::uint32_t h) {
    ce_unity::Image out{w, h, {}};
    if (!in.width || !in.height || !w || !h || in.rgba.size() != std::size_t{in.width} * in.height * 4)
        return out;
    // Premultiply (Pillow's RGBA -> RGBa).
    std::vector<u8> pre(in.rgba.size());
    for (std::size_t i = 0; i < pre.size(); i += 4) {
        const u32 a = in.rgba[i + 3];
        for (int k = 0; k < 3; ++k) {
            const u32 t = in.rgba[i + k] * a + 128;
            pre[i + k] = static_cast<u8>(((t >> 8) + t) >> 8);
        }
        pre[i + 3] = static_cast<u8>(a);
    }
    // Rows first, then columns, each pass rounded to 8 bits as Pillow does.
    const Taps tx = MakeTaps(in.width, w), ty = MakeTaps(in.height, h);
    std::vector<u8> mid(std::size_t{w} * in.height * 4);
    for (std::uint32_t y = 0; y < in.height; ++y) {
        const u8* row = pre.data() + std::size_t{y} * in.width * 4;
        for (std::uint32_t x = 0; x < w; ++x) {
            float acc[4]{};
            const float* k = &tx.w[x * tx.width];
            const u8* s = row + std::size_t{tx.first[x]} * 4;
            for (std::uint32_t j = 0; j < tx.count[x]; ++j, s += 4)
                for (int c = 0; c < 4; ++c)
                    acc[c] += k[j] * s[c];
            u8* o = &mid[(std::size_t{y} * w + x) * 4];
            for (int c = 0; c < 4; ++c)
                o[c] = Clip(acc[c]);
        }
    }
    out.rgba.assign(std::size_t{w} * h * 4, 0);
    for (std::uint32_t y = 0; y < h; ++y) {
        const float* k = &ty.w[y * ty.width];
        for (std::uint32_t x = 0; x < w; ++x) {
            float acc[4]{};
            for (std::uint32_t j = 0; j < ty.count[y]; ++j) {
                const u8* s = &mid[((std::size_t{ty.first[y]} + j) * w + x) * 4];
                for (int c = 0; c < 4; ++c)
                    acc[c] += k[j] * s[c];
            }
            u8* o = &out.rgba[(std::size_t{y} * w + x) * 4];
            const u8 a = Clip(acc[3]);
            // Back to straight alpha (Pillow's RGBa -> RGBA).
            for (int c = 0; c < 3; ++c) {
                const u8 v = Clip(acc[c]);
                o[c] = a == 0 || a == 255 ? v : static_cast<u8>(std::min(255u, 255u * v / a));
            }
            o[3] = a;
        }
    }
    return out;
}

std::uint32_t ScaledSide(double units) {
    return static_cast<std::uint32_t>(std::nearbyint(units * ArtScale));
}

Art::Art(ce_unity::RangeReader romfs)
    : romfs_{std::move(romfs)}, cells_{new std::atomic<std::uint8_t>[Cols * Rows]} {
    for (int i = 0; i < Cols * Rows; ++i)
        cells_[i].store(0, std::memory_order_relaxed);
}

void Art::SetAstcDecoder(ce_unity::AstcDecoder astc) {
    std::lock_guard lock{mutex_};
    astc_ = std::move(astc);
}

bool Art::OpenBundleLocked() {
    if (bundle_ && file_)
        return true;
    if (!romfs_)
        return false;
    const auto size = romfs_.size(MapBundle);
    if (!size)
        return false;
    ce_unity::ByteSource src;
    src.size = *size;
    src.read = [romfs = romfs_](std::uint64_t at, std::uint8_t* out, std::size_t n) {
        return romfs.read(MapBundle, at, out, n);
    };
    bundle_ = ce_unity::Bundle::Open(std::move(src));
    if (!bundle_)
        return false;
    for (const auto& node : bundle_->Nodes()) {
        if (node.flags & 4) { // the serialized file (the other node is its .resS)
            file_ = ce_unity::SerializedFile::Open(bundle_->NodeSource(node));
            break;
        }
    }
    if (!file_)
        bundle_.reset();
    return file_ != nullptr;
}

std::optional<ce_unity::Image> Art::LoadTexture(const Piece& piece) {
    try {
        std::lock_guard lock{mutex_};
        if (!astc_ || !OpenBundleLocked())
            return std::nullopt;
        for (const auto& object : file_->Objects()) {
            if (object.class_id != ClassTexture2D || file_->PeekName(object) != piece.texture)
                continue;
            const auto raw = file_->ReadRaw(object);
            auto tex = raw ? ParseTexture2D(*raw) : std::nullopt;
            if (!tex)
                return std::nullopt;
            std::vector<u8> data = std::move(tex->image_data);
            if (tex->stream_size) {
                const auto slash = tex->stream_path.rfind('/');
                const auto* node = bundle_->FindNode(
                    slash == std::string::npos ? tex->stream_path : tex->stream_path.substr(slash + 1));
                if (!node || tex->stream_offset > node->size || tex->stream_size > node->size - tex->stream_offset)
                    return std::nullopt;
                data.resize(tex->stream_size);
                if (!bundle_->Read(node->offset + tex->stream_offset, data.data(), data.size()))
                    return std::nullopt;
            }
            return ce_unity::DecodeTextureData(data, *tex, astc_, file_->Platform());
        }
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

void Art::AddCoverage(std::size_t index, const ce_unity::Image& tex) {
    if (index >= Pieces.size() || !tex.width || !tex.height ||
        tex.rgba.size() != std::size_t{tex.width} * tex.height * 4)
        return;
    const Piece& pc = Pieces[index];
    const auto mark = static_cast<std::uint8_t>(index + 1);
    for (int r = 0; r < Rows; ++r) {
        const double my = MapHalfH - (r + 0.5) * Cell, v = (pc.cy + pc.h / 2 - my) / pc.h;
        if (!(v >= 0 && v < 1))
            continue;
        for (int c = 0; c < Cols; ++c) {
            const double mx = -MapHalfW + (c + 0.5) * Cell, u = (mx - (pc.cx - pc.w / 2)) / pc.w;
            if (!(u >= 0 && u < 1))
                continue;
            const std::size_t px = static_cast<std::size_t>(u * tex.width), py = static_cast<std::size_t>(v * tex.height);
            if (tex.rgba[(py * tex.width + px) * 4 + 3] <= 128)
                continue;
            auto& cell = cells_[r * Cols + c];
            std::uint8_t now = cell.load(std::memory_order_relaxed);
            while (now < mark && !cell.compare_exchange_weak(now, mark, std::memory_order_relaxed)) {
            }
        }
    }
}

bool Art::LoadNames() {
    std::lock_guard lock{names_mutex_};
    if (names_ready_.load(std::memory_order_acquire))
        return true;
    if (names_tried_)
        return false;
    names_tried_ = true;
    const auto table = ReadZipMember(romfs_, TextZip, TextFile);
    if (!table)
        return false;
    auto names = ParseLocBin(*table, AreaKeys);
    if (std::any_of(names.begin(), names.end(), [](const std::string& s) { return s.empty(); }))
        return false;
    names_ = std::move(names);
    names_ready_.store(true, std::memory_order_release);
    return true;
}

std::optional<ce_unity::Image> Art::LoadImage(std::string_view key) {
    if (!key.starts_with(ImagePrefix))
        return std::nullopt;
    key.remove_prefix(ImagePrefix.size());
    for (std::size_t i = 0; i < Pieces.size(); ++i) {
        if (key != Pieces[i].key)
            continue;
        LoadNames();
        const auto tex = LoadTexture(Pieces[i]);
        state_[i].store(tex ? 1 : 2, std::memory_order_relaxed);
        if (!tex)
            return std::nullopt;
        AddCoverage(i, *tex);
        if (std::all_of(state_.begin(), state_.end(), [](const auto& v) { return v.load(std::memory_order_relaxed) == 1; })) {
            // Every piece read: the bundle's tables and blocks are not needed any more.
            std::lock_guard lock{mutex_};
            bundle_.reset(), file_.reset();
        }
        return Resize(*tex, ScaledSide(Pieces[i].w), ScaledSide(Pieces[i].h));
    }
    return std::nullopt;
}

bool Art::MissingArt() const {
    return std::any_of(state_.begin(), state_.end(), [](const auto& v) { return v.load(std::memory_order_relaxed) == 2; });
}

const char* Art::AreaName(int area) const {
    if (area < 0 || area >= AreaCount || !names_ready_.load(std::memory_order_acquire))
        return nullptr;
    return names_[static_cast<std::size_t>(area)].c_str();
}

int Art::AreaAt(double mx, double my) const {
    const int c = static_cast<int>(std::floor((mx + MapHalfW) / Cell)),
              r = static_cast<int>(std::floor((MapHalfH - my) / Cell));
    if (c < 0 || r < 0 || c >= Cols || r >= Rows)
        return -1;
    const std::uint8_t v = cells_[r * Cols + c].load(std::memory_order_relaxed);
    return v ? Pieces[v - 1u].area : -1;
}

} // namespace ddv
