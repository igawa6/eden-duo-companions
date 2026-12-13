// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hades2_sjson.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

constexpr const char* kSyntheticTraitSjson = R"({
  /* comment */
  lang = "fr"
  Texts = [
    {
      Id = "ZeusWeaponBoon"
      DisplayName = "{#BoldFormat}Frappe {#HighlightFormat}Foudroyante"
      Description = "Votre {#BoldFormat}Attaque{#BaseFormat} inflige {$TooltipData.Stat} degats."
    }
    {
      Id = "ManaBurstCountBoon"
      DisplayName = "Echo Solaire"
      Description = "Vos explosions de mana frappent {$TooltipData.Count} fois.\nEfficace."
    }
    {
      Id = "ChanneledCast"
      DisplayName = "L'Impratatrice"
    }
    {
      Id = "ChannelSlowMetaUpgrade"
      InheritFrom = "ChanneledCast"
    }
    {
      Id = "CodexData_Melinoe_01"
      InheritFrom = "BaseCodexEntry"
      DisplayName = """
        {#CodexItalicFormat}Line 1 with {!Icons.Health} and {!Icons.Mana}.

        {#CodexItalicFormat}Line 2.
      """
    }
  ]
})";

constexpr const char* kSyntheticTraitSjsonEn = R"({
  lang = "en"
  Texts = [
    {
      Id = "CodexData_Melinoe_01"
      InheritFrom = "BaseCodexEntry"
      DisplayName = """
        {#CodexItalicFormat}Line 1 with {!Icons.Health} and {!Icons.Mana}.

        {#CodexItalicFormat}Line 2.
      """
    }
  ]
})";

size_t MockReadRomfs(void* userdata, const char* path, uint64_t offset, void* output, size_t size) {
    if (!path || !output || size == 0)
        return 0;
    const auto* root = static_cast<const std::string*>(userdata);
    if (root && !root->empty()) {
        std::filesystem::path full = std::filesystem::path(*root) / path;
        std::ifstream f(full, std::ios::binary);
        if (f) {
            f.seekg(static_cast<std::streamoff>(offset));
            f.read(static_cast<char*>(output), static_cast<std::streamsize>(size));
            return static_cast<size_t>(f.gcount());
        }
    }
    if (std::string_view(path).find("TraitText.en.sjson") != std::string_view::npos) {
        const std::string_view src(kSyntheticTraitSjsonEn);
        if (offset >= src.size())
            return 0;
        const size_t n = std::min(size, src.size() - static_cast<size_t>(offset));
        std::memcpy(output, src.data() + offset, n);
        return n;
    }
    if (std::string_view(path).find("TraitText.fr.sjson") != std::string_view::npos) {
        const std::string_view src(kSyntheticTraitSjson);
        if (offset >= src.size())
            return 0;
        const size_t n = std::min(size, src.size() - static_cast<size_t>(offset));
        std::memcpy(output, src.data() + offset, n);
        return n;
    }
    return 0;
}

} // namespace

