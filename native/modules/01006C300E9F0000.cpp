// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition (01006C300E9F0000) companion module, build 1719AABF.
// Serves the game's own area map pictures to the bottom screen ("module:map/<picture index>"), read from the player's
// pak through read_romfs (dq11_pak.h) and decoded at up to 1100 px a side (dq11_tex.h). Which picture, and the hero's arrow on it,
// come from live memory (dq11_world.h, read-only): the area row the game's own map shows, and the hero's place and facing.
// The parchment the pictures are painted on is taken out (dq11_ink.h), and the area's pickups are marked, a switch per kind,
// with a card for a tapped one (dq11_pickups.h). Windows, icons ("module:ui/<name>") and the font are the game's own (dq11_ui.h).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <optional>
#include <cmath>
#include <limits>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "dq11_ink.h"
#include "dq11_live.h"
#include "dq11_maps.h"
#include "dq11_pickups.h"
#include "dq11_ui.h"
#include "dq11_world.h"

namespace {
constexpr std::uint64_t TitleId = UINT64_C(0x01006C300E9F0000);
constexpr const char* Builds[]{"1719AABFA5EAE42B"}; // update v196608 (1.0.3)
constexpr const char* MapKey = "module:map/";
constexpr const char* UiKey = "module:ui/";
constexpr const char* GreyKey = "grey-"; // before a picture's name: the same in grey, for what the hero already has
constexpr const char* FontKey = "module:font/0";
constexpr const char* KindName[dq11::kKinds]{"chest", "sparkle", "gather", "pot", "book", "service", "travel"};

EdenDsmodBool SupportsBuild(const char* id) {
    if (!id || std::strlen(id) < 16)
        return EDEN_DSMOD_FALSE;
    for (const char* b : Builds) {
        int i = 0;
        while (i < 16 && std::toupper(static_cast<unsigned char>(id[i])) == b[i])
            ++i;
        if (i == 16)
            return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}

struct Companion {
    int picture = -1;  ///< the picture last published as map.src (kept through loading screens)
    std::string why;   ///< the last reason no hero was read, logged once per change
    std::optional<dq11::Arrow> arrow; ///< the arrow last published (SteadyArrow)
    bool shown = false;               ///< whether map.me_x / map.me_y last held a place
    int pins_picture = -1, pins_camera = -1; ///< what `pins` was made for
    std::vector<dq11::Pin> pins;             ///< every pickup of the page
    std::vector<int> slots;                  ///< marker slot -> pickup, as last published
    int card = -1;                           ///< the tapped pickup
    std::map<std::uint32_t, std::string> names; ///< the game's names already looked up (dq11::ReadItems)
    std::vector<dq11::Mark> marks;           ///< per dq11::kPickups: there, collected, or not to be shown; empty: not known yet
    dq11::FlagIndex flags;
    std::uint64_t there_at = 0;              ///< when that was last read (ms)
    std::string there_said;                  ///< the last count logged
    // Shared with LoadImage, which runs on the host's own threads:
    std::mutex mu;
    std::shared_ptr<const std::vector<dq11::u8>> text;   ///< the item names, once read
    std::shared_ptr<const std::vector<dq11::u8>> titles; ///< the map titles, once read
    bool text_tried = false;
    std::unique_ptr<const dq11::Paper> paper; ///< LoadImage only (its calls are serialized)
    int row = -1; ///< the map row last seen, for its title
    // The font is asked for through a call that brings no host, so a copy of it is kept (valid for the module's life).
    EdenDsmodHostApi host{};
    std::mutex font_mu;
    std::shared_ptr<const dq11::FontAtlas> font;
};

void* Create(const EdenDsmodHostApi* h, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(h) || h->title_id != TitleId || !h->read_memory || !h->publish_text ||
            !h->read_romfs)
            return nullptr;
        auto* c = new Companion;
        c->host = *h;
        return c;
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    delete static_cast<Companion*>(p);
}
dq11::RomfsRead Reader(const EdenDsmodHostApi* host) {
    return [host](const char* path, std::uint64_t offset, void* out, std::size_t size) {
        return host->read_romfs(host->userdata, path, offset, out, size);
    };
}
void Warn(const EdenDsmodHostApi* host, const std::string& what) {
    if (host->log) host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("DQ XI companion: " + what).c_str());
}

