// SPDX-License-Identifier: GPL-3.0-or-later
// The asset layer, see mcd_art.h.
#include "mcd_art.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>

namespace McdArt {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;

// Highest priority first. The overlay (update over base) resolves each path to the update's file when it has one; the base
// game's own paks come second and only when something is missing.
constexpr const char* kOverlayPaks[] = {"Dungeons/Content/Paks/pakchunk50-Switch.pak", "Dungeons/Content/Paks/pakchunk40-Switch.pak",
                                        "Dungeons/Content/Paks/pakchunk5-Switch.pak",  "Dungeons/Content/Paks/pakchunk4-Switch.pak",
                                        "Dungeons/Content/Paks/pakchunk0-Switch.pak"};
constexpr const char* kBasePaks[] = {"Dungeons/Content/Paks/pakchunk50-Switch.pak", "Dungeons/Content/Paks/pakchunk40-Switch.pak",
                                     "Dungeons/Content/Paks/pakchunk4-Switch.pak", "Dungeons/Content/Paks/pakchunk0-Switch.pak"};

// The UI face. MinecraftTen is the game's HUD and title face (see ui/DESIGN.md); Seven and Five are tried if it is missing.
constexpr const char* kFontPaths[] = {"dungeons/content/fonts/minecraftten.ufont", "dungeons/content/fonts/minecraftseven.ufont",
                                      "dungeons/content/fonts/minecraftfive.ufont"};

bool EndsWith(std::string_view s, std::string_view suffix) { return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0; }
bool StartsWith(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.compare(0, p.size(), p) == 0; }

bool SafeTexturePath(std::string_view p) {
    if (p.empty() || p.size() > 200 || p.front() == '/' || p.find("..") != std::string_view::npos)
        return false;
    for (const char c : p)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '/' || c == '-' || c == '.'))
            return false;
    return true;
}

bool ParseUint(std::string_view s, u32 max, u32& out) {
    if (s.empty() || s.size() > 6)
        return false;
    u32 v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9')
            return false;
        v = v * 10 + static_cast<u32>(c - '0');
    }
    if (v > max)
        return false;
    out = v;
    return true;
}

std::vector<std::string_view> Split(std::string_view s, char sep) {
    std::vector<std::string_view> parts;
    std::size_t at = 0;
    while (parts.size() < 9) {
        const std::size_t e = s.find(sep, at);
        parts.push_back(s.substr(at, e == std::string_view::npos ? std::string_view::npos : e - at));
        if (e == std::string_view::npos)
            break;
        at = e + 1;
    }
    return parts;
}

// Integer nearest-neighbour upscale of `src`, centred on a transparent size x size canvas.
bool UpscaleCentered(const Image& src, u32 size, Image& out) {
    out = {};
    if (!src.Valid() || size == 0 || size > TexLimits::kMaxSide || src.w > size || src.h > size)
        return false;
    const u32 k = std::max<u32>(1, std::min(size / src.w, size / src.h));
    const u32 ow = src.w * k, oh = src.h * k, ox = (size - ow) / 2, oy = (size - oh) / 2;
    out.w = out.h = size;
    out.rgba.assign(std::size_t(size) * size * 4, 0);
    for (u32 y = 0; y < oh; ++y)
        for (u32 x = 0; x < ow; ++x)
            std::memcpy(&out.rgba[(std::size_t(y + oy) * size + (x + ox)) * 4], &src.rgba[(std::size_t(y / k) * src.w + (x / k)) * 4], 4);
    return true;
}

// A w x h rectangle at (x, y) of `src`; false when it does not lie inside the image.
bool CropImage(const Image& src, u32 x, u32 y, u32 w, u32 h, Image& out) {
    out = {};
    if (!src.Valid() || w == 0 || h == 0 || x > src.w || y > src.h || w > src.w - x || h > src.h - y)
        return false;
    out.w = w;
    out.h = h;
    out.rgba.resize(std::size_t(w) * h * 4);
    for (u32 r = 0; r < h; ++r)
        std::memcpy(&out.rgba[std::size_t(r) * w * 4], &src.rgba[(std::size_t(y + r) * src.w + x) * 4], std::size_t(w) * 4);
    return true;
}

} // namespace

