// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
// FANTASY LIFE i: the game's own UI art (frames, gauges, icons, portraits, map chrome), decoded at runtime from the
// player's IoStore and served as module images "module:fli:art:<name>". Nothing of the game is shipped.
//
// Names (all pictures are decoded at their native size, mip 0, straight (non-premultiplied) RGBA8 as the host's image
// sink expects; the alpha is the game's own):
//   panel            tex_window_000260      192x192  9-slice window, insets l/t/r/b = see kPanelSlice
//   gauge_track      tex_com_gauge_001020   48x20    gauge background
//   gauge_hp         tex_com_gauge_000010   48x20    green fill
//   gauge_sp         tex_com_gauge_000020   48x20    cyan fill
//   gauge_exp        tex_com_gauge_000030   48x20    orange fill
//   nameplate        tex_character_000020   504x192  character name plate
//   mapframe         tex_map_100600         80x80    round map frame
//   mapmask          tex_map_100610         80x80    its mask
//   logo             tex_icon_logo_000000   1024x1024 the game's title logo (BC7, one mip; L10N/en copy first)
//   marker:player    tex_icon_map_mui000000 32x32    the player's arrow
//   marker:<NNNNNN>  tex_icon_map_mui<NNNNNN>        any other map marker (000100 .. 000400, 010000 .. 010400, ...)
//   life:<lifeId>    tex_icon_life_{b,c,g,w}NN_000040 96x96   "life0004", "life4" or "4": 1-4 b01-04, 5-7 c01-03, 8 g01, 9-14 w01-06
//   chr:<id>         tex_icon_chrXXXXVV     256x256  portrait; <id> is a companion's param id ("para_chr002500") or "chr002500"
//   chrs:<id>        Chr_small tex_icon_chrXXXX1V     small portrait (variant 00..04 maps to 10)
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "fli_iostore.h"
#include "fli_texture.h"

namespace FliArt {

// 9-slice insets {left, top, right, bottom} of "panel" in source pixels (measured from the decoded texture)
constexpr std::array<int, 4> kPanelSlice{44, 44, 44, 44};

// One place a picture may live: the container (e.g. "pakchunk29-Switch") and the package path below the mount.
struct Source {
    std::string chunk, path;
};
// The candidates for `name` in order (first that exists wins); empty for an unknown name.
std::vector<Source> Resolve(const std::string& name);

// Containers opened on demand and kept; `dir` is the directory of the container files, "pakchunk29-Switch" is appended.
class Loader {
public:
    Loader(FliIo::FileReader read, std::string dir) : read(std::move(read)), dir(std::move(dir)) {}
    // Mip 0 of the named picture; false (with `why`) when unknown / missing / undecodable.
    bool Decode(const std::string& name, FliTex::Image& out, std::string* why = nullptr);
    // Mip 0 of the package whose file name (without extension) is `stem` anywhere in the pak chunks (directory index search,
    // built once per chunk and cached): the Ginormosia minimap tiles "minimap_Map_200000_parts100".
    bool DecodeStem(const std::string& stem, FliTex::Image& out, std::string* why = nullptr);

private:
    FliIo::Container* Chunk(const std::string& chunk);
    bool DecodeAt(const Source& s, FliTex::Image& out, std::string* why);
    FliIo::FileReader read;
    std::string dir;
    std::map<std::string, std::unique_ptr<FliIo::Container>> open;
    std::map<std::string, Source> stem_index; // "minimap_Map_*" packages found so far
    std::set<std::string> walked;             // chunks whose directory index was searched
};

// Asset worker entry: decodes `name` and hands it to `sink`. Keeps its own containers (one asset worker).
bool Load(const EdenDsmodHostApi& host, const std::string& name, void* receiver, EdenDsmodImageSink sink);
// The composite of the HUD minimap's 2x2 tiles, key argument "<areaId>_<lt>" (e.g. "200000_100": tiles
// minimap_Map_200000_parts100, 101, 112, 113 as LT, RT, LB, RB), served as a 1024x1024 picture "module:fli:huge:<arg>".
bool LoadHuge(const EdenDsmodHostApi& host, const std::string& arg, void* receiver, EdenDsmodImageSink sink);
// 0 not requested / loading, 1 decoded and handed over, 2 failed
int HugeStatus(const std::string& arg);

// True once at least one picture was decoded; bind "fli.art_ok" to it.
bool Ok();
// Pictures decoded / failed so far
int Decoded();
int Failed();
// Forgets everything kept from the previous session (the pak index, retry and status tables, counters); called by create().
void ResetSession();

// Writes "[fli] <line>" to stderr, and in research builds (FLI_RESEARCH) also to fli-research.log next to the DM_CTL control
// file; safe from any thread. Used by the art and font loaders.
void Diag(const std::string& line);
// research: write each composed huge-map picture to <dir>/fli-huge-<key>.rgba (empty dir = off)
void SetHugeDumpDir(const std::string& dir);

// "life0004" / "life4" / "4" -> "life0004" style id number 1..14 (0 when not a life id)
int LifeNumber(const std::string& life_id);
// "para_chr002500" / "chr002500" / "002500" -> "chr002500" (empty when not a character id)
std::string ChrId(const std::string& id);
// The full image keys for a bind ("" when the id is not usable): "module:fli:art:life:life0004", "module:fli:art:chr:chr002500"
std::string LifeKey(const std::string& life_id);
std::string ChrKey(const std::string& param_id, bool small = false);

} // namespace FliArt
