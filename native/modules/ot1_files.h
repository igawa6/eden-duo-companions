// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: the player's own game files, read at runtime.
// Two version 4 paks (the base and the update, the update wins) with zlib blocks, cooked UE 4.18 packages (DataTables,
// Texture2D) and the plain font files. Nothing decoded here is shipped.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ffr_assets.h"  // ffr::Image, shared with the compositor (ffr_draw)

namespace ot1 {

// Rows and texts by name, whatever the case: the names come from the files and from the running game, which may spell one differently.
struct NameHash { size_t operator()(const std::string& s) const; };
struct NameSame { bool operator()(const std::string& a, const std::string& b) const; };
template <class T> using ByName = std::unordered_map<std::string, T, NameHash, NameSame>;

using ffr::Image;
// read(path, offset, out, size) -> bytes read; out == nullptr -> file size (EdenDsmodHostApi::read_romfs)
using RomRead = std::function<size_t(const char*, uint64_t, void*, size_t)>;

// One tagged property value of a cooked DataTable row.
struct Value {
    enum class Kind : uint8_t { None, Int, Real, Text, List, Struct } kind = Kind::None;
    int64_t i = 0;
    double f = 0;
    std::string s;  // names, strings, enum constants ("E::NewEnumerator3"), soft object paths, texts
    std::vector<Value> list;
    std::vector<std::pair<std::string, Value>> fields;

    const Value& operator[](const char* name) const;  // a struct's field (an empty value when there is none)
    const Value& at(size_t n) const;                  // a list's item (an empty value when there is none)
    int Int(int def = 0) const { return kind == Kind::Int ? int(i) : kind == Kind::Real ? int(f) : def; }
    double Real(double def = 0) const { return kind == Kind::Real ? f : kind == Kind::Int ? double(i) : def; }
    bool Named() const { return kind == Kind::Text && !s.empty() && s != "None"; }
};
using Table = std::vector<std::pair<std::string, Value>>;  // row name, row
// An object of a cooked package, with the values that differ from its class. One that points to another object of the package has
// that one's index as a whole number.
struct PackageObject {
    std::string cls, name;
    int index = 0, outer = 0;
    Value fields;
};

// "Money_2_4F0A...": blueprint structs suffix their members with an index and a GUID; the plain name.
std::string PlainName(const std::string& n);

class GameFiles {
public:
    bool Open(const RomRead& read, std::string& err);
    bool ok() const { return !files_.empty(); }
    size_t count() const { return files_.size(); }
    // Paths under Kingship/Content/, with their extension.
    bool Has(const std::string& path) const { return files_.count(path) != 0; }
    bool Read(const std::string& path, std::vector<uint8_t>& out) const;
    // Paths under Kingship/Content/ without an extension.
    bool ReadTable(const std::string& path, Table& out) const;
    bool ReadTexture(const std::string& path, Image& out) const;
    // The objects of these classes in a package.
    bool ReadObjects(const std::string& path, const std::vector<std::string>& classes, std::vector<PackageObject>& out) const;
    // GameText<LANG>: label -> text
    bool ReadTexts(const std::string& path, ByName<std::string>& out) const;

private:
    struct Entry {
        uint8_t pak;
        bool zlib;
        uint64_t off, size;
        uint32_t first, blocks;  // in blocks_
        uint32_t block_size;
    };
    bool OpenPak(const std::string& path, uint8_t index, std::string& err);
    RomRead read_;
    std::vector<std::string> paks_;
    std::unordered_map<std::string, Entry> files_;
    std::vector<std::pair<uint64_t, uint64_t>> blocks_;
};

// Parsers, for the tests.
bool ParseTable(const std::vector<uint8_t>& uasset, const std::vector<uint8_t>& uexp, Table& out);
bool ParseObjects(const std::vector<uint8_t>& uasset, const std::vector<uint8_t>& uexp, const std::vector<std::string>& classes, std::vector<PackageObject>& out);
bool ParseTexture(const std::vector<uint8_t>& uexp, const std::vector<uint8_t>& ubulk, Image& out);
// The Tegra block linear layout of one mip: bytes per row (aligned) and GOBs per block.
struct Tiling { uint32_t stride, block_height; };
Tiling TilingOf(uint32_t width_blocks, uint32_t height_blocks, uint32_t bytes_per_block);

} // namespace ot1
