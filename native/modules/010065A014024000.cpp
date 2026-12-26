// SPDX-License-Identifier: GPL-3.0-or-later
// Grand Theft Auto: San Andreas - The Definitive Edition 1.0.8 (010065A014024000): live radar map with the game's own GPS route,
// and a status strip. The map is drawn here, tile by tile, at the exact scale of the screen, from the triangles of the game's
// radar. Every picture, letter, name and shape comes from the player's own pak (gta_sa_assets); the package holds none. The
// addresses are those of main b898981d... only: supports_build refuses any other build. Writes to the game: the map waypoint, set
// or removed the way the game does it.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "gta_sa_assets.h"

namespace {
using gta_sa::Glyph;
using namespace dsmod_sdk::int_types;
using Host = EdenDsmodHostApi;

constexpr u64 kTitle = 0x010065A014024000ULL;
constexpr std::string_view kBuild = "B898981D361D0201A88E084895209FE7";

namespace A {  // addresses, from the start of main
constexpr u64 kGame = 0x687cd08, kBlips = 0x6a83f58, kZones = 0x6a7cac4, kClock = 0x6a22218, kPlayer = 0x6a3ce28,
              kMoney = 0x6a3cf14, kMaxHealth = 0x6a3cfab, kMaxArmour = 0x6a3cfac;
constexpr u64 kPeds = 0x6a296c0, kVehicles = 0x6a296c8, kObjects = 0x6a296d8, kPickups = 0x69ab0e8;
constexpr u64 kRouteDelay = 0x62f1f68, kRouteState = 0x69aa728, kLocale = 0x7225870;
constexpr int kBlipCount = 250;
}  // namespace A

constexpr float kWorld = 3200.0f;                                       // the map spans -3200 to +3200 m
constexpr int kLarge = 1280, kSmall = 256;                              // tile sides in metres
constexpr std::array<double, 5> kWindows{387.5, 620, 992, 1590, 2540};  // metres shown across around CJ (the + and - buttons)
constexpr int kColours = 20;  // the game's 17 map colours, then the route's edge, the route, its end

struct Rgb {
    u8 r, g, b;
};
constexpr std::array<Rgb, kColours> kClear{{{121, 194, 243}, {121, 194, 243}, {140, 122, 82}, {105, 92, 58},  {74, 62, 36},
                                            {86, 74, 49},    {203, 197, 120}, {35, 79, 59},   {88, 129, 80},  {151, 151, 151},
                                            {115, 115, 115}, {0, 0, 0},       {35, 79, 59},   {86, 86, 86},   {108, 45, 49},
                                            {255, 255, 255}, {194, 194, 194}, {58, 38, 0},    {246, 190, 40}, {255, 255, 255}}};
// the same under the veil of districts not discovered yet, as on the game's own map
constexpr std::array<Rgb, kColours> kVeiled{{{31, 56, 63}, {31, 56, 63}, {48, 51, 35}, {41, 45, 30},   {34, 38, 22},
                                             {38, 42, 28}, {61, 64, 42}, {28, 42, 28}, {42, 50, 34},   {50, 53, 46},
                                             {42, 50, 42}, {13, 28, 13}, {28, 42, 28}, {38, 46, 38},   {38, 37, 24},
                                             {73, 75, 71}, {60, 62, 55}, {30, 20, 0},  {246, 190, 40}, {255, 255, 255}}};

struct Point {
    float x, y;
};
struct Segment {
    float x0, y0, x1, y1;
};

// ------------------------------------------------------------------------------------------------ the map
// Antialiased drawing: 4 x 4 samples per pixel, one byte (a colour number) per sample, in bands of 32 rows.
class Canvas {
public:
    static constexpr int S = 4, kBand = 32;
    Canvas(int l, int h, float x_ouest, float y_nord, float ppm)
        : l_(l), h_(h), x0_(x_ouest), y0_(y_nord), k_(ppm * S), w_(l * S) {}
    void triangle(const s16* p, u8 c) {
        F f;
        f.c = c;
        for (int i = 0; i < 3; ++i) {
            f.p[2 * i] = (p[2 * i] * 0.1f - x0_) * k_;
            f.p[2 * i + 1] = (y0_ - p[2 * i + 1] * 0.1f) * k_;
        }
        add(f);
    }
    void line(const Segment& s, float half, u8 c) {  // half width in pixels, round ends
        const float r = half * S, ax = (s.x0 - x0_) * k_, ay = (y0_ - s.y0) * k_, bx = (s.x1 - x0_) * k_, by = (y0_ - s.y1) * k_;
        const float dx = bx - ax, dy = by - ay, d = std::sqrt(dx * dx + dy * dy);
        if (d > 0.01f) {
            const float nx = -dy / d * r, ny = dx / d * r;
            add({{ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny}, 0, 0, c});
            add({{ax + nx, ay + ny, bx - nx, by - ny, ax - nx, ay - ny}, 0, 0, c});
        }
        disc(ax, ay, r, c);
        disc(bx, by, r, c);
    }
    void render(const std::vector<u8>& zones, int zx, int zy, int zn, int zm,
                std::vector<u8>& image);  // discovered zones (zn x zm from zx, zy)
private:
    struct F {
        float p[6];
        float top, bottom;
        u8 c;
    };
    void disc(float x, float y, float r, u8 c) {
        constexpr int N = 14;
        for (int i = 1; i + 1 < N; ++i) {
            const auto pt = [&](int k) {
                const float a = float(k) * 6.2831853f / N;
                return Point{x + r * std::cos(a), y + r * std::sin(a)};
            };
            const Point a = pt(0), b = pt(i), d = pt(i + 1);
            add({{a.x, a.y, b.x, b.y, d.x, d.y}, 0, 0, c});
        }
    }
    void add(F f) {
        f.top = std::min({f.p[1], f.p[3], f.p[5]});
        f.bottom = std::max({f.p[1], f.p[3], f.p[5]});
        const float g = std::min({f.p[0], f.p[2], f.p[4]}), d = std::max({f.p[0], f.p[2], f.p[4]});
        if (f.bottom > 0 && f.top < float(h_ * S) && d > 0 && g < float(w_) && std::isfinite(g + d + f.top + f.bottom))
            shapes_.push_back(f);
    }
    void fill(const F& f, u8* t, int y0, int n) const {
        float ax = f.p[0], ay = f.p[1], bx = f.p[2], by = f.p[3], cx = f.p[4], cy = f.p[5];
        if (ay > by) std::swap(ax, bx), std::swap(ay, by);
        if (by > cy) std::swap(bx, cx), std::swap(by, cy);
        if (ay > by) std::swap(ax, bx), std::swap(ay, by);
        const int ys = std::max(y0, int(std::ceil(ay - 0.5f))), ye = std::min(y0 + n, int(std::ceil(cy - 0.5f)));
        if (ys >= ye) return;
        const float ac = (cx - ax) / (cy - ay), ab = by > ay ? (bx - ax) / (by - ay) : 0.0f,
                    bc = cy > by ? (cx - bx) / (cy - by) : 0.0f, large = float(w_);
        for (int y = ys; y < ye; ++y) {
            const float yc = float(y) + 0.5f;
            float g = ax + (yc - ay) * ac, d = yc < by ? ax + (yc - ay) * ab : bx + (yc - by) * bc;
            if (g > d) std::swap(g, d);
            const int i0 = int(std::ceil(std::clamp(g, 0.0f, large) - 0.5f)),
                      i1 = std::min(w_, int(std::ceil(std::clamp(d, 0.0f, large) - 0.5f)));
            if (i1 > i0) std::memset(t + size_t(y - y0) * w_ + i0, f.c, size_t(i1 - i0));
        }
    }
    int l_, h_;
    float x0_, y0_, k_;
    int w_;
    std::vector<F> shapes_;
};

// How far the veil is lifted at a place: the zones' edges are soft, as on the game's map.
struct FogStep {
    int z;
    float f;
};
FogStep fogAt(float p) {
    constexpr float kSoft = 65.0f;
    const float q = p + 3000.0f;
    const int z = int(std::floor(q / 600.0f));
    const float r = q - 600.0f * float(z);
    if (r < kSoft) return {z - 1, 0.5f + r / (2 * kSoft)};
    if (r > 600.0f - kSoft) return {z, (r - (600.0f - kSoft)) / (2 * kSoft)};
    return {z, 0.0f};
}

void Canvas::render(const std::vector<u8>& zones, int zx, int zy, int zn, int zm, std::vector<u8>& image) {
    image.resize(size_t(l_) * h_ * 4);
    const bool all = std::all_of(zones.begin(), zones.end(), [](u8 v) { return v != 0; }) && !zones.empty(),
               none = std::none_of(zones.begin(), zones.end(), [](u8 v) { return v != 0; });
    const auto read = [&](int i, int j) {
        i -= zx;
        j -= zy;
        return i >= 0 && j >= 0 && i < zn && j < zm && zones[size_t(j) * zn + i] ? 1.0f : 0.0f;
    };
    std::vector<FogStep> cx(all || none ? 0 : l_);
    std::array<u16, 257> lift{};
    for (size_t i = 0; i < cx.size(); ++i) cx[i] = fogAt(x0_ + (float(i) + 0.5f) * S / k_);
    for (int i = 0; i <= 256; ++i) lift[i] = u16(std::lround(256.0f * (1.0f - std::pow(1.0f - float(i) / 256.0f, 1.7f))));
    std::vector<u8> t(size_t(w_) * kBand * S);
    for (int y0 = 0; y0 < h_; y0 += kBand) {
        const int n = std::min(kBand, h_ - y0);
        const float hb = float(y0 * S), bb = float((y0 + n) * S);
        std::memset(t.data(), 0, size_t(w_) * n * S);
        for (const F& f : shapes_)
            if (f.bottom > hb && f.top < bb) fill(f, t.data(), y0 * S, n * S);
        for (int y = 0; y < n; ++y) {
            u8* o = &image[size_t(y0 + y) * l_ * 4];
            const u8* r = &t[size_t(y) * S * w_];
            FogStep cy{};
            if (!cx.empty()) cy = fogAt(y0_ - (float(y0 + y) + 0.5f) * S / k_);
            for (int x = 0; x < l_; ++x, o += 4, r += S) {
                u32 a, b, c, d;
                std::memcpy(&a, r, 4);
                std::memcpy(&b, r + w_, 4);
                std::memcpy(&c, r + 2 * w_, 4);
                std::memcpy(&d, r + 3 * w_, 4);
                u32 m[3] = {}, s[3] = {};  // clear, veiled (sums of 16 samples)
                if (a == b && c == d && a == c && a == (a & 0xFF) * 0x01010101u) {
                    const Rgb k = kClear[a & 0xFF], v = kVeiled[a & 0xFF];
                    m[0] = k.r * 16u;
                    m[1] = k.g * 16u;
                    m[2] = k.b * 16u;
                    s[0] = v.r * 16u;
                    s[1] = v.g * 16u;
                    s[2] = v.b * 16u;
                } else {
                    for (u32 q : {a, b, c, d})
                        for (int i = 0; i < 4; ++i, q >>= 8) {
                            const Rgb k = kClear[q & 0xFF], v = kVeiled[q & 0xFF];
                            m[0] += k.r;
                            m[1] += k.g;
                            m[2] += k.b;
                            s[0] += v.r;
                            s[1] += v.g;
                            s[2] += v.b;
                        }
                }
                u32 g = all ? 256 : 0;
                if (!cx.empty()) {
                    const FogStep& e = cx[x];
                    const float h0 = read(e.z, cy.z) * (1 - e.f) + read(e.z + 1, cy.z) * e.f,
                                h1 = read(e.z, cy.z + 1) * (1 - e.f) + read(e.z + 1, cy.z + 1) * e.f;
                    g = lift[size_t(std::clamp(int(256.0f * (h0 * (1 - cy.f) + h1 * cy.f)), 0, 256))];
                }
                for (int i = 0; i < 3; ++i) o[i] = u8((m[i] * g + s[i] * (256 - g) + 2048) >> 12);
                o[3] = 255;
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------ lettering and strip
struct Strip {  // RGBA picture, premultiplied while it is composed
    int l, h;
    std::vector<float> p;
    Strip(int w, int g) : l(w), h(g), p(size_t(w) * g * 4) {}
    void put(int x, int y, float r, float v, float b, float a) {
        if (x < 0 || y < 0 || x >= l || y >= h || a <= 0) return;
        float* q = &p[(size_t(y) * l + x) * 4];
        const float k = 1 - a;
        q[0] = r * a + q[0] * k;
        q[1] = v * a + q[1] * k;
        q[2] = b * a + q[2] * k;
        q[3] = a + q[3] * k;
    }
    void box(float x0, float y0, float x1, float y1, Rgb c, float a = 1, float radius = 0) {
        for (int y = std::max(0, int(y0)); y < std::min(h, int(std::ceil(y1))); ++y)
            for (int x = std::max(0, int(x0)); x < std::min(l, int(std::ceil(x1))); ++x) {
                float k = 1;
                if (radius > 0) {
                    const float dx = std::max({x0 + radius - (x + .5f), (x + .5f) - (x1 - radius), 0.0f}),
                                dy = std::max({y0 + radius - (y + .5f), (y + .5f) - (y1 - radius), 0.0f});
                    k = std::clamp(radius - std::sqrt(dx * dx + dy * dy) + .5f, 0.0f, 1.0f);
                }
                put(x, y, c.r, c.g, c.b, a * k);
            }
    }
    void image(const Glyph& g, int x, int y, float a = 1) {
        for (int j = 0; j < g.h; ++j)
            for (int i = 0; i < g.w; ++i) {
                const u8* q = &g.pixels[(size_t(j) * g.w + i) * 4];
                put(x + i, y + j, q[0], q[1], q[2], q[3] / 255.0f * a);
            }
    }
    void letter(const Glyph& g, int x, int y, Rgb c, int pass) {
        for (int j = 0; j < g.h; ++j)
            for (int i = 0; i < g.w; ++i) {
                const u8* q = &g.pixels[(size_t(j) * g.w + i) * 2];
                if (pass)
                    put(x + i, y + j, 0, 0, 0, q[1] / 255.0f);
                else
                    put(x + i, y + j, c.r, c.g, c.b, q[0] / 255.0f);
            }
    }
    std::vector<u8> bytes() const {
        std::vector<u8> o(p.size());
        for (size_t i = 0; i < p.size(); i += 4) {
            const float a = p[i + 3];
            for (int k = 0; k < 3; ++k) o[i + k] = u8(std::clamp(a > 0 ? p[i + k] / a + .5f : 0.0f, 0.0f, 255.0f));
            o[i + 3] = u8(std::clamp(a * 255 + .5f, 0.0f, 255.0f));
        }
        return o;
    }
};
struct Lettering {
    gta_sa::Glyphs g;
    const Glyph* find(const std::string& n) const {
        const auto i = g.find(n);
        return i == g.end() ? nullptr : &i->second;
    }
    template <class Fn>
    void walk(char font, std::string_view t, Fn&& fn) const {
        const Glyph* ref = find(std::string(1, font) + (font == 'G' || font == 'g' ? "a" : "0"));
        const int space = ref ? ref->advance * (font == 'P' ? 1 : 3) / (font == 'P' ? 1 : 5) : 10;
        int x = 0;
        for (size_t i = 0; i < t.size();) {
            const u8 c = u8(t[i]);
            const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            const Glyph* q = find(std::string(1, font) + std::string(t.substr(i, n)));
            i += n;
            if (q) {
                fn(*q, x);
                x += q->advance;
            } else
                x += space;
        }
        fn(Glyph{}, x);
    }
    int width(char font, std::string_view t) const {
        int w = 0;
        walk(font, t, [&](const Glyph&, int x) { w = x; });
        return w;
    }
    void write(Strip& o, char font, std::string_view t, int x, int y, Rgb c) const {
        for (int pass : {1, 0})
            walk(font, t, [&](const Glyph& q, int dx) {
                if (!q.pixels.empty()) o.letter(q, x + dx, y, c, pass);
            });
    }
};

std::vector<std::string_view> split(std::string_view s, char c) {
    std::vector<std::string_view> r;
    for (size_t i = 0;;) {
        const size_t j = s.find(c, i);
        r.push_back(s.substr(i, j == s.npos ? s.npos : j - i));
        if (j == s.npos) return r;
        i = j + 1;
    }
}
int number(std::string_view s) {
    return int(std::strtol(std::string(s).c_str(), nullptr, 10));
}

// ------------------------------------------------------------------------------------------------ the companion
class Companion {
public:
    Companion() {
        for (int i = 0; i < 96; ++i) {
            const std::string b = "b" + std::to_string(i);
            names_[size_t(i)] = {b + ".x", b + ".y", b + ".s", b + ".t"};
            const std::string q = "q" + std::to_string(i);
            small_[size_t(i)] = {q + ".x", q + ".y", q + ".s", q + ".t"};
        }
    }

    void sample(const Host* h) {
        const u64 n = n_++;
        if (n % 3 == 0) readPosition(h);
        if (n % 6 == 0) readState(h);
        if (n % 9 == 0) readBlips(h);
        if (n % 24 == 0) readRoute(h);
        if (n % 60 == 0) readZones(h);
        if (request_.kind) apply(h);
        view(h);
        publish(h);
    }

    bool action(std::string_view a) {
        if (a == "closer") {
            if (window_ == 0) return false;
            --window_;
            return true;
        }
        if (a == "farther") {
            if (window_ + 1 >= kWindows.size()) return false;
            ++window_;
            return true;
        }
        if (a == "waypoint") {  // a long press sets the waypoint under the finger, or removes the one pressed
            if (!inGame_ || !view_.ok || !finger_.seen) return false;
            const float x = float(view_.cx + (finger_.x - (view_.x + view_.w / 2)) / view_.ppm),
                        y = float(view_.cy - (finger_.y - (view_.y + view_.h / 2)) / view_.ppm);
            const bool remove = waypoint_.seen && std::hypot(waypoint_.x - x, waypoint_.y - y) * view_.ppm < 44.0;
            if (!remove && (std::fabs(x) > 2990 || std::fabs(y) > 2990)) return false;
            request_ = {remove ? 2 : 1, x, y};
            return true;
        }
        return false;
    }

    // Runs on the asset worker, the only thread that decodes. ready_ publishes the map and the district boxes to the tick thread.
    bool image(const Host* h, std::string_view key, void* r, EdenDsmodImageSink sink) {
        if (!key.starts_with("module:")) return false;
        const auto c = split(key.substr(7), '/');
        std::vector<u8> px;
        int l = 0, t = 0;
        load(h);
        if (c[0] == "c" && c.size() == 7) {
            if (!tile(number(c[1]), number(c[2]), number(c[3]), number(c[4]), c[5], c[6], px, l)) return false;
            t = l;
        } else if (c[0] == "e" && c.size() == 4) {
            if (!whole(number(c[1]), c[2], c[3], px, l)) return false;
            t = l;
        } else if (c[0] == "i" && c.size() == 2) {
            gta_sa::Image i;
            if (!gta_sa::LoadBlip(reader(h), number(c[1]), i)) return false;
            px = std::move(i.rgba);
            l = i.w;
            t = i.h;
        } else if (c[0] == "h" && c.size() == 15) {
            prepare(h, number(c[2]), number(c[13]));
            px = strip(c);
            l = 1240;
            t = 120;
        } else if (c[0] == "d" && c.size() == 3) {
            px = routeChip(c[1], u32(std::strtoul(std::string(c[2]).c_str(), nullptr, 10)));
            l = 300;
            t = 64;
        } else {
            h->log(h->userdata, EDEN_DSMOD_LOG_WARNING, ("GTA SA: unknown image asked for: " + std::string(key)).c_str());
            return false;
        }
        sink(r, u32(l), u32(t), px.data(), px.size());
        return true;
    }

private:
    // ---- the player's files (asset worker)
    static gta_sa::PakRead reader(const Host* h) {
        return [h](u64 o, void* p, size_t n) {
            return h->read_romfs(h->userdata, "romfs:Gameface/Content/Paks/pakchunk0-Switch.pak", o, p, n) == n;
        };
    }
    void load(const Host* h) {
        if (ready_.load(std::memory_order_relaxed) || tried_ == attempt_.load())
            return;  // one try per attempt number; publish raises it
        tried_ = attempt_.load();
        const auto read = reader(h);
        const bool m = gta_sa::LoadMap(read, map_), e = m && gta_sa::LoadLettering(read, lettering_.g),
                   q = e && gta_sa::LoadDistricts(read, districts_);
        h->log(h->userdata, q ? EDEN_DSMOD_LOG_INFO : EDEN_DSMOD_LOG_WARNING,
               q    ? "GTA SA: map, lettering and districts read from the game"
               : !m ? "GTA SA: the radar map cannot be read from the game's pak"
               : !e ? "GTA SA: the lettering cannot be read from the game's pak"
                    : "GTA SA: the districts cannot be read from the game's pak");
        if (q)
            ready_.store(true, std::memory_order_release);
        else
            lettering_.g.clear(), districts_.clear();
    }
    void prepare(const Host* h, int weapon, int language) {  // what one strip needs beyond the common part
        if (!ready_) return;
        const std::string n = "weapon" + std::to_string(weapon);
        gta_sa::Glyph g;
        if (!lettering_.g.contains(n) && gta_sa::LoadWeapon(reader(h), weapon, g)) lettering_.g.emplace(n, std::move(g));
        if (language != namesOf_) {
            std::string l = "en";
            {
                std::scoped_lock v{mutex_};
                if (language > 0) l = locale_;
            }
            if (!gta_sa::LoadNames(reader(h), l, districts_, districtNames_))
                districtNames_.clear(), h->log(h->userdata, EDEN_DSMOD_LOG_WARNING, "GTA SA: the district names cannot be read");
            namesOf_ = language;
        }
    }

    template <class T>
    static bool get(const Host* h, u64 a, T& v) {
        return a && dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(*h, a, &v, sizeof v);
    }
    static bool block(const Host* h, u64 a, void* v, size_t n) {
        return a && dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(*h, a, v, n);
    }
    template <class T>
    static bool set(const Host* h, u64 a, T v) {
        return a && h->write_memory(h->userdata, a, &v, sizeof v);
    }

    // ---- reading the game
    void readPosition(const Host* h) {
        const u64 m = h->main_base;
        u64 g = 0, r = 0, p = 0;
        inGame_ = get(h, m + A::kGame, g) && get(h, g + 0x128, r) && r && get(h, m + A::kPlayer, p) && p;
        radar_ = inGame_ ? r : 0;
        player_ = inGame_ ? p : 0;
        if (!inGame_) return;
        float v[9];
        u8 inside = 0;
        if (!block(h, r + 0x428, v, sizeof v) || !get(h, r + 0x620, inside)) return;
        inside_ = inside == 1;
        const float x = v[0] / 100, y = -v[1] / 100;
        if (!inside_ && std::isfinite(x + y) && std::fabs(x) < 20000 && std::fabs(y) < 20000 && (x != 0 || y != 0)) {
            cj_ = {x, y};
            hasCj_ = true;
            if (std::isfinite(v[3] + v[4]) && std::fabs(v[3]) + std::fabs(v[4]) > 0.01f)
                heading_ = std::atan2(v[3], -v[4]) * 57.29578f;
        }
        float z = 0;
        Point q{};
        if (place(h, p, q, z)) cjZ_ = z;
    }
    static bool place(const Host* h, u64 e, Point& q, float& z) {  // where a character, vehicle or object is
        u64 matrix = 0;
        float v[3];
        if (!get(h, e + 0x18, matrix) || !block(h, matrix ? matrix + 0x30 : e + 8, v, sizeof v) ||
            !std::isfinite(v[0] + v[1] + v[2]))
            return false;
        q = {v[0], v[1]};
        z = v[2];
        return true;
    }
    static u64 entity(const Host* h, u64 pool, s32 handle,
                      u32 size) {  // the game's pools: the objects, then a check byte per slot
        u64 r = 0, o = 0, f = 0;
        u8 c = 0;
        const u32 i = u32(handle) >> 8;
        return handle >= 0 && get(h, h->main_base + pool, r) && get(h, r, o) && get(h, r + 8, f) && get(h, f + i, c) &&
                       c == u8(handle)
                   ? o + u64(i) * size
                   : 0;
    }
    void readState(const Host* h) {
        if (!inGame_) return;
        const u64 m = h->main_base, p = player_;
        u32 t[2] = {};
        if (!localeKnown_) {  // Unreal's copy of the console's locale, a UTF-16 string
            u16 u[12] = {};
            std::string l;
            if (block(h, m + A::kLocale, u, sizeof u))
                for (u16 c : u) {
                    if (!c) break;
                    if (c > 0x7E || c < 0x2D) {
                        l.clear();
                        break;
                    }
                    l += char(c);
                }
            if (l.size() >= 2 && l.size() < 11) {
                std::scoped_lock v{mutex_};
                locale_ = l;
                localeKnown_ = 1;
            }
        }
        float health[3] = {};
        u8 mp = 100, ma = 100;
        u64 w = 0;
        State e = state_;
        if (block(h, m + A::kClock, t, sizeof t) && t[0] < 24 && t[1] < 60) {
            e.h = int(t[0]);
            e.m = int(t[1]);
        }
        s32 a = 0;
        if (get(h, m + A::kMoney, a)) e.money = a;
        get(h, m + A::kMaxHealth, mp);
        get(h, m + A::kMaxArmour, ma);
        if (block(h, p + 0x76c, health, sizeof health) && std::isfinite(health[0] + health[2])) {
            e.health = std::clamp(int(std::ceil(health[0] * 100 / std::max<int>(mp, 1))), 0, 100);
            e.armour = std::clamp(int(std::ceil(health[2] * 100 / std::max<int>(ma, 1))), 0, 100);
        }
        u32 et = 0;
        if (get(h, m + A::kPlayer + 8, w) && get(h, w + 44, et) && et <= 6) e.stars = int(et);
        u8 place = 0;
        u32 weapon[4] = {};
        if (get(h, p + 0xa10, place) && place < 13 && block(h, p + 0x7f0 + u64(place) * 0x28, weapon, sizeof weapon) &&
            weapon[0] < 47) {
            e.weapon = int(weapon[0]);
            const bool usesAmmo = weapon[0] >= 16;
            e.clip = usesAmmo ? int(std::min(weapon[2], 9999u)) : 0;
            e.spare = usesAmmo ? int(std::min(weapon[3], 99999u)) - e.clip : 0;
            e.spare = std::max(0, e.spare);
        }
        u8 flags = 0;
        u64 v = 0;
        float pv_v = 0;
        e.vehicle = -1;
        if (get(h, p + 0x635, flags) && (flags & 1) && get(h, p + 0x7c8, v) && get(h, v + 0x79c, pv_v) && std::isfinite(pv_v))
            e.vehicle = std::clamp(int((pv_v - 250) / 7.5f), 0, 100);
        if (hasCj_ && ready_.load(std::memory_order_acquire)) {
            float s = 1e12f;
            e.district = -1;
            for (size_t i = 0; i < districts_.size(); ++i) {
                const auto& q = districts_[i];
                const float k = (q.x1 - q.x0) * (q.y1 - q.y0);
                if (cj_.x >= q.x0 && cj_.x <= q.x1 && cj_.y >= q.y0 && cj_.y <= q.y1 && k < s) {
                    s = k;
                    e.district = int(i);
                }
            }
        }
        state_ = e;
    }
    struct Blip {
        float x, y;
        std::string image;
        u32 tint;
        int order;
    };
    void readBlips(const Host* h) {
        blips_.clear();
        waypoint_.seen = false;
        if (!inGame_) return;
        std::vector<u8> t(size_t(A::kBlipCount) * 0x30);
        if (!block(h, h->main_base + A::kBlips, t.data(), t.size())) return;
        for (int i = 0; i < A::kBlipCount; ++i) {
            const u8* b = &t[size_t(i) * 0x30];
            const u16 d = dsmod_sdk::Le16(b + 0x29);
            const int kind = d >> 10 & 15, shown = d >> 8 & 3;
            const u8 icon = b[0x28];
            if (!(d & 2) || kind == 0) continue;
            float v[3];
            std::memcpy(v, b + 8, 12);
            Point q{v[0], v[1]};
            float z = v[2];
            const s32 handle = s32(dsmod_sdk::Le32(b + 4));
            if (d & 0x4000) {
                waypoint_ = {true, q.x, q.y};
            }
            if (shown < 2) continue;
            if (kind == 1 || kind == 2 || kind == 3) {
                u64 e = kind == 1   ? entity(h, A::kVehicles, handle, 0xdb8)
                        : kind == 2 ? entity(h, A::kPeds, handle, 0xb10)
                                    : entity(h, A::kObjects, handle, 0x248);
                if (kind == 2 && e) {
                    u8 flags = 0;
                    u64 a = 0;
                    if (get(h, e + 0x635, flags) && (flags & 1) && get(h, e + 0x7c8, a) && a) e = a;
                }
                if (!e || !place(h, e, q, z)) continue;
            } else if (kind == 7) {
                u8 o[0x24];
                if (handle == -1 || !block(h, h->main_base + A::kPickups + u64(u32(handle) & 0xFFFF) * 0x24, o, sizeof o) ||
                    dsmod_sdk::Le16(o + 30) != u32(handle) >> 16)
                    continue;
                q = {s16(dsmod_sdk::Le16(o + 20)) / 8.0f, s16(dsmod_sdk::Le16(o + 22)) / 8.0f};
                z = s16(dsmod_sdk::Le16(o + 24)) / 8.0f;
            } else if (kind != 4 && kind != 5)
                continue;
            if (!std::isfinite(q.x + q.y) || std::fabs(q.x) > 3200 || std::fabs(q.y) > 3200) continue;
            const bool nearby = d & 4;
            if (nearby && !discovered(q) && std::hypot(q.x - cj_.x, q.y - cj_.y) > 300)
                continue;  // shops show in discovered zones only
            const u32 c = dsmod_sdk::Le32(b);
            Blip r{q.x, q.y, {}, 0, 0};
            if (icon >= 5 && icon <= 65) {
                r.image = "module:i/" + std::to_string(icon);
                r.order = d & 0x4000 ? 4 : nearby ? (icon == 35 ? 1 : 0) : 2;
            } else {
                r.image = z - cjZ_ > 6 ? "file:img/above.png" : z - cjZ_ < -6 ? "file:img/below.png" : "file:img/level.png";
                r.tint = colour(c, d & 1, d & 8);
                r.order = 3;
            }
            blips_.push_back(std::move(r));
        }
        std::stable_sort(blips_.begin(), blips_.end(), [](const Blip& a, const Blip& b) { return a.order < b.order; });
        if (blips_.size() > names_.size()) blips_.erase(blips_.begin(), blips_.end() - s64(names_.size()));
    }
    static u32 colour(u32 c, bool bright, bool friendly) {  // the game's blip colours, slightly lighter for the small screen
        switch (c) {
            case 0:
            case 5:
                return bright ? 0xFFE0282E : 0xFF9A1A1E;
            case 1:
                return bright ? 0xFF5FB04E : 0xFF3C6E31;
            case 2:
            case 6:
                return bright ? 0xFFACCBF1 : 0xFF3A40E0;
            case 3:
                return bright ? 0xFFFFFFFF : 0xFFB4B4B4;
            case 4:
            case 8:
                return 0xFFF2CE67;
            case 7:
                return friendly ? 0xFF4A6CF0 : 0xFFE0282E;
            default:
                return 0xFF000000u | c >> 8;
        }
    }
    bool discovered(Point p) const {
        const int i = int((p.x + 3000) / 600), j = int((p.y + 3000) / 600);
        return i >= 0 && j >= 0 && i < 10 && j < 10 && zones_[size_t(j * 10 + i)] != 0;
    }
    void readZones(const Host* h) {
        std::array<u8, 100> z{};
        if (!inGame_ || !block(h, h->main_base + A::kZones, z.data(), z.size())) return;
        for (int i = 0; i < 10; ++i)
            for (int j = 0; j < 10; ++j)
                zones_[size_t(j * 10 + i)] = z[size_t(10 * i + 9 - j)] ? 1 : 0;  // rows from south to north
    }
    void readRoute(const Host* h) {
        std::vector<Point> t;
        u64 p = 0;
        u32 n = 0;
        if (inGame_ && get(h, radar_ + 0x5e8, p) && get(h, radar_ + 0x5f0, n) && n >= 2 &&
            n <= 4096) {  // from the goal to CJ, in centimetres; the game shortens the list as CJ advances
            std::vector<float> v(size_t(n) * 3);
            if (block(h, p, v.data(), v.size() * 4))
                for (u32 i = 0; i < n; ++i) {
                    const float x = v[i * 3] / 100, y = -v[i * 3 + 1] / 100;
                    if (!std::isfinite(x + y) || std::fabs(x) > 4000 || std::fabs(y) > 4000) {
                        t.clear();
                        break;
                    }
                    t.push_back({x, y});
                }
        }
        if (t.size() >= 2 && hasCj_ && std::hypot(t.back().x - cj_.x, t.back().y - cj_.y) < 400)
            t.push_back({std::round(cj_.x), std::round(cj_.y)});  // the game stops at the last junction: extended to CJ
        distance_ = 0;
        for (size_t i = 0; i + 1 < t.size(); ++i) distance_ += std::hypot(t[i].x - t[i + 1].x, t[i].y - t[i + 1].y);
        if (t.size() != route_.size() || (!t.empty() && std::memcmp(t.data(), route_.data(), t.size() * sizeof(Point)) != 0)) {
            route_ = std::move(t);
            ++routeId_;
        }
    }

    // ---- the waypoint, written as the game writes it (the same fields, the flags last)
    void apply(const Host* h) {
        const auto d = request_;
        request_ = {};
        if (!inGame_) return;
        const u64 t = h->main_base + A::kBlips;
        int freeSlot = -1, taken = -1;
        for (int i = 0; i < A::kBlipCount; ++i) {
            u16 f = 0;
            if (!get(h, t + u64(i) * 0x30 + 0x29, f)) return;
            if ((f & 0x4002) == 0x4002) {
                taken = i;
                break;
            }
            if (freeSlot < 0 && !(f & 2)) freeSlot = i;
        }
        const u64 b = t + u64(taken >= 0 ? taken : freeSlot) * 0x30;
        u16 f = 0, c = 0;
        if ((taken < 0 && (d.kind == 2 || freeSlot < 0)) || !get(h, b + 0x29, f) || !get(h, b + 0x14, c)) return;
        if (d.kind == 2) {
            set<u16>(h, b + 0x29, u16((f & 0x8000) | 1));
            set<u8>(h, b + 0x28, 0);
            set<float>(h, b + 0x18, 1.0f);
            set<u16>(h, b + 0x1c, 1);
            set<u64>(h, b + 0x20, 0);
        } else {
            const float p[3] = {d.x, d.y, 20.0f};
            h->write_memory(h->userdata, b + 8, p, sizeof p);
            if (taken < 0) {
                set<u32>(h, b, 7);
                set<u32>(h, b + 4, 0);
                set<u16>(h, b + 0x14, c >= 0xFFFE ? 1 : u16(c + 1));
                set<float>(h, b + 0x18, 1.0f);
                set<u16>(h, b + 0x1c, 5);
                set<u64>(h, b + 0x20, 0);
                set<u8>(h, b + 0x28, 0x40);
                set<u16>(h, b + 0x29, u16((f & 0x8000) | 0x5303));
            }
        }
        set<float>(h, h->main_base + A::kRouteDelay, 350.0f);
        set<u64>(h, h->main_base + A::kRouteState, 0);
        set<u32>(h, h->main_base + A::kRouteState + 8, 0);
        set<u8>(h, h->main_base + A::kRouteState + 12, 0);  // the game computes the route again
        readBlips(h);
    }

    // ---- which tiles to show, and at what scale
    void view(const Host* h) {
        const auto f = [&](const char* n) { return h->get_f64(h->userdata, n, NAN); };
        View v{f("@map_view_cx:sa"), f("@map_view_cy:sa"), f("@map_view_ppw:sa"), f("@map_view_x:sa"),
               f("@map_view_y:sa"),  f("@map_view_w:sa"),  f("@map_view_h:sa"),   false};
        v.ok = std::isfinite(v.cx + v.cy + v.ppm + v.x + v.y + v.w + v.h) && v.ppm > 0.01 && v.w > 0;
        if (!v.ok) v = {cj_.x, cj_.y, 2.0, 0, 120, 1240, 960, false};
        const double dx = f("@view_touch_x:map"), dy = f("@view_touch_y:map");
        if (std::isfinite(dx + dy)) finger_ = {true, dx, dy};
        // The pictures follow the zoom once it stops; during the gesture the existing ones are kept.
        if (std::fabs(v.ppm - view_.ppm) > 1e-4 * v.ppm)
            still_ = 0;
        else if (still_ < 1000)
            ++still_;
        const int before = level_;
        const double p = v.ppm;
        level_ = p < (level_ == 0 ? 0.30 : 0.27) ? 0 : p < (level_ == 2 ? 0.75 : 0.85) ? 1 : 2;
        if (still_ == 6 || scale_ == 0 || level_ != before || p > scale_ * 1.8 || p < scale_ * 0.55) scale_ = p;
        view_ = v;
    }
    std::string veil(float x0, float y0, float x1, float y1) const {  // the discovered zones around a tile, as 0 and 1
        const int i0 = int(std::floor((x0 - 66 + 3000) / 600)), i1 = int(std::floor((x1 + 66 + 3000) / 600)),
                  j0 = int(std::floor((y0 - 66 + 3000) / 600)), j1 = int(std::floor((y1 + 66 + 3000) / 600));
        std::string s;
        bool u = false, z = false;
        for (int j = j0; j <= j1; ++j)
            for (int i = i0; i <= i1; ++i) {
                const bool c = i >= 0 && j >= 0 && i < 10 && j < 10 && zones_[size_t(j * 10 + i)];
                s += c ? '1' : '0';
                (c ? u : z) = true;
            }
        return !u ? "0" : !z ? "1" : s;
    }
    std::string routePart(float x0, float y0, float x1,
                          float y1) {  // the part of the route that crosses a tile: its hash, its points kept for the drawing
        std::vector<Segment> s;
        const float g = 16;
        for (size_t i = 0; i + 1 < route_.size(); ++i) {
            const Point a = route_[i], b = route_[i + 1];
            if (std::max(a.x, b.x) > x0 - g && std::min(a.x, b.x) < x1 + g && std::max(a.y, b.y) > y0 - g &&
                std::min(a.y, b.y) < y1 + g)
                s.push_back({a.x, a.y, b.x, b.y});
        }
        if (s.empty()) return "0";
        const u64 k = dsmod_sdk::Fnv1a64(reinterpret_cast<const u8*>(s.data()), s.size() * sizeof(Segment));
        char t[24];
        std::snprintf(t, sizeof t, "%016llx", static_cast<unsigned long long>(k));
        std::scoped_lock v{mutex_};
        if (routeParts_.emplace(t, std::move(s)).second) {
            partOrder_.push_back(t);
            if (partOrder_.size() > 400) {
                routeParts_.erase(partOrder_.front());
                partOrder_.pop_front();
            }
        }
        return t;
    }
    void tiles() {
        const double w = view_.w / view_.ppm / 2, t = view_.h / view_.ppm / 2;
        Keys c{level_, 0, 0, 0, 0, scale_, routeId_, zones_};
        const int side = level_ == 1 ? kLarge : kSmall, n = int(2 * kWorld) / side;
        if (level_) {
            const auto k = [&](double v) { return std::clamp(int(std::floor((v + kWorld) / side)), 0, n - 1); };
            c.i0 = k(view_.cx - w);
            c.i1 = k(view_.cx + w);
            c.j0 = k(view_.cy - t);
            c.j1 = k(view_.cy + t);
        }
        if (c == keys_ && !visible_.empty()) return;
        keys_ = c;
        visible_.clear();
        char b[96];
        if (!level_ || base_.empty()) {  // the whole map, also the backdrop of the tiles
            const int px = std::clamp(int(std::lround(2 * kWorld * (level_ ? 0.17 : scale_))), 960, 1960);
            std::string z;
            for (u8 v : zones_) z += v ? '1' : '0';
            base_ =
                "module:e/" + std::to_string(px) + "/" + z + "/" + (level_ ? "0" : routePart(-kWorld, -kWorld, kWorld, kWorld));
            baseZones_ = zones_;
        } else if (baseZones_ != zones_) {
            base_.clear();
            keys_.level = -1;
            return tilesAgain();
        }
        listTiles(side, n, b, sizeof b);
    }
    void tilesAgain() { tiles(); }
    void listTiles(int side, int n, char* b, size_t nb) {
        if (!level_) {
            visible_.push_back({"", ""});
            return;
        }
        const int px = std::clamp(int(std::lround(side * scale_)), 32, 1400);
        for (int j = keys_.j0; j <= keys_.j1; ++j)
            for (int i = keys_.i0; i <= keys_.i1; ++i) {
                const float x0 = float(i * side) - kWorld, y0 = float(j * side) - kWorld, x1 = x0 + side, y1 = y0 + side;
                std::snprintf(b, nb, "module:c/%d/%d/%d/%d/", level_, i, j, px);
                std::string name = (level_ == 1 ? "g" : "p") + std::to_string(j * n + i);
                visible_.push_back({std::move(name), b + veil(x0, y0, x1, y1) + "/" + routePart(x0, y0, x1, y1)});
            }
    }

    // ---- what the page shows
    void publish(const Host* h) {
        void* u = h->userdata;
        tiles();
        const bool ready = ready_.load(std::memory_order_acquire);
        if (!ready && ++waited_ % 180 == 0 && attempt_ < 20)
            ++attempt_;  // the game's files may not be ready yet: again every three seconds
        h->publish_text(u, "map.base", ready ? base_.c_str() : "");
        if (ready)
            for (const auto& [name, key] : visible_)
                if (!name.empty()) h->publish_text(u, name.c_str(), key.c_str());
        h->publish_i64(u, "playing", inGame_ && hasCj_);
        h->publish_i64(u, "view.whole", level_ == 0);
        h->publish_i64(u, "gps.active", inGame_ && route_.size() >= 2);
        const double l = kWindows[window_] / 2, t = l * 960 / 1240;
        h->publish_f64(u, "view.x0", cj_.x - l);
        h->publish_f64(u, "view.y0", cj_.y - t);
        h->publish_f64(u, "view.x1", cj_.x + l);
        h->publish_f64(u, "view.y1", cj_.y + t);
        // The runtime redraws the map only when a value it reads changes, and rounds positions to 4 m: this key (a picture never
        // shown) changes with every pixel moved.
        const double k = view_.ok ? view_.ppm : 1240 / kWindows[window_];
        char v[96];
        std::snprintf(v, sizeof v, "module:v/%zu/%lld/%lld/%d", window_, std::llround(cj_.x * k), std::llround(cj_.y * k),
                      int(std::lround(heading_ / 3)));
        h->publish_text(u, "view.key", v);
        if (hasCj_) {
            h->publish_f64(u, "cj.x", cj_.x);
            h->publish_f64(u, "cj.y", cj_.y);
            h->publish_f64(u, "cj.heading", std::round(heading_ / 3) * 3);
        }
        for (size_t i = 0; i < blips_.size(); ++i) {
            const auto& r = blips_[i];
            const auto& n = (level_ == 0 && r.order < 3 ? small_ : names_)[i];
            h->publish_f64(u, n[0].c_str(), r.x);
            h->publish_f64(u, n[1].c_str(), r.y);
            h->publish_text(u, n[2].c_str(), r.image.c_str());
            if (r.tint) h->publish_i64(u, n[3].c_str(), s64(r.tint));
        }
        const State& e = state_;
        char b[256];
        std::snprintf(b, sizeof b, "module:h/%d/%d/%d/%d/%d/%d/%d/%02d/%02d/%d/%d/%d/%d/%d", inGame_ && hasCj_, e.weapon, e.clip,
                      e.spare, e.health, e.armour, e.stars, e.h, e.m, e.money, e.vehicle, e.district, localeKnown_,
                      ready ? 0 : 1 + attempt_.load());
        h->publish_text(u, "hud.image", b);
        u32 goal = 0;
        if (!route_.empty()) {
            float m = 120;
            for (const auto& r : blips_) {
                const float k = std::hypot(r.x - route_[0].x, r.y - route_[0].y);
                if (k < m) m = k, goal = r.tint;
            }
        }
        const int d = int(distance_);
        if (d >= 1000)
            std::snprintf(b, sizeof b, "module:d/%d.%d KM/%u", d / 1000, d % 1000 / 100, goal);
        else
            std::snprintf(b, sizeof b, "module:d/%d M/%u", d / 10 * 10, goal);
        h->publish_text(u, "gps.image", b);
    }

    // ---- pictures (asset worker: fixed data only, and the route parts under the lock)
    std::vector<Segment> routeOf(std::string_view k) {
        if (k == "0") return {};
        std::scoped_lock v{mutex_};
        const auto i = routeParts_.find(std::string(k));
        return i == routeParts_.end() ? std::vector<Segment>{} : i->second;
    }
    void paintRoute(Canvas& d, const std::vector<Segment>& s, float ppm) const {
        const float half = std::clamp(3.4f * ppm, 3.2f, 10.0f);
        for (const auto& q : s) d.line(q, half + 2.2f, 17);
        for (const auto& q : s) d.line(q, half, 18);
    }
    bool tile(int level, int i, int j, int px, std::string_view z, std::string_view k, std::vector<u8>& o, int& l) {
        if (!ready_ || level < 1 || level > 2 || px < 16 || px > 1400) return false;
        const auto& v = map_.levels[size_t(level - 1)];
        if (i < 0 || j < 0 || i >= int(v.n) || j >= int(v.n)) return false;
        const float x0 = float(i * int(v.side)) - kWorld, y0 = float(j * int(v.side)) - kWorld, c = float(v.side),
                    ppm = float(px) / c;
        Canvas d(px, px, x0, y0 + c, ppm);
        for (u32 t = v.start[size_t(j) * v.n + i]; t < v.start[size_t(j) * v.n + i + 1]; ++t) {
            const u32 q = v.list[t];
            d.triangle(&map_.points[size_t(q) * 6], map_.material[q]);
        }
        paintRoute(d, routeOf(k), ppm);
        const int i0 = int(std::floor((x0 - 66 + 3000) / 600)), i1 = int(std::floor((x0 + c + 66 + 3000) / 600)),
                  j0 = int(std::floor((y0 - 66 + 3000) / 600)), j1 = int(std::floor((y0 + c + 66 + 3000) / 600)),
                  zn = i1 - i0 + 1, zm = j1 - j0 + 1;
        std::vector<u8> g(size_t(zn) * zm, z == "1");
        if (z.size() == g.size())
            for (size_t n = 0; n < g.size(); ++n) g[n] = z[n] == '1';
        d.render(g, i0, j0, zn, zm, o);
        l = px;
        return true;
    }
    bool whole(int px, std::string_view z, std::string_view k, std::vector<u8>& o, int& l) {
        if (!ready_ || px < 256 || px > 2000 || z.size() != 100) return false;
        const float ppm = float(px) / (2 * kWorld);
        Canvas d(px, px, -kWorld, kWorld, ppm);
        for (size_t t = 0; t < map_.material.size(); ++t) d.triangle(&map_.points[t * 6], map_.material[t]);
        paintRoute(d, routeOf(k), ppm);
        std::vector<u8> g(100);
        for (size_t n = 0; n < 100; ++n) g[n] = z[n] == '1';
        d.render(g, 0, 0, 10, 10, o);
        l = px;
        return true;
    }
    std::vector<u8> strip(const std::vector<std::string_view>& c) const {
        Strip t(1240, 120);
        t.box(0, 0, 1240, 120, {11, 13, 12});
        t.box(0, 118, 1240, 120, {70, 78, 72});
        if (!number(c[1])) {
            const char* m = "WAITING FOR THE GAME";
            lettering_.write(t, 'B', m, (1240 - lettering_.width('B', m)) / 2, 34, {235, 232, 238});
            return t.bytes();
        }
        const int weapon = number(c[2]), ch = number(c[3]), re = number(c[4]), health = number(c[5]), ar = number(c[6]),
                  et = number(c[7]), money = number(c[10]), ve = number(c[11]), qu = number(c[12]);
        if (const Glyph* g = lettering_.find("weapon" + std::to_string(weapon)); g) {
            t.box(12, 9, 112, 109, {235, 232, 238}, 1, 12);
            t.box(15, 12, 109, 106, {10, 11, 10}, 1, 9);
            t.image(*g, 12 + (100 - g->w) / 2, 9 + (100 - g->h) / 2);
        }
        if (weapon >= 16 && (ch || re) && ch + re < 9999) {
            const std::string m = weapon >= 22 && weapon <= 38 && weapon != 35 && weapon != 36
                                      ? std::to_string(re) + "-" + std::to_string(ch)
                                      : std::to_string(ch + re);
            lettering_.write(t, 'm', m, 62 - lettering_.width('m', m) / 2, 81, {235, 232, 238});
        }
        if (qu >= 0 && qu < int(districtNames_.size())) {
            const auto& n = districtNames_[size_t(qu)];
            const bool large = lettering_.width('G', n) <= 520;
            lettering_.write(t, large ? 'G' : 'g', n, 128, large ? 3 : 17, {172, 203, 241});
        }
        const auto bar = [&](float x, float y, float w, float h, int k, Rgb full, Rgb empty) {
            t.box(x, y, x + w, y + h, {0, 0, 0}, 1, 4);
            t.box(x + 3, y + 3, x + w - 3, y + h - 3, empty, 1, 2);
            if (k > 0) t.box(x + 3, y + 3, x + 3 + (w - 6) * float(k) / 100, y + h - 3, full, 1, 2);
        };
        bar(130, 82, 300, 24, health, {196, 30, 34}, {70, 10, 12});
        if (ar > 0) bar(442, 82, 190, 24, ar, {226, 226, 226}, {66, 66, 66});
        if (const Glyph* g = lettering_.find("E*"))
            for (int i = 0; i < 6; ++i) {
                const bool on = i < et;
                for (int p : {1, 0}) t.letter(*g, 660 + i * 50, 8, on ? Rgb{242, 200, 92} : Rgb{52, 56, 53}, p);
            }
        if (ve >= 0) {
            if (const Glyph* g = lettering_.find("wheel")) t.image(*g, 662, 77);
            bar(706, 82, 140, 24, ve, ve > 40 ? Rgb{150, 190, 160} : ve > 0 ? Rgb{236, 150, 44} : Rgb{196, 30, 34}, {44, 50, 46});
        }
        const std::string clock = std::string(c[8]) + ":" + std::string(c[9]);
        lettering_.write(t, 'P', clock, 1224 - lettering_.width('P', clock), -8, {255, 255, 255});
        char m[24];
        std::snprintf(m, sizeof m, money < 0 ? "-$%07lld" : "$%08lld", std::llabs(s64(money)));
        lettering_.write(t, 'P', m, 1224 - lettering_.width('P', m), 48, money < 0 ? Rgb{196, 30, 34} : Rgb{104, 172, 90});
        return t.bytes();
    }
    std::vector<u8> routeChip(std::string_view text, u32 goal) const {
        Strip t(300, 64);
        const int w = 70 + lettering_.width('B', text) + 18;
        t.box(0, 0, float(std::min(300, w)), 64, {11, 13, 12}, 0.86f, 32);
        if (goal) {
            t.box(19, 17, 49, 47, {0, 0, 0});
            t.box(23, 21, 45, 43, {u8(goal >> 16), u8(goal >> 8), u8(goal)});
        } else if (const Glyph* g = lettering_.find("waypoint"))
            t.image(*g, 12, 10);
        lettering_.write(t, 'B', text, 66, 6, {246, 206, 92});
        return t.bytes();
    }

    struct State {
        int h = 0, m = 0, money = 0, health = 100, armour = 0, stars = 0, weapon = 0, clip = 0, spare = 0, vehicle = -1,
            district = -1;
    };
    struct View {
        double cx, cy, ppm, x, y, w, h;
        bool ok;
    };
    struct Keys {
        int level = -1, i0 = 0, i1 = 0, j0 = 0, j1 = 0;
        double scale = 0;
        u64 route = 0;
        std::array<u8, 100> zones{};
        bool operator==(const Keys&) const = default;
    };
    gta_sa::RadarMap map_;
    Lettering lettering_;
    std::vector<gta_sa::District> districts_;
    std::vector<std::string> districtNames_;
    std::atomic<bool> ready_{false};
    std::atomic<int> attempt_{0};
    int tried_ = -1, namesOf_ = -1, localeKnown_ = 0, waited_ = 0;
    std::string locale_;
    std::array<std::array<std::string, 4>, 96> names_,
        small_;  // normal blips; small ones for shops and missions on the whole map
    u64 n_ = 0, radar_ = 0, player_ = 0, routeId_ = 0;
    bool inGame_ = false, inside_ = false, hasCj_ = false;
    Point cj_{2495, -1687};
    float cjZ_ = 0, heading_ = 0, distance_ = 0;
    State state_;
    std::vector<Blip> blips_;
    struct {
        bool seen;
        float x, y;
    } waypoint_{};
    std::vector<Point> route_;
    std::array<u8, 100> zones_{}, baseZones_{};
    View view_{0, 0, 2, 0, 0, 0, 0, false};
    struct {
        bool seen;
        double x, y;
    } finger_{};
    struct {
        int kind;
        float x, y;
    } request_{};
    int still_ = 0, level_ = 2;
    double scale_ = 0;
    size_t window_ = 1;
    Keys keys_;
    std::vector<std::pair<std::string, std::string>> visible_;
    std::string base_;
    std::mutex mutex_;
    std::unordered_map<std::string, std::vector<Segment>> routeParts_;
    std::deque<std::string> partOrder_;
};

// ------------------------------------------------------------------------------------------------ the C interface (no exception
// leaves it)
EdenDsmodBool supportsBuild(const char* v) {
    if (!v || std::strlen(v) < kBuild.size()) return EDEN_DSMOD_FALSE;
    for (size_t i = 0; i < kBuild.size(); ++i)
        if ((v[i] >= 'a' ? v[i] - 32 : v[i]) != kBuild[i]) return EDEN_DSMOD_FALSE;
    return EDEN_DSMOD_TRUE;
}
void* create(const Host* h, const char*) {
    if (!dsmod_sdk::HostAbiMatches(h)) return nullptr;
    try {
        return new Companion();
    } catch (...) {
        return nullptr;
    }
}
void destroy(void* c) {
    delete static_cast<Companion*>(c);
}
void sample(void* c, const Host* h) {
    try {
        static_cast<Companion*>(c)->sample(h);
    } catch (...) {
    }
}
void tick(void*, const Host*) {}
void configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool action(void* c, const char* a, int64_t) {
    try {
        return a && static_cast<Companion*>(c)->action(a);
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}
EdenDsmodBool image(void* c, const Host* h, const char* k, void* r, EdenDsmodImageSink p) {
    try {
        return k && p && static_cast<Companion*>(c)->image(h, k, r, p);
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi MODULE{
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    kTitle,
    "gta-san-andreas",
    EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN,
    supportsBuild,
    create,
    destroy,
    sample,
    tick};
const EdenDsmodModuleExtensions EXTENSIONS{
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, configure, action, image};
}  // namespace

DSMOD_SDK_EXPORT_MODULE(MODULE)
DSMOD_SDK_EXPORT_EXTENSIONS(EXTENSIONS)
