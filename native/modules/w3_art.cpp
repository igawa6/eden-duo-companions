// SPDX-License-Identifier: GPL-3.0-or-later
#include "w3_art.h"
#include <algorithm>
#include <charconv>

namespace w3 {
namespace {
constexpr std::string_view KeyPrefix = "module:w3:";
constexpr std::uint32_t Block = 6; // ASTC 6x6

std::optional<int> Int(std::string_view s) {
    int v = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (s.empty() || ec != std::errc{} || end != s.data() + s.size() || v < 0)
        return std::nullopt;
    return v;
}
std::vector<std::string_view> Split(std::string_view s) {
    std::vector<std::string_view> parts;
    while (true) {
        const std::size_t slash = s.find('/');
        parts.push_back(s.substr(0, slash));
        if (slash == std::string_view::npos)
            return parts;
        s.remove_prefix(slash + 1);
    }
}
const Hub* HubById(std::string_view id) {
    for (const auto& h : Hubs())
        if (id == h.id)
            return &h;
    return nullptr;
}
// "<prefix>gameplay\gui_new\maps\<tiles>\level<L>\tile<X>x<Y>.jpg" -> hub, L, x, y
struct ParsedTile {
    const Hub* hub;
    int level, x, y;
};
std::optional<ParsedTile> ParseTileName(std::string_view name) {
    for (const auto& h : Hubs()) {
        const std::string head = std::string(h.prefix) + "gameplay\\gui_new\\maps\\" + h.tiles + "\\level";
        if (!name.starts_with(head))
            continue;
        std::string_view rest = name.substr(head.size());
        const std::size_t sep = rest.find("\\tile");
        const std::size_t x = rest.find('x', sep == std::string_view::npos ? 0 : sep + 5);
        if (sep == std::string_view::npos || x == std::string_view::npos || !rest.ends_with(".jpg"))
            return std::nullopt;
        const auto l = Int(rest.substr(0, sep));
        const auto tx = Int(rest.substr(sep + 5, x - sep - 5));
        const auto ty = Int(rest.substr(x + 1, rest.size() - 4 - x - 1));
        if (!l || !tx || !ty || *l > MaxLevel || *tx >= (1 << *l) || *ty >= (1 << *l))
            return std::nullopt;
        return ParsedTile{&h, *l, *tx, *ty};
    }
    return std::nullopt;
}
void Blit(Rgba& dst, const Rgba& src, std::uint32_t x0, std::uint32_t y0) {
    for (std::uint32_t y = 0; y < src.height && y0 + y < dst.height; ++y) {
        const std::uint32_t n = std::min(src.width, dst.width - std::min(dst.width, x0));
        std::copy_n(src.rgba.data() + std::size_t{y} * src.width * 4, std::size_t{n} * 4,
                    dst.rgba.data() + (std::size_t{y0 + y} * dst.width + x0) * 4);
    }
}
} // namespace

Rgba Resize(const Rgba& img, std::uint32_t width, std::uint32_t height) {
    Rgba out{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4, 0)};
    if (!img.width || !img.height || img.rgba.size() < std::size_t{img.width} * img.height * 4)
        return out;
    for (std::uint32_t y = 0; y < height; ++y) {
        std::uint32_t sy0 = static_cast<std::uint32_t>(std::uint64_t{y} * img.height / height);
        std::uint32_t sy1 = static_cast<std::uint32_t>(std::uint64_t{y + 1} * img.height / height);
        if (sy1 <= sy0)
            sy1 = sy0 + 1;
        for (std::uint32_t x = 0; x < width; ++x) {
            std::uint32_t sx0 = static_cast<std::uint32_t>(std::uint64_t{x} * img.width / width);
            std::uint32_t sx1 = static_cast<std::uint32_t>(std::uint64_t{x + 1} * img.width / width);
            if (sx1 <= sx0)
                sx1 = sx0 + 1;
            std::uint32_t sum[4]{};
            for (std::uint32_t sy = sy0; sy < sy1; ++sy)
                for (std::uint32_t sx = sx0; sx < sx1; ++sx)
                    for (int c = 0; c < 4; ++c)
                        sum[c] += img.rgba[(std::size_t{sy} * img.width + sx) * 4 + c];
            const std::uint32_t n = (sy1 - sy0) * (sx1 - sx0);
            for (int c = 0; c < 4; ++c)
                out.rgba[(std::size_t{y} * width + x) * 4 + c] = static_cast<std::uint8_t>((sum[c] + n / 2) / n);
        }
    }
    return out;
}

