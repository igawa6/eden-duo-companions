// The DAIMA maps start covered and open piece by piece, as on the game's own map. The game keeps the names of the
// opened pieces in the save (ATSaveGameArea +0x178); the pictures come from the player's own game files.
namespace fog {
struct Piece { int area; const char* name; const char* tex; int x, y, w, h, turn; };
#include "kk_fog_gen.inc"

// Area 81 is area 71 again, later in the story, with the same pieces.
inline int Kind(int area) { return area == 71 || area == 81 ? 71 : area == 85 ? 85 : 0; }

struct State {
    int kind = 0;
    bool open[128]{};             // by piece number of the area
    std::string bits;             // the same as hex digits; the paths stay drawn when everything is open
    std::map<game::U, int> names; // FName -> 1000 * area + piece, -1 for something else
    std::string under, now;       // picture keys: the one that is up, and the newest
    std::mutex mu; std::string loaded;

    void Read(const game::Mem& m, game::U save, int area) {
        kind = 0; bits.clear();
        const int want = Kind(area);
        if (!want || !game::Mem::Heap(save)) return;
        const game::U list = m.P(save + 0xc5850 + 0x178);
        const unsigned n = m.D(save + 0xc5850 + 0x180);
        if (n > 512 || (n && !game::Mem::Heap(list))) return;
        std::vector<game::U> ids(n);
        if (n && !m.h->read_memory(m.h->userdata, list, ids.data(), n * 8)) return;
        std::fill(std::begin(open), std::end(open), false);
        for (game::U id : ids) {
            auto at = names.find(id);
            if (at == names.end()) {
                std::string s = m.Name(unsigned(id));
                if (s.empty()) continue;
                if (id >> 32) s += "_" + std::to_string((id >> 32) - 1);
                int hit = -1, k = 0, last = 0;
                for (const Piece& p : pieces) {
                    if (p.area != last) { last = p.area; k = 0; }
                    if (*p.name && s == "Op_Area" + std::to_string(p.area) + "_Hide_" + p.name) hit = 1000 * p.area + k;
                    ++k;
                }
                at = names.emplace(id, hit).first;
            }
            if (at->second / 1000 == want) open[at->second % 1000] = true;
        }
        kind = want;
        for (int i = 0; i < 128; i += 4)
            bits += "0123456789abcdef"[open[i] | open[i + 1] << 1 | open[i + 2] << 2 | open[i + 3] << 3];
    }
    // A marker in a square that is still covered is not on the game's map either.
    bool Covered(double x, double y, double lx, double ly, double rx, double ry) const {
        if (!kind) return false;
        const int cx = int(std::floor((x - lx) / (rx - lx) * 16)), cy = int(std::floor((y - ly) / (ry - ly) * 16));
        if (cx < 0 || cy < 0 || cx > 15 || cy > 15) return false;
        const int p = (kind == 71 ? grid71 : grid85)[cy * 16 + cx];
        return p && !open[p - 1];
    }
    // The old picture stays below until the new one is there.
    void Keys(std::string out[2]) {
        const std::string want = kind ? "module:kk:fog:" + std::to_string(kind) + ":" + bits : "";
        if (want != now) { under = now; now = want; }
        if (now.empty()) under.clear();
        else if (under != now) {
            std::lock_guard lock(mu);
            if ("module:" + loaded == now) { if (++wait >= 6) { under = now; wait = 0; } } else wait = 0;
        }
        out[0] = under; out[1] = now;
    }
    void Loaded(const std::string& key) { std::lock_guard lock(mu); loaded = key; }
    int wait = 0;
};

// kk:fog:<area>:<32 hex digits, the opened pieces>
inline bool Draw(kk::Library& lib, const std::string& key, kk::Image& out) {
    int area = 0; char hex[40]{};
    if (std::sscanf(key.c_str(), "kk:fog:%d:%32[0-9a-f]", &area, hex) != 2 || std::strlen(hex) != 32) return false;
    constexpr int N = 1080;
    out.w = out.h = N;
    out.rgba.assign(size_t(N) * N * 4, 0);
    std::map<std::string, kk::Image> art;
    int k = -1;
    bool any = false;
    for (const Piece& p : pieces) {
        if (p.area != area) continue;
        ++k;
        const bool lines = !*p.name;  // the outline of the paths, always there
        if (!lines) {
            const int d = hex[k / 4] <= '9' ? hex[k / 4] - '0' : hex[k / 4] - 'a' + 10;
            if (d >> (k & 3) & 1) continue;
        }
        auto& t = art[p.tex];
        if (t.Empty() && !lib.Texture(p.tex, t)) return false;
        const int x0 = p.x - p.w / 2, y0 = p.y - p.h / 2;
        for (int y = std::max(0, y0); y < std::min(N, y0 + p.h); ++y)
            for (int x = std::max(0, x0); x < std::min(N, x0 + p.w); ++x) {
                double u = (x - x0 + .5) / p.w, v = (y - y0 + .5) / p.h;
                if (p.turn & 1) { u = 1 - u; v = 1 - v; }
                if (p.turn & 2) u = 1 - u;
                const double sx = std::clamp(u * t.w - .5, 0., t.w - 1.), sy = std::clamp(v * t.h - .5, 0., t.h - 1.);
                const int ix = int(sx), iy = int(sy), jx = std::min(ix + 1, t.w - 1), jy = std::min(iy + 1, t.h - 1);
                const double ax = sx - ix, ay = sy - iy;
                const uint8_t* q[4] = {&t.rgba[(size_t(iy) * t.w + ix) * 4], &t.rgba[(size_t(iy) * t.w + jx) * 4],
                                       &t.rgba[(size_t(jy) * t.w + ix) * 4], &t.rgba[(size_t(jy) * t.w + jx) * 4]};
                const double w[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
                double c[4]{};
                for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) c[j] += w[i] * q[i][j];
                double a = c[3] / 255;
                if (a <= 0) continue;
                if (!lines) { c[0] *= 54 / 255.; c[1] *= 111 / 255.; c[2] *= 37 / 255.; }  // the game's tint
                uint8_t* o = &out.rgba[(size_t(y) * N + x) * 4];
                const double b = o[3] / 255. * (1 - a), sum = a + b;
                for (int j = 0; j < 3; ++j) o[j] = uint8_t(std::clamp((c[j] * a + o[j] * b) / sum + .5, 0., 255.));
                o[3] = uint8_t(std::clamp(sum * 255 + .5, 0., 255.));
                any = true;
            }
    }
    return any;
}
}  // namespace fog

