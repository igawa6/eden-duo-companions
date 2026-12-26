// SPDX-License-Identifier: GPL-3.0-or-later
// See gta_sa_assets.h. Every member is checked before it is decoded (ooz is not fuzz safe) and after.
#include "gta_sa_assets.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>

#define BCDEC_STATIC
#define BCDEC_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "third_party/bcdec/bcdec.h"
#pragma GCC diagnostic pop
#include "third_party/ooz/ooz.h"

namespace gta_sa {
namespace {

struct Member {
    u64 offset;
    u32 stored, size, first_block, blocks, crc_stored, crc;
};
struct Mesh {
    u32 member, vertices_at, vertices, indices_at, wide, indices, first_section, sections;
};
struct Section {
    u32 material, first, triangles;
};
struct Picture {
    u32 member, at, w, h, format;
};
struct Numbered {
    int number;
    Picture picture;
};
struct Language {
    std::string_view locale;
    u32 member;
};
#include "gta_sa_pins.inc"

using Bytes = std::vector<u8>;
constexpr std::size_t kBlock = 0x10000;

u32 Crc32(const u8* p, std::size_t n) {
    static const auto table = [] {
        std::array<u32, 256> t{};
        for (u32 i = 0; i < 256; ++i) {
            u32 c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    u32 c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}

/// A decoded member, empty when a check fails.
Bytes Read(const PakRead& read, u32 index) {
    const Member& m = kMembers[index];
    Bytes in(m.stored);
    if (!read(m.offset, in.data(), in.size()) || Crc32(in.data(), in.size()) != m.crc_stored) return {};
    Bytes out(m.size + OOZ_SAFE_SPACE);
    std::size_t from = 0, to = 0;
    for (u32 i = 0; i < m.blocks; ++i) {
        const std::size_t n = kBlocks[m.first_block + i], k = std::min(kBlock, m.size - to);
        if (from + n > in.size() || ooz_decompress(&in[from], n, &out[to], k) != int(k)) return {};
        from += n;
        to += k;
    }
    out.resize(m.size);
    return to == m.size && Crc32(out.data(), out.size()) == m.crc ? out : Bytes{};
}

template <class T>
T At(const Bytes& b, std::size_t p) {
    T v{};
    if (p + sizeof v <= b.size()) std::memcpy(&v, &b[p], sizeof v);
    return v;
}

// ---- the map
// Radar units to metres, measured in the game (the same for every piece).
constexpr double kScaleX = 9.822593573930947, kScaleY = 9.816940661569161;

void ListTiles(const RadarMap& map, u32 side, RadarMap::Level& level) {
    const std::size_t n = map.material.size();
    level.side = side;
    level.n = 6400 / side;
    const auto tiles = [&](std::size_t t, auto&& use) {
        const s16* p = &map.points[t * 6];
        const auto cell = [&](int v) { return std::clamp((v + 32000) / int(side * 10), 0, int(level.n) - 1); };
        const int x0 = cell(std::min({p[0], p[2], p[4]})), x1 = cell(std::max({p[0], p[2], p[4]}));
        const int y0 = cell(std::min({p[1], p[3], p[5]})), y1 = cell(std::max({p[1], p[3], p[5]}));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) use(std::size_t(y) * level.n + std::size_t(x));
    };
    level.start.assign(std::size_t(level.n) * level.n + 1, 0);
    for (std::size_t t = 0; t < n; ++t) tiles(t, [&](std::size_t k) { ++level.start[k + 1]; });
    for (std::size_t k = 1; k < level.start.size(); ++k) level.start[k] += level.start[k - 1];
    level.list.resize(level.start.back());
    std::vector<u32> next(level.start.begin(), level.start.end() - 1);
    for (std::size_t t = 0; t < n; ++t) tiles(t, [&](std::size_t k) { level.list[next[k]++] = u32(t); });
}

// ---- pictures
/// The resampling used for every size change: Lanczos with three lobes, on premultiplied channels, columns then rows.
Bytes Resize(const Bytes& in, int w, int h, int channels, int tw, int th) {
    struct Span {
        int first;
        std::vector<double> k;
    };
    const auto spans = [](int from, int to) {
        const double scale = double(from) / to, reach = 3.0 * std::max(scale, 1.0), f = std::max(scale, 1.0);
        const auto sinc = [](double x) { return x == 0 ? 1.0 : std::sin(x * M_PI) / (x * M_PI); };
        std::vector<Span> r(static_cast<std::size_t>(to));
        for (int i = 0; i < to; ++i) {
            const double centre = (i + 0.5) * scale;
            const int a = std::max(0, int(centre - reach + 0.5)), b = std::min(from, int(centre + reach + 0.5));
            Span& s = r[std::size_t(i)];
            s.first = a;
            double sum = 0;
            for (int k = a; k < b; ++k) {
                const double x = (k + 0.5 - centre) / f, v = std::fabs(x) < 3 ? sinc(x) * sinc(x / 3) : 0;
                s.k.push_back(v);
                sum += v;
            }
            for (double& v : s.k) v /= sum;
        }
        return r;
    };
    const auto byte = [](double v) { return u8(std::clamp(int(std::floor(v + 0.5)), 0, 255)); };
    const auto columns = spans(w, tw), rows = spans(h, th);
    Bytes half(std::size_t(tw) * h * channels), out(std::size_t(tw) * th * channels);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < tw; ++x)
            for (int c = 0; c < channels; ++c) {
                const Span& s = columns[std::size_t(x)];
                const u8* p = &in[(std::size_t(y) * w + s.first) * channels + c];
                double v = 0;
                for (std::size_t k = 0; k < s.k.size(); ++k) v += s.k[k] * p[k * channels];
                half[(std::size_t(y) * tw + x) * channels + c] = byte(v);
            }
    for (int y = 0; y < th; ++y)
        for (int x = 0; x < tw; ++x)
            for (int c = 0; c < channels; ++c) {
                const Span& s = rows[std::size_t(y)];
                const u8* p = &half[(std::size_t(s.first) * tw + x) * channels + c];
                double v = 0;
                for (std::size_t k = 0; k < s.k.size(); ++k) v += s.k[k] * p[k * tw * channels];
                out[(std::size_t(y) * tw + x) * channels + c] = byte(v);
            }
    return out;
}

Image Resized(const Image& in, int w, int h) {
    Bytes p = in.rgba;
    for (std::size_t i = 0; i < p.size(); i += 4)
        for (int c = 0; c < 3; ++c) p[i + c] = u8((p[i + c] * p[i + 3] + 127) / 255);
    Image out{w, h, Resize(p, in.w, in.h, 4, w, h)};
    for (std::size_t i = 0; i < out.rgba.size(); i += 4)
        if (const int a = out.rgba[i + 3]; a != 0 && a != 255)
            for (int c = 0; c < 3; ++c) out.rgba[i + c] = u8(std::min(255, out.rgba[i + c] * 255 / a));
    return out;
}

Image Crop(const Image& in, int x0, int y0, int x1, int y1) {
    Image out{x1 - x0, y1 - y0, {}};
    for (int y = y0; y < y1; ++y) {
        const auto row = in.rgba.begin() + (std::ptrdiff_t(y) * in.w + x0) * 4;
        out.rgba.insert(out.rgba.end(), row, row + std::ptrdiff_t(out.w) * 4);
    }
    return out;
}

/// Without the empty border (alpha up to 16).
Image Trimmed(const Image& in) {
    int x0 = in.w, y0 = in.h, x1 = 0, y1 = 0;
    for (int y = 0; y < in.h; ++y)
        for (int x = 0; x < in.w; ++x)
            if (in.rgba[(std::size_t(y) * in.w + x) * 4 + 3] > 16)
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x + 1), y1 = std::max(y1, y + 1);
    return x1 > x0 ? Crop(in, x0, y0, x1, y1) : in;
}

/// Reduced to fit a square, keeping its proportions.
Image Fitted(const Image& in, int side) {
    if (in.w <= side && in.h <= side) return in;
    const double k = double(side) / std::max(in.w, in.h);
    return Resized(in, std::max(1, int(std::lround(in.w * k))), std::max(1, int(std::lround(in.h * k))));
}

std::optional<Image> Decode(const PakRead& read, const Picture& p) {
    const Bytes b = Read(read, p.member);
    const std::size_t block = p.format == 1 ? 8 : 16, bw = (p.w + 3) / 4, bh = (p.h + 3) / 4;
    const std::size_t need = p.format == 0 ? std::size_t(p.w) * p.h * 4 : bw * bh * block;
    if (b.empty() || p.at + need > b.size()) return std::nullopt;
    Image out{int(p.w), int(p.h), Bytes(std::size_t(p.w) * p.h * 4)};
    if (p.format == 0) {
        for (std::size_t i = 0; i < need; i += 4) {
            const u8* s = &b[p.at + i];
            out.rgba[i] = s[2], out.rgba[i + 1] = s[1], out.rgba[i + 2] = s[0], out.rgba[i + 3] = s[3];
        }
        return out;
    }
    u8 t[64];
    alignas(8) u8 s[16];
    for (std::size_t y = 0; y < bh; ++y)
        for (std::size_t x = 0; x < bw; ++x) {
            std::memcpy(s, &b[p.at + (y * bw + x) * block], block);
            p.format == 1 ? bcdec_bc1(s, t, 16) : bcdec_bc3(s, t, 16);
            for (std::size_t j = 0; j < 4 && y * 4 + j < p.h; ++j)
                std::memcpy(&out.rgba[((y * 4 + j) * p.w + x * 4) * 4], t + j * 16, std::min<std::size_t>(4, p.w - x * 4) * 4);
        }
    return out;
}

// ---- lettering
/// One letter of a 16-column sheet: cut out, resized three times too large, outlined, then averaged down.
void AddLetter(Glyphs& glyphs, char font, std::string_view letter, const Image& sheet, int column, int row, double scale,
               int border, double tight) {
    constexpr int S = 3, kCellW = 64, kCellH = 80;
    const int left = column * kCellW, width = std::min(sheet.w - left, kCellW - (font == 'P' ? 1 : 0));
    // The sheet ends inside its last row.
    const auto alpha = [&](int x, int y) {
        return row * kCellH + y < sheet.h ? sheet.rgba[(std::size_t(row * kCellH + y) * sheet.w + left + x) * 4 + 3] : u8(0);
    };
    int x0 = width, x1 = 0;
    for (int y = 0; y < kCellH; ++y)
        for (int x = 0; x < width; ++x)
            if (alpha(x, y) > 24) x0 = std::min(x0, x), x1 = std::max(x1, x + 1);
    if (x1 <= x0) return;
    Bytes cut;
    for (int y = 0; y < kCellH; ++y)
        for (int x = x0; x < x1; ++x) cut.push_back(alpha(x, y));
    const int w = std::max(1, int(std::nearbyint((x1 - x0) * scale))), h = int(std::nearbyint(kCellH * scale)),
              margin = border + 1;
    const int cw = (w + 2 * margin) * S, ch = h * S;
    const Bytes big = Resize(cut, x1 - x0, kCellH, 1, w * S, ch);
    Bytes fill(std::size_t(cw) * ch), outline;
    for (int y = 0; y < ch; ++y)
        std::memcpy(&fill[std::size_t(y) * cw + margin * S], &big[std::size_t(y) * w * S], std::size_t(w) * S);
    outline = fill;
    // The outline is the largest value within a disc. Each row of the disc is a run of 2 * reach + 1 points: runs grow one step
    // at a time.
    Bytes run = fill;
    const int r = border * S;
    const auto grow = [&](Bytes& to, const Bytes& from, int dx, int dy) {
        for (int y = std::max(0, dy); y < std::min(ch, ch + dy); ++y) {
            u8* o = &to[std::size_t(y) * cw];
            const u8* f = &from[std::size_t(y - dy) * cw];
            for (int x = std::max(0, dx); x < std::min(cw, cw + dx); ++x) o[x] = std::max(o[x], f[x - dx]);
        }
    };
    for (int reach = 0; reach <= r; ++reach) {
        if (reach > 0) grow(run, fill, reach, 0), grow(run, fill, -reach, 0);
        for (int dy = -r; dy <= r; ++dy)
            if (reach * reach + dy * dy <= r * r && (reach + 1) * (reach + 1) + dy * dy > r * r) grow(outline, run, 0, dy);
    }
    Glyph g{w + 2 * margin, h, int(std::nearbyint(w + tight * scale)), false, {}};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < g.w; ++x)
            for (const Bytes* b : {&fill, &outline}) {
                int sum = 0;
                for (int j = 0; j < S; ++j)
                    for (int i = 0; i < S; ++i) sum += (*b)[std::size_t(y * S + j) * cw + x * S + i];
                g.pixels.push_back(u8(std::nearbyint(sum / 9.0)));
            }
    glyphs[std::string(1, font) + std::string(letter)] = std::move(g);
}