bool KeepEntry(std::string_view p) {
    if (!EndsWith(p, ".uexp") && !EndsWith(p, ".ufont"))
        return false;
    if (EndsWith(p, ".ufont"))
        return p.find("/content/fonts/") != std::string_view::npos;
    if (p.find("/content/ui/materials/hotbar") != std::string_view::npos || p.find("/content/ui/materials/gamepad/_switch/") != std::string_view::npos)
        return true;
    // 0.0.23: the map tab's marker pictures (Pins/questmarker, Pins/player_dot, treasuremarker) live under ui/materials/map/; the index did not keep them (device run 19b: "entry not found")
    if (p.find("/content/ui/materials/map/") != std::string_view::npos)
        return true;
    return EndsWith(p, "_icon.uexp") || EndsWith(p, "_gearicon.uexp");
}

std::string NormaliseItemId(std::string_view raw) {
    std::string s;
    if (raw.size() > 128)
        raw = raw.substr(0, 128);
    for (const char c : raw) {
        if (c >= 'A' && c <= 'Z')
            s += static_cast<char>(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            s += c;
    }
    return s;
}

Art::Art(ReadFn read, std::string overlay_prefix, std::string base_prefix)
    : read_(std::move(read)), overlay_prefix_(std::move(overlay_prefix)), base_prefix_(std::move(base_prefix)) {}

std::string Art::last_error() const {
    std::lock_guard<std::mutex> lk(mu_);
    return error_;
}

namespace {
std::uint32_t MsSince(std::chrono::steady_clock::time_point t0) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    return static_cast<std::uint32_t>(std::max<long long>(1, ms)); // 1 at least: 0 means "not done"
}
} // namespace

bool Art::EnsureIndex(bool with_base) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!ready_.load(std::memory_order_relaxed)) {
        const auto t0 = std::chrono::steady_clock::now();
        for (const char* name : kOverlayPaks) {
            std::string err;
            if (pak_.AddPak(read_, overlay_prefix_ + name, KeepEntry, &err)) {
                ++paks_ok_;
            } else {
                ++paks_failed_;
                error_ = err;
            }
        }
        if (paks_ok_ == 0)
            return false;
        BuildIconIndex();
        PublishCounts();
        hud_art_.store(HasLocked("UI/Materials/HotBar2/SlotBig/bigslot") && HasLocked("UI/Materials/HotBar/heart_frame") &&
                           HasLocked("UI/Materials/HotBar/heart_color") && HasLocked("UI/Materials/GamePad/_switch/SWITCH-256xGridCoreUIPw2"),
                       std::memory_order_release);
        index_ms.store(MsSince(t0), std::memory_order_relaxed);
        ready_.store(true, std::memory_order_release);
    }
    if (with_base && !base_loaded_) {
        base_loaded_ = true;
        const auto t0 = std::chrono::steady_clock::now();
        for (const char* name : kBasePaks) {
            std::string err;
            if (pak_.AddPak(read_, base_prefix_ + name, KeepEntry, &err))
                ++paks_ok_;
            else
                ++paks_failed_; // a host without the "base:" source simply has none
        }
        BuildIconIndex();
        PublishCounts();
        base_ms.store(MsSince(t0), std::memory_order_relaxed);
    }
    return true;
}

void Art::PublishCounts() {
    n_paks_ok.store(static_cast<u32>(paks_ok_), std::memory_order_relaxed);
    n_paks_failed.store(static_cast<u32>(paks_failed_), std::memory_order_relaxed);
    n_entries.store(static_cast<u32>(pak_.size()), std::memory_order_relaxed);
    n_icons.store(static_cast<u32>(icons_.size()), std::memory_order_relaxed);
}

void Art::BuildIconIndex() {
    icons_.clear();
    pak_.ForEach([&](const std::string& path, const PakEntry&) {
        const bool icon = EndsWith(path, "_icon.uexp"), gear = EndsWith(path, "_gearicon.uexp");
        if (!icon && !gear)
            return;
        const std::size_t slash = path.find_last_of('/');
        const std::string_view file = std::string_view(path).substr(slash == std::string::npos ? 0 : slash + 1);
        if (!StartsWith(file, "t_"))
            return;
        const std::size_t cut = icon ? 10 : 14; // "_icon.uexp" / "_gearicon.uexp"
        if (file.size() <= 2 + cut)
            return;
        const std::string id = NormaliseItemId(file.substr(2, file.size() - 2 - cut));
        if (id.empty())
            return;
        IconRef& r = icons_[id];
        std::string& slot = icon ? r.icon : r.gear;
        if (slot.empty() || path < slot) // deterministic when two folders share an id
            slot = path;
    });
}

