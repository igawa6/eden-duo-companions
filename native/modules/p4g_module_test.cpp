// SPDX-License-Identifier: GPL-3.0-or-later
// Persona 4 Golden module: ABI gates, behaviour without a game, and the rules copied from the game's code.
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "p4g_art.h"
#include "p4g_map.h"
#include "p4g_reader.h"
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>

extern "C" const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t, uint64_t);
extern "C" const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t, uint64_t);

namespace {
void Require(bool value, const char* why) {
    if (!value) throw std::runtime_error(why);
}
int writes = 0;
p4g::Bytes Record(size_t n, std::initializer_list<std::pair<int, int>> bytes) {
    p4g::Bytes b(n);
    for (auto [at, v] : bytes) b[size_t(at)] = uint8_t(v);
    return b;
}
void Module() {
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    Require(api && ext, "ABI entry points");
    Require(!eden_dsmod_get_module(99, 0) && !eden_dsmod_get_extensions(99, 0), "wrong ABI is refused");
    Require(api->supports_build("66B2B6D53549A6364A43F69E282E3882F4D7028E000000000000000000000000"), "game 1.0.2");
    Require(api->supports_build(std::string(64, '0').c_str()), "a main without a build ID is left to the code fingerprints");
    Require(!api->supports_build("66B2B6D53549A636") && !api->supports_build("") && !api->supports_build(nullptr), "other builds are refused");

    using Output = std::map<std::string, int64_t>;
    Output output;
    EdenDsmodHostApi host{};
    host.title_id = UINT64_C(0x010062B01525C000);
    host.userdata = &output;
    host.is_mapped = [](void*, uint64_t, uint64_t) -> EdenDsmodBool { return EDEN_DSMOD_FALSE; };
    host.read_memory = [](void*, uint64_t, void*, size_t) -> EdenDsmodBool { return EDEN_DSMOD_FALSE; };
    host.write_memory = [](void*, uint64_t, const void*, size_t) -> EdenDsmodBool { ++writes; return EDEN_DSMOD_TRUE; };
    host.publish_i64 = [](void* p, const char* key, int64_t v) { (*static_cast<Output*>(p))[key] = v; };
    host.publish_text = [](void*, const char*, const char*) {};
    auto other = host;
    other.title_id = 1;
    Require(!api->create(&other, "{}"), "another title is refused");
    void* m = api->create(&host, "{}");
    Require(m, "create");
    for (int tick = 0; tick < 100; ++tick) {
        output.clear();
        api->sample(m, &host);
        Require(output.contains("live.ready") && !output.at("live.ready") && output.at("ui.page") == 11, "start page while nothing is loaded");
    }
    Require(ext->on_action(m, "ui_open", 1) && ext->on_action(m, "ui_open", 10), "pages open");
    Require(!ext->on_action(m, "ui_open", 0) && !ext->on_action(m, "ui_open", 11), "page range");
    Require(!ext->on_action(m, "member_select", 0) && !ext->on_action(m, "item_pick", 0), "rows that are not shown");
    for (int page : {2, 4, 5}) {
        ext->on_action(m, "ui_open", page);
        for (const char* a : {"persona_equip", "equip_choose", "item_use", "unknown"})
            for (int64_t arg : {int64_t(-1), int64_t(0), int64_t(1) << 40}) Require(!ext->on_action(m, a, arg), "nothing to change");
    }
    Require(!writes, "nothing is written");
    api->destroy(m);
}
void Rules() {
    using namespace p4g;
    Require(Maximum(101, {}, {}, false) == 101 && Maximum(100, {0x210, 0x211, 0x212}, {}, false) == 160, "HP passives");
    Require(Maximum(101, {0x22c}, {}, false) == 202 && Maximum(101, {0x22c}, {}, true) == 51, "HP up, SP down");
    Require(Maximum(900, {0x24d}, {{0x5b, 2}}, false) == 999, "cap");
    const auto physical = Record(0x2c, {{6, 1}, {8, 10}}), magic = Record(0x2c, {{6, 2}, {8, 5}});
    Require(SkillCost(physical, 205, 90, {}, false) == 20 && SkillCost(physical, 205, 90, {0x22b}, false) == 10, "HP cost");
    Require(SkillCost(magic, 205, 90, {}, false) == 5 && SkillCost(magic, 205, 90, {0x22a}, false) == 2, "SP cost");
    Require(SkillCost(magic, 205, 90, {}, true) == 15 && SkillCost(Record(0x2c, {{6, 2}}), 205, 90, {}, false) == 0, "tripled and free");
    Require(AffinityOf(0) == Normal && AffinityOf(0x800) == Weak && AffinityOf(0x1000) == Resist && AffinityOf(0x100) == Null &&
                AffinityOf(0x200) == Repel && AffinityOf(0x400) == Drain, "affinities");

    Require(MonthDay(0) == std::pair{4, 1} && MonthDay(30) == std::pair{5, 1} && Weekday(0) == 5, "April 1, 2011 is a Friday");
    Require(MonthStart(2) + 29 == MonthStart(3) && MonthDay(MonthStart(3)) == std::pair{3, 1}, "February 2012 has 29 days");

    const auto flat = HealingOf(Record(0x2c, {{0x15, 5}, {0x16, 20}}));
    Require(flat.Any() && !flat.all, "flat heal");
    Require(Apply(flat, 50, 10, 0, 70, 41).hp == 70 && Apply(flat, 65, 10, 0, 70, 41).hp == 70, "healing stops at the maximum");
    Require(!Apply(flat, 70, 10, 0, 70, 41).changed && !Apply(flat, 0, 10, KnockedOut, 70, 41).changed, "refused at full HP and on the fallen");
    Healing revive{false, 0xb, 50, 0, 0, KnockedOut};
    const auto up = Apply(revive, 0, 10, KnockedOut, 70, 41);
    Require(up.changed && up.hp == 35 && !up.status, "revival");

    const auto rows = Record(12, {{0, 1}, {1, 1}, {2, 7}, {4, 3}, {5, 1}, {6, 9}});
    Require(NextSkills(rows, 5, 6, {}) == std::vector<std::pair<int, int>>{{8, 9}}, "skills still to learn");
    Require(NextSkills(rows, 5, 6, {9}).empty(), "a known skill is not listed");
    const std::array<uint8_t, 5> text{'H' , 'i', '\n', '!', 0};
    Require(p4g_text::Decode(text, false) == "Hi !", "text");
}
void Map() {
    p4g::FloorMap m;
    const auto blank = p4g_map::Render(m);
    Require(blank.w && blank.h && blank.rgba.size() == size_t(blank.w) * size_t(blank.h) * 4, "an empty floor still has a picture");
    m.kind[5 * 16 + 4] = m.kind[5 * 16 + 5] = 1;
    m.sides[5 * 16 + 4] = m.sides[5 * 16 + 5] = 15;
    Require(p4g_map::Render(m).rgba == blank.rgba, "cells the hero has not seen stay hidden");
    m.seen[5 * 16 + 4] = m.seen[5 * 16 + 5] = 1;
    const auto rooms = p4g_map::Render(m);
    Require(rooms.rgba != blank.rgba, "cells are drawn");
    auto closed = m;
    closed.doors[5 * 16 + 4] = 15;
    Require(!p4g_map::SamePicture(m, closed) && p4g_map::Render(closed).rgba != rooms.rgba, "doors are drawn");
    auto exit = m;
    exit.stairs[5 * 16 + 5] = 2;
    Require(p4g_map::Render(exit).rgba != rooms.rgba, "stairs are drawn");
    auto walked = m;
    walked.x += 10;
    Require(p4g_map::SamePicture(m, walked), "walking does not redraw the floor");
}
} // namespace

int main() {
    try {
        Module();
        Rules();
        Map();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
    std::puts("ok");
}