/// Letters of one sheet row, a space standing for a cell to skip.
void AddRow(Glyphs& glyphs, char font, const Image& sheet, int row, std::string_view letters, double scale, int border,
            double tight) {
    int column = 0;
    for (std::size_t i = 0; i < letters.size(); ++column) {
        const u8 c = u8(letters[i]);
        const std::size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : 3;
        if (c != ' ') AddLetter(glyphs, font, letters.substr(i, n), sheet, column, row, scale, border, tight);
        i += n;
    }
}

Glyph AsGlyph(Image image) {
    return {image.w, image.h, image.w, true, std::move(image.rgba)};
}

const Numbered* Find(const Numbered* first, const Numbered* last, int number) {
    const auto i = std::find_if(first, last, [&](const Numbered& n) { return n.number == number; });
    return i == last ? nullptr : i;
}

// ---- texts
/// An Unreal string at p, as UTF-8; p moves past it.
std::string String(const Bytes& b, std::size_t& p) {
    const auto n = At<std::int32_t>(b, p);
    p += 4;
    std::string s;
    if (n >= 0) {
        if (p + std::size_t(n) > b.size()) return p = b.size(), s;
        if (n > 0) s.assign(reinterpret_cast<const char*>(&b[p]), std::size_t(n) - 1);
        p += std::size_t(n);
        return s;
    }
    const std::size_t k = std::size_t(-std::int64_t(n));
    if (p + k * 2 > b.size()) return p = b.size(), s;
    for (std::size_t i = 0; i + 1 < k; ++i) {
        const u32 c = At<u16>(b, p + i * 2);  // the names have no character beyond the first plane
        if (c < 0x80)
            s += char(c);
        else if (c < 0x800)
            s += char(0xC0 | c >> 6), s += char(0x80 | (c & 63));
        else
            s += char(0xE0 | c >> 12), s += char(0x80 | (c >> 6 & 63)), s += char(0x80 | (c & 63));
    }
    p += k * 2;
    return s;
}

