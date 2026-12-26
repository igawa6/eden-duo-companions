// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition (01006C300E9F0000) companion module, build 1719AABF.
// Serves the game's own area map pictures to the bottom screen ("module:map/<picture index>"), read from the player's
// pak through read_romfs (dq11_pak.h) and decoded at up to 1100 px a side (dq11_tex.h). Which picture, and the hero's arrow on it,
// come from live memory (dq11_world.h, read-only): the area row the game's own map shows, and the hero's place and facing.
// The parchment the pictures are painted on is taken out (dq11_ink.h), and the area's pickups are marked, a switch per kind,
// with a card for a tapped one (dq11_pickups.h). More pages show the party (dq11_party.h), what it has (dq11_items.h), the recipes
// (dq11_recipes.h) and the quests (dq11_quests.h); one opens by itself while there is a fight (dq11_battle.h). Windows, icons ("module:ui/<name>") and the font are the game's own (dq11_ui.h).
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <optional>
#include <cmath>
#include <limits>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "dq11_battle.h"
#include "dq11_browse.h"
#include "dq11_goal.h"
#include "dq11_ink.h"
#include "dq11_items.h"
#include "dq11_live.h"
#include "dq11_maps.h"
#include "dq11_party.h"
#include "dq11_pickups.h"
#include "dq11_quests.h"
#include "dq11_recipes.h"
#include "dq11_sizes.inc"
#include "dq11_ui.h"
#include "dq11_world.h"

namespace {
constexpr std::uint64_t TitleId = UINT64_C(0x01006C300E9F0000);
constexpr const char* Builds[]{"1719AABFA5EAE42B"}; // update v196608 (1.0.3)
constexpr const char* MapKey = "module:map/";
constexpr const char* UiKey = "module:ui/";
constexpr const char* GuestKey = "guest-"; ///< dq11::kGuests
constexpr const char* GreyKey = "grey-"; // before a picture's name: the same in grey, for what the hero already has
constexpr const char* FontKey = "module:font/"; // and the page
constexpr const char* KindName[dq11::kKinds]{"chest", "sparkle", "gather", "pot", "book", "service", "travel", "quest"};

EdenDsmodBool SupportsBuild(const char* id) {
    if (!id || std::strlen(id) < 16)
        return EDEN_DSMOD_FALSE;
    for (const char* b : Builds) {
        int i = 0;
        while (i < 16 && std::toupper(static_cast<unsigned char>(id[i])) == b[i])
            ++i;
        if (i == 16)
            return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}

/// What a page shows, kept to be published again: the host forgets everything that was published at every tick.
struct Kept {
    std::map<std::string, std::string> texts;
    std::map<std::string, std::int64_t> numbers;
    void Publish(const EdenDsmodHostApi* h) const {
        for (const auto& [name, v] : texts) h->publish_text(h->userdata, name.c_str(), v.c_str());
        for (const auto& [name, v] : numbers) h->publish_i64(h->userdata, name.c_str(), v);
    }
};

constexpr int StoryLine = -2; ///< a line of the quests' page: the story itself

struct Companion {
    int picture = -1;  ///< the picture last published as map.src (kept through loading screens)
    std::string why;   ///< the last reason no hero was read, logged once per change
    std::optional<dq11::Arrow> arrow; ///< the arrow last published (SteadyArrow)
    bool shown = false;               ///< whether map.me_x / map.me_y last held a place
    int pins_picture = -1, pins_camera = -1; ///< what `pins` was made for
    std::vector<dq11::Pin> pins;             ///< every pickup of the page
    std::vector<int> slots;                  ///< marker slot -> pickup, as last published
    int card = -1;                           ///< the tapped pickup
    std::map<std::uint32_t, std::string> names; ///< the game's names already looked up (dq11::ReadItems)
    std::vector<dq11::Mark> marks;           ///< per dq11::kPickups: there, collected, or not to be shown; empty: not known yet
    dq11::FlagIndex flags;
    std::vector<int> quests;                 ///< per dq11::kQuests: how far it is
    dq11::QuestIndex quest_index;
    int goal = -1;                           ///< the story's hint that stands now: index into dq11::kGoals
    dq11::GoalIndex goal_index;
    std::vector<int> open_quests;            ///< per dq11::kAreas, while the list of maps is open
    std::uint64_t there_at = 0;              ///< when that was last read (ms)
    std::string there_said;                  ///< the last count logged
    std::string world;                       ///< the world the hero is in: "PL_M01"
    std::vector<bool> flagged;               ///< per dq11::kPickups: collected
    // Looking at other maps:
    bool filter_open = false;                ///< the list of the icons' switches
    bool maps_open = false;                  ///< the list of maps; never both
    std::optional<dq11::Progress> progress;  ///< read while the list is open or another map is shown
    dq11::ProgressIndex progress_index;
    std::uint64_t progress_at = 0;
    std::vector<dq11::AreaEntry> areas;      ///< the list as last published
    int areas_here = -2;                     ///< the hero's area in it
    Kept areas_kept;                         ///< its lines
    int browse = -1;                         ///< the area looked at, -1: the hero's own map
    std::vector<int> browse_maps;            ///< its maps: rows of dq11::kRows
    int browse_at = 0;                       ///< which of them
    std::string browse_from;                 ///< the world the hero was in then
    std::vector<dq11::Mark> away;            ///< what to mark there
    // The party:
    bool party_page = false;                 ///< its page is the open one
    std::optional<dq11::Party> party;        ///< as last read
    std::uint64_t party_at = 0;
    Kept party_kept;                         ///< what its page shows
    int member = 0;                          ///< which of the eight is shown at length
    // The items:
    bool items_page = false;
    std::uint64_t items_at = 0;              ///< when they were last read; 0: at once
    std::uint64_t items_until = 0;           ///< still shown for a moment after the page is left, while it fades
    std::optional<dq11::Bags> bags;
    dq11::ItemRows item_rows;
    int kind = 0;                            ///< the kind shown
    std::array<int, dq11::kItemKinds> line{}; ///< the chosen line of each
    Kept items_kept;
    // The recipes and the medals:
    bool recipes_page = false;
    std::uint64_t recipes_at = 0, recipes_until = 0; ///< as for the items
    std::optional<dq11::Crafts> crafts;
    dq11::CraftTables craft_tables;
    int craft_kind = 0;                      ///< CraftKind
    std::array<int, 4> craft_line{};
    Kept recipes_kept;
    // The quests:
    bool quests_page = false;
    std::uint64_t quests_at = 0, quests_until = 0; ///< as for the items
    int quest_kind = 0;                      ///< dq11::QuestList
    std::array<int, dq11::kQuestLists> quest_chosen{StoryLine, -1, -1}; ///< the chosen one of each: into dq11::kQuests
    std::vector<int> quest_lines;            ///< the list as last published: into dq11::kQuests, or StoryLine
    dq11::QuestGiver giver;                  ///< where to find who gave the chosen one
    Kept quests_kept;
    int asked = -1;                          ///< the pickup shown because its quest's page asked for it, its switch on or not
    std::uint64_t to_map_until = 0;          ///< the map's page is asked for until then
    // The fight:
    dq11::BattlePlace battle_place;
    std::string battle_state;                ///< as last logged
    std::optional<dq11::Battle> battle;      ///< as last read; nothing while there is none
    std::uint64_t battle_at = 0, battle_seen = 0; ///< when it was last looked for, and last there
    std::uint64_t battle_search = 0;         ///< when the battle manager was last searched for
    std::string page = "map", page_before = "map"; ///< the open page, and the last one that was not the fight's
    std::uint64_t leave_until = 0, leave_again = 0; ///< `page_before` is asked for until then; when to ask once more
    int ticks = 0;                           ///< the first few only show the host that there is no fight yet
    bool options_open = false;               ///< the list of the page's switches
    bool details = false;                    ///< the switch for the monsters' details, as last seen
    int foe = -1;                            ///< the one shown at length
    std::map<int, int> levels_before;        ///< each companion's level when the fight began
    Kept battle_kept;
    // Shared with LoadImage, which runs on the host's own threads:
    std::mutex mu;
    std::shared_ptr<const std::vector<dq11::u8>> text;   ///< the item names, once read
    std::shared_ptr<const std::vector<dq11::u8>> titles; ///< the map titles, once read
    std::shared_ptr<const std::vector<dq11::u8>> quest_names; ///< the quests' names, once read
    std::shared_ptr<const std::vector<std::string>> goal_texts; ///< the story's hints, once read
    std::shared_ptr<const std::array<std::vector<int>, dq11::kMembers>> levels; ///< the EXP each level takes, once read
    bool texts_done = false; ///< LoadImage only, like the paper
    int texts_tries = 0;
    std::unique_ptr<const dq11::Paper> paper; ///< LoadImage only (its calls are serialized)
    int row = -1; ///< the map row last seen, for its title
    // The font is asked for through a call that brings no host, so a copy of it is kept (valid for the module's life).
    EdenDsmodHostApi host{};
    std::mutex font_mu;
    std::shared_ptr<const dq11::FontAtlas> font;
};

void* Create(const EdenDsmodHostApi* h, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(h) || h->title_id != TitleId || !h->read_memory || !h->publish_text ||
            !h->read_romfs)
            return nullptr;
        auto* c = new Companion;
        c->host = *h;
        return c;
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    delete static_cast<Companion*>(p);
}
dq11::RomfsRead Reader(const EdenDsmodHostApi* host) {
    return [host](const char* path, std::uint64_t offset, void* out, std::size_t size) {
        return host->read_romfs(host->userdata, path, offset, out, size);
    };
}
void Warn(const EdenDsmodHostApi* host, const std::string& what) {
    if (host->log) host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("DQ XI companion: " + what).c_str());
}

/// The game's font, read and drawn into its atlas once; nothing while it cannot be read.
std::shared_ptr<const dq11::FontAtlas> Font(Companion& c) {
    const std::lock_guard lock(c.font_mu);
    if (!c.font) {
        std::string why;
        const auto file = dq11::ReadMember(dq11::kFont, dq11::kUiBlocks, Reader(&c.host), &why);
        auto atlas = file ? dq11::RasteriseFont(*file) : std::nullopt;
        if (atlas)
            c.font = std::make_shared<const dq11::FontAtlas>(std::move(*atlas));
        else
            Warn(&c.host, "font: " + (file ? std::string("not a font this can draw") : why));
    }
    return c.font;
}

