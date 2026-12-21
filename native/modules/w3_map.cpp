// SPDX-License-Identifier: GPL-3.0-or-later
#include "w3_map.h"
#include "za_sha256.h"
#include <cstdlib>
#include <cstring>

namespace w3 {
namespace {
std::uint16_t U16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | p[1] << 8);
}
std::uint32_t U32(const std::uint8_t* p) {
    return std::uint32_t{p[0]} | std::uint32_t{p[1]} << 8 | std::uint32_t{p[2]} << 16 |
           std::uint32_t{p[3]} << 24;
}
float F32(const std::uint8_t* p) {
    const std::uint32_t v = U32(p);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

// CR2W (version 163+): ten tables of (offset, count, crc) at 0x28; 0 = strings, 1 = names
// (u32 string offset, u32 hash), 4 = exports (u16 class, u16 flags, u32 parent, u32 size,
// u32 offset, u32 template, u32 crc). An export's data is one byte, then its properties.
struct Cr2w {
    std::span<const std::uint8_t> d;
    std::vector<std::string_view> names;
    struct Export {
        std::string_view cls;
        std::size_t begin, end;
    };
    std::vector<Export> exports;

    explicit Cr2w(std::span<const std::uint8_t> data) : d(data) {
        if (d.size() < 0x28 + 120 || std::memcmp(d.data(), "CR2W", 4) != 0)
            return;
        const auto table = [&](int i, int field) { return U32(d.data() + 0x28 + 12 * i + 4 * field); };
        const std::size_t s_off = table(0, 0), s_len = table(0, 1);
        const std::size_t n_off = table(1, 0), n_count = table(1, 1);
        const std::size_t e_off = table(4, 0), e_count = table(4, 1);
        if (s_off + s_len > d.size() || n_off + n_count * 8 > d.size() || e_off + e_count * 24 > d.size())
            return;
        const auto* strings = reinterpret_cast<const char*>(d.data() + s_off);
        for (std::size_t i = 0; i < n_count; ++i) {
            const std::size_t at = U32(d.data() + n_off + 8 * i);
            if (at >= s_len)
                return;
            names.emplace_back(strings + at, strnlen(strings + at, s_len - at));
        }
        for (std::size_t i = 0; i < e_count; ++i) {
            const std::uint8_t* e = d.data() + e_off + 24 * i;
            const std::uint16_t cls = U16(e);
            const std::size_t size = U32(e + 8), off = U32(e + 12);
            if (cls >= names.size() || off >= d.size())
                continue;
            exports.push_back({names[cls], off, std::min(d.size(), off + size)});
        }
    }
    std::string_view Name(std::size_t at) const {
        const std::uint16_t i = U16(d.data() + at);
        return i < names.size() ? names[i] : std::string_view{};
    }
    // Calls fn(name, type, value_begin, value_end) per property from `p`; returns the position
    // after the terminator, or 0 when the stream is malformed.
    template <typename F>
    std::size_t Props(std::size_t p, std::size_t end, F&& fn) const {
        while (p + 2 <= end) {
            if (U16(d.data() + p) == 0)
                return p + 2;
            if (p + 8 > end)
                return 0;
            const std::size_t size = U32(d.data() + p + 4);
            if (size < 4 || p + 4 + size > end)
                return 0;
            fn(Name(p), Name(p + 2), p + 8, p + 4 + size);
            p += 4 + size;
        }
        return 0;
    }
};

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
        s.remove_suffix(1);
    return s;
}