/// The texts of a .locres (version 3) for the wanted keys.
bool ReadTexts(const Bytes& b, std::unordered_map<std::string, std::string>& wanted) {
    if (b.size() < 33) return false;
    std::size_t q = std::size_t(At<u64>(b, 17));
    const u32 count = At<u32>(b, q);
    if (q >= b.size() || count > 1000000) return false;
    q += 4;
    std::vector<std::string> strings;
    strings.reserve(count);
    for (u32 i = 0; i < count && q < b.size(); ++i, q += 4) strings.push_back(String(b, q));
    std::size_t p = 33;
    for (u32 n = At<u32>(b, 29); n != 0 && p < b.size(); --n) {
        p += 4;
        String(b, p);
        u32 keys = At<u32>(b, p);
        p += 4;
        for (; keys != 0 && p < b.size(); --keys) {
            p += 4;
            const std::string key = String(b, p);
            const u32 at = At<u32>(b, p + 4);
            p += 8;
            if (const auto i = wanted.find(key); i != wanted.end() && at < strings.size()) i->second = strings[at];
        }
    }
    return true;
}

}  // namespace

bool LoadMap(const PakRead& read, RadarMap& map) {
    std::array<std::vector<s16>, kMaterials> parts;  // the game draws the colours in this order
    for (const Mesh& m : kMeshes) {
        const Bytes b = Read(read, m.member);
        if (b.empty() || m.vertices_at + std::size_t(m.vertices) * 12 > b.size() ||
            m.indices_at + std::size_t(m.indices) * (m.wide ? 4 : 2) > b.size())
            return false;
        for (u32 s = 0; s < m.sections; ++s) {
            const Section& section = kSections[m.first_section + s];
            if (section.material == 0) continue;  // the sea is the background
            for (u32 t = 0; t < section.triangles; ++t) {
                double x[3], y[3];
                for (u32 k = 0; k < 3; ++k) {
                    const std::size_t i = section.first + t * 3 + k,
                                      v = m.wide ? At<u32>(b, m.indices_at + i * 4) : At<u16>(b, m.indices_at + i * 2);
                    if (i >= m.indices || v >= m.vertices) return false;
                    x[k] = (At<float>(b, m.vertices_at + v * 12) + 278.508453) * kScaleX - 2737.049375;
                    y[k] = -((At<float>(b, m.vertices_at + v * 12 + 4) + 237.479584) * kScaleY - 2354.5409375);
                }
                if (std::fabs((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])) / 2 <= 0.05) continue;
                for (u32 k = 0; k < 3; ++k)
                    for (const double v : {x[k], y[k]})
                        parts[section.material].push_back(s16(std::clamp(std::nearbyint(v * 10), -32760.0, 32760.0)));
            }
        }
    }
    RadarMap out;
    for (std::size_t c = 0; c < parts.size(); ++c) {
        out.points.insert(out.points.end(), parts[c].begin(), parts[c].end());
        out.material.insert(out.material.end(), parts[c].size() / 6, u8(c));
    }
    ListTiles(out, 1280, out.levels[0]);
    ListTiles(out, 256, out.levels[1]);
    map = std::move(out);
    return true;
}

