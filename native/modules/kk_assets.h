// Kakarot companion: read UI art, fonts and text from the player's own game files.
// Host-independent so it can be tested on Linux; kk_module.cpp adapts it to the Eden ABI.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <ostream>
#include <string>
#include <vector>

namespace kk {

// (path, offset, out, size) -> bytes read; out == nullptr returns the file size.
using Reader = std::function<size_t(const std::string&, uint64_t, void*, size_t)>;

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // straight RGBA8
    bool Empty() const { return w <= 0 || h <= 0; }
};

struct PakEntry {
    uint64_t offset = 0, csize = 0, usize = 0;
    uint32_t method = 0, header = 0;
    std::vector<std::pair<uint64_t, uint64_t>> blocks;  // relative to offset
};

class Pak {
public:
    bool Open(const Reader& read, const std::string& path, std::string* why);
    const PakEntry* Find(const std::string& path) const;  // "AT/Content/..."
    bool Read(const Reader& read, const PakEntry& e, std::vector<uint8_t>& out) const;
    const std::map<std::string, PakEntry>& Entries() const { return entries_; }
    const std::string& Path() const { return path_; }
private:
    std::string path_;
    std::map<std::string, PakEntry> entries_;
};

class Library {
public:
    // Opens every pak of the game that exists (patch paks first, they win).
    int Open(const Reader& read, std::string* log);
    bool ReadFile(const std::string& path, std::vector<uint8_t>& out) const;
    // A texture by asset name ("Micon20") or full path without extension.
    bool Texture(const std::string& name, Image& out) const;
    // "kk:x:<name>[:@x,y,w,h][:%scale]" or "kk:t:..." (see RenderText).
    bool Load(const std::string& key, Image& out);
    bool Has(const std::string& name) const;  // a texture with this base name exists
    // English game text (messageData) by row name, "" when missing.
    std::string Text(const std::string& key);
    bool TextReady() const { return text_loaded_; }
    size_t Paks() const { return paks_.size(); }
private:
    bool Fonts();
    bool RenderText(const std::string& spec, Image& out);
    Reader read_;
    std::vector<std::unique_ptr<Pak>> paks_;
    std::map<std::string, std::string> names_;  // lowercase basename -> path without .uexp
    struct Font;
    std::vector<std::shared_ptr<Font>> fonts_;
    std::map<std::string, std::string> text_;
    bool text_loaded_ = false;
};

bool DecodeTexture(const std::vector<uint8_t>& uexp, Image& out, std::string* why = nullptr);
void LoadMessages(const std::vector<uint8_t>& asset, const std::vector<uint8_t>& exp,
                  std::map<std::string, std::string>& out);

}  // namespace kk
