// 0.0.20: the map probe, second version (see mcd_map.h). Reads and logs only: nothing in this file calls write_memory.
#include "mcd_map.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace McdMap {
namespace {
std::string Hex(u64 v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(v));
    return b;
}
std::string Num(long long v) { return std::to_string(v); }
std::string F1(double v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.1f", v);
    return b;
}
std::string HexBytes(const u8* p, std::size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (std::size_t i = 0; i < n; ++i) {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}
u64 Fnv(const u8* p, std::size_t n) {
    u64 h = 1469598103934665603ull;
    for (std::size_t i = 0; i < n; ++i)
        h = (h ^ p[i]) * 1099511628211ull;
    return h;
}
template <class T>
T Get(const u8* p, std::size_t at) {
    T v;
    std::memcpy(&v, p + at, sizeof v);
    return v;
}
bool GoodFloat(float f) { return std::isfinite(f) && std::fabs(f) < 1e8f; }
std::string Hash16(u64 h) {
    char b[24];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(h));
    return b;
}
std::string Hist(const PixelStats& s) {
    return "b0 [0:" + Num(static_cast<long long>(s.b0[0])) + " 1:" + Num(static_cast<long long>(s.b0[1])) + " 2:" + Num(static_cast<long long>(s.b0[2])) + " 3:" + Num(static_cast<long long>(s.b0[3])) +
           " other:" + Num(static_cast<long long>(s.b0[4])) + "] b1 [0:" + Num(static_cast<long long>(s.b1[0])) + " 1:" + Num(static_cast<long long>(s.b1[1])) + " 99:" + Num(static_cast<long long>(s.b1[2])) +
           " other:" + Num(static_cast<long long>(s.b1[3])) + "] mix [b0=0: b1=0 " + Num(static_cast<long long>(s.mix[0][0])) + " b1=1 " + Num(static_cast<long long>(s.mix[0][1])) + " b1=99 " + Num(static_cast<long long>(s.mix[0][2])) +
           "; b0>0: b1=0 " + Num(static_cast<long long>(s.mix[1][0])) + " b1=1 " + Num(static_cast<long long>(s.mix[1][1])) + " b1=99 " + Num(static_cast<long long>(s.mix[1][2])) + "]";
}
const char* LayerName(int i) {
    static const char* const n[8] = {"+0x00 u8 other", "+0x20 u8 other", "+0x40 u16 height fine", "+0x60 u16 height coarse", "+0x80 u8 type fine", "+0xa0 u8 type coarse", "+0xc0 u32 reveal fine", "+0xe0 u32 reveal coarse"};
    return n[i & 7];
}
const int kJobLayers[3] = {3, 5, 7}; // coarse height, coarse type, coarse reveal
} // namespace

PixelStats Analyze(const u8* buf, std::size_t n) {
    PixelStats s;
    s.hash = Fnv(buf, n);
    for (std::size_t i = 0; i + 1 < n; i += 2) {
        const u8 a = buf[i], b = buf[i + 1];
        ++s.b0[a <= 3 ? a : 4];
        ++s.b1[b == 0 ? 0 : b == 1 ? 1 : b == 99 ? 2 : 3];
        ++s.mix[a != 0][b == 0 ? 0 : b == 1 ? 1 : 2];
        if (a || b) {
            ++s.nonzero;
            const int px = static_cast<int>((i / 2) % 256), py = static_cast<int>((i / 2) / 256);
            if (s.x0 < 0 || px < s.x0)
                s.x0 = px;
            if (s.x1 < 0 || px > s.x1)
                s.x1 = px;
            if (s.y0 < 0 || py < s.y0)
                s.y0 = py;
            if (s.y1 < 0 || py > s.y1)
                s.y1 = py;
        }
    }
    return s;
}

// byte 0: '.' 0, '1' '2' '3', '?' other. byte 1: '.' 0, 'o' 1, '#' 99, '?' other. One of the 64 cells is the pixel at (4*col+2, 4*row+2).
std::string Downsample(const u8* buf, int byte, int row) {
    std::string s;
    for (int c = 0; c < kGridCells; ++c) {
        const std::size_t at = (static_cast<std::size_t>(4 * row + 2) * 256 + static_cast<std::size_t>(4 * c + 2)) * 2 + static_cast<std::size_t>(byte);
        const u8 v = buf[at];
        if (byte == 0)
            s += v == 0 ? '.' : v <= 3 ? static_cast<char>('0' + v) : '?';
        else
            s += v == 0 ? '.' : v == 1 ? 'o' : v == 99 ? '#' : '?';
    }
    return s;
}

// CORRECTIONS.md B. hq = (fz / step) * step with C division, as u16; diff = |hq - h|; hq < h: class 3 when diff > step else 2; otherwise 2 when diff <= step else 1;
// byte 0 is the class for type 0 or 3 and 0 for any other type; byte 1: reveal 0 -> 0, 1 -> 1, else 99.
void RuleB(u8 type, std::uint16_t height, u32 reveal, int fz, int step, u8& b0, u8& b1) {
    b0 = 0;
    b1 = reveal == 0 ? 0 : reveal == 1 ? 1 : 99;
    if ((type != 0 && type != 3) || step <= 0)
        return;
    const std::uint16_t hq = static_cast<std::uint16_t>((fz / step) * step);
    const int diff = hq > height ? hq - height : height - hq;
    if (hq < height)
        b0 = diff > step ? 3 : 2;
    else
        b0 = diff <= step ? 2 : 1;
}

Probe::Probe(McdUe::Reflection& ue, const EdenDsmodHostApi* host, LogFn log) : ue_(ue), host_(host), log_(std::move(log)) {
    Log("on: reads only, writes nothing; build 13f573e3; probe 0.0.20");
}

bool Probe::Rd(u64 at, void* out, std::size_t n) {
    if (!host_ || !host_->read_memory || at < 0x10000 || (at >> 48) != 0 || n == 0 || at > ~0ull - n)
        return false;
    ++reads_;
    return host_->read_memory(host_->userdata, at, out, n) != 0;
}
bool Probe::RdPtr(u64 at, u64& out) {
    out = 0;
    u64 v = 0;
    if ((at & 7) != 0 || !Rd(at, &v, 8) || !McdUe::PlausiblePtr(v))
        return false;
    out = v;
    return true;
}
// A failed expectation is one plain line. It is logged again when its text changes (its inputs changed) and at the latest after kHeartbeat ticks while it keeps failing;
// a success forgets it, so the next failure is logged at once.
bool Probe::Expect(const std::string& key, bool ok, const std::string& text) {
    if (ok) {
        failed_.erase(key);
        return true;
    }
    const auto it = failed_.find(key);
    if (it == failed_.end() || it->second.text != text || tick_ >= it->second.tick + kHeartbeat) {
        failed_[key] = Fail{tick_, text};
        Log(text);
    }
    return false;
}
void Probe::Queue(const std::string& s) {
    if (pending_.size() >= 1500) {
        if (dropped_++ == 0)
            Log("log queue full: lines of pictures are dropped until it drains");
        return;
    }
    pending_.push_back(s);
}

int Probe::Category(u64 cls) {
    const auto it = cls_cat_.find(cls);
    if (it != cls_cat_.end())
        return it->second;
    static const char* const kNames[kCats] = {"MapTexture2D", "LovikaLevelActor", "GameBP", "MapStatActor", "UMG_MapCanvas_C"};
    int cat = -1;
    for (int i = 0; i < kCats && cat < 0; ++i)
        if (ue_.ClassIsA(cls, kNames[i]))
            cat = i;
    if (cls_cat_.size() < 8192)
        cls_cat_[cls] = cat;
    return cat;
}