enum CraftKind { kWeapons, kArmour, kAccessories, kMedals, kCraftKinds }; ///< the recipes page's headings
constexpr int kRecipeLines = 260; ///< that page's most lines (gen_manifest.py MAX_RECIPES)
constexpr int kItemLines = 400; ///< the page's most lines (gen_manifest.py MAX_ITEMS)
constexpr int ZoomSlot = -2; ///< Companion::slots: ZoomSlot - i stands for dq11::kZooms[i]
static_assert(std::size(dq11::kZooms) <= dq11::kMaxPins);

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
bool FlagUp(const EdenDsmodHostApi* h, const char* flag) {
    return h->get_i64 && h->get_i64(h->userdata, flag, 0) != 0;
}
bool InHisWorld(const Companion& c, int area) {
    return c.world == std::string("PL_") + dq11::kAreas[area].id;
}

/// Shows an area's maps instead of the hero's; from the one he is on, if it is among them.
bool Browse(Companion& c, const EdenDsmodHostApi* h, int area) {
    if (!c.progress || area < 0) return false;
    auto maps = dq11::AreaMaps(area, *c.progress, FlagUp(h, "@flag:dq.show_unvisited"));
    if (maps.empty()) return false;
    c.browse = area, c.browse_maps = std::move(maps), c.browse_at = 0, c.browse_from = c.world, c.maps_open = false, c.card = -1;
    for (std::size_t i = 0; i < c.browse_maps.size(); ++i)
        if (c.picture >= 0 && int(dq11::kRows[c.browse_maps[i]].picture) == c.picture) c.browse_at = int(i);
    c.away = dq11::MarksElsewhere(area, c.progress->story, c.flagged);
    dq11::MarkQuests(c.away, c.quests);
    return true;
}

/// The list of maps, and how far the player is, once a second while either is needed.
void PublishMaps(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read) {
    if (!h->publish_i64) return;
    if (c.browse >= 0 && c.world != c.browse_from) c.browse = -1; // he went somewhere else: back to his map
    const auto now = NowMs();
    if ((c.maps_open || c.browse >= 0) && (c.progress_at == 0 || now - c.progress_at >= 1000)) {
        c.progress_at = now;
        if (auto p = dq11::ReadProgress(read, h->main_base, c.names, c.progress_index)) c.progress = std::move(p);
        if (c.browse >= 0 && c.progress) {
            c.away = dq11::MarksElsewhere(c.browse, c.progress->story, c.flagged);
            dq11::MarkQuests(c.away, c.quests);
        }
        c.open_quests.clear();
        if (c.maps_open && c.progress && FlagUp(h, "@flag:dq.show_quest"))
            for (int a = 0; a < static_cast<int>(std::size(dq11::kAreas)); ++a) {
                auto marks = dq11::MarksElsewhere(a, c.progress->story, {});
                dq11::MarkQuests(marks, c.quests);
                c.open_quests.push_back(dq11::OpenQuests(marks));
            }
    }
    h->publish_i64(h->userdata, "dq.maps_open", c.maps_open);
    h->publish_i64(h->userdata, "dq.maps_lit", c.maps_open || c.browse >= 0);
    h->publish_i64(h->userdata, "dq.browse", c.browse >= 0);
    h->publish_i64(h->userdata, "dq.browse_more", c.browse >= 0 && c.browse_maps.size() > 1);
    if (c.browse >= 0)
        h->publish_text(h->userdata, "dq.browse_page", (std::to_string(c.browse_at + 1) + " / " + std::to_string(c.browse_maps.size())).c_str());
    const bool all = FlagUp(h, "@flag:dq.show_unvisited");
    h->publish_i64(h->userdata, "dq.on_unvisited", c.maps_open && all);
    h->publish_i64(h->userdata, "dq.off_unvisited", c.maps_open && !all);
    if (!c.maps_open || !c.progress) return;
    std::shared_ptr<const std::vector<dq11::u8>> titles;
    {
        const std::lock_guard lock(c.mu);
        titles = c.titles;
    }
    if (!titles) return;
    // the quest sign on the areas that have one to take up or go on with
    const auto quest = [&](int area) { return area >= 0 && static_cast<std::size_t>(area) < c.open_quests.size() && c.open_quests[static_cast<std::size_t>(area)] > 0; };
    auto list = dq11::AreaList(*titles, *c.progress, all);
    const int here = c.row >= 0 ? dq11::AreaOfRow(c.row) : -1;
    const bool same = here == c.areas_here && std::equal(list.begin(), list.end(), c.areas.begin(), c.areas.end(),
                                                         [](const auto& a, const auto& b) { return a.area == b.area && a.text == b.text; });
    for (std::size_t i = 0; i < list.size(); ++i)
        h->publish_text(h->userdata, ("dq.m" + std::to_string(i) + ".quest").c_str(), quest(list[i].area) ? "module:ui/quest" : "");
    if (same) {
        c.areas_kept.Publish(h);
        return;
    }
    c.areas = std::move(list), c.areas_here = here, c.areas_kept = {};
    for (std::size_t i = 0; i < c.areas.size(); ++i) {
        const auto& e = c.areas[i];
        const std::string at = "dq.m" + std::to_string(i);
        auto& out = c.areas_kept.texts;
        out[at + ".head"] = e.area < 0 ? e.text : "";
        out[at + ".name"] = e.area < 0 ? "" : e.text;
        out[at + ".src"] = e.area < 0 ? "" : std::string(UiKey) + dq11::kAreas[e.area].icon;
        out[at + ".me"] = e.area >= 0 && e.area == here ? "module:ui/hero" : "";
    }
    c.areas_kept.numbers["dq.m_count"] = static_cast<std::int64_t>(c.areas.size());
    c.areas_kept.Publish(h);
}

/// The party, read once a second while its page is open, and now and then before, so that the page is never empty at first: a line for
/// each, and the chosen one at length.
void PublishParty(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read) {
    if (!h->publish_i64) return;
    const auto number = [&](const std::string& name, std::int64_t v) { c.party_kept.numbers[name] = v; };
    const auto text = [&](const std::string& name, const std::string& v) { c.party_kept.texts[name] = v; };
    const bool due = c.party_at == 0 || NowMs() - c.party_at >= (c.party_page ? 1000u : 5000u);
    if (!due) {
        c.party_kept.Publish(h);
        return;
    }
    c.party_at = NowMs();
    c.party = dq11::ReadParty(read, h->main_base, c.names);
    c.party_kept = {};
    number("dq.party_shown", c.party.has_value());
    if (!c.party) {
        c.party_kept.Publish(h);
        return;
    }
    const auto& members = c.party->members;
    const auto chosen = std::find_if(members.begin(), members.end(), [&](const auto& m) { return m.who == c.member; });
    const auto& m = chosen == members.end() ? members.front() : *chosen;
    std::shared_ptr<const std::vector<dq11::u8>> names;
    std::shared_ptr<const std::array<std::vector<int>, dq11::kMembers>> levels;
    {
        const std::lock_guard lock(c.mu);
        names = c.text, levels = c.levels;
    }
    const auto of = [](int have, int all) { return std::to_string(have) + " / " + std::to_string(all); };
    number("dq.p_count", static_cast<std::int64_t>(members.size()));
    text("dq.gold", std::to_string(c.party->gold));
    for (std::size_t i = 0; i < members.size(); ++i) {
        const auto& o = members[i];
        const std::string at = "dq.p" + std::to_string(i);
        text(at + ".face", UiKey + ("face" + std::to_string(o.who + 1)));
        text(at + ".name", o.name);
        text(at + ".level", "Lv. " + std::to_string(o.level));
        number(at + ".on", o.who == m.who);
        number(at + ".hp", o.hp), number(at + ".hp_max", o.values[dq11::kMaxHp]);
        number(at + ".mp", o.mp), number(at + ".mp_max", o.values[dq11::kMaxMp]);
        text(at + ".hp_text", of(o.hp, o.values[dq11::kMaxHp]));
        text(at + ".mp_text", of(o.mp, o.values[dq11::kMaxMp]));
    }
    text("dq.c.bust", UiKey + ("bust" + std::to_string(m.who + 1)));
    text("dq.c.name", m.name);
    text("dq.c.level", "Lv. " + std::to_string(m.level));
    number("dq.c.hp", m.hp), number("dq.c.hp_max", m.values[dq11::kMaxHp]);
    number("dq.c.mp", m.mp), number("dq.c.mp_max", m.values[dq11::kMaxMp]);
    text("dq.c.hp_text", of(m.hp, m.values[dq11::kMaxHp]));
    text("dq.c.mp_text", of(m.mp, m.values[dq11::kMaxMp]));
    const int next = levels ? dq11::ToNext(m, (*levels)[static_cast<std::size_t>(m.who)]) : -1;
    text("dq.c.exp", std::to_string(m.exp));
    text("dq.c.next", next < 0 ? "-" : std::to_string(next));
    text("dq.c.points", std::to_string(m.skill_points));
    for (std::size_t v = 0; v < m.values.size(); ++v) text("dq.c.v" + std::to_string(v), std::to_string(m.values[v]));
    constexpr const char* Bare[dq11::kSlots]{"no-hand", "no-off", "no-head", "no-body", "no-extra", "no-extra"};
    for (std::size_t s = 0; s < m.worn.size(); ++s) {
        const std::string at = "dq.c.g" + std::to_string(s);
        const int gear = m.worn[s];
        const std::string name = gear >= 0 && names ? dq11::ItemName(*names, dq11::kItems[gear].name_at) : std::string();
        text(at + ".src", UiKey + std::string(gear >= 0 ? dq11::kUi[dq11::kItems[gear].ui].name : Bare[s]));
        text(at + ".name", name);
        text(at + ".none", !name.empty() ? "" : gear == dq11::kNoItem ? "Nothing" : "?");
    }
    c.party_kept.Publish(h);
}