bool HubArt::Has(int level, int x, int y) const {
    if (level < 0 || level >= static_cast<int>(present.size()) || x < 0 || y < 0)
        return false;
    const int n = 1 << level;
    return x < n && y < n && present[level][static_cast<std::size_t>(y) * n + x];
}

const HubArt* Index::For(const Hub& hub) const {
    for (const auto& h : hubs)
        if (h.hub == &hub)
            return &h;
    return nullptr;
}

std::vector<std::string> DefaultCaches() {
    std::vector<std::string> caches;
    for (int i = 0; i <= 12; ++i)
        caches.push_back("content/content" + std::to_string(i) + "/texture.cache");
    caches.push_back("content/patch0/texture.cache");
    caches.push_back("aoc:/dlc/bob/content/texture.cache");
    return caches;
}

Art::Art(Romfs romfs, const SwfPin& swf, std::vector<std::string> caches)
    : romfs_(std::move(romfs)), swf_(swf), caches_(std::move(caches)) {}

void Art::SetAstcDecoder(AstcDecoder decode) {
    std::scoped_lock lock{mutex_};
    decode_ = std::move(decode);
}

const Index& Art::Build() {
    if (index_)
        return *index_;
    auto index = std::make_unique<Index>();
    tiles_ = MapTiles(romfs_, caches_);
    std::vector<HubSettings> settings;
    if (const auto csv = ReadBundleFile(romfs_, SettingsBundle, SettingsFile))
        settings = ParseMinimapSettings(std::string_view(reinterpret_cast<const char*>(csv->data()), csv->size()));
    index->missing = settings.empty() || tiles_.empty();
    std::vector<HubArt> all;
    for (const auto& h : Hubs()) {
        HubArt a;
        a.hub = &h;
        for (int l = 0; l <= MaxLevel; ++l)
            a.present.emplace_back(std::size_t{1} << (2 * l), false);
        all.push_back(std::move(a));
    }
    for (const auto& [name, entry] : tiles_)
        if (const auto t = ParseTileName(name))
            all[static_cast<std::size_t>(t->hub - Hubs().data())].present[t->level][static_cast<std::size_t>(t->y) * (1 << t->level) + t->x] = true;
    for (auto& a : all) {
        const auto any = [&a](int l) {
            return std::find(a.present[l].begin(), a.present[l].end(), true) != a.present[l].end();
        };
        int lo = -1, hi = -1;
        const auto row = std::find_if(settings.begin(), settings.end(),
                                      [&a](const HubSettings& s) { return s.key == a.hub->settings; });
        if (*a.hub->settings && row != settings.end()) {
            a.size = row->size;
            lo = std::clamp(row->min_lod, 0, MaxLevel);
            hi = std::clamp(row->max_lod, lo, MaxLevel);
        } else if (a.hub->fixed_size > 0) {
            a.size = a.hub->fixed_size;
            for (int l = 1; l <= MaxLevel; ++l)
                if (any(l)) {
                    if (lo < 0)
                        lo = l;
                    hi = l;
                }
        }
        if (!(a.size > 0) || lo < 0)
            continue;
        a.base_level = lo;
        for (int l = lo; l <= hi; ++l)
            if ((1024u << l) / 2 > BaseSide && any(l))
                a.detail_levels.push_back(l);
        if (const auto pins = ReadBundleFile(romfs_, a.hub->pins_from, a.hub->pins_file))
            a.pins = ParsePins(*pins);
        index->hubs.push_back(std::move(a));
    }
    index_ = std::move(index);
    ready_.store(index_.get(), std::memory_order_release);
    return *index_;
}

std::optional<Rgba> Art::DecodeTile(const HubArt& hub, int level, int x, int y) {
    if (!decode_ || !hub.Has(level, x, y))
        return std::nullopt;
    const auto it = tiles_.find(TileName(*hub.hub, level, x, y));
    if (it == tiles_.end())
        return std::nullopt;
    const auto blocks = ReadTileBlocks(romfs_, it->second);
    Rgba img{it->second.width, it->second.height, {}};
    if (!blocks || !decode_(blocks->data(), blocks->size(), img.width, img.height, Block, Block, img.rgba) ||
        img.rgba.size() != std::size_t{img.width} * img.height * 4)
        return std::nullopt;
    return img;
}

