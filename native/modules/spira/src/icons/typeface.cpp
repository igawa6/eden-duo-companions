#include "typeface.h"

#include "archive.h"
#include "surface.h"

#include <algorithm>
#include <cstring>
#include <new>
#include <utility>

namespace spira::icons {
namespace {
using Byte = std::uint8_t;
using Pixel = std::uint32_t;
constexpr std::string_view marks = "%&()+,-./:!?;*=~\"'";
constexpr unsigned codes[] = {15, 16, 18, 19, 21, 22, 23, 24, 25, 26, 11, 31, 27, 20, 29, 13, 41, 936};
static_assert(marks.size() == sizeof(codes) / sizeof(codes[0]));
constexpr int count = 62 + marks.size(), space = count;
constexpr int max_height = 128, min_cap = 44;
constexpr int above = 50, below = 8, cell = 56;
constexpr int sheet_w = 512, sheet_h = 4096;
constexpr unsigned header = 3157, payload = sheet_w * sheet_h;

constexpr const char* paths[2][2] = {
    {"ffx_data/gamedata/ps3data/menu/base_ftc/nvn/font_0_0.dds.phyre",
     "ffx_data/gamedata/ps3data/menu/base_ftc/nvn/font_0_1.dds.phyre"},
    {"ffx-2_data/gamedata/ps3data/menu/base_ftc/nvn/font_0_0.dds.phyre",
     "ffx-2_data/gamedata/ps3data/menu/base_ftc/nvn/font_0_1.dds.phyre"}
};

unsigned le32(const Byte* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | unsigned(p[3]) << 24;
}

int index_of(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    if (c >= 'a' && c <= 'z') return c - 'a' + 36;
    const auto pos = marks.find(c);
    return pos == marks.npos ? -1 : 62 + int(pos);
}

// Map pixel centers into an isolated span, clamping both taps at its edges.
struct Tap { int first, last, weight; };
Tap tap(int pos, int src, int dst) {
    const int u = std::clamp((2 * pos + 1) * src * 128 / dst - 128, 0, (src - 1) * 256);
    return {u / 256, (u + 255) / 256, u % 256};
}

// The X menus and subtitles shade the ink vertically over the cap height.
// Keep other colors intact, e.g. low HP or dark ink on a light field menu.
Pixel ink(Pixel rgb, int row, int size, bool x2) {
    const bool gold = rgb == 0xffe492;
    if (!gold && rgb != 0xfffefa && rgb != 0xffffff) return rgb;
    const int t = std::clamp(row, 0, size);
    auto fade = [=](int a, int b) { return a - ((a - b) * t + size / 2) / size; };
    // Fitted to the neutral strokes in both the command list and subtitles.
    if (!gold) return 0x010101u * (x2 ? fade(230, 184) : fade(227, 183));
    return (fade(229, 224) << 16) | (fade(201, 157) << 8) | fade(66, 53);
}

void mix(Pixel& dst, Pixel rgb, int alpha) {
    Pixel out = 0xff000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        const int a = (rgb >> (16 - shift)) & 255, b = (dst >> shift) & 255;
        out |= ((a * alpha + b * (255 - alpha) + 127) / 255) << shift;
    }
    dst = out;
}
}  // namespace

void Typeface::clear() { *this = Typeface{}; }