constexpr Hub HubTable[] = {
    {"prolog_village", "prolog_village.w2w", "", "prolog_village", 0, "White Orchard",
     "content/content0/bundles/startup.bundle", "game\\hub_pins\\prolog_village.w2em", "prolog_village"},
    {"novigrad", "novigrad.w2w", "", "novigrad", 0, "Velen & Novigrad",
     "content/content0/bundles/startup.bundle", "game\\hub_pins\\novigrad.w2em", "novigrad"},
    {"skellige", "skellige.w2w", "", "skellige", 0, "Skellige",
     "content/content0/bundles/startup.bundle", "game\\hub_pins\\skellige.w2em", "skellige"},
    {"kaer_morhen", "kaer_morhen.w2w", "", "kaer_morhen", 0, "Kaer Morhen",
     "content/content0/bundles/startup.bundle", "game\\hub_pins\\kaer_morhen.w2em", "kaer_morhen"},
    {"bob", "bob.w2w", "dlc\\bob\\data\\", "", 8000.0, "Toussaint",
     "aoc:/dlc/bob/content/bundles/blob.bundle", "dlc\\bob\\data\\game\\hub_pins\\bob.w2em", "bob"},
    {"island_of_mist", "island_of_mist.w2w", "", "island_of_mist", 0, "Isle of Mists",
     "content/content0/bundles/startup.bundle", "game\\hub_pins\\island_of_mist.w2em", "island_of_mist"},
    {"spiral", "spiral.w2w", "", "the_spiral", 0, "The Spiral",
     "content/content0/bundles/startup.bundle", "game\\hub_pins\\spiral.w2em", "spiral"},
    {"wyzima_castle", "wyzima_castle.w2w", "", "wyzima_castle", 0, "Royal Palace in Vizima",
     "content/content0/bundles/startup.bundle", "game\\hub_pins\\wyzima_castle.w2em", "wyzima_castle"},
};

struct NamedIcon {
    const char* type;
    IconRect rect;
};
// From panel_worldmap.redswf (SHA-256 below): sprite 696's frame for each pin type, its one
// bitmap-filled shape, that shape's DefineSubImage rectangle. Atlas 0 = "_i95" (1024 x 1024),
// atlas 1 = "_i1" (1024 x 780).
constexpr NamedIcon Icons[] = {
    {"RoadSign", {1, 64, 528, 116, 592}},
    {"TreasureHuntMappin", {0, 619, 749, 669, 821}},
    {"Entrance", {0, 65, 965, 126, 1024}},
    {"BossAndTreasure", {0, 816, 827, 862, 893}},
    {"Contraband", {0, 952, 194, 1020, 255}},
    {"BanditCampfire", {1, 924, 462, 986, 526}},
    {"Whetstone", {0, 944, 965, 1005, 1021}},
    {"MonsterNest", {0, 486, 827, 538, 896}},
    {"NoticeBoard", {1, 968, 528, 1013, 583}},
    {"Rift", {1, 362, 528, 428, 589}},
    {"RescuingTown", {1, 564, 528, 628, 589}},
    {"Harbor", {0, 602, 194, 659, 256}},
    {"ArmorRepairTable", {0, 513, 965, 577, 1023}},
    {"PlaceOfPower", {1, 190, 528, 260, 591}},
    {"Teleport", {1, 430, 528, 496, 589}},
    {"DungeonCrawl", {0, 548, 749, 617, 821}},
    {"BanditCamp", {0, 53, 749, 104, 825}},
    {"SpoilsOfWar", {0, 66, 898, 125, 963}},
    {"MagicLamp", {1, 856, 528, 893, 584}},
    {"PlayerStash", {0, 775, 194, 828, 256}},
    {"PlayerStashDiscoverable", {0, 775, 194, 828, 256}},
    {"WineContract", {1, 262, 528, 310, 591}},
    {"InfestedVineyard", {0, 407, 749, 475, 823}},
    {"Plegmund", {0, 663, 827, 697, 894}},
    {"Hideout", {1, 157, 594, 211, 648}},
    {"KnightErrant", {0, 756, 965, 811, 1023}},
    {"SignalingStake", {1, 990, 0, 1022, 61}},
    {"MutagenDismantle", {0, 886, 965, 942, 1022}},
    {"AlchemyTable", {0, 794, 651, 872, 729}},
    {"Bed", {1, 260, 594, 321, 646}},
    {"Bookshelf", {1, 0, 594, 60, 649}},
    {"WitcherHouse", {1, 673, 528, 740, 588}},
    {"Player", {1, 630, 528, 671, 589}},
};
} // namespace

const SwfPin WorldmapSwf{
    {0x12, 0xe5, 0xe6, 0x46, 0xec, 0x95, 0xab, 0x85, 0x3b, 0x19, 0xfa, 0x22, 0x7c, 0x4b, 0x36, 0x57,
     0x64, 0x83, 0xdd, 0xb3, 0x96, 0xf6, 0x00, 0xfc, 0xbc, 0xb6, 0xe3, 0x92, 0x3d, 0x32, 0x15, 0xfc},
    {AtlasPin{1051908, 1024, 1024, 704512}, AtlasPin{347280, 1024, 780, 704512}}};