std::string Art::IndexReport() const {
    std::lock_guard<std::mutex> lk(mu_);
    return "paks " + std::to_string(paks_ok_) + " ok " + std::to_string(paks_failed_) + " failed, entries " + std::to_string(pak_.size()) +
           ", icons " + std::to_string(icons_.size());
}

bool Art::ReadEntry(const std::string& path, std::vector<u8>& out, std::string* why) {
    PakIndex::Located l;
    bool found;
    {
        std::lock_guard<std::mutex> lk(mu_);
        found = pak_.Locate(path, l);
    }
    if (!found) {
        EnsureIndex(true); // a miss: the base game's paks may hold it (no-op when they were read already)
        std::lock_guard<std::mutex> lk(mu_);
        found = pak_.Locate(path, l);
    }
    if (!found) {
        if (why)
            *why = "not in the index";
        return false;
    }
    if (!PakIndex::ReadLocated(read_, l, out)) {
        if (why)
            *why = "found but unreadable (" + std::string(l.e.compressed ? "compressed" : "read or size check failed") + ")";
        return false;
    }
    return true;
}

bool Art::HasLocked(const std::string& texture) const {
    PakIndex::Located l;
    return SafeTexturePath(texture) && pak_.Locate("dungeons/content/" + texture + ".uexp", l);
}

bool Art::HasTexture(const std::string& texture) {
    std::lock_guard<std::mutex> lk(mu_);
    return HasLocked(texture);
}

bool Art::LoadTexture(const std::string& texture, int mip, u32 want_w, u32 want_h, Image& out, std::string* why) {
    out = {};
    auto fail = [&](const char* t) {
        if (why)
            *why = t;
        return false;
    };
    if (!SafeTexturePath(texture))
        return fail("bad texture path");
    if (!ready_.load(std::memory_order_acquire) && !EnsureIndex())
        return fail("no pak could be read");
    std::vector<u8> bytes;
    std::string rwhy;
    if (!ReadEntry("dungeons/content/" + texture + ".uexp", bytes, &rwhy))
        return fail(rwhy.empty() ? "entry not found or unreadable" : rwhy.c_str());
    CookedTexture tex;
    if (!ParseCooked(bytes.data(), bytes.size(), tex, why))
        return false;
    int use = mip;
    if (use < 0)
        use = want_w > 0 && want_h > 0 ? PickMip(tex, want_w, want_h) : PickMip(tex, 1u << 20, 1u << 20);
    if (use < 0)
        return fail("no decodable mip");
    Image img;
    if (!DecodeMip(bytes.data(), bytes.size(), tex, static_cast<std::size_t>(use), img, why))
        return false;
    if (mip < 0 && want_w > 0 && want_h > 0 && (img.w != want_w || img.h != want_h))
        return BoxResample(img, want_w, want_h, out) || fail("resample failed");
    out = std::move(img);
    return true;
}

IconMatch Art::MatchIcon(std::string_view raw_id, bool wait) {
    IconMatch m;
    m.how = "none";
    if (!ready_.load(std::memory_order_acquire))
        return m;
    const std::string n = NormaliseItemId(raw_id);
    if (n.empty())
        return m;
    std::unique_lock<std::mutex> lk(mu_, std::defer_lock);
    if (wait) {
        lk.lock();
    } else if (!lk.try_lock()) {
        m.how = "busy";
        return m;
    }
    auto usable = [&](const std::string& k) {
        const auto it = icons_.find(k);
        return it != icons_.end() && (!it->second.icon.empty() || !it->second.gear.empty());
    };
    if (usable(n)) {
        m.key = n;
        m.how = "exact";
        return m;
    }
    // a prefix the game puts on an id and its icon folder does not
    static constexpr const char* kPrefixes[] = {"item", "artifact", "equipment", "melee", "ranged", "armor", "bp"};
    for (const char* p : kPrefixes) {
        const std::size_t pl = std::strlen(p);
        if (n.size() > pl + 3 && n.compare(0, pl, p) == 0 && usable(n.substr(pl))) {
            m.key = n.substr(pl);
            m.how = "prefix";
            return m;
        }
    }
    // the id the game names its icon folder after, with a trailing "item" ("FireworksArrow" -> T_FireworksArrowItem_Icon)
    if (usable(n + "item")) {
        m.key = n + "item";
        m.how = "suffix-item";
        return m;
    }
    // the longest icon id the raw id ends with (at least 6 letters and 70 percent of the id), when it is the only one that long
    std::string best;
    bool tie = false;
    for (const auto& kv : icons_) {
        const std::string& k = kv.first;
        if (k.size() < 6 || k.size() * 10 < n.size() * 7 || k.size() >= n.size() || n.compare(n.size() - k.size(), k.size(), k) != 0)
            continue;
        if (k.size() > best.size()) {
            best = k;
            tie = false;
        } else if (k.size() == best.size()) {
            tie = true;
        }
    }
    if (!best.empty() && !tie && usable(best)) {
        m.key = best;
        m.how = "suffix";
    }
    return m;
}

