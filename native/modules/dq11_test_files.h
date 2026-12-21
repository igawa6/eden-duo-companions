// SPDX-License-Identifier: GPL-3.0-or-later
// Made-up files for the DQ XI module's host tests, laid out the way the game's are (no game data).
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "dq11_pak.h"

namespace dq11::test {

using Bytes = std::vector<u8>;

inline void Put32(Bytes& b, std::size_t at, u32 v) {
    for (int i = 0; i < 4; ++i)
        b[at + i] = static_cast<u8>(v >> (8 * i));
}

/// One BC1 block of a single colour (RGB565): colour 0 = c, colour 1 = 0, every pixel index 0.
inline void SolidBlock(u8* at, unsigned c565) {
    std::memset(at, 0, 8);
    at[0] = static_cast<u8>(c565);
    at[1] = static_cast<u8>(c565 >> 8);
}

/// A cooked Texture2D .uexp as the game stores its map pictures: {w, h, 1, 8}, "PF_DXT1", 16 other bytes, the bulk
/// header {0x48, size, size, u64 offset}, the DXT1 blocks, then {w, h}. Every 4x4 block gets colours[i % size].
inline Bytes MapTexture(u32 w, u32 h, const std::vector<unsigned>& colours, TexPin* pin) {
    const u32 format_at = 32, data_at = format_at + 8 + 36, data_bytes = (w / 4) * (h / 4) * 8;
    Bytes b(data_at + data_bytes + 8 + 4, 0xEE);
    Put32(b, format_at - 16, w);
    Put32(b, format_at - 12, h);
    Put32(b, format_at - 8, 1);
    Put32(b, format_at - 4, 8);
    std::memcpy(b.data() + format_at, "PF_DXT1", 8);
    Put32(b, data_at - 20, 0x48);
    Put32(b, data_at - 16, data_bytes);
    Put32(b, data_at - 12, data_bytes);
    Put32(b, data_at - 8, 0x1234);
    Put32(b, data_at - 4, 0);
    for (u32 i = 0; i < data_bytes / 8; ++i)
        SolidBlock(b.data() + data_at + i * 8, colours[i % colours.size()]);
    Put32(b, data_at + data_bytes, w);
    Put32(b, data_at + data_bytes + 4, h);
    if (pin)
        *pin = TexPin{w, h, format_at, data_at, data_bytes};
    return b;
}

/// A pak block holding `data` as one stored LZ5 sub-block: level 20, flag 0x80, u24 length, the bytes.
inline Bytes StoredBlock(const u8* data, std::size_t n) {
    Bytes b{20, 0x80, static_cast<u8>(n), static_cast<u8>(n >> 8), static_cast<u8>(n >> 16)};
    b.insert(b.end(), data, data + n);
    return b;
}

/// A made-up pak archive: `before` filler bytes, then one member (the v4 in-data entry header, 53 bytes + u32 count +
/// 16 per block, then its blocks, each 64 KiB of `file` stored), then filler. Fills in the pin for that member.
inline Bytes Pak(const Bytes& file, std::size_t before, PicturePin* pin, std::vector<u32>* blocks) {
    constexpr std::size_t kBlock = 0x10000;
    Bytes stored;
    blocks->clear();
    for (std::size_t at = 0; at < file.size(); at += kBlock) {
        const auto block = StoredBlock(file.data() + at, std::min(kBlock, file.size() - at));
        blocks->push_back(static_cast<u32>(block.size()));
        stored.insert(stored.end(), block.begin(), block.end());
    }
    const std::size_t head = 53 + 4 + 16 * blocks->size();
    Bytes pak(before, 0xAB);
    Bytes header(head, 0x11);
    pak.insert(pak.end(), header.begin(), header.end());
    pak.insert(pak.end(), stored.begin(), stored.end());
    pak.insert(pak.end(), 100, 0xCD);
    const std::span<const u8> span(pak.data() + before, head + stored.size());
    *pin = PicturePin{"T_Hud_Map_Test_Open", 0, before, static_cast<u32>(span.size()), static_cast<u32>(file.size()), 0,
                      static_cast<u32>(blocks->size()), Crc32(span), Crc32(file), TexPin{}};
    return pak;
}

/// read_romfs over in-memory archives (path -> bytes); with out == nullptr the size.
inline RomfsRead Reader(const std::vector<std::pair<std::string, Bytes>>& files) {
    return [&files](const char* path, u64 offset, void* out, std::size_t size) -> std::size_t {
        for (const auto& [name, bytes] : files) {
            if (name != path)
                continue;
            if (!out)
                return bytes.size();
            if (offset > bytes.size() || size > bytes.size() - offset)
                return 0;
            std::memcpy(out, bytes.data() + offset, size);
            return size;
        }
        return 0;
    };
}

} // namespace dq11::test