/// What the party has, read once a second while its page is open: the lines of the chosen kind, and the chosen one at length.
/// What the game calls an item, "?" while that is not known.
std::string ItemWord(const std::vector<dq11::u8>* words, int item) {
    const std::string s = words && item >= 0 ? dq11::ItemName(*words, dq11::kItems[item].name_at) : std::string();
    return s.empty() ? std::string("?") : s;
}
std::string ItemPicture(int item) {
    return UiKey + std::string(item >= 0 ? dq11::kUi[dq11::kItems[item].ui].name : "bag");
}
/// What a piece of gear adds, as the lines "<at>.v0.name", ... and their number "<at>.values".
void PutValues(Kept& out, const std::string& at, const std::optional<std::array<int, dq11::kValues>>& adds) {
    constexpr std::pair<int, const char*> Shown[]{{dq11::kAttack, "Attack"}, {dq11::kDefence, "Defence"}, {dq11::kMaxHp, "Max HP"}, {dq11::kMaxMp, "Max MP"},
        {dq11::kStrength, "Strength"}, {dq11::kResilience, "Resilience"}, {dq11::kAgility, "Agility"}, {dq11::kDeftness, "Deftness"}, {dq11::kCharm, "Charm"},
        {dq11::kMight, "Magical Might"}, {dq11::kMending, "Magical Mending"}};
    int lines = 0;
    for (const auto& [value, label] : Shown) {
        const int v = adds ? (*adds)[static_cast<std::size_t>(value)] : 0;
        if (v == 0) continue;
        const std::string line = at + ".v" + std::to_string(lines++);
        out.texts[line + ".name"] = label;
        out.texts[line + ".value"] = (v > 0 ? "+" : "") + std::to_string(v);
    }
    out.numbers[at + ".values"] = lines;
}
/// The bags, read again; nothing before a save is loaded.
void ReadAllBags(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read) {
    std::vector<int> members;
    if (c.party)
        for (const auto& m : c.party->members) members.push_back(m.who);
    if (!c.party) c.bags.reset();
    else if (auto bags = dq11::ReadBags(read, h->main_base, c.names, members)) c.bags = std::move(bags);
}
std::shared_ptr<const std::vector<dq11::u8>> Words(Companion& c) {
    const std::lock_guard lock(c.mu);
    return c.text;
}

void PublishItems(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read) {
    if (!h->publish_i64) return;
    const auto now = NowMs();
    if (c.items_page) c.items_until = now + 400;
    if (now > c.items_until) return;
    if (!c.items_page || (c.items_at != 0 && now - c.items_at < 1000)) {
        c.items_kept.Publish(h);
        return;
    }
    c.items_at = now;
    ReadAllBags(c, h, read);
    const auto words = Words(c);
    auto& out = c.items_kept = {};
    out.numbers["dq.items_shown"] = c.bags.has_value();
    out.numbers["dq.i_kind"] = c.kind;
    for (int k = 0; k < dq11::kItemKinds; ++k) {
        out.numbers["dq.i_on" + std::to_string(k)] = k == c.kind;
        out.numbers["dq.i_off" + std::to_string(k)] = k != c.kind;
    }
    if (c.bags) {
        const auto& list = (*c.bags)[static_cast<std::size_t>(c.kind)];
        const int count = std::min(static_cast<int>(list.size()), kItemLines);
        int& line = c.line[static_cast<std::size_t>(c.kind)];
        line = std::clamp(line, 0, std::max(0, count - 1));
        out.numbers["dq.i_count"] = count;
        out.numbers["dq.i_empty"] = count == 0;
        out.numbers["dq.i_any"] = count > 0;
        for (int i = 0; i < count; ++i) {
            const auto& held = list[static_cast<std::size_t>(i)];
            const std::string at = "dq.i" + std::to_string(i);
            out.texts[at + ".src"] = ItemPicture(held.item);
            out.texts[at + ".name"] = ItemWord(words.get(), held.item);
            out.texts[at + ".count"] = std::to_string(held.count);
            if (held.owner >= 0) out.texts[at + ".face"] = UiKey + ("face" + std::to_string(held.owner + 1));
        }
        if (count > 0) {
            const auto& held = list[static_cast<std::size_t>(line)];
            out.numbers["dq.i" + std::to_string(line) + ".on"] = 1;
            out.texts["dq.i.src"] = ItemPicture(held.item);
            out.texts["dq.i.name"] = ItemWord(words.get(), held.item);
            out.texts["dq.i.about"] = words && held.item >= 0 && dq11::kItems[held.item].text_at ? dq11::ItemName(*words, dq11::kItems[held.item].text_at) : "";
            std::string where = "In the bag: " + std::to_string(held.count);
            for (const auto& m : c.party->members)
                if (m.who == held.owner) where = (held.worn ? "Worn by " : "Carried by ") + m.name + (held.count > 1 ? ": " + std::to_string(held.count) : "");
            out.texts["dq.i.where"] = where;
            PutValues(out, "dq.i", c.kind == dq11::kEquipment ? dq11::ReadItemValues(read, h->main_base, c.item_rows, held.name) : std::nullopt);
        }
    }
    out.Publish(h);
}

/// The recipes known, what each takes against what there is, and the mini medals' rewards: those had and the next one.
void PublishRecipes(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read) {
    if (!h->publish_i64) return;
    const auto now = NowMs();
    if (c.recipes_page) c.recipes_until = now + 400;
    if (now > c.recipes_until) return;
    if (!c.recipes_page || (c.recipes_at != 0 && now - c.recipes_at < 1000)) {
        c.recipes_kept.Publish(h);
        return;
    }
    c.recipes_at = now;
    ReadAllBags(c, h, read);
    if (!c.party) c.crafts.reset();
    else if (auto crafts = dq11::ReadCrafts(read, h->main_base, c.names, c.craft_tables)) c.crafts = std::move(crafts);
    const auto words = Words(c);
    auto& out = c.recipes_kept = {};
    const bool shown = c.crafts && c.bags;
    out.numbers["dq.recipes_shown"] = shown;
    for (int k = 0; k < kCraftKinds; ++k) {
        out.numbers["dq.r_on" + std::to_string(k)] = k == c.craft_kind;
        out.numbers["dq.r_off" + std::to_string(k)] = k != c.craft_kind;
    }
    out.numbers["dq.r_kind"] = c.craft_kind;
    if (shown) {
        std::map<int, int> have;
        bool album = false; // the medals' stamp book: before it is had, the game does not show the rewards
        for (const auto& bag : *c.bags)
            for (const auto& held : bag) have[held.item] += held.count;
        if (const int book = dq11::FindItem("I_S_027"); book >= 0) album = have.contains(book);
        struct Line {
            int item;
            dq11::GameName name;
            std::vector<dq11::Need> needs;
            bool ready;
            std::string where;
        };
        std::vector<Line> list;
        const int medals = c.crafts->medals + c.crafts->handed_in;
        if (c.craft_kind == kMedals) {
            for (const auto& r : c.crafts->rewards) {
                if (!album && c.crafts->handed_in == 0) break;
                const bool had = r.medals <= c.crafts->handed_in;
                std::vector<dq11::Need> needs;
                if (!had) needs.push_back({dq11::FindItem("I_USE_045"), r.medals});
                list.push_back({r.item, r.name, std::move(needs), had,
                                (had ? "Received for " : medals >= r.medals ? "Ready to be handed out: " : "The next reward: ") + std::to_string(r.medals) + " medals"});
                if (!had) break;
            }
        } else {
            constexpr char First[]{'W', 'E', 'A'};
            for (const auto& r : c.crafts->recipes) {
                if (dq11::kItems[r.item].id[0] != First[c.craft_kind] || static_cast<int>(list.size()) == kRecipeLines) continue;
                bool ready = true;
                for (const auto& n : r.needs) ready = ready && have.contains(n.item) && have[n.item] >= n.count;
                const int own = have.contains(r.item) ? have[r.item] : 0;
                list.push_back({r.item, r.name, r.needs, ready, (ready ? "Ready to forge" : "Materials missing") + (own ? ", you have " + std::to_string(own) : std::string())});
            }
        }
        const int count = static_cast<int>(list.size());
        int& line = c.craft_line[static_cast<std::size_t>(c.craft_kind)];
        line = std::clamp(line, 0, std::max(0, count - 1));
        out.numbers["dq.r_count"] = count;
        out.numbers["dq.r_empty"] = count == 0;
        out.numbers["dq.r_any"] = count > 0;
        if (count == 0) {
            out.texts["dq.r_nothing"] = c.craft_kind != kMedals ? "No recipes here yet" : medals == 1 ? "You have 1 mini medal" : "You have " + std::to_string(medals) + " mini medals";
            out.texts["dq.r_how"] = c.craft_kind != kMedals ? "Reading recipe books adds them" : "Someone in the story collects them";
        }
        for (int i = 0; i < count; ++i) {
            const auto& r = list[static_cast<std::size_t>(i)];
            const std::string at = "dq.r" + std::to_string(i);
            out.texts[at + ".src"] = ItemPicture(r.item);
            out.texts[at + ".name"] = ItemWord(words.get(), r.item);
            if (r.ready) out.texts[at + ".tick"] = std::string(UiKey) + "check";
        }
        if (count > 0) {
            const auto& r = list[static_cast<std::size_t>(line)];
            out.numbers["dq.r" + std::to_string(line) + ".on"] = 1;
            out.texts["dq.r.src"] = ItemPicture(r.item);
            out.texts["dq.r.name"] = ItemWord(words.get(), r.item);
            out.texts["dq.r.where"] = r.where;
            out.numbers["dq.r.needs"] = static_cast<int>(r.needs.size());
            for (std::size_t i = 0; i < r.needs.size(); ++i) {
                const auto& n = r.needs[i];
                const std::string at = "dq.r.n" + std::to_string(i);
                const int got = c.craft_kind == kMedals ? medals : have.contains(n.item) ? have[n.item] : 0;
                out.texts[at + ".src"] = ItemPicture(n.item);
                out.texts[at + ".name"] = ItemWord(words.get(), n.item);
                out.texts[at + ".have"] = std::to_string(got) + " / " + std::to_string(n.count);
                out.numbers[at + ".ok"] = got >= n.count;
                out.numbers[at + ".short"] = got < n.count;
            }
            PutValues(out, "dq.r", dq11::ReadItemValues(read, h->main_base, c.item_rows, r.name));
        }
    }
    out.Publish(h);
}