/// The game's font, read and drawn into its atlas once; nothing while it cannot be read.
std::shared_ptr<const dq11::FontAtlas> Font(Companion& c) {
    const std::lock_guard lock(c.font_mu);
    if (!c.font) {
        std::string why;
        const auto file = dq11::ReadMember(dq11::kFont, dq11::kUiBlocks, Reader(&c.host), &why);
        auto atlas = file ? dq11::RasteriseFont(*file) : std::nullopt;
        if (atlas)
            c.font = std::make_shared<const dq11::FontAtlas>(std::move(*atlas));
        else
            Warn(&c.host, "font: " + (file ? std::string("not a font this can draw") : why));
    }
    return c.font;
}

/// The page's pickups: a marker for each of the kinds switched on, the count of every kind, and the tapped one's card.
void PublishPins(Companion& c, const EdenDsmodHostApi* h, int picture, int camera) {
    if (!h->publish_f64 || !h->publish_i64) return;
    if (picture != c.pins_picture || camera != c.pins_camera) {
        c.pins = dq11::PagePins(picture, camera);
        c.pins_picture = picture, c.pins_camera = camera;
        c.card = -1;
    }
    bool on[dq11::kKinds]{};
    int count[dq11::kKinds]{};
    for (int k = 0; k < dq11::kKinds; ++k)
        on[k] = h->get_i64 && h->get_i64(h->userdata, (std::string("@flag:dq.show_") + KindName[k]).c_str(), 0) != 0;
    const bool open = h->get_i64 && h->get_i64(h->userdata, "@flag:dq.panel", 0) != 0;
    bool lit = open; // the list's button: bright while in use
    for (int k = 0; k < dq11::kKinds; ++k) {
        lit |= on[k];
        h->publish_i64(h->userdata, (std::string("dq.on_") + KindName[k]).c_str(), open && on[k]);
        h->publish_i64(h->userdata, (std::string("dq.off_") + KindName[k]).c_str(), open && !on[k]);
    }
    h->publish_i64(h->userdata, "dq.lit", lit);
    constexpr double None = std::numeric_limits<double>::quiet_NaN();
    double sx = None, sy = None;
    c.slots.clear();
    const bool hide = h->get_i64 && h->get_i64(h->userdata, "@flag:dq.hide_collected", 0) != 0;
    h->publish_i64(h->userdata, "dq.on_collected", open && !hide);
    h->publish_i64(h->userdata, "dq.off_collected", open && hide);
    int have[dq11::kKinds]{};
    const auto taken = [&](int pickup) { return !c.marks.empty() && c.marks[pickup] == dq11::Mark::kTaken; };
    const auto put = [&](const dq11::Pin& pin, bool grey) {
        const int kind = dq11::kPickups[pin.pickup].kind;
        if (!on[kind] || (grey && hide)) return;
        const std::string at = "dq.pin" + std::to_string(c.slots.size());
        h->publish_f64(h->userdata, (at + ".x").c_str(), pin.x);
        h->publish_f64(h->userdata, (at + ".y").c_str(), pin.y);
        h->publish_text(h->userdata, (at + ".src").c_str(), (std::string(UiKey) + (grey ? GreyKey : "") + dq11::PinPicture(dq11::kPickups[pin.pickup])).c_str());
        if (pin.pickup == c.card) sx = pin.x, sy = pin.y;
        c.slots.push_back(pin.pickup);
    };
    for (const auto& pin : c.pins) // what the hero already has, in grey under the rest
        if (taken(pin.pickup)) put(pin, true), ++count[dq11::kPickups[pin.pickup].kind], ++have[dq11::kPickups[pin.pickup].kind];
    for (const auto& pin : c.pins) {
        if (taken(pin.pickup) || (!c.marks.empty() && c.marks[pin.pickup] == dq11::Mark::kNone)) continue; // (another part of the story)
        put(pin, false), ++count[dq11::kPickups[pin.pickup].kind];
    }
    for (int i = static_cast<int>(c.slots.size()); i < dq11::kMaxPins; ++i) {
        const std::string at = "dq.pin" + std::to_string(i);
        h->publish_f64(h->userdata, (at + ".x").c_str(), None);
        h->publish_f64(h->userdata, (at + ".y").c_str(), None);
    }
    if (std::isnan(sx)) c.card = -1; // its kind was switched off, or it was collected and those are hidden
    h->publish_f64(h->userdata, "dq.sel0.x", sx);
    h->publish_f64(h->userdata, "dq.sel0.y", sy);
    h->publish_text(h->userdata, "dq.sel0.src", "module:ui/pointer");
    for (int k = 0; k < dq11::kKinds; ++k)
        h->publish_text(h->userdata, (std::string("dq.n_") + KindName[k]).c_str(), ((k < dq11::kBook && count[k] ? std::to_string(have[k]) + "/" : "") + std::to_string(count[k])).c_str());
    const bool low = c.card >= 0 && sy < 220; // a pickup at the map's foot: its card at the top, not over it
    int rows = 0;
    if (c.card >= 0) {
        std::shared_ptr<const std::vector<dq11::u8>> text;
        {
            const std::lock_guard lock(c.mu);
            text = c.text;
        }
        const auto& pickup = dq11::kPickups[c.card];
        const auto card = dq11::CardFor(pickup, text ? std::span<const dq11::u8>(*text) : std::span<const dq11::u8>(), taken(c.card));
        h->publish_text(h->userdata, "dq.card_title", card.title.c_str());
        for (const auto& row : card.rows) {
            if (rows == dq11::kCardRows) break;
            const std::string at = "dq.card" + std::to_string(rows++);
            h->publish_text(h->userdata, (at + ".name").c_str(), row.name.c_str());
            h->publish_text(h->userdata, (at + ".amount").c_str(), row.amount.c_str());
            h->publish_text(h->userdata, (at + ".src").c_str(), (std::string(UiKey) + row.picture).c_str());
        }
    }
    // the card's window is as tall as its rows: one gate for each height, at the foot and at the top
    for (int n = 1; n <= dq11::kCardRows; ++n) {
        h->publish_i64(h->userdata, ("dq.card_foot" + std::to_string(n)).c_str(), rows == n && !low);
        h->publish_i64(h->userdata, ("dq.card_top" + std::to_string(n)).c_str(), rows == n && low);
    }
    h->publish_i64(h->userdata, "dq.card_top", rows > 0 && low);
}

