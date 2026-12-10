// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// UE 4.27 IoStore container (.utoc + .ucas), TOC versions 3 and 6 (FANTASY LIFE i): file paths from the directory
// index, chunks by id, Oodle blocks with a small decompressed-block cache.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace FliIo {

// Reads `size` bytes of `file` at `offset` into `out` (null: returns the file size); returns the bytes read.
using FileReader = std::function<std::size_t(const std::string& file, std::uint64_t offset, void* out, std::size_t size)>;

enum class ChunkType : std::uint8_t { ExportBundleData = 2, BulkData = 3 };

class Container {
public:
    // `base` is the container's path without extension, e.g. ".../Paks/pakchunk21-Switch"
    bool Open(FileReader read, const std::string& base);

    // the TOC entry of a file, by its path below the mount point ("Game/Content/...uasset")
    std::optional<std::uint32_t> Find(std::string_view path) const;
    // the TOC entry of another chunk of the same package (e.g. the BulkData of an ExportBundleData entry)
    std::optional<std::uint32_t> Sibling(std::uint32_t entry, ChunkType type) const;
    bool Read(std::uint32_t entry, std::vector<std::uint8_t>& out) const;
    // Reads `size` bytes of the (uncompressed) chunk starting at `offset`; decodes only the blocks it touches.
    bool ReadRange(std::uint32_t entry, std::uint64_t offset, std::uint64_t size, std::uint8_t* out) const;

    int Version() const { return version; }
    std::size_t Entries() const { return offlen.size(); }
    std::uint8_t Type(std::uint32_t entry) const { return ids[entry][11]; }
    std::uint64_t Size(std::uint32_t entry) const { return offlen[entry].second; }
    // every file path with its entry (research only: builds the whole list)
    void Walk(const std::function<void(const std::string&, std::uint32_t)>& visit) const;

private:
    struct Dir {
        std::uint32_t name, child, sibling, file;
    };
    struct File {
        std::uint32_t name, next, entry;
    };
    struct Block {
        std::uint64_t offset;
        std::uint32_t compressed, size;
        std::uint8_t method;
    };

    std::string_view Name(std::uint32_t i) const;
    void WalkDir(std::uint32_t dir, const std::string& prefix,
                 const std::function<void(const std::string&, std::uint32_t)>& visit) const;

    // decompressed block `b`, from the cache or the container; null on failure
    const std::uint8_t* BlockData(std::uint64_t b) const;

    static constexpr std::size_t CacheSlots = 4;
    struct Slot {
        std::uint64_t block{~0ull};
        std::uint64_t stamp{};
        std::vector<std::uint8_t> data;
    };
    mutable Slot cache[CacheSlots];
    mutable std::uint64_t clock{};
    mutable std::vector<std::uint8_t> packed; // scratch
    int version{};

    FileReader read;
    std::string base;
    std::uint32_t block_size{};
    std::uint64_t partition_size{};
    std::vector<std::array<std::uint8_t, 12>> ids;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> offlen;
    std::vector<Block> blocks;
    std::vector<bool> oodle; // per compression method index
    std::string mount;
    std::vector<Dir> dirs;
    std::vector<File> files;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> strings; // offset and length in `string_data`
    std::string string_data;
};

} // namespace FliIo
