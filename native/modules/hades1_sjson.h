// SPDX-FileCopyrightText: Copyright 2026 Sickops
// Hades (2020) copy of the Hades II companion's hades2_sjson (by Sickops), kept separate so the two
// companions never share code; adapted for Hades 1 (see tools/hades/README.md).
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/mods/dsmod_module_abi.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Hades1 {

struct TextEntry {
    std::string display_name;
    std::string description;
    std::string raw_description;
    /// TraitText entries like the Arcana cards declare only `InheritFrom = "<ParentId>"`; the
    /// visible name lives on the parent entry. NameOr follows this chain.
    std::string inherit;
};

/// Loads localized text entries from Hades II RomFS .sjson files (e.g. TraitText, CodexText, HelpText).
class SjsonCatalog {
public:
    /// Load all text tables from the player's RomFS for `lang` (e.g. "en", "fr", "de", "es", "it",
    /// "pt-BR", "pl", "ru", "uk", "el", "tr", "ja", "ko", "zh-CN", "zh-TW"), falling back to "en".
    void LoadFromRomfs(const EdenDsmodHostApi& host, std::string_view lang = "fr",
                       std::string_view root = ""); // root: RomFS prefix (Hades 1: "Content/")

    bool IsLoaded() const { return loaded_; }
    const std::string& LoadedLang() const { return loaded_lang_; }

    /// Look up DisplayName for an Id (returns nullptr if missing).
    const TextEntry* Find(std::string_view id) const;

    /// Convenience: returns DisplayName or falls back to id.
    std::string NameOr(std::string_view id) const;

    /// Returns cleaned Description following InheritFrom if empty on id itself.
    std::string DescOr(std::string_view id) const;

    /// Resolves `{$TooltipData...}` tokens using `lookup(key)` before cleaning formatting tags.
    std::string FormatDescription(
        std::string_view id,
        const std::function<std::string(std::string_view key)>& lookup) const;

    /// Strip Hades II inline formatting tags ({#...}, {!...}, {$...}) and collapse newlines.
    static std::string CleanText(std::string_view raw);
    /// CleanText with {$Keywords.X} resolved from the loaded entries (the active language).
    std::string Clean(std::string_view raw) const;

    const std::unordered_map<std::string, TextEntry>& Entries() const { return entries_; }

private:
    bool LoadFile(const EdenDsmodHostApi& host, const char* path);
    void ParseSjson(std::string_view content);
    void ResolveEntries();

    bool loaded_ = false;
    std::string loaded_lang_;
    std::unordered_map<std::string, TextEntry> entries_;
};

} // namespace Hades1
