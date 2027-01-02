// SPDX-License-Identifier: GPL-3.0-or-later
#include "b3_assets.h"

#include <algorithm>
#include <cstring>

#include "bc_decoder.h"
#include "ooz.h"

namespace b3 {
namespace {
u32 R32(const Bytes& b, std::size_t o) { u32 v = 0; if (o + 4 <= b.size()) std::memcpy(&v, &b[o], 4); return v; }
u16 R16(const Bytes& b, std::size_t o) { u16 v = 0; if (o + 2 <= b.size()) std::memcpy(&v, &b[o], 2); return v; }
float RF(const Bytes& b, std::size_t o) { float v = 0; if (o + 4 <= b.size()) std::memcpy(&v, &b[o], 4); return v; }

u64 Hash(const u8* p, std::size_t n) { // FNV-1a over 8-byte words, then the tail
    u64 h = 0xcbf29ce484222325ull;
    for (; n >= 8; n -= 8, p += 8) { u64 v; std::memcpy(&v, p, 8); h = (h ^ v) * 0x100000001b3ull; h ^= h >> 29; }
    for (; n; --n, ++p) h = (h ^ *p) * 0x100000001b3ull;
    return h;
}

u32 Crc31(std::string_view s) { // CRC-32 with the top bit cleared: the engine hashes lower-case names
    u32 c = ~0u;
    for (unsigned char ch : s) { c ^= ch >= 'A' && ch <= 'Z' ? ch + 32 : ch; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c & 0x7fffffffu;
}

/// The Kraken decoder is not safe on hostile input, so only the exact 1.2.0 entries are decoded.
struct Pin { const char* name; u64 hash; };
constexpr Pin kPins[] = {
#include "b3_pins.inc"
};

struct Member { std::size_t off = 0, size = 0; };
Member Find(const Bytes& b, std::string_view want) { // DAT bundle member
    if (b.size() < 32 || std::memcmp(b.data(), "DAT\0", 4)) return {};
    const u32 n = R32(b, 4), po = R32(b, 8), no = R32(b, 16), so = R32(b, 20), nl = R32(b, no);
    if (n > 4096 || nl == 0 || nl > 256) return {};
    for (u32 i = 0; i < n; ++i) {
        const std::size_t p = no + 4 + std::size_t(i) * nl;
        if (p + nl > b.size()) return {};
        const char* s = reinterpret_cast<const char*>(&b[p]);
        if (std::string_view(s, strnlen(s, nl)) != want) continue;
        const Member m{R32(b, po + 4 * i), R32(b, so + 4 * i)};
        return m.off <= b.size() && m.size <= b.size() - m.off ? m : Member{};
    }
    return {};
}

bool BlockSize(u32 f, int& bw, int& bh) {
    if (f >= 0x87 && f <= 0x94) f -= 14; // sRGB variants
    static constexpr u8 t[14][2] = {{4,4},{5,4},{5,5},{6,5},{6,6},{8,5},{8,6},{8,8},{10,5},{10,6},{10,8},{10,10},{12,10},{12,12}};
    if (f >= 0x79 && f <= 0x86) { bw = t[f - 0x79][0]; bh = t[f - 0x79][1]; return true; }
    if (f == 0x44) { bw = bh = 4; return true; } // BC3
    return false;
}

struct UiName { const char *dat, *dtt, *base; };
constexpr UiName kUiNames[] = {
    {"ui/ui_core_us.dat", "ui/ui_core_us.dtt", "core"},
    {"ui/ui_hud_us.dat", "ui/ui_hud_us.dtt", "hud"},
    {"ui/ui_menu_us.dat", "ui/ui_menu_us.dtt", "menu"},
    {"ui/ui_title_us.dat", "ui/ui_title_us.dtt", "title"},
};
} // namespace

Bytes Assets::Entry(const char* archive, const char* name) {
    u8 h[32];
    if (read_(archive, 0, h, 32) != 32 || std::memcmp(h, "pkzl", 4)) { error_ = std::string("cannot open ") + archive; return {}; }
    u32 n, eo, nl;
    std::memcpy(&n, h + 16, 4); std::memcpy(&eo, h + 20, 4); std::memcpy(&nl, h + 24, 4);
    if (n > 100000 || nl > (8u << 20)) { error_ = "bad archive table"; return {}; }
    Bytes t(std::size_t(n) * 32 + nl + 1);
    if (read_(archive, eo, t.data(), t.size() - 1) != t.size() - 1) { error_ = "short archive table"; return {}; }
    const char* names = reinterpret_cast<const char*>(&t[std::size_t(n) * 32]);
    for (u32 i = 0; i < n; ++i) {
        const u8* e = &t[std::size_t(i) * 32];
        u32 no, co; u64 us, off, cs;
        std::memcpy(&no, e, 4); std::memcpy(&co, e + 4, 4); std::memcpy(&us, e + 8, 8); std::memcpy(&off, e + 16, 8); std::memcpy(&cs, e + 24, 8);
        if (no >= nl || co >= nl || std::strcmp(names + no, name)) continue;
        if (us > (64u << 20) || cs > (64u << 20)) { error_ = "entry too large"; return {}; }
        Bytes in(cs + 64);
        if (read_(archive, off, in.data(), cs) != cs) { error_ = std::string("short read of ") + name; return {}; }
        const u64 got = Hash(in.data(), cs);
        bool pinned = false;
        for (const Pin& p : kPins) pinned |= !std::strcmp(p.name, name) && p.hash == got;
        if (!pinned) { error_ = std::string(name) + " is not the 1.2.0 file"; return {}; }
        if (!std::strcmp(names + co, "None")) { in.resize(std::min<u64>(us, cs)); return in; }
        Bytes out(us + OOZ_SAFE_SPACE);
        if (ooz_decompress(in.data(), cs, out.data(), us) != int(us)) { error_ = std::string("cannot unpack ") + name; return {}; }
        out.resize(us);
        return out;
    }
    error_ = std::string(name) + " not found";
    return {};
}

bool Assets::LoadUi(int i, bool pixels) {
    Bundle& b = ui_[i];
    if (!b.tried) {
        b.tried = true;
        const Bytes d = Entry("ui_000.pkz", kUiNames[i].dat);
        if (d.empty()) return false;
        const std::string base = kUiNames[i].base;
        auto wta = [&](const std::string& name, std::vector<Tex>& out) {
            const Member m = Find(d, name);
            if (!m.size) return;
            const u32 n = R32(d, m.off + 8), oo = R32(d, m.off + 12), so = R32(d, m.off + 16), io = R32(d, m.off + 24), xo = R32(d, m.off + 28);
            for (u32 k = 0; k < n && k < 64; ++k) {
                const std::size_t x = m.off + xo + 56 * k;
                out.push_back({R32(d, x + 28), R32(d, x + 32), R32(d, x + 36), R32(d, x + 48) & 0xff,
                               R32(d, m.off + oo + 4 * k), R32(d, m.off + so + 4 * k), R32(d, m.off + io + 4 * k)});
            }
        };
        wta(base + ".wta", b.tex);
        wta("mess" + base + ".wta", b.mess);
        if (const Member m = Find(d, base + ".uvd"); m.size) {
            const u32 n = R32(d, m.off + 4), o = R32(d, m.off + 8);
            for (u32 k = 0; k < n && k < 4096; ++k) {
                const std::size_t p = m.off + o + 0x60 * std::size_t(k);
                if (p + 0x60 > d.size()) break;
                const char* s = reinterpret_cast<const char*>(&d[p]);
                b.sprites[std::string(s, strnlen(s, 64))] = {R32(d, p + 68), int(RF(d, p + 72)), int(RF(d, p + 76)), int(RF(d, p + 80)), int(RF(d, p + 84))};
            }
        }
        if (const Member m = Find(d, "mess" + base + ".mcd"); m.size) {
            const std::size_t o = m.off;
            const u32 so = R32(d, o + 8), sc = R32(d, o + 12), go = R32(d, o + 16), gc = R32(d, o + 20);
            const int tw = b.mess.empty() ? 0 : int(b.mess[0].w), th = b.mess.empty() ? 0 : int(b.mess[0].h);
            for (u32 k = 0; k < sc && k < 4096; ++k) {
                const u32 font = R16(d, o + so + 8 * k), ch = R16(d, o + so + 8 * k + 2), ix = R32(d, o + so + 8 * k + 4);
                if (ix >= gc) continue;
                const std::size_t g = o + go + 40 * std::size_t(ix);
                Glyph q;
                q.sheet = i;
                q.x = int(RF(d, g + 4) * tw + .5f); q.y = int(RF(d, g + 8) * th + .5f);
                q.w = int(RF(d, g + 12) * tw + .5f) - q.x; q.h = int(RF(d, g + 16) * th + .5f) - q.y;
                q.advance = int(RF(d, g + 20) + RF(d, g + 32)); // width + spacing
                b.glyphs[font << 16 | ch] = q;
            }
        }
        b.ok = !b.tex.empty() && !b.sprites.empty();
        ok_ |= b.ok;
    }
    if (!b.ok) return false;
    if (pixels && b.dtt.empty()) {
        b.dtt = Entry("ui_000.pkz", kUiNames[i].dtt);
        b.main_off = Find(b.dtt, std::string(kUiNames[i].base) + ".wtp").off;
        b.mess_off = Find(b.dtt, std::string("mess") + kUiNames[i].base + ".wtp").off;
    }
    return !pixels || !b.dtt.empty();
}

Image Assets::Region(const Bytes& data, std::size_t base, const Tex& t, int x, int y, int w, int h) {
    int bw, bh;
    if (!BlockSize(t.fmt, bw, bh) || w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > int(t.w) || y + h > int(t.h) || t.bhl > 5) return {};
    const int bx0 = x / bw, by0 = y / bh, nx = (x + w + bw - 1) / bw - bx0, ny = (y + h + bh - 1) / bh - by0;
    const u32 B = 1u << t.bhl, rows = ((t.h + bh - 1) / bh + 8 * B - 1) / (8 * B);
    u32 pitch = ((t.w + bw - 1) / bw * 16 + 63) / 64; // in 64-byte GOBs
    pitch = std::max<u32>(pitch, u32(t.size / (std::size_t(rows) * 512 * B))); // sparse textures are padded wider
    if (nx * bw > 2048 || ny * bh > 2048) return {};
    Bytes lin(std::size_t(nx) * ny * 16);
    for (int r = 0; r < ny; ++r) for (int c = 0; c < nx; ++c) { // Tegra block-linear, 16-byte blocks
        const u32 yy = by0 + r, xx = (bx0 + c) * 16;
        const std::size_t o = base + t.off + std::size_t(yy / (8 * B)) * pitch * 512 * B + std::size_t(xx / 64) * 512 * B +
            (yy % (8 * B)) / 8 * 512 + (xx % 64) / 32 * 256 + (yy % 8) / 2 * 64 + (xx % 32) / 16 * 32 + yy % 2 * 16;
        if (o + 16 <= data.size()) std::memcpy(&lin[(std::size_t(r) * nx + c) * 16], &data[o], 16);
    }
    Image full(nx * bw, ny * bh);
    if (t.fmt == 0x44) {
        for (int r = 0; r < ny; ++r) for (int c = 0; c < nx; ++c)
            bcn::DecodeBc3(&lin[(std::size_t(r) * nx + c) * 16], full.at(c * 4, r * 4), c * 4, r * 4, full.w, full.h);
    } else if (!astc_ || !astc_(full.w, full.h, bw, bh, lin.data(), lin.size(), full.px.data(), full.px.size())) {
        error_ = "texture decoder refused"; return {};
    }
    Image out(w, h);
    for (int r = 0; r < h; ++r) std::memcpy(out.at(0, r), full.at(x - bx0 * bw, y - by0 * bh + r), std::size_t(w) * 4);
    return out;
}

Image Assets::Sprite(std::string_view name) {
    int first = name.starts_with("hud") ? 1 : name.starts_with("menu") ? 2 : name.starts_with("title") || name.starts_with("b3_") ? 3 : 0;
    for (int k = 0; k < kUi; ++k) {
        const int i = (first + k) % kUi;
        if (!LoadUi(i, false)) continue;
        Bundle& b = ui_[i];
        const auto it = b.sprites.find(name);
        if (it == b.sprites.end()) { continue; }
        for (const Tex& t : b.tex) if (t.id == it->second.tex && LoadUi(i, true))
            return Region(b.dtt, b.main_off, t, it->second.x, it->second.y, it->second.w, it->second.h);
        return {};
    }
    return {};
}

Image Assets::GlyphImage(int font, char32_t c, int* advance) {
    for (int i = 0; i < 3; ++i) {
        if (!LoadUi(i, false) || ui_[i].mess.empty()) continue;
        const auto it = ui_[i].glyphs.find(u32(font) << 16 | u32(c));
        if (it == ui_[i].glyphs.end() || !LoadUi(i, true)) continue;
        const Glyph& g = it->second;
        if (advance) *advance = g.advance;
        return Region(ui_[i].dtt, ui_[i].mess_off, ui_[i].mess[0], g.x, g.y, g.w, g.h);
    }
    return {};
}

bool Assets::LoadFallback() {
    if (fb_.tried) return !fb_.dtt.empty();
    fb_.tried = true;
    const Bytes d = Entry("font_000.pkz", "font/font_02.dat");
    const Member f = Find(d, "font_02.ftb"), m = Find(d, "font_02.wta");
    if (!f.size || !m.size) return false;
    const u32 n = R16(d, f.off + 0x82), o = R32(d, f.off + 0x88);
    for (u32 i = 0; i < n; ++i) {
        const std::size_t p = f.off + o + 12 * std::size_t(i);
        const u16 c = R16(d, p);
        if (c < 0x250 || (c >= 0x2010 && c < 0x2040)) fb_.g[c] = {int(R16(d, p + 2)), R16(d, p + 8), R16(d, p + 10), R16(d, p + 4), R16(d, p + 6), 0};
    }
    const u32 k = R32(d, m.off + 8), oo = R32(d, m.off + 12), so = R32(d, m.off + 16), xo = R32(d, m.off + 28);
    for (u32 i = 0; i < k && i < 8; ++i) {
        const std::size_t x = m.off + xo + 56 * i;
        fb_.tex.push_back({R32(d, x + 28), R32(d, x + 32), R32(d, x + 36), R32(d, x + 48) & 0xff, R32(d, m.off + oo + 4 * i), R32(d, m.off + so + 4 * i), 0});
    }
    fb_.dtt = Entry("font_000.pkz", "font/font_02.dtt");
    fb_.off = Find(fb_.dtt, "font_02.wtp").off;
    return !fb_.dtt.empty();
}

Image Assets::FallbackGlyph(char32_t c) {
    if (!LoadFallback()) return {};
    const auto it = fb_.g.find(u16(c));
    if (it == fb_.g.end() || it->second.sheet < 0 || it->second.sheet >= int(fb_.tex.size())) return {};
    const Glyph& g = it->second;
    return Region(fb_.dtt, fb_.off, fb_.tex[g.sheet], g.x, g.y, g.w, g.h);
}

void Assets::LoadText() {
    text_tried_ = true;
    for (const char* name : {"Text/UI/core_name_USen.bin", "Text/UI/core_pln_USen.bin"}) {
        const Bytes b = Entry("Text_000.pkz", name);
        if (b.size() < 64 || std::memcmp(b.data(), "PTD\0", 4)) continue;
        const u8 key = u8(R32(b, 8));
        const std::size_t s = R32(b, 0x18), col = s + R32(b, s + 0x10), e = col + R32(b, col + 8);
        const u32 n = R32(b, col + 4);
        for (u32 i = 0; i < n && i < 20000; ++i) {
            const std::size_t p = e + 16 * std::size_t(i), o = p + R32(b, p + 4);
            const u32 z = R32(b, p + 12);
            if (o > b.size() || z > b.size() - o) continue;
            std::string t;
            int icon = 0;
            bool space = false;
            for (u32 k = 0; k + 1 < z; k += 2) {
                u32 c = u8(b[o + k] - key) | u32(u8(b[o + k + 1] - key)) << 8;
                if (!c) break;
                if (c == '[') { icon = 1; continue; } // [ICON:...] tags have no glyph here
                if (icon) { if (c == ']') icon = 0; continue; }
                if (c == '\r') continue;
                if (c == '\n' || c == ' ') { space = !t.empty(); continue; }
                if (c == 0x2019 || c == 0x2018) c = '\'';
                if (c == 0x201c || c == 0x201d) c = '"';
                if (c == 0x2013 || c == 0x2014) c = '-';
                if (space) { t += ' '; space = false; }
                if (c == 0x2026) { t += "..."; continue; }
                if (c > 0xFF) continue;
                if (c < 0x80) t += char(c);
                else if (c < 0x800) { t += char(0xC0 | c >> 6); t += char(0x80 | (c & 63)); }
                else { t += char(0xE0 | c >> 12); t += char(0x80 | (c >> 6 & 63)); t += char(0x80 | (c & 63)); }
            }
            text_[R32(b, p)] = std::move(t);
        }
    }
}

const std::string& Assets::Text(const std::string& label) {
    static const std::string none;
    if (!text_tried_) LoadText();
    const auto it = text_.find(Crc31(label));
    return it == text_.end() ? none : it->second;
}

void Assets::Trim() {
    for (Bundle& b : ui_) Bytes().swap(b.dtt);
    if (fb_.tried) { Bytes().swap(fb_.dtt); fb_.tried = false; fb_.g.clear(); fb_.tex.clear(); }
}
} // namespace b3
