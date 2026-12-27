// DRAGON QUEST XI S: the monsters' pictures. The game has none of its 3D monsters, but its 2D mode has one of nearly every kind, drawn for
// that mode's fights. They are read at run time from the player's own game files (dq11_sprites.inc: places and checksums only).
//
// A file: 1, 12 (where the data starts), then the size as told by the game, 4 more than the pixels; width and height (two bytes each); then
// the RGBA pixels, packed: a byte of eight flags, highest first, each for a plain byte (0) or two bytes (1) of 4 bits length - 3 and 12
// bits distance - 1.
#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "dq11_pak.h"
#include "dq11_tex.h"

namespace dq11 {

struct SpritePin {
    u32 pak;         ///< index into kPakPaths
    u64 offset;      ///< its header in the archive
    u32 span;        ///< header and contents
    u32 raw;         ///< the file's size
    u32 first_block; ///< into kSpriteBlocks
    u32 block_count; ///< 0: the archive has it as it is
    u32 crc_stored, crc_decoded;
};

int SpriteCount();
/// The picture of a monster ("M057_E001", or a variant's id such as "M005_E001_S01"): into the pins, -1 if there is none.
int SpriteOf(std::string_view monster);
/// The picture of kMonsters[monster].
int SpriteOfEntry(int monster);

/// The file, checked against its checksums.
std::optional<std::vector<u8>> ReadSprite(int sprite, const RomfsRead& read, std::string* why = nullptr);
/// The picture in it, without the empty border.
std::optional<Image> DecodeSprite(std::span<const u8> file);
/// The picture as large as fits into a square, in its middle, its pixels kept sharp.
Image SpriteOn(const Image& sprite, u32 side);

} // namespace dq11