std::vector<Pin> ParsePins(std::span<const std::uint8_t> w2em) {
    std::vector<Pin> pins;
    const Cr2w c(w2em);
    for (const auto& e : c.exports) {
        if (e.cls != "CEntityMapPinsResource")
            continue;
        c.Props(e.begin + 1, e.end, [&](std::string_view name, std::string_view type, std::size_t v,
                                        std::size_t vend) {
            if (name != "mappinsInfo" || type.substr(0, 6) != "array:" || v + 4 > vend)
                return;
            const std::uint32_t count = U32(c.d.data() + v);
            std::size_t q = v + 4;
            for (std::uint32_t i = 0; i < count && q < vend; ++i) {
                Pin pin;
                bool have_pos = false;
                q = c.Props(q + 1, vend, [&](std::string_view n, std::string_view t, std::size_t a,
                                             std::size_t b) {
                    if (n == "entityType" && t == "CName" && a + 2 <= b) {
                        pin.type = c.Name(a);
                    } else if (n == "entityPosition" && t == "Vector") {
                        c.Props(a + 1, b, [&](std::string_view axis, std::string_view at,
                                              std::size_t f, std::size_t fend) {
                            if (at != "Float" || f + 4 > fend)
                                return;
                            if (axis == "X")
                                pin.x = F32(c.d.data() + f);
                            else if (axis == "Y") {
                                pin.y = F32(c.d.data() + f);
                                have_pos = true;
                            }
                        });
                    }
                });
                if (q == 0)
                    break;
                if (have_pos && !pin.type.empty())
                    pins.push_back(std::move(pin));
            }
        });
    }
    return pins;
}

std::vector<HubSettings> ParseMinimapSettings(std::string_view csv) {
    std::vector<HubSettings> rows;
    bool header = true;
    while (!csv.empty()) {
        const std::size_t nl = csv.find('\n');
        const std::string_view line = csv.substr(0, nl);
        csv.remove_prefix(nl == std::string_view::npos ? csv.size() : nl + 1);
        if (header) {
            header = false;
            continue;
        }
        std::vector<std::string_view> f;
        std::string_view rest = line;
        while (true) {
            const std::size_t semi = rest.find(';');
            f.push_back(Trim(rest.substr(0, semi)));
            if (semi == std::string_view::npos)
                break;
            rest.remove_prefix(semi + 1);
        }
        if (f.size() < 8 || f[0].empty() || f[0] == "none")
            continue;
        const std::string size(f[1]), lo(f[6]), hi(f[7]);
        char* end = nullptr;
        const double s = std::strtod(size.c_str(), &end);
        if (end == size.c_str() || !(s > 0))
            continue;
        rows.push_back({std::string(f[0]), s, std::atoi(lo.c_str()), std::atoi(hi.c_str())});
    }
    return rows;
}

std::span<const Hub> Hubs() {
    return HubTable;
}

const Hub* HubForWorld(std::string_view world_file) {
    for (const auto& h : HubTable)
        if (world_file == h.world)
            return &h;
    return nullptr;
}

std::string TileName(const Hub& hub, int level, int x, int y) {
    return std::string(hub.prefix) + "gameplay\\gui_new\\maps\\" + hub.tiles + "\\level" +
           std::to_string(level) + "\\tile" + std::to_string(x) + "x" + std::to_string(y) + ".jpg";
}

std::optional<IconRect> IconFor(std::string_view type) {
    for (const auto& i : Icons)
        if (type == i.type)
            return i.rect;
    return std::nullopt;
}

std::optional<Bytes> SwfAtlas(std::span<const std::uint8_t> file, const SwfPin& pin, int atlas,
                              std::uint32_t& width, std::uint32_t& height) {
    if (atlas < 0 || atlas >= static_cast<int>(pin.atlases.size()))
        return std::nullopt;
    const AtlasPin& a = pin.atlases[atlas];
    const std::uint32_t bw = (a.width + 5) / 6, bh = (a.height + 5) / 6;
    if (!bw || a.offset + a.size > file.size() || a.size != SwizzledSize(bw, bh, BlockHeightFor(bh)))
        return std::nullopt;
    std::array<std::uint8_t, 32> got{};
    za::crypto::Sha256 h;
    h.Update(file.data(), file.size());
    h.Final(got.data());
    if (got != pin.sha256)
        return std::nullopt;
    width = a.width;
    height = a.height;
    return Deswizzle(file.subspan(a.offset, a.size), bw, bh, BlockHeightFor(bh));
}

} // namespace w3