bool Art::LoadIcon(const std::string& id, u32 size, Image& out, std::string* why) {
    out = {};
    if (size < 4 || size > 256) {
        if (why)
            *why = "bad icon size";
        return false;
    }
    IconRef ref;
    {
        std::lock_guard<std::mutex> lk(mu_);
        const auto it = icons_.find(id);
        if (it == icons_.end()) {
            if (why)
                *why = "no such icon id";
            return false;
        }
        ref = it->second;
    }
    auto strip = [](const std::string& p) { return p.substr(std::strlen("dungeons/content/"), p.size() - std::strlen("dungeons/content/") - 5); };
    if (!ref.icon.empty()) {
        Image img;
        std::string w;
        // the large icon (DXT5 with a mip chain): the smallest mip that covers the slot, area-averaged to it
        if (LoadTexture(strip(ref.icon), -1, size, size, img, &w)) {
            if (img.w == size && img.h == size) {
                out = std::move(img);
                return true;
            }
            if (BoxResample(img, size, size, out))
                return true;
        }
        if (why)
            *why = "icon: " + w;
    }
    if (!ref.gear.empty()) {
        Image img;
        std::string w;
        if (LoadTexture(strip(ref.gear), 0, 0, 0, img, &w) && UpscaleCentered(img, size, out))
            return true;
        if (why)
            *why = "gear icon: " + w;
    }
    return false;
}

std::shared_ptr<const FontAtlas> Art::Font() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (font_)
            return font_;
    }
    if (!ready_.load(std::memory_order_acquire) && !EnsureIndex())
        return nullptr;
    const auto t0 = std::chrono::steady_clock::now();
    for (const char* path : kFontPaths) {
        std::vector<u8> bytes;
        if (!ReadEntry(path, bytes))
            continue;
        auto atlas = std::make_shared<FontAtlas>();
        std::string why;
        if (RasteriseFont(bytes.data(), bytes.size(), *atlas, 2, &why)) {
            std::lock_guard<std::mutex> lk(mu_);
            font_ = atlas;
            font_ms.store(MsSince(t0), std::memory_order_relaxed);
            font_ready_.store(true, std::memory_order_release);
            return font_;
        }
        std::lock_guard<std::mutex> lk(mu_);
        error_ = std::string("font ") + path + ": " + why;
    }
    return nullptr;
}

bool Art::FontPage(u32 page, Image& out) {
    out = {};
    const auto atlas = Font();
    if (!atlas || page >= atlas->pages.size())
        return false;
    out.w = FontAtlas::kPageW;
    out.h = FontAtlas::kPageH;
    PageToRgba(*atlas, page, out.rgba);
    return true;
}

