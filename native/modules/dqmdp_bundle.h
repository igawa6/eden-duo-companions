// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST MONSTERS: The Dark Prince (0100A77018EA0000): reads picture bytes out of the player's own game files.
// A map file is a UnityFS archive (LZ4 blocks); a picture in it is ASTC, stored in the console's block-linear order.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace dqmdp {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using RomfsRead = std::function<bool(const char* path, u64 offset, void* out, std::size_t size)>;

/// One LZ4 block; true only if it fills `out` exactly without leaving either buffer.
bool Lz4Decode(std::span<const u8> in, std::span<u8> out);

/// `size` bytes at `at` of the archive's unpacked data; unpacks only the blocks that hold them.
std::optional<std::vector<u8>> ReadBundleRange(const RomfsRead& read, const char* path, u64 at, u64 size, std::string* why = nullptr);

/// 16-byte blocks from block-linear (gobs of 64 x 8 bytes, `block_height` gobs high) to row order; nothing if `in` is short.
std::optional<std::vector<u8>> Untile(std::span<const u8> in, u32 blocks_wide, u32 blocks_high, u32 block_height);

} // namespace dqmdp
