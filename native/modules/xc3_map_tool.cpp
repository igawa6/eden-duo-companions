// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Desktop check of the XC3 map assets against an extracted romfs:
//   xc3-map-tool <romfs dir>                       prints the map.areas JSON
//   xc3-map-tool <romfs dir> <floor> <out.rgba> [variants]
//                                                  writes the floor picture (raw RGBA8) and its
//                                                  size; variants = the bit set of the floor's
//                                                  map variants to draw
//   xc3-map-tool <romfs dir> variants x            prints every floor's map variants and the
//                                                  flag tests each one shows under
//   xc3-map-tool <romfs dir> floor <region> x y z  prints the floor holding that world point
//   xc3-map-tool <romfs dir> tex <path> <prefix>   writes every texture of a .wilay as
//                                                  <prefix>_<i>.rgba and prints "i w h"
//   xc3-map-tool <romfs dir> raw <path> <out>      writes an archive file as it is
//   xc3-map-tool <romfs dir> text <quest id>...    prints quest and item names, and the quests'
//                                                  steps (state flag, objective)
//   xc3-map-tool <romfs dir> gimmicks [region]     counts the map gimmicks per kind and icon
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "xc3_assets.h"
#include "xc3_layout.h"
#include "xc3_progress.h"

namespace {
std::string g_root;

size_t ReadRomfs(void*, const char* path, uint64_t offset, void* out, size_t size) {
    std::string p = path;
    if (p.rfind("romfs:", 0) == 0)
        p = p.substr(6);
    std::FILE* f = std::fopen((g_root + "/" + p).c_str(), "rb");
    if (!f)
        return 0;
    std::fseek(f, 0, SEEK_END);
    const long long total = std::ftell(f);
    size_t got = 0;
    if (!out)
        got = size_t(total);
    else if (std::fseek(f, (long)offset, SEEK_SET) == 0)
        got = std::fread(out, 1, size, f);
    std::fclose(f);
    return got;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <romfs dir> [<floor> <out.rgba> | floor <region> x y z]\n",
                     argv[0]);
        return 2;
    }
    g_root = argv[1];
    EdenDsmodHostApi host{};
    host.read_romfs = &ReadRomfs;
    xc3::Assets assets;
    if (argc < 4) {
        const auto image = [](const xc3::Floor& f) { return "module:xc3:map/" + f.name; };
        const auto none = [](const xc3::Floor&) { return std::string(); };
        std::printf("%s\n", assets.AreasJson(host, image, none).c_str());
        for (const xc3::Floor& f : assets.Floors(host))
            std::printf("%s min %g %g level %u base %u x %u \"%s\"\n", f.name.c_str(), f.min_x,
                        f.min_z, f.level, f.base_cols, f.base_rows, f.title.c_str());
        return 0;
    }
    if (std::strcmp(argv[2], "font") == 0) {
        const auto wifnt = assets.ReadFile(host, xc3::FontPath);
        const auto font = wifnt ? xc3::ParseFont(wifnt->data(), wifnt->size()) : std::nullopt;
        const auto atlas = wifnt ? xc3::FontAtlas(*wifnt) : std::nullopt;
        if (!font || !atlas) {
            std::fprintf(stderr, "no font\n");
            return 1;
        }
        std::printf("atlas %u %u line_height %u first %u glyphs %zu\n", atlas->w, atlas->h,
                    font->line_height, font->first, font->glyphs.size());
        for (const char c : std::string_view(argv[3])) {
            const auto& g = font->glyphs[static_cast<unsigned char>(c) - font->first];
            std::printf("%c %u %u %u %u %d %d %u\n", c, g.x, g.y, g.w, g.h, g.bearing_x,
                        g.bearing_y, g.advance);
        }
        if (argc >= 5)
            if (std::FILE* o = std::fopen(argv[4], "wb")) {
                std::fwrite(atlas->rgba.data(), 1, atlas->rgba.size(), o);
                std::fclose(o);
            }
        return 0;
    }
    if (std::strcmp(argv[2], "raw") == 0 && argc >= 5) {
        xc3::Archive archive;
        const auto w = archive.Open(host) ? archive.Read(host, argv[3]) : std::nullopt;
        std::FILE* o = w ? std::fopen(argv[4], "wb") : nullptr;
        if (!o) {
            std::fprintf(stderr, "no file %s\n", argv[3]);
            return 1;
        }
        std::fwrite(w->data(), 1, w->size(), o);
        std::fclose(o);
        std::printf("%zu\n", w->size());
        return 0;
    }
    if (std::strcmp(argv[2], "set") == 0 && argc >= 5) {
        // A menu element as the companion draws it: its pieces put together.
        const auto img = assets.UiSet(host, argv[3]);
        std::FILE* o = img ? std::fopen(argv[4], "wb") : nullptr;
        if (!o) {
            std::fprintf(stderr, "no picture %s\n", argv[3]);
            return 1;
        }
        std::fwrite(img->rgba.data(), 1, img->rgba.size(), o);
        std::fclose(o);
        std::printf("%u %u\n", img->w, img->h);
        return 0;
    }
    if (std::strcmp(argv[2], "tex") == 0 && argc >= 5) {
        xc3::Archive archive;
        const auto w = archive.Open(host) ? archive.Read(host, argv[3]) : std::nullopt;
        if (!w) {
            std::fprintf(stderr, "no file %s\n", argv[3]);
            return 1;
        }
        const uint32_t count = xc3::WilayTextureCount(*w);
        for (uint32_t i = 0; i < (count ? count : 1); ++i) {
            const auto img = count ? xc3::DecodeWilay(*w, i) : xc3::DecodeWilayPicture(*w);
            if (!img) {
                std::printf("%u undecodable\n", i);
                continue;
            }
            const std::string out = std::string(argv[4]) + "_" + std::to_string(i) + ".rgba";
            if (std::FILE* o = std::fopen(out.c_str(), "wb")) {
                std::fwrite(img->rgba.data(), 1, img->rgba.size(), o);
                std::fclose(o);
            }
            std::printf("%u %u %u\n", i, img->w, img->h);
        }
        return 0;
    }
    if (std::strcmp(argv[2], "items") == 0 && argc >= 4) {
        xc3::GameText text;
        text.Load(assets, host);
        std::FILE* f = std::fopen(argv[3], "rb");
        if (!f)
            return 1;
        std::vector<unsigned char> save(4 << 20);
        save.resize(std::fread(save.data(), 1, save.size(), f));
        std::fclose(f);
        const auto& a = xc3::layout::Collectibles;
        const std::uint64_t base = a.offset - 0x80F58;
        for (std::uint32_t i = 0; i < a.capacity && base + (i + 1) * 16 <= save.size(); ++i) {
            const unsigned char* s = save.data() + base + i * 16;
            const auto u16 = [s](int o) { return unsigned(s[o] | s[o + 1] << 8); };
            const auto u32 = [s](int o) { return unsigned(s[o] | s[o + 1] << 8 | s[o + 2] << 16 | s[o + 3] << 24); };
            if (!u16(0))
                continue;
            std::printf("%4u id %5u slot %5u type %u serial %6u n %3u flags %04x  %s\n", i, u16(0),
                        u16(2), u32(4), u32(8), u16(12), u16(14),
                        std::string(text.ItemName(u32(4), u16(0))).c_str());
        }
        return 0;
    }
    if (std::strcmp(argv[2], "text") == 0) {
        xc3::GameText text;
        text.Load(assets, host);
        std::printf("%u quests; items 3:2002 \"%s\" 5:1 \"%s\" 7:16090 \"%s\" 1:6001 \"%s\"\n",
                    text.QuestCount(), std::string(text.ItemName(3, 2002)).c_str(),
                    std::string(text.ItemName(5, 1)).c_str(),
                    std::string(text.ItemName(7, 16090)).c_str(),
                    std::string(text.ItemName(1, 6001)).c_str());
        for (int i = 3; i < argc; ++i) {
            const xc3::QuestInfo* q = text.Quest(uint32_t(std::strtoul(argv[i], nullptr, 10)));
            if (!q)
                continue;
            std::printf("%s: \"%s\" kind %u lv %u flag %u\n  summary \"%s\"\n  done \"%s\"\n",
                        argv[i], q->name.c_str(), q->kind, q->level, q->flag, q->summary.c_str(),
                        q->done_summary.c_str());
            for (const auto& s : q->steps)
                std::printf("  %u \"%s\"\n", s.flag, s.objective.c_str());
            if (const xc3::QuestReward* r = text.Reward(q->reward)) {
                std::printf("  reward %u: exp %u gold %u sp %u\n", q->reward, r->exp, r->gold, r->sp);
                for (const auto& [id, n] : r->items)
                    std::printf("    %u x%u \"%s\"\n", id, n, std::string(text.AnyItemName(id)).c_str());
            }
        }
        const auto& cards = text.Cards();
        std::printf("%zu cards\n", cards.size());
        for (size_t c = 0; c < cards.size() && c < 3; ++c) {
            std::printf("  %u colony %u \"%s\" reward \"%s\" request \"%s\"\n", cards[c].id,
                        cards[c].colony, std::string(text.ColonyName(cards[c].colony)).c_str(),
                        std::string(text.AnyItemName(cards[c].reward)).c_str(),
                        cards[c].request.c_str());
            for (const auto id : cards[c].items)
                std::printf("    %u \"%s\"\n", id, std::string(text.AnyItemName(id)).c_str());
        }
        const auto& marks = text.Landmarks();
        std::printf("%zu landmarks\n", marks.size());
        const size_t step = std::getenv("XC3_ALL_LANDMARKS") ? 1 : 25;
        for (size_t l = 0; l < marks.size(); l += step)
            std::printf("  %s cat %u \"%s\" %.1f %.1f %.1f\n", marks[l].region.c_str(),
                        marks[l].category, marks[l].name.c_str(), marks[l].x, marks[l].y,
                        marks[l].z);
        return 0;
    }
    if (std::strcmp(argv[2], "gimmicks") == 0) {
        // gimmicks [region]: how many map gimmicks of each kind and icon, and every one of the
        // region's.
        xc3::GameText text;
        text.Load(assets, host);
        std::map<std::pair<unsigned, unsigned>, size_t> count;
        for (const xc3::Gimmick& g : text.Gimmicks()) {
            ++count[{g.kind, g.icon}];
            if (argc >= 4 && g.region == argv[3])
                std::printf("  %s kind %u icon %u seq %u %.1f %.1f %.1f\n", g.region.c_str(),
                            g.kind, g.icon, g.index, g.x, g.y, g.z);
        }
        for (const auto& [k, n] : count)
            std::printf("kind %u icon %u: %zu\n", k.first, k.second, n);
        return 0;
    }
    if (std::strcmp(argv[2], "kit") == 0 && argc >= 4) {
        // kit <character>: every class's growth for the character, and the form's Soul Tree.
        xc3::GameText text;
        text.Load(assets, host);
        const uint32_t who = uint32_t(std::strtoul(argv[3], nullptr, 10));
        for (uint32_t k = 1; k <= 64; ++k) {
            const xc3::ClassGrowth* g = text.Growth(k, who);
            if (!g)
                continue;
            std::printf("class %u \"%s\" nation %u\n", k, std::string(text.ClassName(k)).c_str(),
                        g->nation);
            for (const xc3::GrowthStep& s : g->steps) {
                const bool art = s.kind == xc3::Grow::Art || s.kind == xc3::Grow::MasterArt;
                std::printf("  rank %u kind %u id %u \"%s\"\n", s.rank, unsigned(s.kind), s.id,
                            std::string(art ? text.ArtName(s.id) : text.SkillName(s.id)).c_str());
            }
        }
        const auto tree = text.Tree(who);
        for (size_t n = 0; n < tree.size(); ++n)
            std::printf("node %zu kind %u id %u \"%s\" cost %u links %u %u %u %u %u\n", n + 1,
                        tree[n].kind, tree[n].id,
                        std::string(tree[n].kind % 2 ? text.ArtName(tree[n].id)
                                                     : text.SkillName(tree[n].id)).c_str(),
                        tree[n].cost, tree[n].links[0], tree[n].links[1], tree[n].links[2],
                        tree[n].links[3], tree[n].links[4]);
        return 0;
    }
    if (std::strcmp(argv[2], "variants") == 0) {
        xc3::GameText text;
        text.Load(assets, host);
        for (const xc3::Floor& f : assets.Floors(host))
            for (size_t i = 0; i < f.variants.size(); ++i) {
                const xc3::Condition* c = text.MapCondition(f.variants[i].condition);
                std::printf("%s bit %zu %s:", f.name.c_str(), i, f.variants[i].name.c_str());
                if (!c || c->empty())
                    std::printf(" (not judged)");
                else
                    for (const xc3::ConditionRow& row : *c) {
                        for (const xc3::FlagTerm& t : row.terms)
                            std::printf(" %s%u-bit flag %u in %u..%u", t.negate ? "not " : "",
                                        t.bits, t.index, t.min, t.max);
                        std::printf("%s", row.next == 1 ? " AND" : row.next == 2 ? " OR" : "");
                    }
                std::printf("\n");
            }
        return 0;
    }
    if (std::strcmp(argv[2], "floor") == 0 && argc >= 7) {
        assets.Floors(host);
        const std::string floor(assets.FloorAt(argv[3], std::strtof(argv[4], nullptr),
                                               std::strtof(argv[5], nullptr),
                                               std::strtof(argv[6], nullptr)));
        std::printf("%s \"%s\"\n", floor.empty() ? "(none)" : floor.c_str(),
                    std::string(assets.FloorTitle(floor)).c_str());
        return 0;
    }
    assets.Floors(host);
    const auto img = assets.FloorImage(host, argv[2],
                                       argc >= 5 ? std::uint32_t(std::strtoul(argv[4], nullptr, 0)) : 0);
    if (!img) {
        std::fprintf(stderr, "no picture for %s\n", argv[2]);
        return 1;
    }
    std::FILE* o = std::fopen(argv[3], "wb");
    if (!o)
        return 1;
    std::fwrite(img->rgba.data(), 1, img->rgba.size(), o);
    std::fclose(o);
    std::printf("%u %u\n", img->w, img->h);
    return 0;
}