bool LoadLettering(const PakRead& read, Glyphs& glyphs) {
    const auto numbers = Decode(read, kFonts[0]), text = Decode(read, kFonts[1]), waypoint = Decode(read, kMarks[0]),
               wheel = Decode(read, kMarks[1]);
    if (!numbers || !text || !waypoint || !wheel) return false;
    // P: clock and money.
    AddRow(glyphs, 'P', *numbers, 9, "0123456789:", 1.0, 4, 5);
    AddLetter(glyphs, 'P', "$", *numbers, 13, 5, 1.0, 4, 5);
    // G and g: the district, large and small.
    constexpr std::string_view gothic[] = {" !\"    '    ,-.", "0123456789",       " ABCDEFGHIJKLMNO",
                                           "PQRSTUVWXYZ",      " abcdefghijklmno", "pqrstuvwxyz",
                                           "ÀÁÂÄÆÇÈÉÊËÌÍÎÏÒÓ", "ÔÖÙÚÛÜßàáâäæçèéê", "ëìíîïòóôöùúûüÑñ"};
    for (int row = 0; row < int(std::size(gothic)); ++row) {
        AddRow(glyphs, 'G', *text, row, gothic[row], 0.92, 3, 6);
        AddRow(glyphs, 'g', *text, row, gothic[row], 0.60, 2, 6);
    }
    // B: distance and messages. m: ammunition, under the weapon. E: the wanted star.
    AddRow(glyphs, 'B', *text, 0, " !   % '   +,-./", 0.62, 2, 7);
    constexpr std::string_view capitals[] = {"0123456789 ABCDE", "FGHIJKLMNOPQRSTU", "VWXYZÀÁÂÄÆÇÈÉÊËÌ", "ÍÎÏÒÓÔÖÙÚÛÜßÑ"};
    for (int row = 0; row < 4; ++row) AddRow(glyphs, 'B', *text, 9 + row, capitals[row], 0.62, 2, 7);
    AddRow(glyphs, 'm', *text, 9, "0123456789", 0.38, 2, 5);
    AddLetter(glyphs, 'm', "-", *text, 13, 0, 0.38, 2, 5);
    AddLetter(glyphs, 'E', "*", *text, 13, 3, 0.80, 3, 0);
    glyphs["waypoint"] = AsGlyph(Fitted(*waypoint, 44));
    glyphs["wheel"] = AsGlyph(Fitted(Trimmed(*wheel), 34));
    return true;
}

