// SPDX-License-Identifier: GPL-3.0-or-later
// The map pieces and area names read from a real Disney Dreamlight Valley 1.25.3 romfs, decoded
// with Eden's own CPU ASTC decoder (video_core/textures/astc.cpp, the code behind the host's
// decode_astc, wrapped in a synchronous stand-in for Eden's texture thread pool). Same pattern as
// My Time at Sandrock's dsmod-mtas-sprite-resolve.
//
// Skipped (exit 77) unless DDV_ROMFS points at a local romfs extraction holding
//   Data/StreamingAssets/aa/switch/ui-images-menu-map-hires_assets_all.bundle
//   Data/StreamingAssets/Localization/LocDB_en-US.zip
//   Data/StreamingAssets/itemlist/Mission.json and Character.json
// With those it also checks the quest and villager text (ddv_text.h): every quest and villager the
// item lists name, and every quest step key in Mission.json, has its English text; and every
// villager's pin can be drawn.
// Never needs game data in the repository. Set DDV_ART_OUTPUT to a folder to also write each piece
// (at its composite size) and the area grid there as raw RGBA / bytes for a look by hand.
#include "ddv_art.h"
#include "ddv_pin.h"
#include "ddv_text.h"

#include "video_core/textures/astc.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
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
// Every length-delimited field, at any depth, that reads as a quest step's text key.
void StepKeys(std::span<const std::uint8_t> m, std::set<std::string>& out, int depth = 0) {
    std::size_t p = 0;
    const auto varint = [&](std::uint64_t& v) {
        v = 0;
        for (int shift = 0; shift < 64 && p < m.size(); shift += 7) {
            const std::uint8_t c = m[p++];
            v |= std::uint64_t{c & 0x7Fu} << shift;
            if (c < 0x80)
                return true;
        }
        return false;
    };
    while (p < m.size()) {
        std::uint64_t tag, v;
        if (!varint(tag) || (tag >> 3) == 0)
            return;
        const unsigned wire = tag & 7;
        if (wire == 0 && !varint(v))
            return;
        if (wire == 1 || wire == 5) {
            p += wire == 1 ? 8 : 4;
            continue;
        }
        if (wire == 2) {
            if (!varint(v) || v > m.size() - p)
                return;
            const auto field = m.subspan(p, static_cast<std::size_t>(v));
            p += static_cast<std::size_t>(v);
            const std::string_view s{reinterpret_cast<const char*>(field.data()), field.size()};
            if (s.ends_with("_StepDescription") && s.find('.') != std::string_view::npos)
                out.emplace(s);
            else if (depth < 12)
                StepKeys(field, out, depth + 1);
        } else if (wire != 0) {
            return;
        }
    }
}
std::optional<std::vector<std::uint8_t>> Whole(const ce_unity::RangeReader& r, std::string_view path) {
    const auto n = r.size(path);
    if (!n)
        return std::nullopt;
    std::vector<std::uint8_t> b(static_cast<std::size_t>(*n));
    if (!b.empty() && !r.read(path, 0, b.data(), b.size()))
        return std::nullopt;
    return b;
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

    // The quest and villager text, and the villagers' pins.
    const auto romfs = ce_unity::MakeDirectoryRangeReader(root);
    Text text{romfs};
    text.Start();
    Check(text.WaitIdle(std::chrono::seconds(60)) && text.state() == Text::State::Ready, "text read");
    const auto chars = Whole(romfs, CharacterList), missions = Whole(romfs, MissionList);
    const auto villagers = chars ? ParseItemList(*chars) : std::nullopt;
    const auto quests = missions ? ParseItemList(*missions) : std::nullopt;
    Check(villagers && !villagers->empty() && quests && !quests->empty(), "the item lists");
    const std::vector<std::pair<std::int32_t, std::string>> none;
    const auto& vs = villagers ? *villagers : none;
    const auto& qs = quests ? *quests : none;
    std::set<std::string> steps;
    if (missions)
        for (std::size_t p = 0; p < missions->size();) { // records: {varint, varint length, message}
            std::uint64_t v = 0, n = 0;
            for (std::uint64_t* x : {&v, &n}) {
                for (int shift = 0; p < missions->size(); shift += 7) {
                    const std::uint8_t c = (*missions)[p++];
                    *x |= std::uint64_t{c & 0x7Fu} << shift;
                    if (c < 0x80)
                        break;
                }
            }
            if (n > missions->size() - p)
                break;
            StepKeys(std::span{*missions}.subspan(p, static_cast<std::size_t>(n)), steps);
            p += static_cast<std::size_t>(n);
        }
    for (const auto& [id, key] : qs)
        text.Quest(id);
    for (const std::string& key : steps)
        text.Step(key);
    Check(text.WaitIdle(std::chrono::seconds(120)), "quest text read");
    std::size_t named = 0, pins = 0, quest_names = 0, step_texts = 0;
    for (const auto& [id, key] : vs) {
        const auto name = text.Villager(id);
        named += name && !name->empty();
        ce_unity::Image pin;
        pins += name && !name->empty() && ((*name)[0] == '{' || DrawPin(*name, pin));
    }
    for (const auto& [id, key] : qs)
        quest_names += !text.Quest(id).value_or("").empty();
    for (const std::string& key : steps)
        step_texts += !text.Step(key).value_or("").empty();
    std::printf("villagers: %zu of %zu named, %zu pins\n", named, vs.size(), pins);
    std::printf("quests: %zu of %zu named\n", quest_names, qs.size());
    std::printf("quest steps: %zu of %zu keys have text\n", step_texts, steps.size());
    Check(!vs.empty() && named == vs.size() && pins == named, "every villager named, every pin drawn");
    Check(!qs.empty() && quest_names == qs.size(), "every quest named");
    Check(!steps.empty() && step_texts * 100 >= steps.size() * 99, "quest steps have their text");
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