/// The quests under way, to be had and finished, by the save's own record, and the chosen one at length. The story's present hint
/// stands first among those under way.
void PublishQuests(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read) {
    if (!h->publish_i64) return;
    const auto now = NowMs();
    h->publish_i64(h->userdata, "dq.to_map", now < c.to_map_until);
    if (c.quests_page) c.quests_until = now + 400;
    if (now > c.quests_until) return;
    if (!c.quests_page || (c.quests_at != 0 && now - c.quests_at < 1000)) {
        c.quests_kept.Publish(h);
        return;
    }
    c.quests_at = now;
    if (auto p = dq11::ReadProgress(read, h->main_base, c.names, c.progress_index)) c.progress = std::move(p);
    std::shared_ptr<const std::vector<dq11::u8>> quest_words, titles;
    std::shared_ptr<const std::vector<std::string>> hints;
    {
        const std::lock_guard lock(c.mu);
        quest_words = c.quest_names, titles = c.titles, hints = c.goal_texts;
    }
    const auto items = Words(c);
    const auto words = quest_words ? std::span<const dq11::u8>(*quest_words) : std::span<const dq11::u8>();
    auto& out = c.quests_kept = {};
    out.numbers["dq.quests_shown"] = !c.quests.empty();
    out.numbers["dq.q_kind"] = c.quest_kind;
    for (int k = 0; k < dq11::kQuestLists; ++k) {
        out.numbers["dq.q_on" + std::to_string(k)] = k == c.quest_kind;
        out.numbers["dq.q_off" + std::to_string(k)] = k != c.quest_kind;
    }
    c.giver = {};
    c.quest_lines.clear();
    if (!c.quests.empty()) {
        // the copy of the giver's area for the present part of the story, or the area itself; only where he has been
        const auto areas = [&](int quest) {
            std::vector<int> all;
            if (!c.progress) return all;
            const int own = dq11::kQuestInfo[quest].area;
            for (const int a : {dq11::PresentCopy(dq11::kAreas[own].base >= 0 ? dq11::kAreas[own].base : own, *c.progress, false), own})
                if (a >= 0 && std::find(all.begin(), all.end(), a) == all.end() && !dq11::AreaMaps(a, *c.progress, false).empty()) all.push_back(a);
            return all;
        };
        std::vector<bool> known;
        for (int i = 0; i < static_cast<int>(std::size(dq11::kQuests)); ++i) known.push_back(!areas(i).empty());
        const std::string hint = hints && c.goal >= 0 ? (*hints)[static_cast<std::size_t>(c.goal)] : "";
        if (c.quest_kind == dq11::kUnderWay && !hint.empty()) c.quest_lines.push_back(StoryLine);
        for (const int q : dq11::ListQuests(c.quests, static_cast<dq11::QuestList>(c.quest_kind), known)) c.quest_lines.push_back(q);
        const auto state = [&](int q) { return c.quests[static_cast<std::size_t>(q)]; };
        const auto name = [&](int q) {
            const auto s = q == StoryLine ? std::string("Main story") : dq11::ItemName(words, dq11::kQuests[q].name_at);
            return s.empty() ? std::string("?") : s;
        };
        const auto picture = [&](int q) {
            return UiKey + std::string(q == StoryLine ? "goal" : state(q) >= dq11::kQuestDone ? "grey-scroll" : state(q) > dq11::kQuestOpen && state(q) < dq11::kQuestAchieved ? "scroll" : "quest");
        };
        const int count = static_cast<int>(c.quest_lines.size());
        out.numbers["dq.q_count"] = count;
        out.numbers["dq.q_empty"] = count == 0;
        out.numbers["dq.q_any"] = count > 0;
        if (count == 0) {
            constexpr std::pair<const char*, const char*> Nothing[]{{"No quests under way", "Accept one and it is listed here"},
                {"No quests to take up in the places you have been", "People with a purple sign above them have one"}, {"No quests finished yet", "Those you hand in are kept here"}};
            out.texts["dq.q_nothing"] = Nothing[c.quest_kind].first, out.texts["dq.q_how"] = Nothing[c.quest_kind].second;
        }
        int& chosen = c.quest_chosen[static_cast<std::size_t>(c.quest_kind)];
        if (count > 0 && std::find(c.quest_lines.begin(), c.quest_lines.end(), chosen) == c.quest_lines.end()) chosen = c.quest_lines[0];
        for (int i = 0; i < count; ++i) {
            const int q = c.quest_lines[static_cast<std::size_t>(i)];
            const std::string at = "dq.q" + std::to_string(i);
            out.texts[at + ".src"] = picture(q);
            out.texts[at + ".name"] = name(q);
            if (q == chosen) out.numbers[at + ".on"] = 1;
        }
        if (count > 0) {
            out.texts["dq.q.src"] = picture(chosen);
            out.texts["dq.q.name"] = name(chosen);
            out.texts["dq.q.where"] = chosen == StoryLine ? "Where to go next" : dq11::QuestStateName(state(chosen));
            out.texts["dq.q.about"] = hint;
        }
        if (count > 0 && chosen != StoryLine) {
            const auto& info = dq11::kQuestInfo[chosen];
            std::string hero = "the hero";
            if (c.party)
                for (const auto& m : c.party->members)
                    if (m.who == 0) hero = m.name;
            out.texts["dq.q.about"] = dq11::QuestAbout(words, chosen, state(chosen), hero);
            out.numbers["dq.q.quest"] = 1;
            int pays = 0;
            for (const auto& p : info.pays) {
                if (p.item < 0) continue;
                const std::string at = "dq.q.n" + std::to_string(pays++);
                out.texts[at + ".src"] = ItemPicture(p.item);
                out.texts[at + ".name"] = ItemWord(items.get(), p.item);
                out.texts[at + ".count"] = p.count > 1 ? "x" + std::to_string(p.count) : "";
            }
            out.numbers["dq.q.pays"] = pays;
            if (info.words_at) out.texts["dq.q.words"] = dq11::QuestText(words, info.words_at, hero);
            const auto where = areas(chosen);
            if (titles) out.texts["dq.q.area"] = dq11::AreaName(*titles, where.empty() ? info.area : where[0]);
            if (state(chosen) < dq11::kQuestDone)
                for (const int a : where) {
                    auto marks = InHisWorld(c, a) ? c.marks : dq11::MarksElsewhere(a, c.progress->story, c.flagged);
                    dq11::MarkQuests(marks, c.quests);
                    c.giver = dq11::FindGiver(chosen, a, marks, dq11::AreaMaps(a, *c.progress, false));
                    if (c.giver.pickup >= 0) break;
                }
            out.numbers["dq.q.map"] = c.giver.pickup >= 0;
        }
    }
    out.Publish(h);
}

/// "Fire +25%, Ice +10%": what a monster takes more of (or, with `less`, less of) than usual.
std::string Elements(const dq11::Fighter& foe, bool less) {
    std::string out;
    int immune = 0;
    for (std::size_t e = 0; e < foe.takes.size(); ++e) {
        const int v = foe.takes[e] - 100;
        immune += v <= -100;
        if (v == 0 || (v < 0) != less) continue;
        out += (out.empty() ? "" : ", ") + std::string(dq11::kElementName[e]) + (v <= -100 ? " immune" : (v > 0 ? " +" : " ") + std::to_string(v) + "%");
    }
    if (less && immune == static_cast<int>(foe.takes.size())) return "Every element: immune";
    return out.empty() ? "Nothing" : out;
}

