// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/mods/dsmod_module_extensions.h"

namespace totk_assets {

struct Image {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint8_t> rgba;
};

struct AstcDecoder {
    void* userdata{};
    EdenDsmodAstcDecoder decode{};
};

using RomfsReader = std::function<std::optional<std::vector<std::uint8_t>>(const std::string&)>;

struct FontAtlas {
    Image atlas;
    std::uint32_t line_height{};
    std::uint32_t first_codepoint{};
    std::vector<EdenDsmodFontGlyph> glyphs;
};

std::shared_ptr<const FontAtlas> BuildFontAtlas(const RomfsReader& read, std::string_view spec_text);
std::optional<std::string> ParseFontSpec(std::span<const std::uint8_t> bytes);
bool WalkSarcArchive(const RomfsReader& read, const std::string& path,
                     const std::function<void(std::string_view, std::span<const std::uint8_t>)>& visitor);

class Decoder {
public:
    explicit Decoder(std::size_t cache_budget = 64 * 1024 * 1024);
    ~Decoder();
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    void SetAstcDecoder(AstcDecoder decoder);
    std::shared_ptr<const Image> Load(const RomfsReader& read, std::string_view key);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace totk_assets