bool Art::LoadKey(const std::string& key, Image& out) {
    out = {};
    constexpr std::string_view kPrefix = "module:mcd:";
    if (key.size() > 300 || key.compare(0, kPrefix.size(), kPrefix) != 0) {
        ++images_failed;
        return false;
    }
    const std::string rest = key.substr(kPrefix.size());
    std::vector<std::string_view> parts = Split(rest, ':');
    // An optional last part "g<percent>" (1..100) greys and dims the finished image (the cooling / unusable look of an icon).
    unsigned grey = 0;
    if (parts.size() >= 3 && parts.back().size() >= 2 && parts.back().size() <= 4 && parts.back()[0] == 'g') {
        u32 pct = 0;
        if (ParseUint(parts.back().substr(1), 100, pct) && pct >= 1) {
            grey = pct;
            parts.pop_back();
        }
    }
    bool ok = false;
    if (parts.size() >= 2 && parts[0] == "tex") {
        int mip = 0;
        u32 w = 0, h = 0;
        bool sized = false;
        if (parts.size() == 3 && parts[2].size() > 1 && parts[2][0] == 'm') {
            u32 k = 0;
            if (ParseUint(parts[2].substr(1), TexLimits::kMaxMips - 1, k))
                mip = static_cast<int>(k);
            else
                mip = -2;
        } else if (parts.size() == 3 && parts[2].size() > 2 && parts[2][0] == 's') {
            const std::string_view dims = parts[2].substr(1);
            const std::size_t x = dims.find('x');
            sized = x != std::string_view::npos && ParseUint(dims.substr(0, x), TexLimits::kMaxSide, w) && ParseUint(dims.substr(x + 1), TexLimits::kMaxSide, h) && w > 0 && h > 0;
            mip = sized ? -1 : -2;
        } else if (parts.size() != 2) {
            mip = -2;
        }
        if (mip != -2)
            ok = LoadTexture(std::string(parts[1]), mip, w, h, out);
    } else if ((parts.size() == 6 || parts.size() == 8) && parts[0] == "crop") {
        // crop:<texture>:<x>:<y>:<w>:<h>[:<outw>:<outh>] -- a rectangle of mip 0, box-resampled to outw x outh when given
        u32 v[6] = {};
        bool good = true;
        for (std::size_t i = 0; i < parts.size() - 2; ++i)
            good = good && ParseUint(parts[i + 2], TexLimits::kMaxSide, v[i]);
        if (good && v[2] > 0 && v[3] > 0) {
            Image full;
            if (LoadTexture(std::string(parts[1]), 0, 0, 0, full) && CropImage(full, v[0], v[1], v[2], v[3], out)) {
                ok = true;
                if (parts.size() == 8) {
                    Image scaled;
                    ok = v[4] > 0 && v[5] > 0 && BoxResample(out, v[4], v[5], scaled);
                    if (ok)
                        out = std::move(scaled);
                    else
                        out = {};
                }
            }
        }
    } else if (parts.size() == 3 && parts[0] == "icon") {
        u32 size = 0;
        if (ParseUint(parts[2], 256, size))
            ok = LoadIcon(std::string(parts[1]), size, out);
    } else if (parts.size() == 2 && parts[0] == "fontpage") {
        u32 page = 0;
        if (ParseUint(parts[1], FontAtlas::kMaxPages, page))
            ok = FontPage(page, out);
    }
    if (ok && grey)
        GreyDim(out, grey);
    const bool is_icon = !parts.empty() && parts[0] == "icon", is_page = !parts.empty() && parts[0] == "fontpage";
    if (ok) {
        ++images_served;
        if (is_icon)
            ++served_icons;
        else if (is_page)
            ++served_fontpages;
    } else {
        ++images_failed;
        if (is_icon)
            ++failed_icons;
        else if (is_page)
            ++failed_fontpages;
    }
    return ok;
}

std::uint32_t UintFromJson(const char* json, const char* key, std::uint32_t lo, std::uint32_t hi, std::uint32_t fallback) {
    if (!json || !key)
        return fallback;
    const std::string text(json, strnlen(json, 1u << 20));
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t p = text.find(needle);
    if (p == std::string::npos)
        return fallback;
    p = text.find(':', p);
    if (p == std::string::npos)
        return fallback;
    while (++p < text.size() && (text[p] == ' ' || text[p] == '\t' || text[p] == '\n' || text[p] == '\r'))
        ;
    std::uint64_t v = 0;
    std::size_t n = 0;
    while (p < text.size() && text[p] >= '0' && text[p] <= '9' && n < 9) {
        v = v * 10 + std::uint64_t(text[p] - '0');
        ++p;
        ++n;
    }
    return n == 0 ? fallback : static_cast<std::uint32_t>(std::clamp<std::uint64_t>(v, lo, hi));
}

std::string IconKey(std::string_view icon, unsigned px) { return "module:mcd:icon:" + std::string(icon) + ":" + std::to_string(px); }

std::string GreyKey(std::string_view key, unsigned percent) { return key.empty() ? std::string() : std::string(key) + ":g" + std::to_string(percent); }

std::string IconDiagText(std::string_view slot_key, std::string_view id_safe, std::string_view icon_key, std::string_view how) {
    std::string out = "id " + std::string(id_safe);
    if (!icon_key.empty())
        return out + " icon " + std::string(icon_key) + " by " + std::string(how);
    if (slot_key == "potion")
        return out + " has no item icon of its own, the page draws the game HUD bottle potion empty";
    return out + " has no icon";
}

} // namespace McdArt