// ---- the sweep -------------------------------------------------------------------------------------------------------------
void Probe::Publish(bool final_pass) {
    static const char* const kNames[kCats] = {"MapTexture2D", "LovikaLevelActor", "GameBP", "MapStatActor", "UMG_MapCanvas_C"};
    swept_gp_ = fresh_[2].empty() ? 0 : fresh_[2][0];
    const std::string t = " (objects " + Num(ue_.ObjectCount()) + ", pass " + Num(static_cast<long long>(passes_)) +
                          (fast_ ? (final_pass ? ", whole array" : ", partial: the newest part of a whole-array pass") : ", newest " + Num(kSweepSpan)) + "):";
    std::string body;
    for (int i = 0; i < kCats; ++i) {
        found_[i] = fresh_[i];
        if (i == 2 && reg_gp_) { // the registry's GameBP first
            found_[i].erase(std::remove(found_[i].begin(), found_[i].end(), reg_gp_), found_[i].end());
            found_[i].insert(found_[i].begin(), reg_gp_);
        }
        body += std::string(" ") + kNames[i] + " " + Num(static_cast<long long>(found_[i].size()));
        for (const u64 a : found_[i])
            body += " " + Hex(a);
        body += ";";
    }
    if (body != counts_text_ || tick_ >= inst_tick_ + kHeartbeat) {
        counts_text_ = body;
        inst_tick_ = tick_;
        Log("inst" + t + body);
    }
}

void Probe::SweepStep(u64 tick) {
    if (!active_) {
        if (!fast_next_ && tick < next_pass_)
            return;
        const s32 n = ue_.ObjectCount();
        if (n <= 0)
            return;
        fast_ = fast_next_;
        fast_next_ = false;
        cursor_ = n - 1;
        floor_ = fast_ ? 0 : std::max<s32>(0, n - kSweepSpan);
        checkpoint_ = fast_ ? std::max<s32>(0, n - kSweepSpan) : -1;
        partial_done_ = false;
        for (auto& f : fresh_)
            f.clear();
        active_ = true;
    }
    if (tick % static_cast<u64>(fast_ ? 1 : kSweepEvery) != 0)
        return;
    const s32 next = ue_.SweepObjectsDown(cursor_, fast_ ? kFastObjectsPerStep : kSweepObjectsPerStep, fast_ ? kFastBudgetUs : kSweepBudgetUs, [&](u64 object, const McdUe::ObjectHeader& h, u32 item_flags) {
        if ((item_flags & (McdUe::Static::kItemUnreachable | McdUe::Static::kItemPendingKill)) != 0 || (h.flags & McdUe::Static::kObjClassDefault) != 0)
            return;
        const int cat = Category(h.cls);
        if (cat >= 0 && static_cast<int>(fresh_[cat].size()) < kMaxPerClass)
            fresh_[cat].push_back(object);
    });
    cursor_ = next;
    if (fast_ && !partial_done_ && checkpoint_ > 0 && cursor_ < checkpoint_) {
        partial_done_ = true;
        Publish(false); // the newest part is known after a few seconds: say so, the rest of the array follows
    }
    if (cursor_ < floor_) {
        active_ = false;
        ++passes_;
        next_pass_ = tick + kPassEvery;
        Publish(true);
    }
}

// A new level: every cached address is dropped and the sweep reads the whole array once at the higher rate.
void Probe::ResetWorld(const std::string& why) {
    Log("world reset (" + why + "): the cached addresses are dropped and the whole object array is swept again");
    for (auto& f : found_)
        f.clear();
    for (auto& f : fresh_)
        f.clear();
    reg_gp_ = swept_gp_ = 0;
    grid_ = Grid{};
    AbortWork();
    tex_hash_.clear();
    tex_cell_.clear();
    zero_logged_.clear();
    nz_logged_.clear();
    snap_pending_ = false;
    last_tex_line_.clear();
    last_gamebp_.clear();
    last_stat_.clear();
    last_players_.clear();
    last_reg_.clear();
    last_level_.clear();
    counts_text_.clear();
    failed_.clear();
    active_ = false;
    fast_next_ = true;
    have_job_ = false;
    cen_done_ = false;
    level_tick_ = 0;
    tex_step_ = 6;
    reset_tick_ = tick_;
}
void Probe::AbortWork() {
    job_.active = false;
    cmp_.active = false;
    cen_.active = false;
}

void Probe::ReadHero(u64 pawn) {
    hero_.ok = false;
    u64 root = 0;
    u8 b[0x2c];
    if (!RdPtr(pawn + L::PawnRoot, root) || !Rd(root + L::RootQuat, b, 0x2c))
        return;
    float q[4], p[3];
    std::memcpy(q, b, 16);
    std::memcpy(p, b + (L::RootPos - L::RootQuat), 12);
    if (!GoodFloat(p[0]) || !GoodFloat(p[1]) || !GoodFloat(p[2]))
        return;
    hero_.x = static_cast<s32>(std::floor(p[0] * 0.01f));
    hero_.y = static_cast<s32>(std::floor(p[1] * 0.01f));
    hero_.fz = static_cast<s32>(std::floor(p[2] * 0.01f));
    hero_.z = p[2] * 0.01f;
    for (int i = 0; i < 3; ++i)
        hero_.cm[i] = static_cast<long long>(std::llround(p[i]));
    const float wz = q[3], x = q[0], y = q[1], z = q[2];
    hero_.yaw = GoodFloat(wz) && GoodFloat(x) && GoodFloat(y) && GoodFloat(z) ? std::atan2(2.0f * (wz * z + x * y), 1.0f - 2.0f * (y * y + z * z)) * 57.29578f : 0.0f;
    hero_.ok = true;
    Log("hero cell " + Num(hero_.x) + "," + Num(hero_.y) + " z " + F1(hero_.z) + " m yaw " + F1(hero_.yaw) + " deg");
}

void Probe::LogWorld(u64 world, u64 pawn) {
    if (!world) {
        if (last_world_.empty())
            Expect("worldunknown", false, "world unknown, pawn outer '" + McdUe::DiagSafe(ue_.OuterPath(pawn), 100) + "'");
        return;
    }
    const std::string key = Hex(world) + " name '" + McdUe::DiagSafe(ue_.ObjectName(world), 60) + "' outer '" + McdUe::DiagSafe(ue_.OuterPath(world), 100) + "'";
    if (key == last_world_)
        return;
    const bool first = last_world_.empty();
    if (!first && tick_ >= reset_tick_ + 300)
        ResetWorld("world changed");
    Log("world " + key + (first ? " (first)" : " (changed)"));
    last_world_ = key;
}

// ---- the registry ----------------------------------------------------------------------------------------------------------
void Probe::Registry() {
    const u64 main = ue_.roots().main_base;
    if (!main)
        return;
    u8 h[0x50];
    if (!Expect("reg", Rd(main + L::Registry, h, sizeof h), "reg: main+0x8506680 cannot be read"))
        return;
    const u64 elems = Get<u64>(h, 0);
    const s32 count = Get<s32>(h, 8);
    std::string t = "reg raw " + HexBytes(h, sizeof h) + " count " + Num(count);
    if (!Expect("regcount", count >= 0 && count <= 256 && (count == 0 || McdUe::PlausiblePtr(elems)), "reg: count " + Num(count) + " elements " + Hex(elems) + ", expected 0..256 and a pointer")) {
        if (t != last_reg_) {
            last_reg_ = t;
            Log(t);
        }
        return;
    }
    const int n = std::min<int>(count, 8);
    u8 e[8 * 32] = {};
    if (n > 0 && !Expect("regel", Rd(elems, e, static_cast<std::size_t>(n) * 32), "reg: the elements cannot be read"))
        return;
    u64 first_gp = 0;
    for (int i = 0; i < n; ++i) {
        const std::size_t at = 32 * static_cast<std::size_t>(i);
        const u64 key = Get<u64>(e, at), data = Get<u64>(e, at + 8);
        const s32 num = Get<s32>(e, at + 16);
        t += " [key " + Hex(key) + " data " + Hex(data) + " num " + Num(num);
        if (num >= 1 && num <= 64 && McdUe::PlausiblePtr(data)) {
            u64 f[4] = {};
            const int k = std::min<int>(num, 4);
            if (Rd(data, f, static_cast<std::size_t>(k) * 8))
                for (int j = 0; j < k; ++j) {
                    const bool gp = McdUe::PlausiblePtr(f[j]) && ue_.VerifyObject(f[j]) && ue_.InstanceIsA(f[j], "GameBP");
                    t += " " + Hex(f[j]) + (gp ? ":GameBP" : ":other");
                    if (gp && !first_gp)
                        first_gp = f[j];
                }
        }
        t += "]";
    }
    t += " first GameBP " + Hex(first_gp) + " same as swept: " +
         (!first_gp ? std::string("n/a") : !swept_gp_ ? std::string("no sweep result yet") : first_gp == swept_gp_ ? std::string("yes") : std::string("NO ") + Hex(swept_gp_));
    if (first_gp && first_gp != reg_gp_) {
        reg_gp_ = first_gp;
        auto& v = found_[2];
        v.erase(std::remove(v.begin(), v.end(), first_gp), v.end());
        v.insert(v.begin(), first_gp);
        if (v.size() > static_cast<std::size_t>(kMaxPerClass))
            v.resize(kMaxPerClass);
    }
    if (t != last_reg_ || tick_ >= reg_tick_ + kHeartbeat) {
        last_reg_ = t;
        reg_tick_ = tick_;
        Log(t);
    }
}