// Markers that lie on top of each other take turns, as on the game's own map: 1.3 seconds each, fading in and out.
struct Turns {
    static constexpr double kEach = 1.3;
    int turn[128]{}, of[128]{};   // of: how many turns its group has, 1 = always there
    // at(i, j): do these two overlap; keep(i): this one stays on all the time.
    template <class On, class At, class Keep> void Sort(int n, On on, At at, Keep keep) {
        int group[128];
        for (int i = 0; i < n; ++i) { turn[i] = 0; of[i] = 1; group[i] = i; }
        auto root = [&](int i) { while (group[i] != i) i = group[i] = group[group[i]]; return i; };
        for (int i = 0; i < n; ++i) {
            if (!on(i)) continue;
            bool used[128]{};
            for (int j = 0; j < n; ++j) if (j != i && on(j) && (j < i || keep(j)) && at(i, j)) {
                used[keep(j) ? 0 : turn[j]] = true;
                group[root(i)] = root(j);
            }
            if (keep(i)) continue;
            while (used[turn[i]]) ++turn[i];
        }
        for (int i = 0; i < n; ++i) if (on(i)) { int& m = of[root(i)]; m = std::max(m, turn[i] + 1); }
        for (int i = 0; i < n; ++i) if (on(i)) of[i] = of[root(i)];
        for (int i = 0; i < n; ++i) if (on(i) && keep(i)) of[i] = 1;
    }
    // 0..8, how solid the marker is at this moment
    int Level(int i, double seconds) const {
        if (of[i] < 2) return 8;
        const double t = std::fmod(seconds / kEach, double(of[i]));
        if (int(t) != turn[i]) return 0;
        const double f = t - int(t);
        return std::clamp(int(std::lround(16 * std::min(f, 1 - f))), 1, 8);
    }
};