int main() {
    assert(Hades2::SjsonCatalog::CleanText("{#Bold}Salut\n  {$Var}  Monde!") == "Salut Monde!");
    assert(Hades2::SjsonCatalog::CleanText("[Canalisent]{$Keywords.HoldNoTooltip} plus vite.") ==
           "Canalisent plus vite.");
    assert(Hades2::SjsonCatalog::CleanText("Vos [Gardiens]{$Keywords.BossPlural_NoTooltip}.") ==
           "Vos Gardiens.");

    // 1. Test with synthetic SJSON
    {
        std::string empty_root;
        EdenDsmodHostApi host{};
        host.userdata = &empty_root;
        host.read_romfs = &MockReadRomfs;

        Hades2::SjsonCatalog cat;
        cat.LoadFromRomfs(host);
        assert(cat.IsLoaded());
        assert(cat.NameOr("ZeusWeaponBoon") == "Frappe Foudroyante");
        assert(cat.NameOr("ManaBurstCountBoon") == "Echo Solaire");
        // InheritFrom chain: nameless entry resolves through its parent.
        assert(cat.NameOr("ChannelSlowMetaUpgrade") == "L'Impratatrice");
        const auto* inh = cat.Find("ChannelSlowMetaUpgrade");
        assert(inh != nullptr && inh->inherit == "ChanneledCast" && inh->display_name.empty());
        const auto* e = cat.Find("ManaBurstCountBoon");
        assert(e != nullptr);
        assert(e->description == "Vos explosions de mana frappent fois. Efficace.");
        const auto* ml = cat.Find("CodexData_Melinoe_01");
        assert(ml != nullptr);
        assert(ml->display_name == "Line 1 with Vie and Magie. Line 2.");
        Hades2::SjsonCatalog cat_en_mock;
        cat_en_mock.LoadFromRomfs(host, "en");
        assert(cat_en_mock.IsLoaded());
        assert(cat_en_mock.NameOr("CodexData_Melinoe_01") == "Line 1 with Health and Magick. Line 2.");
        assert(cat.NameOr("UnknownTrait") == "UnknownTrait");
    }

    // 2. If HADES2_ROMFS_DIR env var is set, test against real RomFS (.en and .fr)
    const char* env_romfs = std::getenv("HADES2_ROMFS_DIR");
    std::string romfs_dir = env_romfs ? env_romfs : "";
    if (!romfs_dir.empty() && std::filesystem::exists(romfs_dir + "/Game/Text/fr/TraitText.fr.sjson")) {
        EdenDsmodHostApi host{};
        host.userdata = &romfs_dir;
        host.read_romfs = &MockReadRomfs;

        Hades2::SjsonCatalog cat_en;
        cat_en.LoadFromRomfs(host, "en");
        assert(cat_en.IsLoaded());
        const std::string codex_en = cat_en.NameOr("CodexData_Melinoe_01");
        assert(!codex_en.empty() && codex_en != "CodexData_Melinoe_01");
        assert(codex_en.find("weak") != std::string::npos);

        Hades2::SjsonCatalog cat;
        cat.LoadFromRomfs(host, "fr");
        assert(cat.IsLoaded());
        assert(cat.Entries().size() > 1000);
        assert(cat.Find("CodexData_Melinoe_01") != nullptr);
        // The Arcana card entry is nameless in TraitText.fr.sjson and inherits its title.
        const std::string want = "L'Impr" "\xc3\xa9" "catrice"; // UTF-8 for L'Imprécatrice
        const std::string got = cat.NameOr("ChannelSlowMetaUpgrade");
        if (got != want)
            std::printf("inherit chain: got '%s' want '%s'\n", got.c_str(), want.c_str());
        assert(got == want);
        // Real RomFS descriptions must never leak raw HoldNoTooltip or bracket tokens.
        for (const char* cid : {"ChannelSlowMetaUpgrade", "CastChannelSlowMetaUpgrade",
                                "BossPreDamageKeepsake", "ArmorGainKeepsake"}) {
            const std::string d = cat.DescOr(cid);
            assert(d.find("HoldNoTooltip") == std::string::npos);
            assert(d.find('[') == std::string::npos);
            assert(d.find(']') == std::string::npos);
        }
        const std::string kd = cat.FormatDescription("BossPreDamageKeepsake", [](std::string_view k) {
            if (k == "Defense") return std::string("20");
            if (k == "Damage") return std::string("15");
            return std::string{};
        });
        assert(kd.find("20%") != std::string::npos);
        assert(kd.find("15%") != std::string::npos);
        assert(kd.find("BossPlural") == std::string::npos);
        std::printf("Real RomFS test OK: %zu fr entries, en CodexData_Melinoe_01 ok\n", cat.Entries().size());
    }

    std::printf("hades2_sjson_test passed\n");
    return 0;
}