bool Typeface::load(const EdenDsmodHostApi& host, bool x2) {
    if (x2 != sequel) clear();
    sequel = x2;
    if (glyphs) return true;
    if (missing || (host.get_i64 &&
        host.get_i64(host.userdata, x2 ? "__source:aoc" : "__source:romfs", -1) == 0))
        return false;

    Archive archive(host, x2 ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf");
    std::unique_ptr<Glyph[]> out(new(std::nothrow) Glyph[count]);
    if (!out) return false;

    // Paired pages alternate even and odd characters. On each page digits
    // start at cell 0 and the Latin alphabet at cell 104, nine cells per row.
    // The two games pack the rows at different heights. Use the baselines of
    // the number, punctuation and Latin rows to preserve descenders.
    constexpr int lines[2][7] = {{66, 139, 212, 870, 944, 1017, 1090},
                                 {65, 137, 208, 856, 927, 999, 1071}};
    for (int page = 0; page < 2; ++page) {
        auto file = archive.member((x2 ? 4487 : 2994) + page, paths[x2][page]);
        const Byte* p = file.bytes.get();
        if (!p || file.size != header + payload || std::memcmp(p, "RYHP", 4) ||
            le32(p + 80) != payload || std::memcmp(p + header - 42, "DXT5", 4) ||
            le32(p + header - 173) != sheet_w || le32(p + header - 169) != sheet_h) {
            missing = true;
            return false;
        }
        Surface surface(p + header, payload, sheet_w, sheet_h, Format::BC3, 16);
        for (int i = 0; i < count; ++i) {
            int code = i < 10 ? i : i < 62 ? 208 + i - 10 : codes[i - 62];
            // X has a separate apostrophe. X-2 reuses that location for a
            // different script. Its quotation mark has the same first stroke.
            const bool single = x2 && code == 936;
            if (single) code = 41;
            if (code % 2 != page) continue;
            const int slot = code / 2, row = slot / 9;
            const int x = slot % 9 * cell;
            const int line = code == 936 ? 3869 : lines[x2][row < 3 ? row : row - 8];
            const int y = line - above;
            auto& glyph = out[i];
            int left = cell, right = 0;
            for (int v = 0; v < above + below; ++v) {
                for (int u = 0; u < cell; ++u) {
                    const Byte a = single && u >= 10 ? 0 :
                        surface.pixel(x + u, sheet_h - 1 - y - v) >> 24;
                    glyph.alpha[v][u] = a;
                    if (a > 24) {
                        left = std::min(left, u);
                        right = std::max(right, u + 1);
                    }
                }
            }
            glyph.left = left;
            glyph.width = std::max(0, right - left);
        }
    }
    glyphs = std::move(out);
    return true;
}

// Store compact indices only for this call. Measurement, wrapping and
// painting must use the same advances even for a mix of ASCII and UTF-8.
struct Typeface::Run {
    Byte ids[512];
    int length = 0, units = 0, gaps = 0, cap = 0, space_width = 0;

    // At 1080p the 22-pixel menu caps and 28-pixel dialogue caps both leave
    // about 3.75 screen pixels between letters. Scale down for smaller text.
    int gap(int size) const { return std::min(15 * cap, 32 * size); }
    int pixels(int n) const { return (n + 2 * cap) / (4 * cap); }
    int width(int size) const { return pixels(units * 4 * size + gaps * gap(size)); }
};

bool Typeface::prepare(const EdenDsmodHostApi* host, bool x2, std::string_view text,
                       int cap_height, Run& run) {
    if (!host || !host->read_romfs || text.empty() || text.size() > sizeof(run.ids) ||
        cap_height <= 0 || cap_height > max_height) return false;
    while (!text.empty()) {
        const Byte c = text.front();
        text.remove_prefix(1);
        int id = c == ' ' ? space : index_of(c);
        if (c == 0xe2 && text.size() >= 2 && Byte(text[0]) == 0x80) {
            const Byte last = text[1];
            text.remove_prefix(2);
            if (last == 0x98 || last == 0x99) id = index_of('\'');
            if (last == 0x9c || last == 0x9d) id = index_of('"');
            if (last == 0xa6) {
                id = index_of('.');
                run.ids[run.length++] = Byte(id);
                run.ids[run.length++] = Byte(id);
            }
        }
        if (id < 0) return false;
        run.ids[run.length++] = Byte(id);
    }
    if (!load(*host, x2)) return false;
    run.cap = x2 ? min_cap : min_cap + 1;
    run.space_width = x2 ? 31 : 30;
    for (int i = 0; i < run.length; ++i) {
        const int id = run.ids[i];
        const int span = id == space ? run.space_width : glyphs[id].width;
        if (!span) return false;
        run.units += span;
        if (id != space && i + 1 < run.length) ++run.gaps;
    }
    return true;
}

int Typeface::measure(const EdenDsmodHostApi* host, bool x2, std::string_view text,
                      int cap_height) {
    Run run;
    return prepare(host, x2, text, cap_height, run) ? run.width(cap_height) : 0;
}

bool Typeface::draw(const EdenDsmodHostApi* host, bool x2, Pixel* rgba, int width, int height,
                    int x, int baseline, std::string_view text, int cap_height, int max_width,
                    Pixel rgb, int align, int opacity, bool shade) {
    if (!rgba || width <= 0 || width > 8192 || height <= 0 || height > 8192 ||
        max_width <= 0 || max_width > 8192 || align < 0 || align > 2 ||
        opacity <= 0 || opacity > 255 || x < -8192 || x > width + 8192 ||
        baseline < -128 || baseline > height + 256 ||
        text.size() > sizeof(Run::ids) || text.find_first_not_of(' ') == text.npos) return false;
    Run run;
    if (!prepare(host, x2, text, cap_height, run)) return false;

    int size = cap_height;
    if (run.width(size) > max_width) {
        int low = 0;
        while (size - low > 1) {
            const int middle = (size + low) / 2;
            if (run.width(middle) <= max_width) low = middle;
            else size = middle;
        }
        size = low;
    }
    if (!size || !run.width(size)) return false;
    const int start = x - run.width(size) * align / 2;
    const int top = baseline - run.pixels(above * 4 * size);
    const int rows = run.pixels((above + below) * 4 * size);
    bool painted = false;
    for (int shadow = shade ? 2 : 0; shadow >= 0; shadow -= 2) {
        int pen = 0;
        for (int k = 0; k < run.length; ++k) {
            const int id = run.ids[k];
            if (id == space) {
                pen += run.space_width * 4 * size;
                continue;
            }
            const auto& g = glyphs[id];
            const int end = run.pixels(pen + g.width * 4 * size);
            const int offset = std::min(run.pixels(pen), run.width(size) - 1);
            const int left = start + offset + shadow;
            const int cols = std::max(1, end - offset);
            pen += g.width * 4 * size + run.gap(size);
            Tap horizontal[(cell * max_height + min_cap - 1) / min_cap];
            for (int i = 0; i < cols; ++i) horizontal[i] = tap(i, g.width, cols);
            for (int j = 0; j < rows; ++j) {
                const int yy = top + j + shadow;
                const Pixel color = shadow ? 0x161616 : ink(rgb, top + j - baseline + size, size, x2);
                if (unsigned(yy) >= unsigned(height)) continue;
                const auto v = tap(j, above + below, rows);
                const auto* a = g.alpha[v.first] + g.left;
                const auto* b = g.alpha[v.last] + g.left;
                for (int i = std::max(0, -left); i < std::min(cols, width - left); ++i) {
                    const auto u = horizontal[i];
                    const int hi = a[u.first] * (256 - u.weight) + a[u.last] * u.weight;
                    const int lo = b[u.first] * (256 - u.weight) + b[u.last] * u.weight;
                    const int mask = (hi * (256 - v.weight) + lo * v.weight + 32768) >> 16;
                    const int alpha = (mask * opacity + 127) / 255;
                    if (!alpha) continue;
                    mix(rgba[yy * width + left + i], color, alpha);
                    painted = true;
                }
            }
        }
    }
    return painted;
}
}  // namespace spira::icons
