// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
// FANTASY LIFE i UI font, read at runtime from the player's own pakchunk0-Switch.pak and rasterised into a paged
// DSMod font atlas (nothing of the game is shipped):
//   1. Game/Content/menu/_test/font/FOT-RodinNTLGPro-DB.ufont   (the game's UI face; a plain OpenType/CFF blob)
//   2. Engine/Content/EngineFonts/Faces/RobotoBold.ufont, RobotoRegular.ufont   (UE's own TrueType fallback)
//   3. neither readable: Loader::Ensure returns 0 and the module declines, so the runtime keeps its default font.
// The .pak is a UE 4.27 pak (version 11, Oodle blocks, unencrypted index): FliIo only reads IoStore containers, so this
// file carries a minimal pak reader and reuses FliIo's Oodle (Kraken_Decompress) decoder.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "fli_iostore.h"

namespace FliFont {

// Same layout as EdenDsmodFontGlyph (static_assert'ed in 0100755017EE0000.cpp).
struct Glyph {
    std::uint16_t x, y, w, h;
    std::int16_t bearing_x, bearing_y;
    std::uint16_t advance;
};

constexpr int kCap = 20;                // cap height in atlas pixels == FontMetrics::line_height: text_scale 4 (4 * 5 px) draws 1:1
constexpr std::uint32_t kPageW = 1024;  // atlas page width; the manifest's "font_page_h" is kPageH
constexpr std::uint32_t kPageH = 1024;
constexpr std::uint32_t kFirstCodepoint = 0x20;

enum Source : int { SourceNone = 0, SourceRodin = 1, SourceRoboto = 2 };

struct Atlas {
    std::uint32_t line_height{kCap};
    std::uint32_t first_codepoint{kFirstCodepoint};
    std::vector<Glyph> glyphs;                    // dense run: codepoint = first_codepoint + index; missing ones are w = h = 0
    std::vector<std::vector<std::uint8_t>> pages; // kPageW x kPageH coverage (8 bit) per page; glyph y / kPageH = the page
    std::vector<std::uint32_t> present;           // every codepoint that has a drawn or blank glyph (research / tests)
    std::vector<std::uint32_t> pua;               // private-use codepoints the font maps (E000..F8FF); not in the atlas
    int pixel_size{};                             // the em size the font was scaled to (cap height = kCap)
};

// A UE pak (v11, unencrypted index). `read` is the host's file reader; `path` the file ("Game/Content/Paks/pakchunk0-Switch.pak").
class Pak {
public:
    bool Open(FliIo::FileReader read, const std::string& path);
    // `name` below the mount point ("../../../" stripped): "Game/Content/menu/_test/font/FOT-RodinNTLGPro-DB.ufont"
    bool ReadFile(std::string_view name, std::vector<std::uint8_t>& out) const;
    bool Has(std::string_view name) const { return files.count(std::string{name}) != 0; }
    std::size_t Count() const { return files.size(); }

private:
    FliIo::FileReader read;
    std::string path;
    std::vector<std::string> methods; // compression method names, by number from 1
    std::vector<std::uint8_t> encoded;
    std::unordered_map<std::string, std::uint32_t> files; // name -> offset into `encoded`
};

// The font file inside a .ufont blob (finds the OpenType/TrueType signature at 0 or after a short header); empty span if none.
std::pair<const std::uint8_t*, std::size_t> FontBytes(const std::vector<std::uint8_t>& blob);

// Rasterises ASCII, Latin-1, Latin Extended-A and a few punctuation/symbol runs at cap height `cap`. False if the font can't be parsed.
bool Rasterise(const std::vector<std::uint8_t>& blob, int cap, Atlas& out);

// An atlas page as RGBA8 (white, coverage in alpha), kPageW x kPageH.
void PageRgba(const Atlas& a, std::uint32_t page, std::vector<std::uint8_t>& rgba);

// Builds the atlas once from the pak (thread-safe; a failed attempt may be retried).
class Loader {
public:
    // `chunk0` is the pakchunk0 container path without extension (".../Paks/pakchunk0-Switch"). Returns the Source used (0 = none).
    int Ensure(const FliIo::FileReader& read, const std::string& chunk0, int skip_below = SourceRodin); // skip_below = SourceRoboto: tests the fallback
    int Status() const { return status.load(std::memory_order_acquire); } // fli.font_ok: 0 none / not yet, 1 Rodin, 2 Roboto
    const std::atomic<int>* StatusPtr() const { return &status; }
    std::shared_ptr<const Atlas> Get() const;

private:
    mutable std::mutex mu;
    std::shared_ptr<const Atlas> atlas;
    std::atomic<int> status{0};
};

} // namespace FliFont