// ---- the game's picture ----------------------------------------------------------------------------------------------------
void Probe::DumpPicture(const char* tag, const std::vector<u8>& pic, u64& id, const std::string& hash, const std::string& extra) {
    ++id;
    const std::string t = tag;
    Queue(t + " begin " + Num(static_cast<long long>(id)) + " hash " + hash + " hero " + Num(hero_.x) + "," + Num(hero_.y) + " " + extra + " (64x64, one cell per 4x4 pixels; byte 0 then byte 1)");
    for (int byte = 0; byte < 2; ++byte)
        for (int r = 0; r < kGridCells; ++r)
            Queue(t + Num(byte) + " " + Num(static_cast<long long>(id)) + " " + (r < 10 ? "0" : "") + Num(r) + " " + Downsample(pic.data(), byte, r));
    Queue(t + " end " + Num(static_cast<long long>(id)));
}

void Probe::Texture(u64 tick) {
    auto& texes = found_[0];
    for (std::size_t i = 0; i < texes.size();) {
        if (!ue_.VerifyObject(texes[i])) {
            Log("tex " + Hex(texes[i]) + " is no longer a live object, dropped");
            texes.erase(texes.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
    if (texes.empty())
        return;
    const u64 tex = texes[tex_rr_++ % texes.size()];
    u8 b[L::TexBlock];
    if (!Rd(tex, b, sizeof b)) {
        Expect("texread" + Hex(tex), false, "MapTexture2D " + Hex(tex) + " cannot be read");
        return;
    }
    u8 small[24];
    {
        const s64 t0 = McdUe::NowUs();
        Rd(tex + L::TexWidth, small, sizeof small);
        t_small_.Add(static_cast<u64>(std::max<s64>(0, McdUe::NowUs() - t0)));
    }
    const u32 w = Get<u32>(b, L::TexWidth), h = Get<u32>(b, L::TexHeight);
    const s32 bpp = Get<s32>(b, L::TexBpp), scale = Get<s32>(b, L::TexScale);
    const u8 mode = b[L::TexMode], step = b[L::TexStep];
    const u64 buf = Get<u64>(b, L::TexBuf), size = Get<u64>(b, L::TexBufSize);
    const std::string a = Hex(tex);
    bool all = true;
    const std::string m = "tex " + a + " w " + Num(w) + (w == 256 ? ":ok" : ":BAD") + " h " + Num(h) + (h == 256 ? ":ok" : ":BAD") + " bpp " + Num(bpp) + (bpp == 2 ? ":ok" : ":BAD") + " mode " + Num(mode) +
                          (mode <= 1 ? ":ok" : ":BAD") + " scale " + Num(scale) + ((scale == 1 || scale == 2) ? ":ok" : ":BAD") + " buf " + Hex(buf) + (McdUe::PlausiblePtr(buf) ? ":ok" : ":BAD") + " size " +
                          Num(static_cast<long long>(size)) + (size == L::BufSize ? ":ok" : ":BAD") + " running " + Num(Get<u32>(b, L::TexRunning)) + " start " + F1(Get<float>(b, L::TexStart)) + " step " + Num(step);
    all = Expect(a + "w", w == 256, "MapTexture2D +0x38 is " + Num(w) + ", expected 256") && all;
    all = Expect(a + "h", h == 256, "MapTexture2D +0x3c is " + Num(h) + ", expected 256") && all;
    all = Expect(a + "bpp", bpp == 2, "MapTexture2D +0x40 is " + Num(bpp) + ", expected 2") && all;
    all = Expect(a + "mode", mode <= 1, "MapTexture2D +0x44 is " + Num(mode) + ", expected 0 or 1") && all;
    all = Expect(a + "scale", scale == 1 || scale == 2, "MapTexture2D +0x48 is " + Num(scale) + ", expected 1 or 2") && all;
    all = Expect(a + "buf", McdUe::PlausiblePtr(buf), "MapTexture2D +0x58 is " + Hex(buf) + ", expected a pointer") && all;
    all = Expect(a + "size", size == L::BufSize, "MapTexture2D +0x60 is " + Num(static_cast<long long>(size)) + ", expected 131072") && all;
    tex_step_ = Expect(a + "step", step >= 1 && step <= 64, "MapTexture2D +0x70 is " + Num(step) + ", expected a small positive step; 6 is used for the rebuild") ? step : 6;
    if (m != last_tex_line_) {
        last_tex_line_ = m;
        Log(m);
    }
    if (!all)
        return;
    // the whole buffer in one read: the host's read has no small cap (64 MiB), the module's own helper caps at 16 KiB, so this goes to the host directly
    pix_.assign(L::BufSize, 0);
    const s64 t0 = McdUe::NowUs();
    const bool ok = Rd(buf, pix_.data(), pix_.size());
    const u64 us = static_cast<u64>(std::max<s64>(0, McdUe::NowUs() - t0));
    if (!Expect(a + "bufread", ok, "MapTexture2D buffer " + Hex(buf) + " cannot be read (131072 bytes)"))
        return;
    t_buf_.Add(us);
    const PixelStats s = Analyze(pix_.data(), pix_.size());
    const std::string hb = Hash16(s.hash);
    if (s.nonzero == 0) {
        const auto z = zero_logged_.find(tex);
        if (z == zero_logged_.end() || tick >= z->second + kHeartbeat) {
            zero_logged_[tex] = tick;
            Log("buf " + a + " all zero (torn, not drawn yet, or never refreshed) read " + Num(static_cast<long long>(us)) + " us");
        }
        return; // not a change: a zero frame says nothing
    }
    const auto prev = tex_hash_.find(tex);
    const bool first = prev == tex_hash_.end(), changed = !first && prev->second != s.hash;
    const auto lg = nz_logged_.find(tex);
    if (first || changed || lg == nz_logged_.end() || tick >= lg->second + kHeartbeat) {
        nz_logged_[tex] = tick;
        std::string line = "buf " + a + " hash " + hb + " nonzero " + Num(static_cast<long long>(s.nonzero)) + " " + Hist(s) + " bbox " + Num(s.x0) + "," + Num(s.y0) + "-" + Num(s.x1) + "," + Num(s.y1) +
                           " read " + Num(static_cast<long long>(us)) + " us";
        if (!first) {
            const Cell& pc = tex_cell_[tex];
            line += std::string(" changed ") + (changed ? "yes" : "no") + " hero cell " + Num(pc.x) + "," + Num(pc.y) + " -> " + Num(hero_.x) + "," + Num(hero_.y);
        } else {
            line += " first";
        }
        Log(line);
    }
    tex_hash_[tex] = s.hash;
    tex_cell_[tex] = hero_;
    if (!first && !changed)
        return;
    // just drawn: keep it for the comparison with the rebuild
    snap_ = pix_;
    snap_pending_ = true;
    snap_cell_ = hero_;
    snap_step_ = tex_step_;
    snap_hash_ = s.hash;
    snap_tex_ = tex;
    for (int py = 124; py <= 132; ++py) {
        std::string row = "buf center row " + Num(py) + ":";
        for (int px = 124; px <= 132; ++px)
            row += " " + HexBytes(pix_.data() + (static_cast<std::size_t>(py) * 256 + static_cast<std::size_t>(px)) * 2, 2);
        Queue(row);
    }
    if (last_dump_ == 0 || tick >= last_dump_ + kPicEvery) {
        last_dump_ = tick ? tick : 1;
        DumpPicture("grid", pix_, dump_id_, hb, "tex " + a);
    }
}

// ---- the grid in GameBP ----------------------------------------------------------------------------------------------------
bool Probe::ReadGridBlock() {
    if (!Expect("gridread", Rd(grid_.ptr, grid_.raw, sizeof grid_.raw), "GameBP grid cannot be read (0x108 bytes)"))
        return false;
    bool all = true;
    for (int i = 0; i < L::kLayers; ++i) {
        Layer& l = grid_.l[i];
        const u64 es = L::LayerEs[i];
        const std::size_t off = 0x20 * static_cast<std::size_t>(i);
        l.def = es == 1 ? grid_.raw[off] : es == 2 ? Get<std::uint16_t>(grid_.raw, off) : Get<u32>(grid_.raw, off);
        l.begin = Get<u64>(grid_.raw, off + 8);
        l.end = Get<u64>(grid_.raw, off + 0x10);
        const bool empty = l.begin == l.end;
        const bool ok = empty || (Addr(l.begin) && l.end > l.begin && (l.end - l.begin) % 24 == 0 && (l.end - l.begin) / 24 <= kMaxRows);
        l.ok = Expect("gl" + Num(i), ok,
                      "GameBP grid layer " + Num(i) + " is not a list of at most " + Num(static_cast<long long>(kMaxRows)) + " rows of 24 bytes (size " + Num(static_cast<long long>(l.end - l.begin)) + ", mod 24 = " +
                          Num(static_cast<long long>((l.end - l.begin) % 24)) + ")");
        l.rows = l.ok && !empty ? (l.end - l.begin) / 24 : 0;
        if (i == 3 || i == 5 || i == 7)
            all = all && l.ok && l.rows > 0;
    }
    grid_.valid = all;
    return true;
}

void Probe::LevelDetail(u64 gp) {
    u8 st = 0;
    u64 raw[4] = {};
    Rd(gp + L::BpLoadState, &st, 1);
    for (int i = 0; i < 4; ++i)
        Rd(gp + L::BpRaw[i], &raw[i], 8);
    Log("level grid " + Hex(grid_.ptr) + " gbp " + Hex(gp) + " radii " + Num(static_cast<std::int8_t>(grid_.raw[L::GridRadius])) + "," + Num(static_cast<std::int8_t>(grid_.raw[L::GridRadius + 1])) + " dirty " +
        Num(grid_.raw[L::GridDirty]) + " state63c " + Num(st) + " raw490 " + Hex(raw[0]) + " raw498 " + Hex(raw[1]) + " raw4a0 " + Hex(raw[2]) + " raw4e0 " + Hex(raw[3]) + " hero " + Num(hero_.x) + "," + Num(hero_.y));
    for (int i = 0; i < L::kLayers; ++i) {
        const Layer& l = grid_.l[i];
        const u64 es = L::LayerEs[i];
        std::string t = std::string("level layer ") + Num(i) + " (" + LayerName(i) + ") default " + Num(static_cast<long long>(l.def)) + " rows " + Num(static_cast<long long>(l.rows)) + " size " +
                        Num(static_cast<long long>(l.end - l.begin)) + " mod24 " + Num(static_cast<long long>((l.end - l.begin) % 24));
        if (!l.ok || l.rows == 0) {
            Log(t + (l.ok ? " (empty)" : " (refused)"));
            continue;
        }
        const auto len = [&](const u64* r) { return Addr(r[0]) && r[1] >= r[0] && (r[1] - r[0]) % es == 0 && (r[1] - r[0]) / es < (1u << 24) ? Num(static_cast<long long>((r[1] - r[0]) / es)) : std::string("?"); };
        u64 r[3 * 8] = {};
        const std::size_t n = static_cast<std::size_t>(std::min<u64>(l.rows, 8));
        if (Rd(l.begin, r, n * 24)) {
            t += " row0 len " + len(r);
            std::string gaps;
            for (std::size_t k = 0; k + 1 < n; ++k)
                gaps += (k ? "," : "") + Num(static_cast<long long>(r[3 * (k + 1)] - r[3 * k]));
            t += " gaps " + gaps;
        }
        u64 mid[3] = {}, last[3] = {};
        if (Rd(l.begin + 24 * (l.rows / 2), mid, 24))
            t += " mid(" + Num(static_cast<long long>(l.rows / 2)) + ") len " + len(mid);
        if (Rd(l.begin + 24 * (l.rows - 1), last, 24))
            t += " last len " + len(last);
        Log(t);
    }
}

void Probe::RoundGrid(u64 tick) {
    auto& gps = found_[2];
    while (!gps.empty() && !(ue_.VerifyObject(gps[0]) && ue_.InstanceIsA(gps[0], "GameBP"))) {
        Log("gbp " + Hex(gps[0]) + " is no longer a live GameBP, dropped");
        if (gps[0] == reg_gp_)
            reg_gp_ = 0;
        gps.erase(gps.begin());
        grid_ = Grid{};
        AbortWork();
    }
    if (gps.empty())
        return;
    const u64 gp = gps[0];
    u64 ptr = 0;
    const bool ok = Rd(gp + L::BpGrid, &ptr, 8);
    if (!Expect("gridptr", ok && Addr(ptr) && (ptr & 7) == 0, "GameBP +0x4d8 is not a pointer"))
        return;
    bool detail = false;
    if (ptr != grid_.ptr) {
        if (grid_.ptr)
            Log("level new grid " + Hex(grid_.ptr) + " -> " + Hex(ptr) + ": the grid work restarts");
        AbortWork();
        grid_ = Grid{};
        grid_.ptr = ptr;
        have_job_ = false;
        cen_done_ = false;
        if (!ReadGridBlock())
            return;
        detail = true;
        CensusStart(tick, 0); // layer by layer: a refused layer is skipped, the others are counted
    } else if (tick >= level_tick_ + kHeartbeat) {
        if (!ReadGridBlock())
            return;
        detail = true;
    }
    if (detail) {
        level_tick_ = tick;
        LevelDetail(gp);
    }
    // the reveal layers change while the hero explores: count them again after a walk
    if (!cen_.active && cen_done_ && grid_.valid && hero_.ok && tick >= cen_done_tick_ + 1800 && (std::abs(hero_.x - cen_hero_.x) >= 20 || std::abs(hero_.y - cen_hero_.y) >= 20)) {
        Log("level census again (reveal layers): the hero moved from " + Num(cen_hero_.x) + "," + Num(cen_hero_.y) + " to " + Num(hero_.x) + "," + Num(hero_.y));
        CensusStart(tick, 6);
    }
}

// ---- the window job: the rebuilt picture ------------------------------------------------------------------------------------
void Probe::JobMaybeStart(u64 tick) {
    if (job_.active || cmp_.active || !grid_.valid || !hero_.ok || found_[2].empty())
        return;
    const s32 cx = hero_.x >> 1, cy = hero_.y >> 1;
    const bool moved = have_job_ && (std::abs(cx - last_job_cx_) >= 16 || std::abs(cy - last_job_cy_) >= 16);
    if (!(snap_pending_ || !have_job_ || moved || tick >= last_job_tick_ + kRebuildEvery))
        return;
    if (!ReadGridBlock() || !grid_.valid)
        return;
    job_ = Job{};
    job_.active = true;
    job_.cx = cx;
    job_.cy = cy;
    job_.fz = hero_.fz;
    job_.hero = hero_;
    job_.step = tex_step_;
    job_.grid = grid_.ptr;
    job_.started = tick;
    for (int k = 0; k < 3; ++k) {
        job_.beg[k] = grid_.l[kJobLayers[k]].begin;
        job_.end[k] = grid_.l[kJobLayers[k]].end;
    }
    if (snap_pending_) {
        std::swap(game_, snap_);
        snap_pending_ = false;
        job_.for_cmp = true;
        job_.step = snap_step_;
        cmp_.buf_cell = snap_cell_;
        cmp_.tex = snap_tex_;
        cmp_.hash = snap_hash_;
    }
    const std::size_t n = static_cast<std::size_t>(kWin) * kWin;
    wh_.assign(n, static_cast<std::uint16_t>(grid_.l[3].def));
    wt_.assign(n, static_cast<u8>(grid_.l[5].def));
    wr_.assign(n, static_cast<u32>(grid_.l[7].def));
}

void Probe::JobStep(u64 tick) {
    int budget = kRowsPerTick;
    while (job_.active && budget > 0) {
        if (job_.k >= 3) {
            JobFinish(tick);
            return;
        }
        const Layer& lay = grid_.l[kJobLayers[job_.k]];
        const u64 es = L::LayerEs[kJobLayers[job_.k]];
        if (!job_.hdr_ok) { // one read of the rows' headers: at most 260 * 24 bytes
            job_.lo = static_cast<int>(std::max<s64>(0, static_cast<s64>(job_.cy) - kHalf));
            job_.hi = static_cast<int>(std::min<s64>(static_cast<s64>(lay.rows), static_cast<s64>(job_.cy) + kHalf));
            job_.hdr.assign(job_.hi > job_.lo ? static_cast<std::size_t>(job_.hi - job_.lo) * 3 : 0, 0);
            if (job_.hi > job_.lo) {
                const s64 t0 = McdUe::NowUs();
                const bool ok = Rd(job_.beg[job_.k] + 24ull * static_cast<u64>(job_.lo), job_.hdr.data(), job_.hdr.size() * 8);
                t_hdr_.Add(static_cast<u64>(std::max<s64>(0, McdUe::NowUs() - t0)));
                ++job_.reads;
                if (!Expect("jobhdr" + Num(job_.k), ok, "GameBP grid layer " + Num(kJobLayers[job_.k]) + ": the rows around the hero cannot be read")) {
                    job_.hi = job_.lo; // the layer stays at its default for this window
                    ++job_.bad_rows;
                }
            }
            job_.hdr_ok = true;
            --budget;
            continue;
        }
        if (job_.r >= kWin) {
            ++job_.k;
            job_.r = 0;
            job_.hdr_ok = false;
            continue;
        }
        const int r = job_.r++;
        --budget;
        const s32 ry = job_.cy - kHalf + r;
        if (ry < job_.lo || ry >= job_.hi)
            continue; // outside the rows: the layer's default (already in the window)
        const u64 b = job_.hdr[static_cast<std::size_t>(ry - job_.lo) * 3], e = job_.hdr[static_cast<std::size_t>(ry - job_.lo) * 3 + 1];
        if (e == b) { // an empty row ({0, 0, 0} included) is the layer's default, not an error (run 17: the 32 "bad rows" were these)
            ++job_.empty_rows[job_.k];
            continue;
        }
        if (!(Addr(b) && e > b && (e - b) % es == 0 && (e - b) / es <= (1u << 22))) {
            ++job_.bad_rows;
            continue;
        }
        ++job_.full_rows[job_.k];
        const s64 len = static_cast<s64>((e - b) / es);
        const s64 c0 = static_cast<s64>(job_.cx) - kHalf;
        const s64 lo = std::max<s64>(c0, 0), hi = std::min<s64>(c0 + kWin, len);
        if (hi <= lo)
            continue; // the row ends before the window: defaults
        const std::size_t cnt = static_cast<std::size_t>(hi - lo);
        u8 tmp[kWin * 4];
        const s64 t0 = McdUe::NowUs();
        const bool ok = Rd(b + es * static_cast<u64>(lo), tmp, cnt * es);
        t_row_.Add(static_cast<u64>(std::max<s64>(0, McdUe::NowUs() - t0)));
        ++job_.reads;
        if (!ok) {
            ++job_.bad_rows;
            continue;
        }
        const std::size_t base = static_cast<std::size_t>(r) * kWin + static_cast<std::size_t>(lo - c0);
        for (std::size_t i = 0; i < cnt; ++i) {
            if (job_.k == 0)
                wh_[base + i] = Get<std::uint16_t>(tmp, 2 * i);
            else if (job_.k == 1)
                wt_[base + i] = tmp[i];
            else
                wr_[base + i] = Get<u32>(tmp, 4 * i);
        }
    }
}

void Probe::BuildPicture(int dx, int dy, std::vector<u8>& out) const {
    out.assign(L::BufSize, 0);
    for (int py = 0; py < 256; ++py) {
        const std::size_t row = static_cast<std::size_t>(py + 2 + dy) * kWin;
        for (int px = 0; px < 256; ++px) {
            const std::size_t i = row + static_cast<std::size_t>(px + 2 + dx);
            const std::size_t g = (static_cast<std::size_t>(py) * 256 + static_cast<std::size_t>(px)) * 2;
            RuleB(wt_[i], wh_[i], wr_[i], job_.fz, job_.step, out[g], out[g + 1]);
        }
    }
}

void Probe::JobFinish(u64 tick) {
    job_.active = false;
    // was the grid replaced while it was read?
    u64 ptr = 0;
    u8 g2[L::GridBlock];
    bool same = !found_[2].empty() && Rd(found_[2][0] + L::BpGrid, &ptr, 8) && ptr == job_.grid && Rd(job_.grid, g2, sizeof g2);
    for (int k = 0; same && k < 3; ++k)
        same = std::memcmp(g2 + 0x20 * kJobLayers[k] + 8, grid_.raw + 0x20 * kJobLayers[k] + 8, 16) == 0;
    if (!same) {
        Log("level grid or its rows replaced while the window was read: the picture is discarded, the grid work restarts");
        have_job_ = false; // the next round reads the grid again; the next job starts from a fresh read of its rows
        return;
    }
    last_job_tick_ = tick;
    last_job_cx_ = job_.cx;
    last_job_cy_ = job_.cy;
    have_job_ = true;
    BuildPicture(0, 0, pic_);
    const PixelStats s = Analyze(pic_.data(), pic_.size());
    const std::string hb = Hash16(s.hash);
    Log("rebuilt hash " + hb + " nonzero " + Num(static_cast<long long>(s.nonzero)) + " " + Hist(s) + " centre " + Num(job_.cx) + "," + Num(job_.cy) + " fz " + Num(job_.fz) + " step " + Num(job_.step) + " reads " +
        Num(static_cast<long long>(job_.reads)) + " ticks " + Num(static_cast<long long>(tick - job_.started)) + " bad rows " + Num(job_.bad_rows) + " rows empty/with cells height " + Num(job_.empty_rows[0]) + "/" + Num(job_.full_rows[0]) + " type " + Num(job_.empty_rows[1]) + "/" + Num(job_.full_rows[1]) + " reveal " +
        Num(job_.empty_rows[2]) + "/" + Num(job_.full_rows[2]) + " hero " + Num(job_.hero.x) + "," + Num(job_.hero.y));
    if (s.hash != last_rhash_ && (last_rdump_ == 0 || tick >= last_rdump_ + kPicEvery)) {
        last_rdump_ = tick ? tick : 1;
        DumpPicture("rgrid", pic_, rdump_id_, hb, "centre " + Num(job_.cx) + "," + Num(job_.cy) + " fz " + Num(job_.fz));
    }
    last_rhash_ = s.hash;
    if (job_.for_cmp) {
        cmp_.active = true;
        cmp_.idx = 0;
        std::fill(std::begin(cmp_.m0), std::end(cmp_.m0), 0);
        std::fill(std::begin(cmp_.m1), std::end(cmp_.m1), 0);
        cmp_.job_cell = job_.hero;
        cmp_.step = job_.step;
        cmp_.fz = job_.fz;
        cmp_.cx = job_.cx;
        cmp_.cy = job_.cy;
    }
}

// one offset a tick: 65536 pixels
void Probe::CmpStep(u64) {
    if (!cmp_.active)
        return;
    if (cmp_.idx >= kOffsets) {
        CmpFinish();
        return;
    }
    const int dx = cmp_.idx % 5 - 2, dy = cmp_.idx / 5 - 2;
    u64 m0 = 0, m1 = 0;
    for (int py = 0; py < 256; ++py) {
        const std::size_t row = static_cast<std::size_t>(py + 2 + dy) * kWin;
        for (int px = 0; px < 256; ++px) {
            const std::size_t i = row + static_cast<std::size_t>(px + 2 + dx);
            u8 a, b;
            RuleB(wt_[i], wh_[i], wr_[i], cmp_.fz, cmp_.step, a, b);
            const std::size_t g = (static_cast<std::size_t>(py) * 256 + static_cast<std::size_t>(px)) * 2;
            m0 += a == game_[g];
            m1 += b == game_[g + 1];
        }
    }
    cmp_.m0[cmp_.idx] = m0;
    cmp_.m1[cmp_.idx] = m1;
    ++cmp_.idx;
}

// The game clips its picture to the placed tile the hero stands in (coordinator's disassembly notes, H until this runs): O = u64[GameBP+0x488], T = O + 0x428; the tile id grid at T+0x1d8 (u16
// default, rows vector begin/end at +0x1e0/+0x1e8); id = rows[fy][fx] with the hero's FINE cell; id 0 = between tiles; tile = u64[[T+0x1a8] + (id-1)*8]; idx = i32[tile+0x2b8];
// the box = 24 bytes at u64[T+0x1c0] + idx*64 - 0x30, six int32 {minX, minHeight, minRow, maxX, maxHeight, maxRow} in fine cells, max exclusive. Every pointer is range checked.
bool Probe::TileBox(const Cell& hero, int box[6], std::string& raw) {
    if (found_[2].empty()) {
        raw = "no GameBP";
        return false;
    }
    u64 o = 0, tile_list = 0, boxes = 0, tile = 0;
    if (!RdPtr(found_[2][0] + 0x488, o)) {
        raw = "GameBP+0x488 is no pointer";
        return false;
    }
    const u64 t = o + 0x428;
    u8 h[0x40];
    if (!Rd(t + 0x1a8, h, 0x20) || !Rd(t + 0x1d8, h + 0x20, 0x20)) {
        raw = "tile block cannot be read";
        return false;
    }
    tile_list = Get<u64>(h, 0);
    boxes = Get<u64>(h, 0x18);
    const std::uint16_t u16def = Get<std::uint16_t>(h, 0x20);
    const u64 rb = Get<u64>(h, 0x28), re = Get<u64>(h, 0x30);
    raw = "def " + Num(u16def) + " rows " + Hex(rb) + ".." + Hex(re) + " list " + Hex(tile_list) + " boxes " + Hex(boxes);
    if (hero.x < 0 || hero.y < 0 || re < rb || (re - rb) % 24 != 0 || static_cast<u64>(hero.y) >= (re - rb) / 24 || !Addr(rb))
        return false;
    u64 row[3];
    if (!Rd(rb + 24ull * static_cast<u64>(hero.y), row, 24) || row[1] <= row[0] || !Addr(row[0]) || static_cast<u64>(hero.x) >= (row[1] - row[0]) / 2)
        return false;
    std::uint16_t id = 0;
    if (!Rd(row[0] + 2ull * static_cast<u64>(hero.x), &id, 2))
        return false;
    raw += " id " + Num(id);
    if (id == 0) {
        raw += " (hero between tiles)";
        return false;
    }
    if (!RdPtr(tile_list + 8ull * (id - 1u), tile) || !Addr(boxes))
        return false;
    s32 idx = 0;
    if (!Rd(tile + 0x2b8, &idx, 4) || idx < 0 || idx > 100000)
        return false;
    s32 b[6];
    if (!Rd(boxes + 64ull * static_cast<u64>(idx) - 0x30, b, 24))
        return false;
    raw += " tile " + Hex(tile) + " idx " + Num(idx) + " box";
    for (int i = 0; i < 6; ++i) {
        box[i] = b[i];
        raw += " " + Num(b[i]);
    }
    return b[3] > b[0] && b[5] > b[2];
}

void Probe::CmpFinish() {
    cmp_.active = false;
    int best = 12; // (0,0)
    for (int i = 0; i < kOffsets; ++i)
        if (cmp_.m0[i] + cmp_.m1[i] > cmp_.m0[best] + cmp_.m1[best])
            best = i;
    const int dx = best % 5 - 2, dy = best / 5 - 2;
    job_.fz = cmp_.fz;
    job_.step = cmp_.step;
    BuildPicture(dx, dy, mine_);
    const PixelStats ms = Analyze(mine_.data(), mine_.size()), gs = Analyze(game_.data(), game_.size());
    u64 nz0 = 0, nzm0 = 0, nz1 = 0, nzm1 = 0;
    for (std::size_t i = 0; i < 65536; ++i) {
        const u8 a = mine_[2 * i], b = game_[2 * i], c = mine_[2 * i + 1], d = game_[2 * i + 1];
        if (a || b) {
            ++nz0;
            nzm0 += a == b;
        }
        if (c || d) {
            ++nz1;
            nzm1 += c == d;
        }
    }
    std::string all;
    for (int i = 0; i < kOffsets; ++i)
        all += (i ? " " : "") + Num(i % 5 - 2) + "," + Num(i / 5 - 2) + ":" + Num(static_cast<long long>(cmp_.m0[i])) + "/" + Num(static_cast<long long>(cmp_.m1[i]));
    Log("cmp best offset " + Num(dx) + "," + Num(dy) + " byte0 match " + Num(static_cast<long long>(cmp_.m0[best])) + "/65536 byte1 match " + Num(static_cast<long long>(cmp_.m1[best])) + "/65536 nonzero byte0 " +
        Num(static_cast<long long>(nzm0)) + "/" + Num(static_cast<long long>(nz0)) + " byte1 " + Num(static_cast<long long>(nzm1)) + "/" + Num(static_cast<long long>(nz1)) + " game hash " + Hash16(cmp_.hash) + " tex " + Hex(cmp_.tex) +
        " step " + Num(cmp_.step) + " fz " + Num(cmp_.fz) + " window centre " + Num(cmp_.cx) + "," + Num(cmp_.cy) + " hero at the buffer read " + Num(cmp_.buf_cell.x) + "," + Num(cmp_.buf_cell.y) + " at the window " +
        Num(cmp_.job_cell.x) + "," + Num(cmp_.job_cell.y));
    Log("cmp offsets (dx,dy:byte0/byte1 matches) " + all);
    {   // the clip to the hero's tile box: the game's picture is (0, 0) outside it. Reported with and without.
        int box[6] = {};
        std::string raw;
        const bool ok = TileBox(cmp_.job_cell, box, raw);
        if (raw != last_tile_) {
            last_tile_ = raw;
            Log("tile " + raw);
        }
        if (ok) {
            const int x0 = box[0] / 2, x1 = (box[3] - 1) / 2, y0 = box[2] / 2, y1 = (box[5] - 1) / 2;
            u64 c0 = 0, c1 = 0;
            for (int py = 0; py < 256; ++py)
                for (int px = 0; px < 256; ++px) {
                    const int cx = cmp_.cx - 128 + px + dx, cy = cmp_.cy - 128 + py + dy;
                    const std::size_t g = (static_cast<std::size_t>(py) * 256 + static_cast<std::size_t>(px)) * 2;
                    const bool inside = cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1;
                    c0 += (inside ? mine_[g] : 0) == game_[g];
                    c1 += (inside ? mine_[g + 1] : 0) == game_[g + 1];
                }
            Log("cmp with the tile clip (coarse box x " + Num(x0) + ".." + Num(x1) + " y " + Num(y0) + ".." + Num(y1) + ") byte0 " + Num(static_cast<long long>(c0)) + "/65536 byte1 " + Num(static_cast<long long>(c1)) +
                "/65536; without the clip byte0 " + Num(static_cast<long long>(cmp_.m0[best])) + " byte1 " + Num(static_cast<long long>(cmp_.m1[best])));
        } else
            Log("cmp tile clip skipped (" + raw + ")");
    }
    Log("cmp hist mine " + Hist(ms) + " game " + Hist(gs));
    int shown = 0;
    u64 total = 0;
    for (int py = 0; py < 256; ++py)
        for (int px = 0; px < 256; ++px) {
            const std::size_t g = (static_cast<std::size_t>(py) * 256 + static_cast<std::size_t>(px)) * 2;
            if (mine_[g] == game_[g] && mine_[g + 1] == game_[g + 1])
                continue;
            ++total;
            if (shown >= 20)
                continue;
            ++shown;
            const std::size_t i = static_cast<std::size_t>(py + 2 + dy) * kWin + static_cast<std::size_t>(px + 2 + dx);
            Queue("cmp mis " + Num(px) + "," + Num(py) + " mine " + Num(mine_[g]) + "/" + Num(mine_[g + 1]) + " game " + Num(game_[g]) + "/" + Num(game_[g + 1]) + " type " + Num(wt_[i]) + " height " + Num(wh_[i]) +
                  " reveal " + Num(static_cast<long long>(wr_[i])) + " fz " + Num(cmp_.fz));
        }
    Queue("cmp mis total " + Num(static_cast<long long>(total)) + " of 65536 pixels differ in at least one byte");
}

// ---- the census of the whole level ------------------------------------------------------------------------------------------
void Probe::CensusStart(u64 tick, int first) {
    cen_ = Census{};
    cen_.active = true;
    cen_.layer = cen_.first = first;
    cen_.grid = grid_.ptr;
    cen_.started = tick;
    cen_.hero = hero_;
}

void Probe::CensusLayerDone() {
    const Layer& l = grid_.l[cen_.layer];
    const u64 es = L::LayerEs[cen_.layer];
    std::string t = std::string("level census layer ") + Num(cen_.layer) + " (" + LayerName(cen_.layer) + ") rows " + Num(static_cast<long long>(l.rows)) + " bytes " + Num(static_cast<long long>(cen_.bytes));
    if (cen_.min_len != ~0ull)
        t += " row length " + Num(static_cast<long long>(cen_.min_len)) + ".." + Num(static_cast<long long>(cen_.max_len)) + " cells";
    if (es == 1) {
        t += " values";
        int n = 0;
        for (int v = 0; v < 256 && n < 40; ++v)
            if (cen_.counts[v]) {
                t += " " + Num(v) + ":" + Num(static_cast<long long>(cen_.counts[v]));
                ++n;
            }
    } else if (es == 4) {
        std::sort(cen_.reveal.begin(), cen_.reveal.end());
        t += " values";
        for (const auto& p : cen_.reveal)
            t += " " + Num(static_cast<long long>(p.first)) + ":" + Num(static_cast<long long>(p.second));
        if (cen_.other)
            t += " other:" + Num(static_cast<long long>(cen_.other));
    }
    Log(t);
    ++cen_.layer;
    cen_.stage = 0;
    cen_.row = cen_.slice = cen_.off = cen_.bytes = 0;
    cen_.min_len = ~0ull;
    cen_.max_len = 0;
    cen_.hdr.clear();
    std::fill(std::begin(cen_.counts), std::end(cen_.counts), 0);
    cen_.reveal.clear();
    cen_.other = 0;
}

void Probe::CensusStep(u64 tick) {
    int reads = 0;
    while (cen_.active && reads < kCensusReadsPerTick) {
        if (cen_.grid != grid_.ptr) {
            cen_.active = false;
            return;
        }
        if (cen_.layer >= L::kLayers) {
            cen_.active = false;
            cen_done_ = true;
            cen_done_tick_ = tick;
            cen_hero_ = cen_.hero;
            Log("level census done in " + Num(static_cast<long long>(tick - cen_.started)) + " ticks, hero at the start " + Num(cen_.hero.x) + "," + Num(cen_.hero.y));
            return;
        }
        const Layer& l = grid_.l[cen_.layer];
        const u64 es = L::LayerEs[cen_.layer];
        if (!l.ok || l.rows == 0) {
            CensusLayerDone();
            continue;
        }
        if (cen_.stage == 0) { // the rows vector, 170 rows (4080 bytes) a read
            if (cen_.hdr.empty())
                cen_.hdr.assign(static_cast<std::size_t>(l.rows) * 3, 0);
            const u64 n = std::min<u64>(170, l.rows - cen_.slice);
            const s64 t0 = McdUe::NowUs();
            const bool ok = Rd(l.begin + 24 * cen_.slice, &cen_.hdr[static_cast<std::size_t>(cen_.slice) * 3], static_cast<std::size_t>(n) * 24);
            t_hdr_.Add(static_cast<u64>(std::max<s64>(0, McdUe::NowUs() - t0)));
            ++reads;
            if (!Expect("cenhdr" + Num(cen_.layer), ok, "level census: the rows vector of layer " + Num(cen_.layer) + " cannot be read")) {
                CensusLayerDone();
                continue;
            }
            cen_.slice += n;
            if (cen_.slice >= l.rows) {
                for (u64 r = 0; r < l.rows; ++r) {
                    const u64 b = cen_.hdr[3 * r], e = cen_.hdr[3 * r + 1];
                    if (e >= b && (e - b) % es == 0 && Addr(b)) {
                        cen_.bytes += e - b;
                        cen_.min_len = std::min<u64>(cen_.min_len, (e - b) / es);
                        cen_.max_len = std::max<u64>(cen_.max_len, (e - b) / es);
                    }
                }
                cen_.stage = 1;
                cen_.row = cen_.off = 0;
                if (es == 2) { // the heights: row counts and sizes only
                    CensusLayerDone();
                    continue;
                }
            }
            continue;
        }
        if (cen_.row >= l.rows) {
            CensusLayerDone();
            continue;
        }
        const u64 b = cen_.hdr[3 * cen_.row], e = cen_.hdr[3 * cen_.row + 1];
        if (!(Addr(b) && e >= b && (e - b) % es == 0) || cen_.off >= e - b) {
            ++cen_.row;
            cen_.off = 0;
            continue;
        }
        const u64 n = std::min<u64>(e - b - cen_.off, kChunk);
        tmp_.resize(kChunk);
        const s64 t0 = McdUe::NowUs();
        const bool ok = Rd(b + cen_.off, tmp_.data(), static_cast<std::size_t>(n));
        t_row_.Add(static_cast<u64>(std::max<s64>(0, McdUe::NowUs() - t0)));
        ++reads;
        if (!ok) {
            ++cen_.row;
            cen_.off = 0;
            continue;
        }
        if (es == 1) {
            for (u64 i = 0; i < n; ++i)
                ++cen_.counts[tmp_[i]];
        } else {
            for (u64 i = 0; i + 4 <= n; i += 4) {
                const u32 v = Get<u32>(tmp_.data(), i);
                bool found = false;
                for (auto& p : cen_.reveal)
                    if (p.first == v) {
                        ++p.second;
                        found = true;
                        break;
                    }
                if (!found) {
                    if (cen_.reveal.size() < 64)
                        cen_.reveal.emplace_back(v, 1);
                    else
                        ++cen_.other;
                }
            }
        }
        cen_.off += n;
    }
}

// ---- GameBP lists, the stat actor, players, timing ---------------------------------------------------------------------------
void Probe::GameBp(u64 tick) {
    if (found_[2].empty())
        return;
    const u64 bp = found_[2][0];
    const std::string a = Hex(bp);
    u8 o[0x14], r[0x10];
    if (!Expect(a + "read", Rd(bp + L::BpObjData, o, sizeof o) && Rd(bp + L::BpRewData, r, sizeof r), "GameBP " + a + " lists cannot be read"))
        return;
    std::string core = "gbp " + a + " use " + Num(o[0x10]);
    for (int k = 0; k < 2; ++k) {
        const u8* h = k == 0 ? o : r;
        const u64 data = Get<u64>(h, 0);
        const s32 num = Get<s32>(h, 8), mx = Get<s32>(h, 12);
        core += k == 0 ? " objectives " : " rewards ";
        if (!Expect(a + "arr" + Num(k), num >= 0 && num <= 4096 && mx >= num && (num == 0 || McdUe::PlausiblePtr(data)),
                    std::string("GameBP list at +0x") + (k == 0 ? "648" : "6a0") + " has num " + Num(num) + " max " + Num(mx) + " data " + Hex(data) + ", expected 0..4096 and a pointer")) {
            core += "?";
            continue;
        }
        core += Num(num);
        const int n = std::min<s32>(num, 16);
        float f[48] = {};
        if (n > 0 && Rd(data, f, static_cast<std::size_t>(n) * 12)) {
            core += " [";
            for (int e = 0; e < n; ++e)
                core += (e ? " " : "") + Num(static_cast<long long>(f[3 * e])) + "," + Num(static_cast<long long>(f[3 * e + 1])) + "," + Num(static_cast<long long>(f[3 * e + 2]));
            core += "]";
        }
    }
    if (core != last_gamebp_ || tick >= gbp_tick_ + kHeartbeat) {
        last_gamebp_ = core;
        gbp_tick_ = tick;
        Log(core + " hero cm " + Num(hero_.cm[0]) + "," + Num(hero_.cm[1]) + "," + Num(hero_.cm[2]) + " cell " + Num(hero_.x) + "," + Num(hero_.y));
    }
}

void Probe::Stat(u64 tick) {
    auto& v = found_[3];
    while (!v.empty() && !ue_.VerifyObject(v[0])) {
        Log("stat " + Hex(v[0]) + " is no longer a live object, dropped");
        v.erase(v.begin());
    }
    if (v.empty())
        return;
    const u64 st = v[0];
    const std::string a = Hex(st);
    u8 h[16];
    if (!Expect(a + "read", Rd(st + L::StatTracked, h, 16), "MapStatActor " + a + " cannot be read"))
        return;
    const u64 data = Get<u64>(h, 0);
    const s32 num = Get<s32>(h, 8), mx = Get<s32>(h, 12);
    if (!Expect(a + "arr", num >= 0 && num <= 4096 && mx >= num && (num == 0 || McdUe::PlausiblePtr(data)),
                "MapStatActor +0x390 has num " + Num(num) + " max " + Num(mx) + " data " + Hex(data) + ", expected 0..4096 and a pointer"))
        return;
    u8 e[16 * 8] = {};
    const int n = std::min<s32>(num, 16);
    std::string body;
    if (n > 0 && Rd(data, e, static_cast<std::size_t>(n) * 8))
        for (int k = 0; k < n; ++k)
            body += " " + Num(e[8 * k]) + "=" + Num(Get<s32>(e, 8 * static_cast<std::size_t>(k) + 4));
    const std::string t = "stat " + a + " tracked num " + Num(num) + " max " + Num(mx) + " [type=count" + std::string(body.empty() ? "" : ":") + body + "] (0 chests opened, 1 chests, 2 secrets found, 3 secrets)";
    if (t != last_stat_ || tick >= stat_tick_ + kHeartbeat) {
        last_stat_ = t;
        stat_tick_ = tick;
        Log(t);
    }
}

void Probe::Players(u64 world) {
    if (!world)
        return;
    u8 h[16];
    if (!Rd(world + L::WorldPlayers, h, 16))
        return;
    const u64 data = Get<u64>(h, 0);
    const s32 num = Get<s32>(h, 8), mx = Get<s32>(h, 12);
    if (!Expect("players", num >= 0 && num <= 64 && mx >= num && (num == 0 || McdUe::PlausiblePtr(data)),
                "World +0x1a0 player list has num " + Num(num) + " max " + Num(mx) + " data " + Hex(data) + ", expected 0..64 and a pointer"))
        return;
    std::string t = "players " + Num(num);
    for (s32 i = 0; i < std::min<s32>(num, 4); ++i) {
        s32 w[2] = {};
        if (!Rd(data + 8ull * static_cast<u64>(i), w, 8))
            continue;
        const u64 ctl = ue_.Object(w[0]);
        u64 pawn = 0;
        if (!ctl || !RdPtr(ctl + McdUe::Off::ControllerPawn, pawn) || !pawn) {
            t += " [controller " + Hex(ctl) + " no pawn]";
            continue;
        }
        u64 root = 0;
        float p[3] = {};
        if (RdPtr(pawn + L::PawnRoot, root) && Rd(root + L::RootPos, p, 12) && GoodFloat(p[0]) && GoodFloat(p[1]))
            t += " [controller " + Hex(ctl) + " pawn " + Hex(pawn) + " cell " + Num(static_cast<long long>(std::floor(p[0] * 0.01f))) + "," + Num(static_cast<long long>(std::floor(p[1] * 0.01f))) + "]";
        else
            t += " [controller " + Hex(ctl) + " pawn " + Hex(pawn) + " position unreadable]";
    }
    if (t != last_players_) {
        Log(t);
        last_players_ = t;
    }
}

void Probe::Timing(u64) {
    const auto line = [&](const char* what, const Tm& t) {
        if (t.n)
            Log(std::string("tim ") + what + " n " + Num(static_cast<long long>(t.n)) + " min " + Num(static_cast<long long>(t.mn)) + " avg " + Num(static_cast<long long>(t.sum / t.n)) + " max " +
                Num(static_cast<long long>(t.mx)) + " us");
    };
    line("buffer 131072 bytes", t_buf_);
    line("small 24 bytes", t_small_);
    line("row slice (at most 8192 bytes)", t_row_);
    line("rows header slice (at most 6240 bytes)", t_hdr_);
}

void Probe::Step(u64 tick, u64 pawn, u64 controller, const std::function<u64()>& world_of) {
    (void)controller;
    tick_ = tick;
    if (!pawn)
        return;
    if (last_pawn_ && pawn != last_pawn_ && tick >= reset_tick_ + 300)
        ResetWorld("the player's pawn changed");
    last_pawn_ = pawn;
    for (int k = 0; k < kLinesPerTick && !pending_.empty(); ++k) {
        Log(pending_.front());
        pending_.pop_front();
    }
    SweepStep(tick);
    JobStep(tick);
    CmpStep(tick);
    CensusStep(tick);
    switch (tick % kRound) {
    case 11: ReadHero(pawn); break;
    case 21: JobMaybeStart(tick); break;
    case 31: LogWorld(world_of ? world_of() : 0, pawn); break;
    case 41: Registry(); break;
    case 51: Texture(tick); break;
    case 61: RoundGrid(tick); break;
    case 91: GameBp(tick); break;
    case 101: Stat(tick); break;
    case 111: Players(world_of ? world_of() : 0); break;
    default: break;
    }
    if (found_[2].empty() && tick % 20 == 5)
        Registry(); // no GameBP yet (a new level): ask the registry every third of a second until it has one
    if (tick % 1800 == 1799)
        Timing(tick);
}
} // namespace McdMap