/// Which pickups the running game has, once a second and at once on a new map.
void ReadThere(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read, const std::string& row, bool now) {
    const auto ms = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    if (!now && c.there_at != 0 && ms - c.there_at < 1000) return;
    c.there_at = ms;
    const auto live = dq11::ReadItems(read, h->main_base, c.names);
    if (!live) return; // loading: keep the last list
    const auto flagged = dq11::Flagged(read, h->main_base, c.names, c.flags);
    c.marks = dq11::Marks(*live, flagged.value_or(std::vector<bool>{}));
    int per[dq11::kKinds]{};
    for (const auto& i : live->items) per[i.kind] += !i.spot;
    std::string said = live->world + ": " + std::to_string(per[dq11::kChest]) + " chests, " + std::to_string(per[dq11::kSparkle]) + " sparkles, " +
                       std::to_string(per[dq11::kGather]) + " gathering spots, " + std::to_string(per[dq11::kPot]) + " pots, " +
                       std::to_string(per[dq11::kBook]) + " bookshelves, " +
                       (flagged ? std::to_string(std::count(flagged->begin(), flagged->end(), true)) + " collected in the whole game" : "no save flags");
    if (said == c.there_said) return;
    c.there_said = said;
    if (h->log) h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("DQ XI companion: " + said + " (map " + row + ")").c_str());
}