std::optional<Rgba> Art::Atlas(int atlas) {
    if (atlas_tried_[atlas])
        return atlas_[atlas];
    if (!decode_)
        return std::nullopt;
    atlas_tried_[0] = atlas_tried_[1] = true;
    const auto file = ReadBundleFile(romfs_, WorldmapBundle, WorldmapFile);
    for (int a = 0; file && a < 2; ++a) {
        std::uint32_t w = 0, h = 0;
        const auto blocks = SwfAtlas(*file, swf_, a, w, h);
        Rgba img{w, h, {}};
        if (blocks && decode_(blocks->data(), blocks->size(), w, h, Block, Block, img.rgba) &&
            img.rgba.size() == std::size_t{w} * h * 4)
            atlas_[a] = std::move(img);
    }
    return atlas_[atlas];
}

std::optional<Rgba> Art::LoadImage(std::string_view key) {
    std::scoped_lock lock{mutex_};
    if (!key.starts_with(KeyPrefix))
        return std::nullopt;
    const Index& index = Build();
    const auto parts = Split(key.substr(KeyPrefix.size()));
    if (parts.size() == 1 && parts[0] == "ready")
        return Rgba{1, 1, {0, 0, 0, 0}};
    if (parts.size() == 2 && parts[0] == "icon") {
        const auto rect = IconFor(parts[1]);
        if (!rect)
            return std::nullopt;
        const auto atlas = Atlas(rect->atlas);
        if (!atlas || rect->x1 <= rect->x0 || rect->y1 <= rect->y0 ||
            static_cast<std::uint32_t>(rect->x1) > atlas->width ||
            static_cast<std::uint32_t>(rect->y1) > atlas->height)
            return std::nullopt;
        // centred in a square: map markers are drawn square
        const std::uint32_t w = static_cast<std::uint32_t>(rect->x1 - rect->x0);
        const std::uint32_t h = static_cast<std::uint32_t>(rect->y1 - rect->y0);
        const std::uint32_t side = std::max(w, h), ox = (side - w) / 2, oy = (side - h) / 2;
        Rgba out{side, side, std::vector<std::uint8_t>(std::size_t{side} * side * 4, 0)};
        for (std::uint32_t y = 0; y < h; ++y)
            std::copy_n(atlas->rgba.data() + ((static_cast<std::size_t>(rect->y0) + y) * atlas->width + static_cast<std::size_t>(rect->x0)) * 4,
                        std::size_t{w} * 4, out.rgba.data() + (std::size_t{oy + y} * side + ox) * 4);
        return out;
    }
    const Hub* hub = parts.size() >= 2 ? HubById(parts[1]) : nullptr;
    const HubArt* art = hub ? index.For(*hub) : nullptr;
    if (!art)
        return std::nullopt;
    if (parts.size() == 2 && parts[0] == "base") {
        if (!decode_)
            return std::nullopt;
        const int n = 1 << art->base_level;
        const std::uint32_t side = BaseSide / static_cast<std::uint32_t>(n);
        Rgba out{BaseSide, BaseSide, std::vector<std::uint8_t>(std::size_t{BaseSide} * BaseSide * 4, 0)};
        bool any = false;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                if (const auto t = DecodeTile(*art, art->base_level, x, y)) {
                    Blit(out, Resize(*t, side, side), static_cast<std::uint32_t>(x) * side,
                         static_cast<std::uint32_t>(n - 1 - y) * side);
                    any = true;
                }
        return any ? std::optional<Rgba>{std::move(out)} : std::nullopt;
    }
    if (parts.size() == 5 && parts[0] == "tile") {
        const auto l = Int(parts[2]), x = Int(parts[3]), y = Int(parts[4]);
        if (!l || !x || !y)
            return std::nullopt;
        const auto t = DecodeTile(*art, *l, *x, *y);
        if (!t)
            return std::nullopt;
        return Resize(*t, (t->width + 1) / 2, (t->height + 1) / 2);
    }
    return std::nullopt;
}

} // namespace w3
