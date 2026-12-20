// SPDX-License-Identifier: GPL-3.0-or-later
// The map pieces and area names read from a real Disney Dreamlight Valley 1.25.3 romfs, decoded
// with Eden's own CPU ASTC decoder (video_core/textures/astc.cpp, the code behind the host's
// decode_astc, wrapped in a synchronous stand-in for Eden's texture thread pool). Same pattern as
// My Time at Sandrock's dsmod-mtas-sprite-resolve.
//
// Skipped (exit 77) unless DDV_ROMFS points at a local romfs extraction holding
//   Data/StreamingAssets/aa/switch/ui-images-menu-map-hires_assets_all.bundle
//   Data/StreamingAssets/Localization/LocDB_en-US.zip
// Never needs game data in the repository. Set DDV_ART_OUTPUT to a folder to also write each piece
// (at its composite size) and the area grid there as raw RGBA / bytes for a look by hand.
#include "ddv_art.h"

#include "video_core/textures/astc.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
int failures = 0;
void Check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        ++failures;
    }
}
ce_unity::AstcDecoder CpuAstc() {
    return [](const std::uint8_t* blocks, std::size_t size, std::uint32_t w, std::uint32_t h,
              std::uint32_t bw, std::uint32_t bh, std::vector<std::uint8_t>& rgba) {
        const std::size_t need = static_cast<std::size_t>((w + bw - 1) / bw) * ((h + bh - 1) / bh) * 16;
        if (size != need)
            return false;
        rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
        Tegra::Texture::ASTC::Decompress(std::span<const std::uint8_t>{blocks, need}, w, h, 1, bw, bh,
                                         std::span<std::uint8_t>{rgba});
        return true;
    };
}
void Save(const char* dir, const std::string& name, const void* data, std::size_t size) {
    if (!dir)
        return;
    if (std::FILE* f = std::fopen((std::string{dir} + "/" + name).c_str(), "wb")) {
        std::fwrite(data, 1, size, f);
        std::fclose(f);
    }
}
} // namespace

int main() {
    using namespace ddv;
    const char* root = std::getenv("DDV_ROMFS");
    if (!root || !*root) {
        std::printf("DDV_ROMFS not set: skipped\n");
        return 77;
    }
    const char* out = std::getenv("DDV_ART_OUTPUT");
    Art art{ce_unity::MakeDirectoryRangeReader(root)};
    Check(!art.LoadImage("module:ddv:map/beach"), "no ASTC decoder: no image");
    art.SetAstcDecoder(CpuAstc());
    for (const Piece& pc : Pieces) {
        const auto img = art.LoadImage(std::string{ImagePrefix} + pc.key);
        Check(img.has_value(), std::string{"piece "} + pc.key);
        if (!img)
            continue;
        Check(img->width == ScaledSide(pc.w) && img->height == ScaledSide(pc.h), std::string{"size of "} + pc.key);
        std::size_t opaque = 0;
        for (std::size_t i = 3; i < img->rgba.size(); i += 4)
            opaque += img->rgba[i] > 128;
        Check(opaque > img->rgba.size() / 4 / 4, std::string{"mostly drawn: "} + pc.key);
        std::printf("%-15s %4ux%-4u %5.1f%% opaque\n", pc.key, img->width, img->height,
                    100.0 * static_cast<double>(opaque) / static_cast<double>(img->rgba.size() / 4));
        Save(out, std::string{pc.key} + ".rgba", img->rgba.data(), img->rgba.size());
    }
    // Every area's name, and every piece's centre in its own area (the castle's centre is the Plaza's).
    for (int area = 0; area < AreaCount; ++area) {
        const char* name = art.AreaName(area);
        Check(name && *name, "name of area " + std::to_string(area));
        std::printf("area %d: %s\n", area, name ? name : "(none)");
    }
    for (const Piece& pc : Pieces)
        Check(art.AreaAt(pc.cx, pc.cy) == pc.area, std::string{"area at the centre of "} + pc.key);
    std::vector<std::uint8_t> grid;
    for (int r = 0; r < Art::Rows; ++r)
        for (int c = 0; c < Art::Cols; ++c)
            grid.push_back(static_cast<std::uint8_t>(art.AreaAt(-MapHalfW + (c + 0.5) * Art::Cell,
                                                                 MapHalfH - (r + 0.5) * Art::Cell)));
    Save(out, "areas.bin", grid.data(), grid.size());
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