void Sample(void* p, const EdenDsmodHostApi* h) {
    try {
        if (!p || !h)
            return;
        auto& c = *static_cast<Companion*>(p);
        const dq11::MemRead read = [h](std::uint64_t a, void* out, std::size_t n) {
            return (!h->is_mapped || h->is_mapped(h->userdata, a, n)) && h->read_memory(h->userdata, a, out, n);
        };
        std::string why;
        const auto hero = dq11::ReadHero(read, h->main_base, &why);
        const auto view = hero ? dq11::PlaceHero(*hero) : std::nullopt;
        constexpr double None = std::numeric_limits<double>::quiet_NaN();
        const bool changed = view && view->picture != c.picture;
        if (view)
            c.picture = view->picture;
        else if (hero)
            why = "no picture for map row " + hero->row;
        if (why != c.why && h->log) {
            if (!why.empty())
                h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("DQ XI companion: " + why).c_str());
            c.why = why;
        }
        if (c.picture >= 0)
            h->publish_text(h->userdata, "map.src", (std::string(MapKey) + std::to_string(c.picture)).c_str());
        if (h->publish_f64) {
            const bool show = view && view->marker;
            const auto now = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                            std::chrono::steady_clock::now().time_since_epoch())
                                                            .count());
            const double heading = show ? view->heading : 0.0;
            if (show) {
                // a new picture or a hidden arrow coming back: place it at once, otherwise steady it
                const dq11::Arrow a = dq11::SteadyArrow(c.shown && !changed ? c.arrow : std::nullopt,
                                                        {view->x, view->y, heading, now});
                c.arrow = a;
                h->publish_f64(h->userdata, "map.me_x", a.x);
                h->publish_f64(h->userdata, "map.me_y", a.y);
                h->publish_f64(h->userdata, "map.me_dir", std::round(a.heading));
            } else {
                h->publish_f64(h->userdata, "map.me_x", None);
                h->publish_f64(h->userdata, "map.me_y", None);
                h->publish_f64(h->userdata, "map.me_dir", 0.0);
                c.arrow.reset();
            }
            c.shown = show;
        }
        if (view) c.row = view->row;
        if (c.row >= 0) {
            std::shared_ptr<const std::vector<dq11::u8>> titles;
            {
                const std::lock_guard lock(c.mu);
                titles = c.titles;
            }
            if (titles) h->publish_text(h->userdata, "dq.title", dq11::ItemName(*titles, dq11::kRowTitleAt[c.row]).c_str());
        }
        if (hero) ReadThere(c, h, read, hero->row, changed);
        if (view)
            PublishPins(c, h, view->picture, view->camera);
        else // a loading screen keeps the last page; before the first area: no markers, no card
            PublishPins(c, h, c.pins_picture, c.pins_camera);
        if (h->publish_i64)
            h->publish_i64(h->userdata, "dq.nomap", c.picture >= 0 && std::strstr(dq11::kPictures[c.picture].name, "NoMap") != nullptr);
    } catch (...) {
    }
}
void Tick(void*, const EdenDsmodHostApi*) {}
void Configure(void*, const EdenDsmodHostExtensions*) {}
/// "pin" <marker slot>: that pickup's card, or closed again. "close": the card closed.
EdenDsmodBool OnAction(void* p, const char* action, std::int64_t arg) {
    if (!p || !action) return EDEN_DSMOD_FALSE;
    auto& c = *static_cast<Companion*>(p);
    if (std::strcmp(action, "close") == 0) {
        c.card = -1;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "pin") != 0 || arg < 0 || arg >= static_cast<std::int64_t>(c.slots.size())) return EDEN_DSMOD_FALSE;
    const int pickup = c.slots[static_cast<std::size_t>(arg)];
    c.card = c.card == pickup ? -1 : pickup;
    return EDEN_DSMOD_TRUE;
}

/// Read once, with the first map: the item names, the map titles, and the bare parchment.
void ReadOnce(Companion& c, const EdenDsmodHostApi* host) {
    const auto read = Reader(host);
    if (!c.text_tried) {
        c.text_tried = true;
        std::string why;
        if (auto text = dq11::ReadMember(dq11::kItemText, dq11::kItemTextBlocks, read, &why)) {
            auto shared = std::make_shared<const std::vector<dq11::u8>>(std::move(*text));
            const std::lock_guard lock(c.mu);
            c.text = std::move(shared);
        } else {
            Warn(host, "item names: " + why);
        }
        if (auto text = dq11::ReadMember(dq11::kTitleText, dq11::kUiBlocks, read, &why)) {
            auto shared = std::make_shared<const std::vector<dq11::u8>>(std::move(*text));
            const std::lock_guard lock(c.mu);
            c.titles = std::move(shared);
        } else {
            Warn(host, "map titles: " + why);
        }
    }
    if (!c.paper) {
        std::vector<std::vector<dq11::u8>> tiles;
        for (const int page : dq11::kPaperPages) {
            std::string why;
            const auto& pin = dq11::kPictures[page];
            const auto file = dq11::ReadMember(pin, dq11::kBlocks, read, &why);
            const auto img = file ? dq11::DecodeMapTexture(*file, pin.tex, 1, &why) : std::nullopt;
            auto tile = img ? dq11::PaperTile(*img) : std::vector<dq11::u8>{};
            if (tile.empty())
                Warn(host, "parchment page " + std::to_string(page) + ": " + why);
            else
                tiles.push_back(std::move(tile));
        }
        c.paper = std::make_unique<const dq11::Paper>(dq11::MakePaper(tiles));
    }
}