/// The page of the fight's lines, from `c.battle`.
void LayOutBattle(Companion& c, const EdenDsmodHostApi* h) {
    constexpr int Signs = 4, Lines = 8, Few = 4;
    constexpr int PepSoon = 50; // the game's own rule: no chance of it below, 30% a turn from here, 50% from 80, certain at 100
    const auto& b = *c.battle;
    const bool bars = FlagUp(h, "@flag:dq.show_enemy_hp"), all = FlagUp(h, "@flag:dq.show_unbeaten");
    auto& out = c.battle_kept = {};
    const auto down = [](const dq11::Fighter& f) { return f.hp == 0 || f.fled; };
    const auto signs = [&](const std::string& at, const dq11::Fighter& f) {
        for (int i = 0; i < Signs; ++i)
            out.texts[at + ".s" + std::to_string(i)] = i < static_cast<int>(f.signs.size()) ? UiKey + std::string(dq11::kUi[f.signs[static_cast<std::size_t>(i)]].name) : "";
    };
    const auto bar = [&](const std::string& at, int have, int most) {
        out.numbers[at] = have, out.numbers[at + "_max"] = std::max(1, most);
        out.texts[at + "_text"] = std::to_string(have) + " / " + std::to_string(most);
    };
    const auto called = [](const dq11::Fighter& f) { return f.name.empty() ? std::string("?") : f.name; };
    // a name as large as the page would have it, or in the smaller letters if it is a long one (gen_manifest.py has both, with these numbers)
    struct NameRoom {
        int large, small, width;
    };
    std::shared_ptr<const dq11::FontAtlas> font;
    {
        const std::lock_guard lock(c.font_mu);
        font = c.font;
    }
    const auto name = [&](const std::string& at, const std::string& text, NameRoom room) {
        const bool fits = !font || dq11::TextWidth(*font, text, room.large) <= room.width;
        out.texts[at + ".name"] = fits ? text : "";
        out.texts[at + ".long"] = fits ? "" : dq11::FitName(*font, text, room.small, room.width);
    };
    out.numbers["dq.b.fighting"] = !b.over;
    out.numbers["dq.b.over"] = b.over;
    // one or two of the party take a low box, more of them two rows; what is above it is as tall as that leaves room for
    const std::string room = b.friends.size() <= 2 ? "dq.b.low" : "dq.b.full";
    out.numbers[room] = 1, out.numbers[room + (b.over ? "_over" : "_fight")] = 1;
    // its options: a list like the map's filter
    const bool details = FlagUp(h, "@flag:dq.show_details"), pep = FlagUp(h, "@flag:dq.show_pep");
    if (b.over) c.options_open = false;
    out.numbers["dq.b.options"] = c.options_open;
    for (const auto& [key, on] : {std::pair<const char*, bool>{"enemy_hp", bars}, {"details", details}, {"unbeaten", all}, {"pep", pep}}) {
        out.numbers[std::string("dq.on_") + key] = c.options_open && on;
        out.numbers[std::string("dq.off_") + key] = c.options_open && !on;
    }
    // whose turn it is
    out.texts["dq.b.round"] = "Round " + std::to_string(std::max(1, b.round));
    const auto who = [&](const dq11::Turn& t) { return called((t.foe ? b.foes : b.friends)[static_cast<std::size_t>(t.index)]); };
    std::string next;
    for (std::size_t i = b.acting ? 1 : 0; i < b.turns.size(); ++i) next += (next.empty() ? "" : ",  ") + who(b.turns[i]);
    out.numbers["dq.b.acting"] = b.acting;
    name("dq.b.now", b.acting ? who(b.turns[0]) : "", {5, 4, 280});
    out.numbers["dq.b.more"] = !next.empty();
    out.texts["dq.b.next"] = next;
    const auto acts = [&](bool foe, std::size_t i) { return b.acting && b.turns[0].foe == foe && b.turns[0].index == static_cast<int>(i); };
    // the party
    for (std::size_t i = 0; i < b.friends.size(); ++i) {
        const auto& f = b.friends[i];
        const std::string at = "dq.a" + std::to_string(i);
        // drawn as large as their number allows
        const std::string size = at + (b.friends.size() == 1 ? ".one" : b.friends.size() == 2 ? ".two" : ".many");
        const bool shown = pep && f.pep >= 0;
        out.numbers[size] = 1, out.numbers[size + "_on"] = acts(false, i);
        out.numbers[size + "_pep"] = shown, out.numbers[size + "_points"] = shown && !f.pepped;
        out.numbers[size + "_pepped"] = shown && f.pepped;
        out.numbers[size + "_soon"] = shown && (f.pepped || f.pep >= PepSoon), out.numbers[size + "_later"] = shown && !f.pepped && f.pep < PepSoon;
        out.numbers[at + ".pep"] = f.pepped ? 100 : std::max(0, f.pep), out.numbers[at + ".pep_max"] = 100;
        out.texts[at + ".pep_text"] = std::to_string(std::max(0, f.pep)) + "%";
        out.texts[at + ".face"] = f.who >= 0 ? UiKey + ("face" + std::to_string(f.who + 1)) : dq11::FindGuest(f.id) ? std::string(UiKey) + GuestKey + f.id : "";
        name(at, called(f), b.friends.size() == 1 ? NameRoom{7, 5, 420} : b.friends.size() == 2 ? NameRoom{6, 5, 340} : NameRoom{5, 4, 190});
        out.texts[at + ".level"] = "Lv. " + std::to_string(f.level);
        bar(at + ".hp", f.hp, f.max_hp), bar(at + ".mp", f.mp, f.max_mp);
        signs(at, f);
    }
    if (b.over) { // what it brought
        const auto words = Words(c);
        out.texts["dq.b.end"] = b.won ? "Victory!" : "The fight is over";
        out.numbers["dq.b.won"] = b.won;
        out.texts["dq.b.exp"] = std::to_string(b.exp), out.texts["dq.b.gold"] = std::to_string(b.gold);
        int lines = 0;
        const auto line = [&](const std::string& picture, const std::string& text) {
            if (lines == Lines) return;
            const std::string at = "dq.w" + std::to_string(lines++);
            out.texts[at + ".src"] = picture, out.texts[at + ".name"] = text;
        };
        for (const auto& f : b.friends)
            if (const auto l = c.levels_before.find(f.who); l != c.levels_before.end() && f.who >= 0 && f.level > l->second)
                line(UiKey + ("face" + std::to_string(f.who + 1)), called(f) + " is now level " + std::to_string(f.level));
        if (b.won)
            for (const int item : b.items) line(ItemPicture(item), ItemWord(words.get(), item));
        out.numbers["dq.w_count"] = lines <= Few ? lines : 0; // one column, or two
        for (int i = 0; i < lines; ++i) out.numbers["dq.w" + std::to_string(i) + ".two"] = lines > Few;
        return;
    }
    // the monsters. One is shown at length: with the details switched on always one, the first that still stands unless another was
    // tapped; else only one that was tapped, until it is tapped again or beaten
    const int count = static_cast<int>(b.foes.size());
    if (c.details && !details) c.foe = -1;
    c.details = details;
    if (c.foe >= count || (c.foe >= 0 && down(b.foes[static_cast<std::size_t>(c.foe)]))) c.foe = -1;
    if (c.foe < 0 && details) {
        c.foe = 0;
        for (int i = count; i-- > 0;)
            if (!down(b.foes[static_cast<std::size_t>(i)])) c.foe = i;
    }
    const bool open = c.foe >= 0;
    out.numbers[std::string("dq.f_") + (open ? "half" : "wide") + (count <= Few ? "_few" : "_many")] = count;
    out.numbers["dq.b.open"] = open, out.numbers[room + "_open"] = open;
    for (int i = 0; i < count; ++i) {
        const auto& f = b.foes[static_cast<std::size_t>(i)];
        const std::string at = "dq.f" + std::to_string(i);
        out.numbers[at + ".on"] = i == c.foe;
        out.numbers[at + ".up"] = !down(f), out.numbers[at + ".down"] = down(f);
        out.numbers[at + ".bar"] = bars && !down(f);
        out.numbers[at + ".acts"] = acts(true, static_cast<std::size_t>(i));
        name(at, called(f), open ? (count <= Few ? NameRoom{6, 5, 370} : NameRoom{5, 4, 290}) : count <= Few ? NameRoom{7, 5, 480} : NameRoom{6, 5, 400});
        out.texts[at + ".state"] = f.fled ? "Fled" : f.hp == 0 ? "Beaten" : "Lv. " + std::to_string(f.level);
        bar(at + ".hp", f.hp, f.max_hp);
        if (!down(f)) signs(at, f);
    }
    if (!open) return;
    const auto& f = b.foes[static_cast<std::size_t>(c.foe)];
    const bool known = all || f.beaten > 0;
    out.texts["dq.f.name"] = called(f);
    out.texts["dq.f.level"] = "Lv. " + std::to_string(f.level);
    out.texts["dq.f.beaten"] = f.beaten > 0 ? "Beaten before: " + std::to_string(f.beaten) : "Not beaten before";
    out.numbers["dq.f.known"] = known, out.numbers["dq.f.hidden"] = !known;
    if (!known) return;
    const auto words = Words(c);
    out.texts["dq.f.weak"] = Elements(f, false), out.texts["dq.f.resists"] = Elements(f, true);
    out.texts["dq.f.exp"] = std::to_string(f.exp), out.texts["dq.f.gold"] = std::to_string(f.gold);
    const auto* drops = dq11::DropsOf(f.id);
    int lines = 0;
    for (const auto& [item, how] : {std::pair<int, const char*>{drops ? drops->common : dq11::kNoItem, ""}, {drops ? drops->rare : dq11::kNoItem, "rare"}}) {
        if (item < 0) continue;
        const std::string at = "dq.d" + std::to_string(lines++);
        out.texts[at + ".src"] = ItemPicture(item), out.texts[at + ".name"] = ItemWord(words.get(), item), out.texts[at + ".how"] = how;
    }
    out.numbers["dq.d_count"] = lines;
    out.numbers["dq.d_none"] = lines == 0;
}

/// Its page opens when a fight begins and gives way to the one before when it is over; only meanwhile is there a tab for it.
void PublishBattle(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read) {
    if (!h->publish_i64) return;
    const auto now = NowMs();
    if (c.ticks < 10) ++c.ticks;
    if (c.battle_at == 0 || now - c.battle_at >= (c.battle ? 150u : 250u)) {
        c.battle_at = now;
        // (the search goes through the level's actors: not at every look)
        const bool look = c.battle_place.manager != 0 || c.battle_search == 0 || now - c.battle_search >= 1000;
        if (look && c.battle_place.manager == 0) c.battle_search = now;
        const bool found = look && dq11::FindBattle(read, h->main_base, c.names, c.battle_place);
        auto b = found ? dq11::ReadBattle(read, h->main_base, c.names, c.battle_place) : std::nullopt;
        if (look && h->log) { // what the game says about the fight, whenever that changes: should the page fail to open, the log tells why
            std::string state = dq11::BattleState(read, c.battle_place) + (b ? ", shown" : "");
            if (state != c.battle_state) h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("DQ XI companion: battle state " + state).c_str());
            c.battle_state = std::move(state);
        }
        if (b) {
            if (!c.battle) {
                c.foe = -1, c.options_open = false, c.levels_before.clear();
                for (const auto& f : b->friends) c.levels_before[f.who] = f.level;
                if (h->log) h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("DQ XI companion: a fight, " + std::to_string(b->foes.size()) + " monsters, " + std::to_string(b->friends.size()) + " of the party").c_str());
            }
            c.battle = std::move(b), c.battle_seen = now;
        } else if (c.battle && now - c.battle_seen >= 600) { // (one look that finds nothing is not the end)
            c.battle.reset();
            if (h->log) h->log(h->userdata, EDEN_DSMOD_LOG_INFO, "DQ XI companion: the fight is over");
        }
        if (c.battle) LayOutBattle(c, h);
    }
    const bool there = c.battle && c.ticks >= 10;
    h->publish_i64(h->userdata, "dq.fight", there);
    h->publish_i64(h->userdata, "dq.to_battle", there);
    if (c.page != "battle") {
        c.leave_until = c.leave_again = 0;
    } else if (!there && now >= c.leave_again) {
        c.leave_until = now + 700, c.leave_again = now + 1500;
        if (c.page_before == "map") c.to_map_until = c.leave_until;
    }
    for (const char* p : {"party", "items", "recipes", "quests"})
        h->publish_i64(h->userdata, (std::string("dq.to_") + p).c_str(), now < c.leave_until && c.page_before == p);
    if (c.battle) c.battle_kept.Publish(h);
}