bool LoadWeapon(const PakRead& read, int weapon, Glyph& out) {
    const Numbered* n = Find(std::begin(kWeapons), std::end(kWeapons), weapon);
    if (!n) return false;
    const auto image = Decode(read, n->picture);
    if (!image) return false;
    out = AsGlyph(Fitted(Trimmed(*image), 86));
    return true;
}

bool LoadBlip(const PakRead& read, int blip, Image& out) {
    const Numbered* n = Find(std::begin(kBlips), std::end(kBlips), blip);
    if (!n) return false;
    const auto image = Decode(read, n->picture);
    if (!image) return false;
    out = Resized(*image, 56, 56);
    return true;
}

bool LoadDistricts(const PakRead& read, std::vector<District>& out) {
    const Bytes b = Read(read, kZones);
    if (b.empty()) return false;
    std::string_view text(reinterpret_cast<const char*>(b.data()), b.size());
    while (!text.empty()) {
        const std::size_t end = std::min(text.find('\n'), text.size());
        std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        std::vector<std::string> f;  // name, type, x0, y0, z0, x1, y1, z1, island, text key
        for (std::size_t p = 0; p != line.npos;) {
            const std::size_t q = line.find(',', p);
            std::string s(line.substr(p, q == line.npos ? q : q - p));
            s.erase(0, std::min(s.find_first_not_of(" \t\r"), s.size()));
            s.erase(s.find_last_not_of(" \t\r") + 1);
            f.push_back(std::move(s));
            p = q == line.npos ? q : q + 1;
        }
        if (f.size() < 10) continue;
        const auto number = [&](int i) { return std::strtof(f[std::size_t(i)].c_str(), nullptr); };
        out.push_back({number(2), number(3), number(5), number(6), f[9]});
    }
    // A few zones have no name on screen.
    std::unordered_map<std::string, std::string> english;
    for (const District& d : out) english[d.key];
    if (!ReadTexts(Read(read, kLanguages[0].member), english)) return false;
    std::erase_if(out, [&](const District& d) { return english[d.key].empty(); });
    return !out.empty();
}

