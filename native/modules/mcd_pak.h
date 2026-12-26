// SPDX-License-Identifier: GPL-3.0-or-later
//
// Unreal pak (version 8, plain index, entries stored raw) reader for the Minecraft Dungeons companion module. It reads only the
// footer and the index of a pak (through the host's ranged read_romfs), keeps the few entries the module wants in memory, and
// reads one entry's bytes on demand. Nothing of the game is stored in this source: the paks are the player's own files, read
// at run time.
//
// Layout facts (art-probe/NOTES.txt, art-probe/footer.py and pakidx.py, checked against the Switch paks of game 1.17.0.0):
//   footer (last 172 + 17 bytes of the file): ... encrypted u8, magic u32 0x5A6F12E1, version u32 (8), index offset u64,
//     index size u64, index sha1 [20], four 32-byte compression method names.
//   index: mount point FString, entry count i32, then per entry: name FString, offset u64, compressed size u64, size u64,
//     compression u8, sha1 [20], (compression != 0: block count u32 + 16 bytes per block), flags u8, block size u32.
//   entry data: an in-file copy of the record (50 bytes when compression is 0) followed by the bytes.
// Every offset, size and count of a pak is untrusted input: all of them are range checked before use, no allocation is sized by
// an unchecked field, and every string and table has a cap.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace McdArt {

// read_romfs shape: reads `size` bytes of `path` at `offset` into `out`; out == nullptr asks for the file size. Returns the byte
// count (0 on failure).
using ReadFn = std::function<std::size_t(const std::string& path, std::uint64_t offset, void* out, std::size_t size)>;

struct PakLimits {
    static constexpr std::uint64_t kMaxIndexBytes = 64ull << 20; // the biggest index of this game is about 8 MiB
    static constexpr std::uint32_t kMaxEntries = 1000000;        // entries a pak may declare
    static constexpr std::uint32_t kMaxKept = 60000;             // entries kept in memory across all paks
    static constexpr std::uint32_t kMaxPath = 400;               // bytes of one entry name
    static constexpr std::uint32_t kMaxBlocks = 4096;            // compression blocks of one entry
    static constexpr std::uint64_t kMaxEntryBytes = 64ull << 20; // the largest entry ReadEntry returns
    static constexpr std::size_t kInDataHeader = 50;             // record in front of the bytes (compression 0)
};

struct PakEntry {
    std::uint32_t pak{};        // index into PakIndex::paks()
    std::uint64_t offset{};     // of the in-file record
    std::uint64_t size{};       // uncompressed (== stored) size
    bool compressed{};          // compression != 0: listed, never served
};

struct PakFooter {
    std::uint32_t version{};
    std::uint64_t index_offset{};
    std::uint64_t index_size{};
    bool encrypted{};
};

// Parses the last bytes of a pak. `tail` are the final min(file size, 512) bytes. False when the magic is missing, the version is
// not 8, the index is encrypted, or the index range does not lie inside the file.
bool ParseFooter(const std::uint8_t* tail, std::size_t tail_size, std::uint64_t file_size, PakFooter& out);

// Which entries to keep: called with the lower-case path below the mount point ("dungeons/content/..."). Null keeps everything.
using KeepFn = bool (*)(std::string_view lower_path);

struct IndexStats {
    std::uint32_t declared{};  // entries the index declared
    std::uint32_t kept{};      // entries added (not shadowed by an earlier pak)
    std::uint32_t rejected{};  // entries refused (bad range, over the cap, overlapping the index)
};

// Parses an index blob. `data_end` is the offset where the entry bytes must end (the index offset). Returns false when the blob is
// malformed (a cap exceeded, a truncated record, a count that does not match the blob); entries parsed before the fault are not
// added then.
class PakIndex;
bool ParseIndex(const std::uint8_t* idx, std::size_t n, std::uint64_t data_end, std::uint32_t pak_id, KeepFn keep, PakIndex& into,
                IndexStats& stats);

class PakIndex {
public:
    // Reads the footer and the index of `path` and adds its entries. A path already present keeps the earlier pak's entry, so add
    // the highest-priority pak first (update before base, a higher chunk before a lower one). Returns false (and sets *error)
    // when the pak is unusable; nothing is added then.
    bool AddPak(const ReadFn& read, const std::string& path, KeepFn keep, std::string* error, IndexStats* stats = nullptr);

    // Case-insensitive; `path` is below the mount point, with or without a leading "../../../".
    const PakEntry* Find(std::string_view path) const;

    // The entry's bytes (compression 0 only), checking the in-file record against the index. False on any mismatch or when the
    // entry is larger than max_bytes.
    bool Read(const ReadFn& read, const PakEntry& e, std::vector<std::uint8_t>& out, std::uint64_t max_bytes = PakLimits::kMaxEntryBytes) const;

    // Parts of a pak's byte range, for callers that need only the head of a large entry.
    bool ReadRange(const ReadFn& read, const PakEntry& e, std::uint64_t at, std::size_t n, std::vector<std::uint8_t>& out) const;

    // An entry with what is needed to read it without touching the index again (so the read can run outside a lock).
    struct Located {
        PakEntry e;
        std::string pak_path;
        std::uint64_t data_end{};
    };
    bool Locate(std::string_view path, Located& out) const;
    static bool ReadLocated(const ReadFn& read, const Located& l, std::vector<std::uint8_t>& out,
                            std::uint64_t max_bytes = PakLimits::kMaxEntryBytes);

    const std::vector<std::string>& paks() const { return paks_; }
    std::size_t size() const { return map_.size(); }
    template <class F>
    void ForEach(F&& fn) const {
        for (const auto& kv : map_)
            fn(kv.first, kv.second);
    }

    // Used by ParseIndex.
    bool Insert(std::string lower_path, const PakEntry& e);
    std::uint32_t AddPakName(const std::string& path);

private:
    std::vector<std::string> paks_;
    std::vector<std::uint64_t> data_end_;
    std::unordered_map<std::string, PakEntry> map_;
};

// Lower-case ASCII and strip a leading "../" run (the usual mount point "../../../").
std::string NormalisePath(std::string_view p);

} // namespace McdArt