/// The page's pickups: a marker for each of the kinds switched on, the count of every kind, and the tapped one's card.
void PublishPins(Companion& c, const EdenDsmodHostApi* h, int picture, int camera, const std::vector<dq11::Mark>& marks) {
    if (!h->publish_f64 || !h->publish_i64) return;
    if (c.card != c.asked) c.asked = -1;
    if (picture != c.pins_picture || camera != c.pins_camera) {
        c.pins = dq11::PagePins(picture, camera);
        c.pins_picture = picture, c.pins_camera = camera;
        c.card = c.asked;
    }
    bool on[dq11::kKinds]{};
    int count[dq11::kKinds]{};
    for (int k = 0; k < dq11::kKinds; ++k)
        on[k] = h->get_i64 && h->get_i64(h->userdata, (std::string("@flag:dq.show_") + KindName[k]).c_str(), 0) != 0;
    const bool open = c.filter_open;
    h->publish_i64(h->userdata, "dq.filter_open", open);
    bool lit = open || FlagUp(h, "@flag:dq.show_goal"); // the list's button: bright while in use
    for (int k = 0; k < dq11::kKinds; ++k) {
        lit |= on[k];
        h->publish_i64(h->userdata, (std::string("dq.on_") + KindName[k]).c_str(), open && on[k]);
        h->publish_i64(h->userdata, (std::string("dq.off_") + KindName[k]).c_str(), open && !on[k]);
    }
    h->publish_i64(h->userdata, "dq.lit", lit);
    constexpr double None = std::numeric_limits<double>::quiet_NaN();
    double sx = None, sy = None;
    c.slots.clear();
    const bool hide = h->get_i64 && h->get_i64(h->userdata, "@flag:dq.hide_collected", 0) != 0;
    h->publish_i64(h->userdata, "dq.on_collected", open && !hide);
    h->publish_i64(h->userdata, "dq.off_collected", open && hide);
    int have[dq11::kKinds]{};
    const auto taken = [&](int pickup) { return !marks.empty() && marks[pickup] == dq11::Mark::kTaken; };
    const auto state = [&](const dq11::PickupPin& p) {
        return p.kind == dq11::kQuest && static_cast<std::size_t>(p.place) < c.quests.size() ? c.quests[static_cast<std::size_t>(p.place)] : 0;
    };
    const auto put = [&](const dq11::Pin& pin, bool grey) {
        const int kind = dq11::kPickups[pin.pickup].kind;
        if (pin.pickup != c.asked && (!on[kind] || (grey && hide))) return;
        const std::string at = "dq.pin" + std::to_string(c.slots.size());
        h->publish_f64(h->userdata, (at + ".x").c_str(), pin.x);
        h->publish_f64(h->userdata, (at + ".y").c_str(), pin.y);
        h->publish_text(h->userdata, (at + ".src").c_str(), (std::string(UiKey) + (grey ? GreyKey : "") + dq11::PinPicture(dq11::kPickups[pin.pickup], state(dq11::kPickups[pin.pickup]))).c_str());
        if (pin.pickup == c.card) sx = pin.x, sy = pin.y;
        c.slots.push_back(pin.pickup);
    };
    for (const auto& pin : c.pins) // what the hero already has, in grey under the rest
        if (taken(pin.pickup)) put(pin, true), ++count[dq11::kPickups[pin.pickup].kind], ++have[dq11::kPickups[pin.pickup].kind];
    for (const auto& pin : c.pins) {
        if (taken(pin.pickup) || (!marks.empty() && marks[pin.pickup] == dq11::Mark::kNone)) continue; // (another part of the story)
        put(pin, false), ++count[dq11::kPickups[pin.pickup].kind];
    }
    if (c.browse >= 0 && dq11::kAreas[c.browse].group == 0 && c.progress) // the world map: the Zoom points he can use
        for (int z = 0; z < static_cast<int>(std::size(dq11::kZooms)); ++z) {
            if (!c.progress->zooms[z]) continue;
            const std::string at = "dq.pin" + std::to_string(c.slots.size());
            h->publish_f64(h->userdata, (at + ".x").c_str(), dq11::kZooms[z].x);
            h->publish_f64(h->userdata, (at + ".y").c_str(), dq11::kZooms[z].y);
            h->publish_text(h->userdata, (at + ".src").c_str(), dq11::kZooms[z].sea ? "module:ui/anchor" : "module:ui/zoom");
            c.slots.push_back(ZoomSlot - z);
        }
    for (int i = static_cast<int>(c.slots.size()); i < dq11::kMaxPins; ++i) {
        const std::string at = "dq.pin" + std::to_string(i);
        h->publish_f64(h->userdata, (at + ".x").c_str(), None);
        h->publish_f64(h->userdata, (at + ".y").c_str(), None);
    }
    if (std::isnan(sx)) c.card = -1; // its kind was switched off, or it was collected and those are hidden
    h->publish_f64(h->userdata, "dq.sel0.x", sx);
    h->publish_f64(h->userdata, "dq.sel0.y", sy);
    h->publish_text(h->userdata, "dq.sel0.src", "module:ui/pointer");
    for (int k = 0; k < dq11::kKinds; ++k)
        h->publish_text(h->userdata, (std::string("dq.n_") + KindName[k]).c_str(), (((k < dq11::kBook || k == dq11::kQuest) && count[k] ? std::to_string(have[k]) + "/" : "") + std::to_string(count[k])).c_str());
    const bool low = c.card >= 0 && sy < 220; // a pickup at the map's foot: its card at the top, not over it
    int rows = 0;
    if (c.card >= 0) {
        const auto& pickup = dq11::kPickups[c.card];
        const bool quest = pickup.kind == dq11::kQuest;
        std::shared_ptr<const std::vector<dq11::u8>> text;
        {
            const std::lock_guard lock(c.mu);
            text = quest ? c.quest_names : c.text;
        }
        const auto words = text ? std::span<const dq11::u8>(*text) : std::span<const dq11::u8>();
        const auto card = quest ? dq11::QuestCard(pickup, words, state(pickup)) : dq11::CardFor(pickup, words, taken(c.card));
        h->publish_text(h->userdata, "dq.card_title", card.title.c_str());
        for (const auto& row : card.rows) {
            if (rows == dq11::kCardRows) break;
            const std::string at = "dq.card" + std::to_string(rows++);
            h->publish_text(h->userdata, (at + ".name").c_str(), row.name.c_str());
            h->publish_text(h->userdata, (at + ".amount").c_str(), row.amount.c_str());
            h->publish_text(h->userdata, (at + ".src").c_str(), (std::string(UiKey) + row.picture).c_str());
        }
    }
    // the card's window is as tall as its rows: one gate for each height, at the foot and at the top
    for (int n = 1; n <= dq11::kCardRows; ++n) {
        h->publish_i64(h->userdata, ("dq.card_foot" + std::to_string(n)).c_str(), rows == n && !low);
        h->publish_i64(h->userdata, ("dq.card_top" + std::to_string(n)).c_str(), rows == n && low);
    }
    h->publish_i64(h->userdata, "dq.card_top", rows > 0 && low);
}

/// Where the story sends him: the hint at the foot of the page (not under a card), and the game's sign on the way out to take.
void PublishGoal(Companion& c, const EdenDsmodHostApi* h, int area, int picture, int camera, const std::optional<dq11::MapView>& view) {
    if (!h->publish_f64 || !h->publish_i64) return;
    const bool on = FlagUp(h, "@flag:dq.show_goal"), open = c.filter_open;
    h->publish_i64(h->userdata, "dq.on_goal", open && on);
    h->publish_i64(h->userdata, "dq.off_goal", open && !on);
    std::shared_ptr<const std::vector<std::string>> texts;
    {
        const std::lock_guard lock(c.mu);
        texts = c.goal_texts;
    }
    const std::string text = on && texts && c.goal >= 0 ? (*texts)[static_cast<std::size_t>(c.goal)] : "";
    h->publish_text(h->userdata, "dq.goal", text.c_str());
    h->publish_i64(h->userdata, "dq.goal_on", !text.empty() && c.card < 0);
    const double hero[2]{view ? view->x : 0, view ? view->y : 0};
    const auto spot = on ? dq11::SpotFor(c.goal, area, picture, camera, view && view->marker && c.browse < 0 ? hero : nullptr) : std::nullopt;
    constexpr double None = std::numeric_limits<double>::quiet_NaN();
    h->publish_f64(h->userdata, "dq.goal0.x", spot ? spot->x : None);
    h->publish_f64(h->userdata, "dq.goal0.y", spot ? spot->y : None);
    h->publish_text(h->userdata, "dq.goal0.src", "module:ui/goal");
}

/// Which pickups the running game has, once a second and at once on a new map.
void ReadThere(Companion& c, const EdenDsmodHostApi* h, const dq11::MemRead& read, const std::string& row, bool now) {
    const auto ms = NowMs();
    if (!now && c.there_at != 0 && ms - c.there_at < 1000) return;
    c.there_at = ms;
    const auto live = dq11::ReadItems(read, h->main_base, c.names);
    if (!live) return; // loading: keep the last list
    const auto flagged = dq11::Flagged(read, h->main_base, c.names, c.flags);
    c.world = live->world;
    if (flagged) c.flagged = *flagged;
    c.marks = dq11::Marks(*live, flagged.value_or(std::vector<bool>{}));
    if (auto quests = dq11::ReadQuests(read, h->main_base, c.names, c.quest_index)) c.quests = std::move(*quests);
    dq11::MarkQuests(c.marks, c.quests);
    if (const auto goal = dq11::ReadGoal(read, h->main_base, c.names, c.goal_index)) c.goal = *goal;
    int per[dq11::kKinds]{};
    for (const auto& i : live->items) per[i.kind] += !i.spot;
    std::string said = live->world + ": " + std::to_string(per[dq11::kChest]) + " chests, " + std::to_string(per[dq11::kSparkle]) + " sparkles, " +
                       std::to_string(per[dq11::kGather]) + " gathering spots, " + std::to_string(per[dq11::kPot]) + " pots, " +
                       std::to_string(per[dq11::kBook]) + " bookshelves, " +
                       (flagged ? std::to_string(std::count(flagged->begin(), flagged->end(), true)) + " collected in the whole game" : "no save flags") + ", " +
                       std::to_string(std::count_if(c.quests.begin(), c.quests.end(), [](int s) { return s >= dq11::kQuestOpen && s < dq11::kQuestDone; })) + " quests open, " +
                       std::to_string(std::count(c.quests.begin(), c.quests.end(), int(dq11::kQuestDone))) + " finished, story " + (c.goal >= 0 ? dq11::kGoals[c.goal].id : "none");
    if (said == c.there_said) return;
    c.there_said = said;
    if (h->log) h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("DQ XI companion: " + said + " (map " + row + ")").c_str());
}