bool LoadNames(const PakRead& read, std::string_view locale, const std::vector<District>& districts,
               std::vector<std::string>& out) {
    // The console's locale ("fr", "fr-CA", "es-419", "pt"...) to one of the game's: the same, then the same language.
    const Language* chosen = &kLanguages[0];
    const auto main = [](std::string_view s) { return s.substr(0, s.find('-')); };
    const std::string_view asked = locale == "es-419" ? "es-MX" : locale;
    for (const Language& l : kLanguages)
        if (l.locale == asked) chosen = &l;
    if (chosen->locale != asked)
        for (const Language& l : kLanguages)
            if (main(l.locale) == main(asked)) {
                chosen = &l;
                break;
            }
    std::unordered_map<std::string, std::string> english, local;
    for (const District& d : districts) english[d.key], local[d.key];
    if (!ReadTexts(Read(read, kLanguages[0].member), english)) return false;
    if (chosen != &kLanguages[0] && !ReadTexts(Read(read, chosen->member), local)) return false;
    out.clear();
    for (const District& d : districts) {
        std::string s = local[d.key].empty() ? english[d.key] : local[d.key];
        s.erase(0, std::min(s.find_first_not_of('"'), s.size()));
        s.erase(s.find_last_not_of('"') + 1);
        out.push_back(std::move(s));
    }
    return true;
}

}  // namespace gta_sa
