// SPDX-License-Identifier: GPL-3.0-or-later
// The build gate, the refusal of missing or altered files and, with GTA_SA_PAK set to your own pakchunk0-Switch.pak, every asset.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "gta_sa_assets.h"

int main() {
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    assert(api && api->title_id == 0x010065A014024000ULL);
    assert(api->supports_build("B898981D361D0201A88E084895209FE700000000000000000000000000000000"));
    assert(api->supports_build("b898981d361d0201a88e084895209fe7"));
    assert(!api->supports_build("B898981D361D0201A88E084895209FE8"));
    assert(!api->supports_build("B898981D"));
    assert(!api->supports_build(nullptr));

    using namespace gta_sa;
    RadarMap map;
    Glyphs glyphs;
    std::vector<District> districts;
    std::vector<std::string> names;
    Glyph glyph;
    Image image;
    const PakRead missing = [](u64, void*, std::size_t) { return false; };
    const PakRead altered = [](u64, void* out, std::size_t n) { return std::fill_n(static_cast<u8*>(out), n, u8(0x8C)), true; };
    for (const PakRead& read : {missing, altered}) {
        assert(!LoadMap(read, map) && map.material.empty());
        assert(!LoadLettering(read, glyphs) && !LoadDistricts(read, districts) && !LoadNames(read, "en", districts, names));
        assert(!LoadWeapon(read, 0, glyph) && !LoadBlip(read, 5, image));
    }

    if (const char* path = std::getenv("GTA_SA_PAK")) {
        std::FILE* f = std::fopen(path, "rb");
        assert(f);
        const PakRead read = [&](u64 at, void* out, std::size_t n) { return fseeko(f, off_t(at), SEEK_SET) == 0 && std::fread(out, 1, n, f) == n; };
        assert(LoadMap(read, map) && map.material.size() == 193369 && map.points.size() == 6 * map.material.size());
        for (const auto& level : map.levels) assert(level.start.size() == std::size_t(level.n) * level.n + 1 && level.start.back() == level.list.size());
        assert(LoadLettering(read, glyphs) && glyphs.contains("P0") && glyphs.contains("Ga") && glyphs.contains("B/") && glyphs.contains("wheel"));
        districts.clear();
        assert(LoadDistricts(read, districts) && districts.size() == 377);
        for (const char* locale : {"en-US", "fr", "fr-CA", "de", "es", "es-419", "it", "pt", "pt-BR", "ja", ""}) {
            assert(LoadNames(read, locale, districts, names) && names.size() == districts.size());
            for (const std::string& s : names) assert(!s.empty());
        }
        for (int i = 0; i < 47; ++i) assert(LoadWeapon(read, i, glyph) == (i < 19 || i > 21));
        for (int i = 0; i < 70; ++i) assert(LoadBlip(read, i, image) == (i >= 5 && i <= 65));
        std::fclose(f);
        std::puts("assets checked");
    }
    std::puts("dsmod-gta-sa: ok");
}