/// The sizes other than 4 that the pages show a text at, as bits; `name` with its numbers as '#' in kSizedNames.
unsigned SizesOf(const char* name) {
    std::string key;
    for (; *name; ++name) {
        if (*name < '0' || *name > '9') key += *name;
        else if (key.empty() || key.back() != '#') key += '#';
    }
    const auto at = std::lower_bound(std::begin(dq11::kSizedNames), std::end(dq11::kSizedNames), std::string_view(key),
                                     [](const dq11::SizedName& a, std::string_view b) { return a.name < b; });
    return at != std::end(dq11::kSizedNames) && at->name == key ? at->sizes : 0;
}
thread_local const EdenDsmodHostApi* sizing_host = nullptr;
/// publish_text, and the same again in the letters of each size it is shown at ("dq.b.end" at 9: "dq.b.end_t9").
void PublishSized(void* userdata, const char* name, const char* text) {
    sizing_host->publish_text(userdata, name, text);
    if (const unsigned sizes = text ? SizesOf(name) : 0)
        for (const int size : dq11::kFontSizes)
            if (sizes >> size & 1)
                sizing_host->publish_text(userdata, (std::string(name) + "_t" + std::to_string(size)).c_str(), dq11::Sized(text, size).c_str());
}

void Sample(void* p, const EdenDsmodHostApi* host) {
    try {
        if (!p || !host)
            return;
        EdenDsmodHostApi sized = *host;
        sizing_host = host;
        sized.publish_text = PublishSized;
        const EdenDsmodHostApi* const h = &sized;
        auto& c = *static_cast<Companion*>(p);
        const dq11::MemRead read = [h](std::uint64_t a, void* out, std::size_t n) {
            return (!h->is_mapped || h->is_mapped(h->userdata, a, n)) && h->read_memory(h->userdata, a, out, n);
        };
        const char* page = h->get_text ? h->get_text(h->userdata, "__page") : nullptr;
        if (page && *page) c.page = page;
        if (c.page != "battle") c.page_before = c.page;
        const bool party = page && std::strcmp(page, "party") == 0;
        if (party != c.party_page) c.party_page = party, c.party_at = 0;
        const bool items = page && std::strcmp(page, "items") == 0;
        if (items != c.items_page) c.items_page = items, c.items_at = 0;
        const bool recipes = page && std::strcmp(page, "recipes") == 0;
        if (recipes != c.recipes_page) c.recipes_page = recipes, c.recipes_at = 0;
        const bool quests = page && std::strcmp(page, "quests") == 0;
        if (quests != c.quests_page) c.quests_page = quests, c.quests_at = 0;
        if (page && std::strcmp(page, "map") == 0) c.to_map_until = 0;
        if (party || items || recipes || quests || c.page == "battle") c.filter_open = c.maps_open = false;
        std::string why;
        const auto hero = dq11::ReadHero(read, h->main_base, &why);
        const auto view = hero ? dq11::PlaceHero(*hero) : std::nullopt;
        constexpr double None = std::numeric_limits<double>::quiet_NaN();
        const bool changed = view && view->picture != c.picture;
        if (view)
            c.picture = view->picture;
        else if (hero)
            why = "no picture for map row " + hero->row;
        if (why != c.why && h->log) {
            if (!why.empty())
                h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("DQ XI companion: " + why).c_str());
            c.why = why;
        }
        if (view) c.row = view->row;
        if (hero) ReadThere(c, h, read, hero->row, changed);
        PublishMaps(c, h, read);
        PublishBattle(c, h, read); // (before the quests' page, which publishes dq.to_map)
        PublishParty(c, h, read);
        PublishItems(c, h, read);
        PublishRecipes(c, h, read);
        PublishQuests(c, h, read);
        // what is shown: the hero's map, kept through loading screens, or the one looked at
        const int other = c.browse >= 0 ? c.browse_maps[static_cast<std::size_t>(c.browse_at)] : -1;
        const int picture = other >= 0 ? static_cast<int>(dq11::kRows[other].picture) : c.picture;
        const bool his = picture == c.picture;
        if (picture >= 0) h->publish_text(h->userdata, "map.src", (std::string(MapKey) + std::to_string(picture)).c_str());
        if (h->publish_f64) {
            const bool show = view && view->marker && his;
            const auto now = NowMs();
            const double heading = show ? view->heading : 0.0;
            if (show) {
                // a new picture or a hidden arrow coming back: place it at once, otherwise steady it
                const dq11::Arrow a = dq11::SteadyArrow(c.shown && !changed ? c.arrow : std::nullopt,
                                                        {view->x, view->y, heading, now});
                c.arrow = a;
                h->publish_f64(h->userdata, "map.me_x", a.x);
                h->publish_f64(h->userdata, "map.me_y", a.y);
                h->publish_f64(h->userdata, "map.me_dir", std::round(a.heading));
            } else {
                h->publish_f64(h->userdata, "map.me_x", None);
                h->publish_f64(h->userdata, "map.me_y", None);
                h->publish_f64(h->userdata, "map.me_dir", 0.0);
                c.arrow.reset();
            }
            c.shown = show;
        }
        if (const int row = his && c.row >= 0 ? c.row : other; row >= 0) {
            std::shared_ptr<const std::vector<dq11::u8>> titles;
            {
                const std::lock_guard lock(c.mu);
                titles = c.titles;
            }
            if (titles) h->publish_text(h->userdata, "dq.title", dq11::TitleOf(*titles, row).c_str());
        }
        if (other >= 0)
            PublishPins(c, h, picture, dq11::kRows[other].camera, InHisWorld(c, c.browse) ? c.marks : c.away);
        else if (view)
            PublishPins(c, h, view->picture, view->camera, c.marks);
        else // a loading screen keeps the last page; before the first area: no markers, no card
            PublishPins(c, h, c.pins_picture, c.pins_camera, c.marks);
        if (other >= 0)
            PublishGoal(c, h, c.browse, picture, dq11::kRows[other].camera, view);
        else
            PublishGoal(c, h, c.row >= 0 ? dq11::AreaOfRow(c.row) : -1, picture, c.pins_camera, view);
        if (h->publish_i64)
        {
            h->publish_i64(h->userdata, "dq.nomap", picture >= 0 && std::strstr(dq11::kPictures[picture].name, "NoMap") != nullptr);
            h->publish_i64(h->userdata, "dq.wait", picture < 0);
        }
    } catch (...) {
    }
}
void Tick(void*, const EdenDsmodHostApi*) {}
void Configure(void*, const EdenDsmodHostExtensions*) {}
/// "pin" <marker slot>: that pickup's card, or closed again; a Zoom point: its area's map. "close": the card closed. "maps": the
/// list of maps opened or closed; "area" <line of it>: that area's map; "step" <1 or -1>: its next or last map; "back": the hero's.
/// "filter": the list of the icons' switches opened or closed; "member" <line of the party>, "item" <line of the
/// items>: that one at length; "kind" <0..4>: that kind of items; "craft" <line of the recipes>,
/// "craft_kind" <0..3>: the same on the recipes' page, "quest" and "quest_kind" <0..2> on the quests'; "giver": who gave the chosen
/// quest, on the map's page; "foe" <line of the monsters>: that one at length, or no longer; "options": the fight's
/// switches shown or not.
EdenDsmodBool OnAction(void* p, const char* action, std::int64_t arg) {
    if (!p || !action) return EDEN_DSMOD_FALSE;
    auto& c = *static_cast<Companion*>(p);
    if (std::strcmp(action, "close") == 0) {
        c.card = -1;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "maps") == 0) {
        c.maps_open = !c.maps_open;
        c.filter_open = false;
        c.progress_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "filter") == 0) {
        c.filter_open = !c.filter_open;
        c.maps_open = false;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "member") == 0) {
        if (!c.party || arg < 0 || arg >= static_cast<std::int64_t>(c.party->members.size())) return EDEN_DSMOD_FALSE;
        c.member = c.party->members[static_cast<std::size_t>(arg)].who;
        c.party_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "kind") == 0) {
        if (arg < 0 || arg >= dq11::kItemKinds) return EDEN_DSMOD_FALSE;
        c.kind = static_cast<int>(arg);
        c.items_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "item") == 0) {
        if (!c.bags || arg < 0 || arg >= static_cast<std::int64_t>((*c.bags)[static_cast<std::size_t>(c.kind)].size())) return EDEN_DSMOD_FALSE;
        c.line[static_cast<std::size_t>(c.kind)] = static_cast<int>(arg);
        c.items_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "craft_kind") == 0) {
        if (arg < 0 || arg >= kCraftKinds) return EDEN_DSMOD_FALSE;
        c.craft_kind = static_cast<int>(arg);
        c.recipes_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "craft") == 0) {
        if (!c.crafts || arg < 0 || arg >= kRecipeLines) return EDEN_DSMOD_FALSE;
        c.craft_line[static_cast<std::size_t>(c.craft_kind)] = static_cast<int>(arg);
        c.recipes_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "quest_kind") == 0) {
        if (arg < 0 || arg >= dq11::kQuestLists) return EDEN_DSMOD_FALSE;
        c.quest_kind = static_cast<int>(arg);
        c.quests_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "quest") == 0) {
        if (arg < 0 || arg >= static_cast<std::int64_t>(c.quest_lines.size())) return EDEN_DSMOD_FALSE;
        c.quest_chosen[static_cast<std::size_t>(c.quest_kind)] = c.quest_lines[static_cast<std::size_t>(arg)];
        c.quests_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "options") == 0) {
        c.options_open = c.battle && !c.battle->over && !c.options_open;
        c.battle_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "foe") == 0) {
        if (!c.battle || arg < 0 || arg >= static_cast<std::int64_t>(c.battle->foes.size())) return EDEN_DSMOD_FALSE;
        c.foe = arg == c.foe && !c.details ? -1 : static_cast<int>(arg);
        c.battle_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "giver") == 0) {
        const auto giver = c.giver;
        if (giver.pickup < 0) return EDEN_DSMOD_FALSE;
        if (InHisWorld(c, giver.area) && giver.picture == c.picture) {
            c.browse = -1;
        } else {
            if (!Browse(c, &c.host, giver.area)) return EDEN_DSMOD_FALSE;
            for (std::size_t i = 0; i < c.browse_maps.size(); ++i)
                if (static_cast<int>(dq11::kRows[c.browse_maps[i]].picture) == giver.picture) c.browse_at = static_cast<int>(i);
        }
        c.card = c.asked = giver.pickup;
        c.to_map_until = NowMs() + 1000;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "back") == 0) {
        c.browse = -1;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "step") == 0) {
        const int n = static_cast<int>(c.browse_maps.size());
        if (c.browse < 0 || n < 2 || (arg != 1 && arg != -1)) return EDEN_DSMOD_FALSE;
        c.browse_at = (c.browse_at + n + static_cast<int>(arg)) % n;
        c.card = -1;
        return EDEN_DSMOD_TRUE;
    }
    if (std::strcmp(action, "area") == 0)
        return arg >= 0 && arg < static_cast<std::int64_t>(c.areas.size()) && Browse(c, &c.host, c.areas[static_cast<std::size_t>(arg)].area)
                   ? EDEN_DSMOD_TRUE
                   : EDEN_DSMOD_FALSE;
    if (std::strcmp(action, "pin") != 0 || arg < 0 || arg >= static_cast<std::int64_t>(c.slots.size())) return EDEN_DSMOD_FALSE;
    const int pickup = c.slots[static_cast<std::size_t>(arg)];
    if (pickup <= ZoomSlot) {
        if (!c.progress) return EDEN_DSMOD_FALSE;
        const int area = dq11::PresentCopy(dq11::kZooms[ZoomSlot - pickup].area, *c.progress, FlagUp(&c.host, "@flag:dq.show_unvisited"));
        return Browse(c, &c.host, area) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    }
    c.card = c.card == pickup ? -1 : pickup;
    return EDEN_DSMOD_TRUE;
}

