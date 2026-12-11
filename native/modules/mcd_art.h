// SPDX-License-Identifier: GPL-3.0-or-later
//
// The module's asset layer: finds the game's own HUD art, item icons and UI font in the player's paks at run time (through the
// host's read_romfs), decodes them in memory and serves RGBA8 images and font atlas pages under `module:mcd:...` keys. Nothing
// the game ships is stored in this source or in the package; a failure of any step means the key is not served and the page
// keeps its package-drawn look.
//
// Keys (load_image):
//   module:mcd:tex:<entry path below Dungeons/Content, no extension>[:m<k>]       one mip of a texture at its own size
//   module:mcd:tex:<path>:s<W>x<H>                                                  the best mip box-resampled to W x H
//   module:mcd:crop:<path>:<x>:<y>:<w>:<h>[:<outw>:<outh>]                          a rectangle of mip 0 (box-resampled to outw x outh when given)
//   module:mcd:icon:<normalised item id>:<N>                                        the item's icon, N x N (4..256)
//   module:mcd:fontpage:<p>                                                         page p of the UI font atlas (RGBA, white, coverage in alpha)
// Any of the four may end in ":g<percent>" (1..100): the image is made grey (Rec. 601 luma) and multiplied by percent / 100, alpha kept.
//   Every image is served at the exact size the page draws it (the resize happens here, box filter in premultiplied alpha), so the
//   page's nearest-neighbour blit is 1:1.
// Bytes (load_data): module:mcd:font -> a short tag; the font itself goes through decode_font (mcd_font.h).
#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "mcd_font.h"
#include "mcd_pak.h"
#include "mcd_tex.h"

namespace McdArt {

// Which entries of the paks are kept in memory (the HUD art, the Switch glyph sheet, UI fonts, item icons).
bool KeepEntry(std::string_view lower_path);

// Item ids are matched case-insensitively with everything but letters and digits removed.
std::string NormaliseItemId(std::string_view raw);

// `"key": <digits>` from a JSON text (the manifest the module is given), clamped to [lo, hi]; `fallback` when absent, not a plain
// number or the text is null. Reads at most 1 MiB. No parser: the keys the module asks for are plain top level numbers.
std::uint32_t UintFromJson(const char* json, const char* key, std::uint32_t lo, std::uint32_t hi, std::uint32_t fallback);
// The key the page asks for an item icon at: "module:mcd:icon:<icon>:<px>"; and its greyed twin (":g<percent>" appended; "" for "").
std::string IconKey(std::string_view icon, unsigned px);
std::string GreyKey(std::string_view key, unsigned percent);
// The words the page's diagnostics show for an item id and the icon decision (`id_safe` already passed DiagSafe). The potion slot never shows an item icon: the
// page draws the game's own HUD bottle there (UI/Materials/HotBar/potion_empty) for every potion, and the paks hold no per-item picture of it, so "no icon"
// there means "the game's bottle is drawn" and says so.
std::string IconDiagText(std::string_view slot_key, std::string_view id_safe, std::string_view icon_key, std::string_view how);

struct IconRef {
    std::string icon; // lower-case entry path of T_<Id>_Icon.uexp ("" if none)
    std::string gear; // lower-case entry path of T_<Id>_GearIcon.uexp ("" if none)
};

struct IconMatch {
    std::string key;  // normalised id of the folder/texture that matched ("" = no match)
    std::string how;  // "exact", "prefix", "suffix", "none" (diagnostics)
};

class Art {
public:
    explicit Art(ReadFn read, std::string overlay_prefix = "", std::string base_prefix = "base:/");

    // Reads the footers and indexes of the paks once (thread safe). `with_base` adds the base game's paks (lower priority) too.
    // Returns false when no pak could be read.
    bool EnsureIndex(bool with_base = false);
    bool IndexReady() const { return ready_.load(std::memory_order_acquire); }
    std::string IndexReport() const; // "paks 5 ok 0 failed, entries 3112, icons 1087" (takes the lock)
    // The same numbers without a lock (for the sampling thread).
    std::atomic<std::uint32_t> n_paks_ok{0}, n_paks_failed{0}, n_entries{0}, n_icons{0};
    // 0.0.7: how long the work took (milliseconds, 0 = not done yet): the first index (the update's paks), the base game's paks, the font.
    std::atomic<std::uint32_t> index_ms{0}, base_ms{0}, font_ms{0};
    bool FontReady() const { return font_ready_.load(std::memory_order_acquire); }

    const PakIndex& pak() const { return pak_; }

    // The raw bytes of an entry ("dungeons/content/..." without extension handling: give the full name with .uexp).
    bool ReadEntry(const std::string& path, std::vector<std::uint8_t>& out, std::string* why = nullptr);

    // A texture entry decoded to RGBA8. `texture` is the path below Dungeons/Content without extension, e.g.
    // "UI/Materials/HotBar2/Heart/heart_main". mip < 0 picks the best mip for (want_w, want_h) and resamples to it when
    // want_w > 0; mip >= 0 returns exactly that mip.
    bool LoadTexture(const std::string& texture, int mip, std::uint32_t want_w, std::uint32_t want_h, Image& out, std::string* why = nullptr);

    // Items: which icon belongs to a raw item id (ItemInstance.ItemIdName).
    // wait = false: gives up with how == "busy" when another thread is indexing (for the sampling thread, which must not block).
    IconMatch MatchIcon(std::string_view raw_id, bool wait = true);
    bool LoadIcon(const std::string& normalised_id, std::uint32_t size, Image& out, std::string* why = nullptr);

    // True when the index holds the texture (path below Dungeons/Content, no extension). No pak I/O.
    bool HasTexture(const std::string& texture);
    // True when the textures the dock cannot do without are in the index (decided when the index is built; lock free).
    bool HudArtPresent() const { return hud_art_.load(std::memory_order_acquire); }

    // Serves a load_image key (see the header comment). False for an unknown or failing key.
    bool LoadKey(const std::string& key, Image& out);

    // The UI font (built once, shared). Null when the font could not be read or parsed.
    std::shared_ptr<const FontAtlas> Font();
    // Page p of the font atlas as RGBA8.
    bool FontPage(std::uint32_t page, Image& out);

    std::string last_error() const;

    // counters (diagnostics)
    std::atomic<std::uint32_t> images_served{0}, images_failed{0};
    // by kind of key (0.0.7): item icons and font pages (the rest is the HUD art: tex / crop keys)
    std::atomic<std::uint32_t> served_icons{0}, failed_icons{0}, served_fontpages{0}, failed_fontpages{0};

private:
    void BuildIconIndex();
    void PublishCounts();

    ReadFn read_;
    std::string overlay_prefix_, base_prefix_;
    mutable std::mutex mu_;
    PakIndex pak_;
    std::map<std::string, IconRef> icons_;
    bool base_loaded_{false};
    int paks_ok_{0}, paks_failed_{0};
    std::string error_;
    std::atomic<bool> ready_{false};
    std::shared_ptr<const FontAtlas> font_;
    std::atomic<bool> font_ready_{false};
    std::atomic<bool> hud_art_{false};
    bool HasLocked(const std::string& texture) const; // mu_ held
};

} // namespace McdArt