/// "module:ui/<name>" → one of the game's interface pictures.
EdenDsmodBool LoadUi(const EdenDsmodHostApi* host, const char* name, void* receiver, EdenDsmodImageSink sink) {
    const bool grey = std::strncmp(name, GreyKey, std::strlen(GreyKey)) == 0;
    if (grey) name += std::strlen(GreyKey);
    const int i = dq11::FindUi(name);
    if (i < 0) return EDEN_DSMOD_FALSE;
    std::string why;
    const auto file = dq11::ReadMember(dq11::kUi[i], dq11::kUiBlocks, Reader(host), &why);
    auto img = file ? dq11::DecodeUiTexture(*file, dq11::kUi[i].tex, &why) : std::nullopt;
    if (!img) {
        Warn(host, std::string("picture ") + name + ": " + why);
        return EDEN_DSMOD_FALSE;
    }
    if (std::strcmp(name, "pointer") == 0) *img = dq11::PointerPicture(*img);
    if (img->rgba.empty()) return EDEN_DSMOD_FALSE;
    if (grey) dq11::Grey(*img);
    sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
    return EDEN_DSMOD_TRUE;
}

/// The interface pictures, the font's page, and "module:map/<index>" → the decoded picture, on black (dq11::MapStep: never over 1100 px a side).
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver,
                        EdenDsmodImageSink sink) {
    try {
        if (!p || !host || !host->read_romfs || !key || !sink) return EDEN_DSMOD_FALSE;
        if (std::strncmp(key, UiKey, std::strlen(UiKey)) == 0) return LoadUi(host, key + std::strlen(UiKey), receiver, sink);
        if (std::strcmp(key, FontKey) == 0) {
            const auto font = Font(*static_cast<Companion*>(p));
            if (!font) return EDEN_DSMOD_FALSE;
            const auto page = dq11::FontPage(*font);
            sink(receiver, page.width, page.height, page.rgba.data(), page.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (std::strncmp(key, MapKey, std::strlen(MapKey)) != 0) return EDEN_DSMOD_FALSE;
        char* end = nullptr;
        const unsigned long i = std::strtoul(key + std::strlen(MapKey), &end, 10);
        if (end == key + std::strlen(MapKey) || *end || i >= std::size(dq11::kPictures))
            return EDEN_DSMOD_FALSE;
        const auto& pin = dq11::kPictures[i];
        auto& c = *static_cast<Companion*>(p);
        ReadOnce(c, host);
        const dq11::RomfsRead read = Reader(host);
        std::string why;
        auto file = dq11::ReadMember(pin, dq11::kBlocks, read, &why);
        if (!file) {
            if (host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("DQ XI companion: map " + std::to_string(i) + ": " + why).c_str());
            return EDEN_DSMOD_FALSE;
        }
        auto img = dq11::DecodeMapTexture(*file, pin.tex, dq11::MapStep(pin.tex), &why);
        if (!img) {
            if (host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("DQ XI companion: map " + std::to_string(i) + ": " + why).c_str());
            return EDEN_DSMOD_FALSE;
        }
        if (std::strstr(pin.name, "NoMap")) // the game's "no map" sheet: plain black, the page says so itself
            for (std::size_t k = 0; k < img->rgba.size(); ++k) img->rgba[k] = k % 4 == 3 ? 255 : 0;
        else if (!std::strstr(pin.name, "WorldMap")) // (the world maps are painted edge to edge)
            dq11::CutPaper(*img, *c.paper);
        sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

/// The package's font file is only a trigger; the font is the game's own. The host tries again for a while after a false.
EdenDsmodBool DecodeFont(void* p, const std::uint8_t*, std::size_t, void* receiver, EdenDsmodFontSink sink) {
    try {
        const auto font = p && sink ? Font(*static_cast<Companion*>(p)) : nullptr;
        if (!font) return EDEN_DSMOD_FALSE;
        std::vector<EdenDsmodFontGlyph> glyphs;
        glyphs.reserve(font->glyphs.size());
        for (const auto& g : font->glyphs) glyphs.push_back({g.x, g.y, g.w, g.h, g.bearing_x, g.bearing_y, g.advance});
        sink(receiver, dq11::kFontCap, dq11::kFontFirst, glyphs.data(), static_cast<std::uint32_t>(glyphs.size()));
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0,
                             EDEN_DSMOD_MODULE_ABI_HASH, TitleId, "DRAGON QUEST XI S",
                             EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ, &SupportsBuild, &Create, &Destroy,
                             &Sample, &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions),
                                           EDEN_DSMOD_EXT_HASH, &Configure, &OnAction, &LoadImage};
const EdenDsmodFontExtensions FontExtensions{EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH,
                                             &DecodeFont};
} // namespace
DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExtensions)