/// Read once, with the first picture of any page (the map may not be the first one opened): the item names, the map titles, the
/// quests' names, the story's hints and what the levels take.
void ReadTexts(Companion& c, const EdenDsmodHostApi* host) {
    if (c.texts_done || c.texts_tries >= 3) return;
    ++c.texts_tries;
    const auto read = Reader(host);
    {
        std::string why;
        if (auto text = dq11::ReadMember(dq11::kItemText, dq11::kItemTextBlocks, read, &why)) {
            auto shared = std::make_shared<const std::vector<dq11::u8>>(std::move(*text));
            const std::lock_guard lock(c.mu);
            c.text = std::move(shared);
        } else {
            Warn(host, "item names: " + why);
        }
        if (auto text = dq11::ReadMember(dq11::kTitleText, dq11::kUiBlocks, read, &why)) {
            auto shared = std::make_shared<const std::vector<dq11::u8>>(std::move(*text));
            const std::lock_guard lock(c.mu);
            c.titles = std::move(shared);
        } else {
            Warn(host, "map titles: " + why);
        }
        if (auto text = dq11::ReadMember(dq11::kQuestText, dq11::kUiBlocks, read, &why)) {
            auto shared = std::make_shared<const std::vector<dq11::u8>>(std::move(*text));
            const std::lock_guard lock(c.mu);
            c.quest_names = std::move(shared);
        } else {
            Warn(host, "quest names: " + why);
        }
        if (const auto text = dq11::ReadMember(dq11::kGuideText, dq11::kUiBlocks, read, &why)) {
            auto shared = std::make_shared<const std::vector<std::string>>(dq11::GoalTexts(*text));
            const std::lock_guard lock(c.mu);
            c.goal_texts = std::move(shared);
        } else {
            Warn(host, "story hints: " + why);
        }
        auto levels = std::make_shared<std::array<std::vector<int>, dq11::kMembers>>();
        for (std::size_t i = 0; i < levels->size(); ++i) {
            const auto file = dq11::ReadMember(dq11::kLevelTables[i], dq11::kUiBlocks, read, &why);
            if (file) (*levels)[i] = dq11::ParseLevels(*file);
            if ((*levels)[i].empty()) Warn(host, "levels of member " + std::to_string(i + 1) + ": " + (file ? std::string("not as expected") : why));
        }
        const std::lock_guard lock(c.mu);
        c.levels = std::move(levels);
        c.texts_done = c.text && c.titles;
    }
}

/// The bare parchment, once, with the first map.
void ReadPaper(Companion& c, const EdenDsmodHostApi* host) {
    const auto read = Reader(host);
    if (!c.paper) {
        std::vector<std::vector<dq11::u8>> tiles;
        for (const int page : dq11::kPaperPages) {
            std::string why;
            const auto& pin = dq11::kPictures[page];
            const auto file = dq11::ReadMember(pin, dq11::kBlocks, read, &why);
            const auto img = file ? dq11::DecodeMapTexture(*file, pin.tex, 1, &why) : std::nullopt;
            auto tile = img ? dq11::PaperTile(*img) : std::vector<dq11::u8>{};
            if (tile.empty())
                Warn(host, "parchment page " + std::to_string(page) + ": " + why);
            else
                tiles.push_back(std::move(tile));
        }
        c.paper = std::make_unique<const dq11::Paper>(dq11::MakePaper(tiles));
    }
}

/// "module:ui/<name>" → one of the game's interface pictures.
EdenDsmodBool LoadUi(const EdenDsmodHostApi* host, const char* name, void* receiver, EdenDsmodImageSink sink) {
    const bool grey = std::strncmp(name, GreyKey, std::strlen(GreyKey)) == 0;
    if (grey) name += std::strlen(GreyKey);
    const int i = dq11::FindUi(name);
    if (i < 0) return EDEN_DSMOD_FALSE;
    std::string why;
    const auto file = dq11::ReadMember(dq11::kUi[i], dq11::kUiBlocks, Reader(host), &why);
    auto img = file ? dq11::DecodeUiTexture(*file, dq11::kUi[i].tex, &why) : std::nullopt;
    if (!img) {
        Warn(host, std::string("picture ") + name + ": " + why);
        return EDEN_DSMOD_FALSE;
    }
    if (std::strcmp(name, "pointer") == 0) *img = dq11::PointerPicture(*img);
    if (std::strncmp(name, GuestKey, std::strlen(GuestKey)) == 0) {
        const auto* head = dq11::FindGuest(name + std::strlen(GuestKey));
        *img = head ? dq11::HeadOf(*img, *head) : dq11::Image{};
    }
    if (img->rgba.empty()) return EDEN_DSMOD_FALSE;
    if (grey) dq11::Grey(*img);
    sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
    return EDEN_DSMOD_TRUE;
}

/// The interface pictures, the font's page, and "module:map/<index>" → the decoded picture, on black (dq11::MapStep: never over 1100 px a side).
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver,
                        EdenDsmodImageSink sink) {
    try {
        if (!p || !host || !host->read_romfs || !key || !sink) return EDEN_DSMOD_FALSE;
        const bool letters = std::strncmp(key, FontKey, std::strlen(FontKey)) == 0;
        if (!letters) ReadTexts(*static_cast<Companion*>(p), host);
        if (std::strncmp(key, UiKey, std::strlen(UiKey)) == 0) return LoadUi(host, key + std::strlen(UiKey), receiver, sink);
        if (letters) {
            const char* number = key + std::strlen(FontKey);
            const auto font = *number >= '0' && *number <= '9' && !number[1] ? Font(*static_cast<Companion*>(p)) : nullptr;
            if (!font) return EDEN_DSMOD_FALSE;
            const auto page = dq11::FontPage(*font, static_cast<dq11::u32>(*number - '0'));
            if (page.rgba.empty()) return EDEN_DSMOD_FALSE;
            sink(receiver, page.width, page.height, page.rgba.data(), page.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (std::strncmp(key, MapKey, std::strlen(MapKey)) != 0) return EDEN_DSMOD_FALSE;
        char* end = nullptr;
        const unsigned long i = std::strtoul(key + std::strlen(MapKey), &end, 10);
        if (end == key + std::strlen(MapKey) || *end || i >= std::size(dq11::kPictures))
            return EDEN_DSMOD_FALSE;
        const auto& pin = dq11::kPictures[i];
        auto& c = *static_cast<Companion*>(p);
        ReadPaper(c, host);
        const dq11::RomfsRead read = Reader(host);
        std::string why;
        auto file = dq11::ReadMember(pin, dq11::kBlocks, read, &why);
        if (!file) {
            if (host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("DQ XI companion: map " + std::to_string(i) + ": " + why).c_str());
            return EDEN_DSMOD_FALSE;
        }
        auto img = dq11::DecodeMapTexture(*file, pin.tex, dq11::MapStep(pin.tex), &why);
        if (!img) {
            if (host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("DQ XI companion: map " + std::to_string(i) + ": " + why).c_str());
            return EDEN_DSMOD_FALSE;
        }
        if (std::strstr(pin.name, "NoMap")) // the game's "no map" sheet: plain black, the page says so itself
            for (std::size_t k = 0; k < img->rgba.size(); ++k) img->rgba[k] = k % 4 == 3 ? 255 : 0;
        else if (!std::strstr(pin.name, "WorldMap")) // (the world maps are painted edge to edge)
            dq11::CutPaper(*img, *c.paper);
        if (img->width != img->height) *img = dq11::OnSquare(*img);
        sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

/// The package's font file is only a trigger; the font is the game's own. The host tries again for a while after a false.
EdenDsmodBool DecodeFont(void* p, const std::uint8_t*, std::size_t, void* receiver, EdenDsmodFontSink sink) {
    try {
        const auto font = p && sink ? Font(*static_cast<Companion*>(p)) : nullptr;
        if (!font) return EDEN_DSMOD_FALSE;
        std::vector<EdenDsmodFontGlyph> glyphs;
        glyphs.reserve(font->glyphs.size());
        for (const auto& g : font->glyphs) glyphs.push_back({g.x, g.y, g.w, g.h, g.bearing_x, g.bearing_y, g.advance});
        sink(receiver, dq11::kFontCap, dq11::kFontFirst, glyphs.data(), static_cast<std::uint32_t>(glyphs.size()));
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0,
                             EDEN_DSMOD_MODULE_ABI_HASH, TitleId, "DRAGON QUEST XI S",
                             EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ, &SupportsBuild, &Create, &Destroy,
                             &Sample, &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions),
                                           EDEN_DSMOD_EXT_HASH, &Configure, &OnAction, &LoadImage};
const EdenDsmodFontExtensions FontExtensions{EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH,
                                             &DecodeFont};
} // namespace
DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExtensions)
