// DRAGON QUEST XI S (01006C300E9F0000), build 1719AABF: build-pinned reads of the player's own pak members.
// The archives are UE4 pak v4 (legacy index, not encrypted). The module never reads the index: each member it needs is
// pinned (dq11_maps.inc) as {pak, entry offset, span, raw size, LZ5 block lengths, CRC-32 of the
// stored span, CRC-32 of the decoded file}. A read fetches the span through host read_romfs, checks the stored CRC
// before anything is decoded, decodes each 64 KiB block with dq_lz5_decode (bounds checked), then checks the decoded CRC.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dq11_tex.h"

namespace dq11 {

using u64 = std::uint64_t;

struct PicturePin {
    const char* name;  ///< T_Hud_Map_<area>_Open
    u32 pak;           ///< index into kPakPaths
    u64 offset;        ///< FPakEntry (in-data header) offset in the archive
    u32 span;          ///< header + every stored block, contiguous
    u32 raw;           ///< decoded .uexp size
    u32 first_block;   ///< index into kBlocks
    u32 block_count;
    u32 crc_stored;
    u32 crc_decoded;
    TexPin tex;
};
struct CameraPin {
    u32 picture;
    float cx, cy, width; ///< picture centre in world units and the world width it shows (square)
};
struct RowPin {
    const char* row;     ///< DT_UIMapInfo row name, e.g. "F01_1F_03"
    u32 picture;
    int camera;          ///< -1: no camera found for this row
};
inline constexpr const char* kPakPaths[] = {"romfs:JackGame/Content/Paks/pakchunk0-Switch.pak",
                                             "romfs:JackGame/Content/Paks/pakchunk1-Switch.pak"};

/// host read_romfs: bytes read (0 on failure); with out == nullptr the file size.
using RomfsRead = std::function<std::size_t(const char* path, u64 offset, void* out, std::size_t size)>;

std::uint32_t Crc32(std::span<const u8> bytes);

/// The decoded member, or nothing (why says which check failed).
std::optional<std::vector<u8>> ReadMember(const PicturePin& pin, std::span<const u32> blocks, const RomfsRead& read,
                                          std::string* why = nullptr);

} // namespace dq11
