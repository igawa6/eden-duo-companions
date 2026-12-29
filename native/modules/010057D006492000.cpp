// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER (010057D006492000) companion module: the C ABI around ot1::Reader (the live game) and ot1::Painter (the
// pages). The pages are drawn from the player's own game files; nothing from the game is shipped. Only what is done by touch, which
// is off until the player switches it on, acts in the game: through its own functions, by ot1::Helper (ot1_touch.h).
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "ot1_area.h"
#include "ot1_data.h"
#include "ot1_files.h"
#include "ot1_map.h"
#include "ot1_pages.h"
#include "ot1_reader.h"
#include "ot1_tales.h"
#include "ot1_touch.h"

namespace {

constexpr uint64_t kTitle = 0x010057D006492000ull;
constexpr const char* kBuild = "67DACC049CEEE858";
constexpr const char* kPages = "module:ot1:page:";
constexpr const char *kLand = "module:ot1:land", *kPins = "module:ot1:pin:", *kNames = "module:ot1:name:", *kCards = "module:ot1:card:", *kWays = "module:ot1:way:",
                     *kMarks = "module:ot1:mark:";
constexpr int kPinSlots = 160;    // the manifest's; more than the game has places
constexpr int kNameSlots = 32;    // the towns'
constexpr int kNearX = 440;       // half of what "Where I am" shows, in the map's units
constexpr int kNearY = kNearX * ot1::kMapH / ot1::kMapW;
constexpr int kCardBands = 8;     // the parts of the card that keep taps from the map under it

struct MapView {
    int pick = -1;      // the place whose card is open, in Atlas::sites
    bool fresh = false;  // just picked: the card's side is not chosen yet
    bool left = false;
};

// What the player is doing on the Battle page. All of it is about the menu as it was on the page: anything that changes there ends it.
struct Fight {
    ot1::BattleAct act;      // tapped, or sent
    ot1::BattleState from;   // the battle it was tapped in
    bool asked = false, acting = false;  // not sent yet; not answered yet, or not seen in the battle yet (a boost)
    uint64_t asked_at = 0;
    int boost = -1;          // the level to go on to, when more was tapped meanwhile
    void Ask(ot1::BattleAct::Kind kind, int to, const ot1::BattleState& battle, uint64_t now) {
        act = {kind, to}, from = battle, asked = acting = true, asked_at = now, boost = armed = -1, said.clear();
    }
    int armed = -1;          // an entry that happens at once waits for a second tap
    uint64_t armed_at = 0;
    ot1::MenuPage page;      // the page of the menu that was turned to
    std::string said;
    uint64_t said_at = 0;
};
bool SameMenu(const ot1::BattleState& a, const ot1::BattleState& b) {
    return a.manager == b.manager && a.turn == b.turn && a.active_actor == b.active_actor && a.menu_step == b.menu_step && a.menu_list == b.menu_list && a.menu_count == b.menu_count &&
           a.boost == b.boost && a.targets == b.targets;
}
constexpr uint64_t kArmedFor = 4000, kBoostSettles = 1000;  // ms

struct Instance {
    ot1::Reader reader;  // the timing thread's
    bool reader_ok = false;
    std::string why;
    uint64_t samples = 0;
    std::string status;  // the last one logged
    int played = -1;     // the same for whether a game is being played
    ot1::World world;
    uint64_t world_from = 0;  // the state the area was worked out from

    ot1::Journal journal;
    uint64_t journal_from = 0;  // the same for the stories
    ot1::SpotFacts facts;       // of this place:
    int facts_of = -1;
    ot1::Helper helper;
    ot1::Steps steps;           // what it was sent
    ot1::ItemUse doing_for;
    ot1::GearChange change;     // or the change of gear it was sent for,
    bool changing = false, fighting = false;  // it was that; or it was something in the battle's menu
    ot1::Member was;            // and the traveler before it
    ot1::Notice doing;          // the item it was sent for, and how everyone was before
    uint64_t done_at = 0;       // when it answered that it was used; 0 once that was told

    std::mutex mu;  // state, retry, files_ok
    ot1::GameState state;
    ot1::Tab tab = ot1::kJourney;
    ot1::PartyView party;
    ot1::AreaView view;
    ot1::Area area;  // what the page shows, worked out when something it depends on changes
    ot1::Area whole;  // also with what the player has not asked to see
    ot1::TalesView told;
    ot1::Story story;
    MapView map;
    std::vector<ot1::Spot> spots;  // what the map shows, by its pins' numbers
    ot1::SpotFacts card;           // the open card's
    std::string card_key;
    bool reveal = false;       // enemy HP and weaknesses before the game has shown them (@flag:ot1.reveal)
    bool textured = false;  // the background; a flag the runtime keeps between launches
    int enemy_page = 0;
    bool alive = false;    // (it was logged)
    ot1::ItemUse ask;      // an item that was tapped for someone
    ot1::GearChange wear;  // or a piece to put on or take off
    bool wearing = false;  // it was that
    bool asked = false, using_item = false;  // not sent yet; not answered yet
    uint64_t said_at = 0;  // when PartyView::said was
    ot1::Notice notice;    // what the last item did, while the pages show it
    uint64_t notice_at = 0;
    Fight fight;
    std::string page_key;
    int retry = 0;
    bool files_ok = false;

    // The asset worker's
    ot1::GameFiles files;
    ot1::Data data;
    ot1::Areas areas;  // these four are read-only once files_ok is set
    ot1::Tales tales;
    ot1::Atlas atlas;
    std::unique_ptr<ot1::Painter> painter;
};

void Log(const EdenDsmodHostApi* h, uint32_t level, const std::string& s) {
    if (h->log) h->log(h->userdata, level, ("OT1 companion: " + s).c_str());
}

// How many rows the party's right side has, for its tap areas. The tables are only read once they are all there (files_ok).
struct PartyRows {
    int pieces = 0, piece_pages = 1;                 // of the list of what could be worn instead, while it is open
    bool party = false, wear = false;                // the traveler is in the party; the picked piece can be put on or taken off
    int gear = 0, items = 0, pages = 1, users = 0;  // users: who an item can be used on
    bool usable = false;                             // the picked item is one of those
};
PartyRows RowsOf(const ot1::Data& data, const ot1::GameState& s, const ot1::PartyView& v) {
    PartyRows r;
    if (const ot1::Member* m = ot1::Chosen(s, v)) {
        r.gear = int(data.SlotsOf(*m).size());
        for (const ot1::Member* one : ot1::Fighters(s)) r.party |= one->index == m->index;
        if (v.view == ot1::kGear && v.change) {
            const ot1::PiecePick p = ot1::PickPiece(data, s, *m, v);
            const ot1::Piece* picked = p.Picked();
            r.pieces = p.count, r.piece_pages = p.pages, r.wear = picked && (picked->worn || picked->free > 0);
        }
    }
    if (v.view == ot1::kItems) r.items = int(data.PocketOf(s, ot1::Pocket(v.pocket)).size());
    r.pages = std::max(1, (r.items + ot1::kItemRows - 1) / ot1::kItemRows);
    return r;
}

uint64_t NowMs() { return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
constexpr uint64_t kSaidFor = 6000;    // ms
constexpr uint64_t kNoticeFor = 5000;  // the same for what an item did,
constexpr uint64_t kSettles = 500;     // and for the game's numbers to follow

// How the ones an item is for are now: the first time before it, then after it.
void Look(const ot1::GameState& s, const ot1::ItemUse& use, ot1::Notice& n) {
    const bool before = n.who.empty();
    for (const ot1::Member* m : ot1::Fighters(s)) {
        if (!use.everyone && m->character != use.character) continue;
        if (before) n.who.push_back({m->character, {m->hp, m->hp}, {m->sp, m->sp}});
        else for (auto& w : n.who) if (w.character == m->character) w.hp[1] = m->hp, w.sp[1] = m->sp;
    }
    const auto held = std::find_if(s.bag.begin(), s.bag.end(), [&](const auto& one) { return one.first == use.item; });
    n.item = use.item, n.left = held == s.bag.end() ? 0 : held->second;
}

// The same for a change of gear.
bool LookAt(const ot1::GameState& s, const ot1::Data& data, const ot1::GearChange& change, ot1::Member& was, ot1::Notice& n) {
    for (const ot1::Member* m : ot1::Fighters(s)) {
        if (m->character != change.character) continue;
        if (n.who.empty()) {
            was = *m;
            n.did = change.row.empty() ? ot1::Notice::kTookOff : ot1::Notice::kPutOn, n.item = change.item;
            n.who.push_back({m->character, {m->hp, m->hp}, {m->sp, m->sp}});
        }
        n.stats.clear();
        for (int stat = 0; stat < ot1::kStats; ++stat)
            if (const int by = ot1::Shown(data, *m, change.slot, stat) - ot1::Shown(data, was, change.slot, stat)) n.stats.emplace_back(stat, by);
        return m->gear[size_t(change.slot)] != was.gear[size_t(change.slot)];
    }
    return false;
}

bool InGame(const ot1::GameState& s) { return s.loaded && s.on_map && s.Find(s.party[0]) && s.Find(s.party[0])->level > 0; }

std::string CardKey(const ot1::GameState& s, const ot1::Spot& spot, const ot1::SpotFacts& facts) {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](int64_t v) { for (int i = 0; i < 8; ++i) h = (h ^ uint8_t(v >> (8 * i))) * 1099511628211ull; };
    const auto text = [&](const std::string& t) { mix(int64_t(t.size())); for (char ch : t) h = (h ^ uint8_t(ch)) * 1099511628211ull; };
    int best = 0;
    for (int index : s.party) if (const ot1::Member* m = s.Find(index)) best = std::max(best, m->level);
    mix(best), mix(spot.here), mix(spot.goal), mix(spot.visited), mix(facts.known), mix(facts.danger), mix(facts.chests), mix(facts.opened), mix(facts.all);
    for (const auto& t : spot.starts) mix(t.character), mix(t.chapter), mix(t.advised), mix(t.joined);
    for (const auto& t : spot.sides) text(t);
    for (const auto& [trade, name] : facts.stores) mix(int(trade)), text(name);
    char b[64];
    std::snprintf(b, sizeof b, "%s%d:%016llx", kCards, spot.site, static_cast<unsigned long long>(h));
    return b;
}
const ot1::Spot* SpotOf(const std::vector<ot1::Spot>& spots, int site) {
    for (const ot1::Spot& s : spots) if (s.site == site) return &s;
    return nullptr;
}
std::string PinKey(const ot1::Atlas& atlas, const ot1::Spot& s, bool picked) {
    const ot1::Site& site = atlas.sites()[size_t(s.site)];
    ot1::PinLook look{site.icon, site.kind, s.here, s.goal, picked, !s.sides.empty(), {0, 0}};
    for (size_t i = 0; i < 2 && i < s.starts.size(); ++i) look.who[i] = s.starts[i].character;
    return kPins + look.Key();
}
// What the map widget needs: a picture and a place for every pin, and what "Where I am" shows.
void PublishMap(const EdenDsmodHostApi* h, const ot1::Atlas& atlas, const std::vector<ot1::Spot>& spots, int picked) {
    static const std::vector<std::array<std::string, 3>> names = [] {
        std::vector<std::array<std::string, 3>> v;
        for (int i = 0; i < kPinSlots; ++i) { const std::string p = "ot1.pin" + std::to_string(i); v.push_back({p + ".x", p + ".y", p + ".src"}); }
        return v;
    }();
    int towns = 0;
    for (size_t i = 0; i < spots.size() && i < names.size(); ++i) {
        const ot1::Site& site = atlas.sites()[size_t(spots[i].site)];
        h->publish_i64(h->userdata, names[i][0].c_str(), site.x);
        h->publish_i64(h->userdata, names[i][1].c_str(), site.y);
        h->publish_text(h->userdata, names[i][2].c_str(), PinKey(atlas, spots[i], spots[i].site == picked).c_str());
        if (site.kind == ot1::PlaceKind::Town && towns < kNameSlots) {
            const std::string p = "ot1.town" + std::to_string(towns++);
            h->publish_i64(h->userdata, (p + ".x").c_str(), site.x), h->publish_i64(h->userdata, (p + ".y").c_str(), site.y);
            h->publish_text(h->userdata, (p + ".src").c_str(), (kNames + std::to_string(spots[i].site)).c_str());
        }
        if (!spots[i].here) continue;
        const int x = std::clamp(site.x, kNearX, ot1::kLandSpanX - kNearX), y = std::clamp(site.y, kNearY, ot1::kLandSpanY - kNearY);
        h->publish_i64(h->userdata, "ot1.near.x0", x - kNearX), h->publish_i64(h->userdata, "ot1.near.x1", x + kNearX);
        h->publish_i64(h->userdata, "ot1.near.y0", y - kNearY), h->publish_i64(h->userdata, "ot1.near.y1", y + kNearY);
    }
}

// The way to the chests of the area's page: an arrow for every row that is not opened, or the radar's marks.
struct Finder {
    bool list = false, radar = false;
    ot1::Standing me;
    std::vector<ot1::Box> boxes;
    int find = 0;
    bool thief = false;
};
void PublishFinder(const EdenDsmodHostApi* h, const Finder& f) {
    static const auto names = [] {
        std::array<std::array<std::string, 7>, ot1::kBoxMost> v;
        for (size_t i = 0; i < v.size(); ++i) {
            const std::string n = std::to_string(i);
            v[i] = {"ot1.tall" + n, "ot1.low" + n, "ot1.way" + n + ".y", "ot1.way" + n + ".src", "ot1.mark" + n + ".x", "ot1.mark" + n + ".y", "ot1.mark" + n + ".src"};
        }
        return v;
    }();
    const bool tall = f.boxes.size() <= size_t(ot1::kBoxTallMost);
    const int step = ot1::BoxStep(int(f.boxes.size()));
    const auto look = [&](const ot1::Box& b, ot1::WayLook::Size size) {
        return kWays + ot1::WayLook{size, ot1::WayTo(f.me, b), b.kind == ot1::Box::Hidden, b.indoors, b.kind == ot1::Box::Locked && !f.thief}.Key();
    };
    bool large = false;
    for (size_t i = 0; i < names.size(); ++i) {
        const auto& n = names[i];
        const ot1::Box* b = i < f.boxes.size() ? &f.boxes[i] : nullptr;
        const bool row = f.list && b && !b->opened, mark = f.radar && b && f.me.known;
        h->publish_i64(h->userdata, n[0].c_str(), row && tall), h->publish_i64(h->userdata, n[1].c_str(), row && !tall);
        if (row) {
            h->publish_i64(h->userdata, n[2].c_str(), int(i) * step + (step - 4 - ot1::kWayH) / 2);
            h->publish_text(h->userdata, n[3].c_str(), look(*b, tall ? ot1::WayLook::Tall : ot1::WayLook::Low).c_str());
        }
        if (mark) {
            const ot1::Way w = ot1::WayTo(f.me, *b);
            ot1::MarkLook m{b->kind, b->opened, b->number == f.find, -1};
            float scale = float(ot1::kRadarR) / ot1::kRadarSteps;
            const float far = std::hypot(w.right, w.down) * scale, edge = ot1::kRadarR - 14.f;
            if (far > edge) m.beyond = w.turn, scale *= edge / far;
            h->publish_i64(h->userdata, n[4].c_str(), std::lround(w.right * scale)), h->publish_i64(h->userdata, n[5].c_str(), std::lround(w.down * scale));
            h->publish_text(h->userdata, n[6].c_str(), (kMarks + m.Key()).c_str());
        } else {
            h->publish_text(h->userdata, n[6].c_str(), "");
        }
        if (f.radar && b && b->number == f.find && !b->opened) large = true, h->publish_text(h->userdata, "ot1.far", look(*b, ot1::WayLook::Large).c_str());
    }
    h->publish_i64(h->userdata, "ot1.finding", f.radar);
    h->publish_i64(h->userdata, "ot1.far_key", large);
}

EdenDsmodBool SupportsBuild(const char* id) {
    if (!id || std::strlen(id) < 16) return EDEN_DSMOD_FALSE;
    for (int i = 0; i < 16; ++i)
        if (std::toupper(static_cast<unsigned char>(id[i])) != kBuild[i]) return EDEN_DSMOD_FALSE;
    return EDEN_DSMOD_TRUE;
}

void* Create(const EdenDsmodHostApi* h, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(h) || h->title_id != kTitle || !h->read_memory || !h->read_romfs || !h->publish_i64 || !h->publish_text) return nullptr;
        auto in = std::make_unique<Instance>();
        char build[33] = {};
        for (int i = 0; i < 16; ++i) std::snprintf(build + 2 * i, 3, "%02X", h->build_id[i]);
        in->reader_ok = in->reader.Init(h, build, in->why);
        Log(h, in->reader_ok ? EDEN_DSMOD_LOG_INFO : EDEN_DSMOD_LOG_WARNING, in->reader_ok ? "ready" : in->why);
        return in.release();
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    if (p) static_cast<Instance*>(p)->helper.Close();
    delete static_cast<Instance*>(p);
}

// What is done by touch: sends what was tapped, once, and reads its answer. What there is to tell the player, or "".
std::string Touch(Instance& in, const EdenDsmodHostApi* h, const ot1::GameState& s, bool field, uint64_t now) {
    ot1::ItemUse ask;
    ot1::GearChange wear;
    ot1::BattleAct act;
    ot1::BattleState from;
    bool asked = false, wearing = false, fighting = false;
    {
        std::lock_guard<std::mutex> lk(in.mu);
        if (in.asked) ask = in.ask, wear = in.wear, wearing = in.wearing, asked = true, in.asked = false;
        else if (in.fight.asked) act = in.fight.act, from = in.fight.from, asked = fighting = true, in.fight.asked = false;
    }
    if (asked && !in.helper.Busy()) in.fighting = fighting;
    const char* const what = (asked ? fighting : in.fighting) ? "battle by touch: " : (asked ? wearing : in.changing) ? "gear by touch: " : "item by touch: ";
    if (!in.helper.Bound()) in.helper.Bind(ot1::MailboxOf(h));
    if (!in.alive && in.helper.Alive()) in.alive = true, Log(h, EDEN_DSMOD_LOG_INFO, "the helper runs in the game");
    static constexpr const char* kNotNow = "Not possible right now";
    if (asked) {
        if (!in.alive) {
            Log(h, EDEN_DSMOD_LOG_WARNING, what + std::string(in.helper.Bound() ? "the helper is hooked in and does not run" : "the helper is not in the game"));
            return "Touch is not ready. Restart the game";
        }
        if (fighting) {
            if (in.helper.Busy() || !SameMenu(from, s.battle)) return kNotNow;
            if (!ot1::BuildBattleAct(in.reader, s.battle, act, in.steps)) {
                Log(h, EDEN_DSMOD_LOG_WARNING, what + std::string("the menu does not have what it takes"));
                return kNotNow;
            }
            return in.helper.Send(in.steps, now) ? "" : kNotNow;
        }
        if (!field || in.helper.Busy() || in.done_at) return kNotNow;
        if (wearing ? !ot1::BuildGearChange(in.reader, wear, in.steps) : !ot1::BuildItemUse(in.reader, ask, in.steps)) {
            Log(h, EDEN_DSMOD_LOG_WARNING, what + ("the game does not have all it takes: " + in.reader.Status()));
            return kNotNow;
        }
        if (!in.helper.Send(in.steps, now)) return kNotNow;
        in.doing = {}, in.doing_for = ask, in.change = wear, in.changing = wearing;
        if (wearing) LookAt(s, in.data, wear, in.was, in.doing);
        else Look(s, ask, in.doing);
        return "";
    }
    if (!in.helper.Busy()) return "";
    ot1::Helper::Answer a;
    const auto state = in.helper.Poll(now, a);
    if (state == ot1::Helper::State::kWaiting) return "";
    if (state == ot1::Helper::State::kLost) {
        Log(h, EDEN_DSMOD_LOG_WARNING, what + std::string("no answer"));
        return "The game did not answer. Try again";
    }
    const std::string where = " at step " + std::to_string(a.step + 1) + " of " + std::to_string(in.steps.size());
    Log(h, EDEN_DSMOD_LOG_INFO, what + (a.done ? std::string("done") : (a.said_no ? "refused" : "failed") + where));
    if (a.done && in.fighting) return "";
    if (a.done) {  // what it did is told from the next look at the game: this one may be from before it
        in.done_at = now;
        return "";
    }
    return a.said_no && a.step < in.steps.size() ? in.steps[a.step].no : kNotNow;
}

void Sample(void* p, const EdenDsmodHostApi* h) {
    auto* in = static_cast<Instance*>(p);
    if (!in || !h) return;
    try {
        ot1::GameState s;
        {
            std::lock_guard<std::mutex> lk(in->mu);
            in->reader.menu_page = in->fight.page;
        }
        if (in->reader_ok) {
            in->reader.Update(h, s);
            if (std::string now = in->reader.Status(); in->samples % 60 == 0 && now != in->status) Log(h, EDEN_DSMOD_LOG_INFO, now), in->status = now;
        }
        ++in->samples;
        const bool playing = InGame(s);
        const uint64_t now = NowMs();
        bool tell = false;
        if (in->done_at) {
            if (!in->changing) Look(s, in->doing_for, in->doing);
            tell = (in->changing ? LookAt(s, in->data, in->change, in->was, in->doing) : in->doing.Changed()) || now - in->done_at > kSettles;
        }
        const std::string said = Touch(*in, h, s, playing && !s.battle.Active(), now);
        if (tell || !playing) in->done_at = 0;
        if (int(playing) != in->played) {
            in->played = playing;
            Log(h, EDEN_DSMOD_LOG_INFO, std::string(playing ? "a game is being played" : "no game yet") + ": map " + std::to_string(s.level) + " " + s.level_name);
        }
        const bool textured = h->get_i64 && h->get_i64(h->userdata, "@flag:ot1.textured", 0) != 0;
        const bool touch = h->get_i64 && h->get_i64(h->userdata, "@flag:ot1.touch", 0) != 0;
        const bool gear_touch = h->get_i64 && h->get_i64(h->userdata, "@flag:ot1.gear_touch", 0) != 0;
        const bool reveal = h->get_i64 && h->get_i64(h->userdata, "@flag:ot1.reveal", 0) != 0;
        const bool meet = h->get_i64 && h->get_i64(h->userdata, "@flag:ot1.meet", 0) != 0;
        const bool contents = h->get_i64 && h->get_i64(h->userdata, "@flag:ot1.contents", 0) != 0;
        char key[340], party[220] = "";
        bool party_page = false, area_page = false, tales_page = false, sides = false;
        ot1::TalePick tale;
        bool meet_key = false;
        ot1::SidePick side;
        PartyRows rows;
        const bool battle = playing && s.battle.Active();
        const bool commands = battle && s.battle.CanCommand();
        const int menu_step = commands ? s.battle.menu_step : -1;
        bool pages = false, weapons = false, large = false;
        int foes = 0, allies = 0;  // cards that can be tapped to aim
        const bool paging = battle && int(s.battle.enemies.size()) > ot1::kEnemyCols;
        // The area is only looked at while its page is open, a few times a second.
        // The same for the stories.
        bool look = false, fresh = false, read = false, told = false, map = false, empty = false;
        int pick = -1;
        {
            std::lock_guard<std::mutex> lk(in->mu);
            look = playing && !battle && in->files_ok && in->tab == ot1::kJourney && in->view.open;
            map = playing && !battle && in->files_ok && in->tab == ot1::kMap;
            read = map || (playing && !battle && in->files_ok && in->tab == ot1::kTales);
            pick = map ? in->map.pick : -1, empty = in->spots.empty();
        }
        ot1::Area area;
        ot1::Story story;
        const bool moved = s.level != in->state.level;  // (only this thread writes the state)
        if (read && (in->journal.events.empty() || (map && (empty || moved)) || in->samples % 20 == 0)) {
            ot1::Journal j = in->reader.ReadJournal();
            if (s.Hash() != in->journal_from || j != in->journal) {
                ot1::World w;
                w.flags = j.flags;
                story = in->tales.At(s, j, in->areas.Purpose(w)), told = true, in->journal = std::move(j), in->journal_from = s.Hash();
            }
        }
        std::vector<ot1::Spot> spots;
        const bool charted = map && !in->journal.events.empty() && (told || empty || moved);
        if (charted) spots = in->atlas.At(s.level, in->journal, told ? story : in->story);
        if (pick < 0) {
            in->facts_of = -1;
        } else if (in->facts_of != pick || told || in->samples % 20 == 0) {
            in->facts = {}, in->facts_of = pick;
            ot1::GameState there = s;
            for (int level : in->atlas.sites()[size_t(pick)].levels) {
                const ot1::Place* place = in->data.PlaceOf(level);
                if (!place) continue;
                there.level = level, there.level_name = place->level_name;
                in->facts.Add(in->areas.At(in->data, there, in->reader.ReadWorld(level, {})));
            }
        }
        if (look && (in->world.level != s.level || in->samples % 10 == 0)) {
            ot1::World w = in->reader.ReadWorld(s.level, in->areas.PeopleOf(s.level_name));
            const uint64_t from = s.Hash() ^ s.BagHash() * 31;
            if (from != in->world_from || w != in->world) area = in->areas.At(in->data, s, w), fresh = true, in->world = std::move(w), in->world_from = from;
        }
        int area_rows = 0;
        Finder finder;
        if (look && contents) finder.me = in->reader.Where();
        std::vector<ot1::Spot> pins;
        std::string card;
        int picked = -1, bands = 0;
        bool card_left = false;
        {
            std::lock_guard<std::mutex> lk(in->mu);
            if (!in->files_ok && in->samples % 300 == 0 && in->retry < 8) ++in->retry;  // (the game's files may open late)
            if (!playing) {
                in->tab = ot1::kJourney;
                in->party = {};
                in->view = {};
                in->told = {}, in->story = {}, in->journal = {};
                in->map = {}, in->spots.clear(), in->card = {};
                in->using_item = false;
            }
            auto& f = in->fight;
            if (!SameMenu(in->state.battle, s.battle) || in->state.battle.cursor != s.battle.cursor || now - f.armed_at > kArmedFor) f.armed = -1;
            if (!in->fighting || !in->helper.Busy()) {
                const bool boost = f.acting && !f.asked && f.act.kind == ot1::BattleAct::kBoost && said.empty() && s.battle.Choosing();
                f.acting = f.asked || (boost && s.battle.boost != f.act.to && now - f.asked_at < kBoostSettles);
                if (!f.acting && boost && f.boost >= 0 && f.boost != s.battle.boost && s.battle.boost == f.act.to) f.Ask(ot1::BattleAct::kBoost, f.boost, s.battle, now);
                else if (!f.acting) f.boost = -1;
            }
            if (in->fighting && !said.empty()) f.said = said, f.said_at = now;
            else if (!commands || now - f.said_at > kSaidFor) f.said.clear();
            if (in->state.battle.manager != s.battle.manager) in->enemy_page = 0;
            if (s.battle.target && s.battle.target != in->state.battle.target) {
                for (int i = 0; i < int(s.battle.enemies.size()); ++i)
                    if (s.battle.enemies[i].actor == s.battle.target) in->enemy_page = i / ot1::kEnemyCols;
            }
            in->enemy_page = std::min(in->enemy_page, std::max(0, (int(s.battle.enemies.size()) - 1) / ot1::kEnemyCols));
            if (commands) {
                pages = s.battle.Choosing() && s.battle.Pages() > 1;
                large = s.battle.Large();
                weapons = !pages && menu_step == 0 && s.battle.weapons.size() > 1 && s.battle.weapon >= 0 && s.battle.attack >= 0;
                if (s.battle.Aiming()) foes = std::min(ot1::kEnemyCols, int(s.battle.enemies.size()) - in->enemy_page * ot1::kEnemyCols), allies = int(s.battle.players.size());
                std::snprintf(party, sizeof party, ":%d:%llx", f.armed, static_cast<unsigned long long>(std::hash<std::string>{}(f.said)));
            }
            party_page = playing && !battle && in->tab == ot1::kParty;
            area_page = playing && !battle && in->tab == ot1::kJourney && in->view.open;
            if (fresh) in->whole = std::move(area);
            if (s.level != in->state.level) {  // another map: nothing of the last one stays
                in->view.page = in->view.row = in->view.find = 0;
                if (!fresh) in->whole = {}, in->world_from = 0, fresh = true;
            }
            if (fresh || in->view.contents != contents) {
                in->area = in->whole;
                if (!contents) in->area.HideUnopened();
            }
            if (!contents || !in->area.BoxOf(in->view.find)) in->view.find = 0;
            in->view.contents = contents, in->reveal = reveal, in->told.meet = meet;
            if (told) in->story = std::move(story);
            tales_page = playing && !battle && in->tab == ot1::kTales;
            if (charted) in->spots = std::move(spots);
            in->card_key.clear();
            map = map && in->tab == ot1::kMap && !in->spots.empty();
            if (map) {
                const ot1::Spot* spot = SpotOf(in->spots, in->map.pick);
                if (!spot) in->map.pick = -1;
                pins = in->spots, picked = in->map.pick;
                if (spot && in->facts_of == picked) {
                    in->card = in->facts;
                    if (!contents) in->card.chests = in->card.opened, in->card.all = false;
                    in->card_key = CardKey(s, *spot, in->card);
                    if (in->map.fresh) {  // the side the place is not on
                        const double cx = h->get_f64 ? h->get_f64(h->userdata, "@map_view_cx:land", 0) : 0;
                        in->map.left = cx > 0 && in->atlas.sites()[size_t(picked)].x > cx, in->map.fresh = false;
                    }
                    card = in->card_key, card_left = in->map.left;
                    bands = std::min(kCardBands, (ot1::CardHeight(*spot, in->card) + ot1::kCardH / kCardBands - 1) * kCardBands / ot1::kCardH);
                }
            }
            if (in->tab == ot1::kMap) std::snprintf(party, sizeof party, ":%d", int(map));
            if (tales_page) {
                tale = ot1::Pick(in->story, in->told), meet_key = tale.tale && !tale.tale->joined, side = ot1::PickSide(in->story, in->told), tale.tale = nullptr;  // (it points into the story)
                std::snprintf(party, sizeof party, ":%d:%d:%d:%d:%d:%d:%d:%d:%llx", int(meet), int(in->told.sides), tale.index, tale.chapter, tale.page, tale.step, side.page, side.row,
                              static_cast<unsigned long long>(in->story.Hash()));
                sides = in->told.sides;
            }
            if (area_page) {
                area_rows = int(ot1::RowsOf(in->area).size());
                in->view.page = std::clamp(in->view.page, 0, std::max(0, (area_rows - 1) / ot1::kAreaRows));
                std::snprintf(party, sizeof party, ":%d:%d:%d:%d:%llx", in->view.page, in->view.row, int(contents), in->view.find, static_cast<unsigned long long>(in->area.Hash()));
                if (contents && in->area.known && in->view.page == 0 && in->view.row == 0) {  // (the chests are always the first row)
                    finder.radar = in->view.find != 0, finder.list = !finder.radar, finder.boxes = in->area.boxes, finder.find = in->view.find;
                    if (finder.radar) std::stable_partition(finder.boxes.begin(), finder.boxes.end(), [&](const ot1::Box& b) { return b.number != finder.find; });  // (its mark over the others)
                    finder.thief = std::any_of(s.party.begin(), s.party.end(), [&](int i) { const ot1::Member* m = s.Find(i); return m && m->character == 6; });
                }
            }
            in->party.touch = touch, in->party.gear_touch = gear_touch;
            if (!said.empty() && !in->fighting) in->party.said = said, in->said_at = now, in->using_item = false;
            else if (!in->using_item && now - in->said_at > kSaidFor) in->party.said.clear();
            if (tell) {
                in->notice = in->doing, in->notice_at = now, in->using_item = false;
                if (in->changing) in->party.change = false;  // back to what is worn
            }
            if (!playing || battle || now - in->notice_at > kNoticeFor) in->notice = {};
            if (party_page) {
                auto& v = in->party;
                if (in->files_ok) {
                    if (v.change) {
                        const ot1::Member* m = ot1::Chosen(s, v);
                        v.change = gear_touch && v.view == ot1::kGear && m && ot1::CanChange(in->data, s, *m, ot1::PickPiece(in->data, s, *m, v).slot);
                    }
                    const ot1::Item* item = v.view == ot1::kItems ? ot1::Settle(in->data, s, v) : nullptr;
                    rows = RowsOf(in->data, s, v);
                    rows.usable = item && item->heals;
                    if (rows.usable && touch) rows.users = int(ot1::Fighters(s).size());
                }
                const ot1::Member* m = ot1::Chosen(s, v);
                std::snprintf(party, sizeof party, ":%d:%d:%d:%d:%d:%d:%d:%llx:%d:%llx:%d:%d:%d", m ? m->index : -1, v.view, v.gear, v.skill, v.pocket, v.page, v.item,
                              v.view == ot1::kItems || v.change ? static_cast<unsigned long long>(s.BagHash()) : 0ull, int(rows.usable && touch),
                              v.view == ot1::kItems || v.change ? static_cast<unsigned long long>(std::hash<std::string>{}(v.said)) : 0ull, int(gear_touch), int(v.change),
                              v.change ? v.pick : 0);
            }
            static constexpr const char* pages[ot1::kTabs] = {"journey", "party", "tales", "map"};
            std::snprintf(key, sizeof key, "%s%s:%016llx:%d:%d:%d:%d:%llx%s", kPages, battle ? "battle" : area_page ? "area" : playing ? pages[in->tab] : "wait",
                          playing ? static_cast<unsigned long long>(s.Hash()) : 0ull, in->retry, in->enemy_page, int(in->reveal), int(textured),
                          static_cast<unsigned long long>(in->notice.Hash()), party);
            in->textured = textured;
            in->state = std::move(s);
            in->page_key = key;
        }
        h->publish_text(h->userdata, "ot1.page", key);
        h->publish_i64(h->userdata, "ot1.playing", playing);
        h->publish_i64(h->userdata, "ot1.field", playing && !battle);
        const int view = party_page ? in->party.view : -1;
        const bool pieces = view == ot1::kGear && in->party.change;
        const bool journey = playing && !battle && !party_page && in->tab == ot1::kJourney;
        h->publish_i64(h->userdata, "ot1.journey_tab", journey);
        h->publish_i64(h->userdata, "ot1.journey", journey && !area_page);
        h->publish_i64(h->userdata, "ot1.area", area_page && area_rows > 0);
        h->publish_i64(h->userdata, "ot1.area_pages", area_page && area_rows > ot1::kAreaRows);
        PublishFinder(h, finder);
        h->publish_i64(h->userdata, "ot1.tales_tab", tales_page);
        h->publish_i64(h->userdata, "ot1.tales", tales_page && !sides);
        h->publish_i64(h->userdata, "ot1.tale_pages", tales_page && !sides && tale.pages > 1);
        h->publish_i64(h->userdata, "ot1.meet_key", tales_page && !sides && meet_key);
        h->publish_i64(h->userdata, "ot1.sides", tales_page && sides);
        h->publish_i64(h->userdata, "ot1.side_pages", tales_page && sides && side.pages > 1);
        h->publish_i64(h->userdata, "ot1.map", map);
        if (map) PublishMap(h, in->atlas, pins, picked);
        if (!card.empty()) h->publish_text(h->userdata, "ot1.card", card.c_str());
        h->publish_i64(h->userdata, "ot1.card_left", !card.empty() && card_left);
        h->publish_i64(h->userdata, "ot1.card_right", !card.empty() && !card_left);
        for (int i = 0; i < 2 * kCardBands; ++i) {
            char name[32];
            const bool left = i < kCardBands;
            std::snprintf(name, sizeof name, "ot1.card_%s%d", left ? "left" : "right", i % kCardBands);
            h->publish_i64(h->userdata, name, left == card_left && i % kCardBands < bands);
        }
        h->publish_i64(h->userdata, "ot1.party", party_page);
        h->publish_i64(h->userdata, "ot1.gear_tall", view == ot1::kGear && !pieces && rows.gear <= ot1::kGearTall);
        h->publish_i64(h->userdata, "ot1.gear_short", view == ot1::kGear && !pieces && rows.gear > ot1::kGearTall);
        h->publish_i64(h->userdata, "ot1.gear_key", view == ot1::kGear && !pieces && rows.party);
        h->publish_i64(h->userdata, "ot1.pieces", pieces);
        h->publish_i64(h->userdata, "ot1.piece_pages", pieces && rows.piece_pages > 1);
        h->publish_i64(h->userdata, "ot1.wear", pieces && rows.wear);
        h->publish_i64(h->userdata, "ot1.skills", view == ot1::kSkills);
        h->publish_i64(h->userdata, "ot1.items", view == ot1::kItems);
        h->publish_i64(h->userdata, "ot1.item_pages", view == ot1::kItems && rows.pages > 1);
        h->publish_i64(h->userdata, "ot1.use_key0", rows.usable && rows.pages == 1);
        h->publish_i64(h->userdata, "ot1.use_key1", rows.usable && rows.pages > 1);
        for (int i = 0; i < 4; ++i) h->publish_i64(h->userdata, ("ot1.use" + std::to_string(i)).c_str(), i < rows.users);
        h->publish_i64(h->userdata, "ot1.battle_controls", battle);
        h->publish_i64(h->userdata, "ot1.paging", paging);
        h->publish_i64(h->userdata, "ot1.commands", menu_step >= 0 && menu_step <= 2);
        h->publish_i64(h->userdata, "ot1.few", menu_step >= 0 && menu_step <= 2 && large);
        h->publish_i64(h->userdata, "ot1.many", menu_step >= 0 && menu_step <= 2 && !large);
        h->publish_i64(h->userdata, "ot1.menu_pages", pages);
        h->publish_i64(h->userdata, "ot1.weapons", weapons);
        h->publish_i64(h->userdata, "ot1.back", menu_step >= 1 && menu_step <= 3);
        h->publish_i64(h->userdata, "ot1.aiming", menu_step == 3);
        h->publish_i64(h->userdata, "ot1.asking", menu_step == 4);
        for (int i = 1; i <= 4; ++i) {
            h->publish_i64(h->userdata, ("ot1.foes" + std::to_string(i)).c_str(), foes == i);
            h->publish_i64(h->userdata, ("ot1.allies" + std::to_string(i)).c_str(), allies == i);
        }
    } catch (...) {
    }
}
void Tick(void*, const EdenDsmodHostApi*) {}
// (required; the helper's mailbox is not the host's: ot1::MailboxOf)
void Configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool OnAction(void* p, const char* action, int64_t arg) {
    auto* in = static_cast<Instance*>(p);
    if (!in || !action) return EDEN_DSMOD_FALSE;
    std::lock_guard<std::mutex> lk(in->mu);
    if (!InGame(in->state)) return EDEN_DSMOD_FALSE;
    if (!in->state.battle.Active()) {
        const auto is = [&](const char* name, int64_t count) { return std::strcmp(action, name) == 0 && arg >= 0 && arg < count; };
        auto& v = in->party;
        if (is("tab", ot1::kTabs)) {
            in->tab = static_cast<ot1::Tab>(arg);
            in->map.pick = -1;
        } else if (in->tab == ot1::kMap) {
            if (is("place", int64_t(in->spots.size()))) {
                const int site = in->spots[size_t(arg)].site;
                in->map.pick = in->map.pick == site ? -1 : site, in->map.fresh = true;
            } else if (std::strcmp(action, "place_close") == 0) {
                in->map.pick = -1;
            } else {
                return EDEN_DSMOD_FALSE;
            }
        } else if (is("journey", 2) && in->tab == ot1::kJourney) {
            in->view.open = arg == 1;
        } else if (in->tab == ot1::kJourney && in->view.open) {
            const int rows = int(ot1::RowsOf(in->area).size()), left = rows - in->view.page * ot1::kAreaRows;
            if (is("area_row", std::min(ot1::kAreaRows, left))) {
                in->view.row = int(arg), in->view.find = 0;
            } else if (is("find", int64_t(in->area.boxes.size())) && in->view.contents && in->view.page == 0 && in->view.row == 0 && !in->view.find && !in->area.boxes[size_t(arg)].opened) {
                in->view.find = in->area.boxes[size_t(arg)].number;
            } else if (std::strcmp(action, "find_close") == 0 && in->view.find) {
                in->view.find = 0;
            } else if (std::strcmp(action, "area_page") == 0 && (arg == 1 || arg == -1)) {
                const int page = in->view.page + int(arg);
                if (page < 0 || page * ot1::kAreaRows >= rows) return EDEN_DSMOD_FALSE;
                in->view.page = page, in->view.row = in->view.find = 0;
            } else {
                return EDEN_DSMOD_FALSE;
            }
        } else if (in->tab == ot1::kTales) {
            auto& t = in->told;
            const ot1::TalePick now = ot1::Pick(in->story, t);
            const ot1::SidePick side = ot1::PickSide(in->story, t);
            const auto turned = [&](const char* name, int page, int pages) { return std::strcmp(action, name) == 0 && (arg == 1 || arg == -1) && page + arg >= 0 && page + arg < pages; };
            if (is("tales_view", 2)) {
                t.sides = arg == 1;
            } else if (!t.sides && is("tale", int64_t(in->story.tales.size()))) {
                t.who = in->story.tales[size_t(arg)].character, t.chapter = 0, t.page = t.step = -1;
            } else if (!t.sides && now.tale && is("chapter", now.tale->Reached())) {
                t.who = now.tale->character, t.chapter = int(arg) + 1, t.page = t.step = -1;
            } else if (!t.sides && now.tale && is("step", now.count)) {
                t.who = now.tale->character, t.chapter = now.chapter, t.page = now.page, t.step = int(arg);
            } else if (!t.sides && now.tale && turned("step_page", now.page, now.pages)) {
                t.who = now.tale->character, t.chapter = now.chapter, t.page = now.page + int(arg), t.step = 0;
            } else if (t.sides && is("side", side.count)) {
                t.side_page = side.page, t.side = int(arg);
            } else if (t.sides && turned("side_page", side.page, side.pages)) {
                t.side_page = side.page + int(arg), t.side = 0;
            } else {
                return EDEN_DSMOD_FALSE;
            }
        } else if (is("traveler", ot1::kRosterSlots) && (in->tab == ot1::kJourney || in->tab == ot1::kParty)) {
            const auto all = in->state.Roster();
            size_t i = size_t(arg);
            if (in->tab == ot1::kJourney) {  // four places of the party, then the tavern
                const size_t party = size_t(std::count_if(all.begin(), all.end(), [&](const ot1::Member* m) {
                    return std::find(in->state.party.begin(), in->state.party.end(), m->index) != in->state.party.end();
                }));
                if (i < 4 && i >= party) return EDEN_DSMOD_FALSE;
                if (i >= 4) i = i - 4 + party;
            } else if (all.size() <= 4) {
                i /= 2;
            }
            if (i >= all.size()) return EDEN_DSMOD_FALSE;
            v.member = all[i]->index, v.gear = 0, v.skill = 0, v.change = false;
            in->tab = ot1::kParty;
        } else if (in->tab != ot1::kParty) {
            return EDEN_DSMOD_FALSE;
        } else if (is("view", ot1::kViews)) {
            v.view = int(arg), v.change = false, v.said.clear();
        } else if (v.view == ot1::kGear && !v.change && in->files_ok && is("gear", RowsOf(in->data, in->state, v).gear)) {
            v.gear = int(arg), v.pick = 0, v.said.clear();
            const ot1::Member* m = ot1::Chosen(in->state, v);
            v.change = v.gear_touch && m && ot1::CanChange(in->data, in->state, *m, in->data.SlotsOf(*m)[size_t(arg)]);
        } else if (v.view == ot1::kGear && v.change && in->files_ok) {
            const ot1::Member* m = ot1::Chosen(in->state, v);
            if (!m) return EDEN_DSMOD_FALSE;
            const ot1::PiecePick p = ot1::PickPiece(in->data, in->state, *m, v);
            const ot1::Piece* picked = p.Picked();
            if (std::strcmp(action, "piece_back") == 0) {
                v.change = false, v.said.clear();
            } else if (is("piece", p.count)) {
                v.pick = p.all[size_t(p.page * ot1::kPieceRows + arg)].id, v.said.clear();
            } else if (std::strcmp(action, "piece_page") == 0 && (arg == 1 || arg == -1) && p.page + arg >= 0 && p.page + arg < p.pages) {
                v.pick = p.all[size_t((p.page + arg) * ot1::kPieceRows)].id, v.said.clear();
            } else if (std::strcmp(action, "wear") == 0 && v.gear_touch && !in->using_item && picked && (picked->worn || picked->free > 0)) {
                in->wear = {picked->worn ? std::string() : in->data.ItemOf(picked->id)->row, picked->id, m->character, p.slot};
                in->wearing = in->asked = in->using_item = true, v.said.clear();
            } else {
                return EDEN_DSMOD_FALSE;
            }
        } else if (v.view == ot1::kSkills && is("skill", ot1::kSkillSlots)) {
            const ot1::Member* m = ot1::Chosen(in->state, v);
            if (arg >= 8 && arg < 16 && m && m->second_job < 0) return EDEN_DSMOD_FALSE;
            v.skill = int(arg);
        } else if (v.view == ot1::kItems && is("pocket", ot1::kPockets)) {
            v.pocket = int(arg), v.page = 0, v.item = 0, v.holds = 0, v.said.clear();
        } else if (v.view == ot1::kItems && in->files_ok && std::strcmp(action, "items") == 0 && (arg == 1 || arg == -1)) {
            const int page = v.page + int(arg);
            if (page < 0 || page >= RowsOf(in->data, in->state, v).pages) return EDEN_DSMOD_FALSE;
            v.page = page, v.item = 0, v.holds = 0, v.said.clear();
        } else if (v.view == ot1::kItems && in->files_ok && is("item", std::min(ot1::kItemRows, RowsOf(in->data, in->state, v).items - v.page * ot1::kItemRows))) {
            v.item = int(arg), v.holds = 0, v.said.clear();
        } else if (v.view == ot1::kItems && in->files_ok && v.touch && v.holds > 0 && !in->using_item && is("use", int64_t(ot1::Fighters(in->state).size()))) {
            const auto party = ot1::Fighters(in->state);
            const ot1::Item* item = in->data.ItemOf(v.holds);
            if (!item || !item->heals) return EDEN_DSMOD_FALSE;
            const ot1::Member* who = party[size_t(arg)];
            if (item->everyone)  // the game is asked about one who needs it
                for (const ot1::Member* m : party) if (!in->data.Helps(*item, *who) && in->data.Helps(*item, *m)) who = m;
            in->ask = {item->row, v.holds, who->character, item->everyone};
            in->wearing = false, in->asked = in->using_item = true, v.said.clear();
        } else {
            return EDEN_DSMOD_FALSE;
        }
    } else if (std::strcmp(action, "enemies") == 0 && (arg == -1 || arg == 1)) {
        const int page = in->enemy_page + int(arg);
        if (page < 0 || ot1::kEnemyCols * page >= int(in->state.battle.enemies.size())) return EDEN_DSMOD_FALSE;
        in->enemy_page = page;
    } else if (in->state.battle.CanCommand()) {
        const auto& battle = in->state.battle;
        auto& f = in->fight;
        using Act = ot1::BattleAct;
        const auto is = [&](const char* name, int64_t count) { return std::strcmp(action, name) == 0 && arg >= 0 && arg < count; };
        const auto ask = [&](Act::Kind kind, int to) { f.Ask(kind, to, battle, NowMs()); };
        const auto aim = [&](uint64_t actor) {  // a card: aims at it, and carries the action out when it was aimed at
            const auto at = std::find(battle.targets.begin(), battle.targets.end(), actor);
            if (at == battle.targets.end()) return false;
            const int to = int(at - battle.targets.begin());
            if (!battle.single) ask(Act::kConfirm, -1);
            else if (to == battle.aim) ask(Act::kConfirm, to);
            else ask(Act::kAim, to);
            return true;
        };
        const size_t first = size_t(in->enemy_page * ot1::kEnemyCols);
        if (battle.Choosing() && std::strcmp(action, "boost") == 0 && (arg == 1 || arg == -1) && (!f.acting || f.act.kind == Act::kBoost)) {
            const int to = (!f.acting ? battle.boost : f.boost >= 0 ? f.boost : f.act.to) + int(arg);
            if (to < 0) return EDEN_DSMOD_FALSE;
            if (to > battle.most_boost) f.said = to > 3 ? "That is the highest boost" : "Not enough boost points", f.said_at = NowMs();
            else if (f.acting) f.boost = to;  // quick taps: goes on from there
            else ask(Act::kBoost, to);
            return EDEN_DSMOD_TRUE;
        }
        if (f.acting) return EDEN_DSMOD_FALSE;  // one thing at a time
        if (battle.Choosing() && is("choose", int64_t(battle.choices.size()))) {
            const int entry = battle.first + int(arg);
            const ot1::Command& choice = battle.choices[size_t(arg)];
            if (!choice.enabled) f.armed = -1, f.said = "That cannot be used now", f.said_at = NowMs();
            else if (choice.AtOnce() && f.armed != entry) f.armed = entry, f.armed_at = NowMs(), f.said.clear();
            else ask(Act::kChoose, entry);
        } else if (battle.menu_step == 0 && battle.weapon >= 0 && battle.attack >= 0 && is("weapon", int64_t(battle.weapons.size())) && arg != battle.weapon) {
            ask(Act::kWeapon, int(arg));
        } else if (battle.Choosing() && std::strcmp(action, "menu_page") == 0 && (arg == 1 || arg == -1)) {
            const int page = battle.first / ot1::kCommandRows + int(arg);
            if (page < 0 || page >= battle.Pages()) return EDEN_DSMOD_FALSE;
            f.page = {battle.menu_list, battle.cursor, battle.boost, page}, f.armed = -1;
        } else if (is("foe", ot1::kEnemyCols) && battle.Aiming() && first + size_t(arg) < battle.enemies.size()) {
            if (!aim(battle.enemies[first + size_t(arg)].actor)) return EDEN_DSMOD_FALSE;
        } else if (is("ally", int64_t(battle.players.size())) && battle.Aiming()) {
            if (!aim(battle.players[size_t(arg)].actor)) return EDEN_DSMOD_FALSE;
        } else if (is("confirm", 1) && battle.Aiming()) {
            ask(Act::kConfirm, battle.single ? battle.aim : -1);
        } else if (is("back", 1) && battle.menu_step >= 1 && battle.menu_step <= 3) {
            ask(Act::kBack, 0);
        } else if (is("answer", 2) && battle.menu_step == 4) {
            ask(Act::kAnswer, int(arg));
        } else {
            return EDEN_DSMOD_FALSE;
        }
    } else {
        return EDEN_DSMOD_FALSE;
    }
    in->page_key.clear();  // Discard requests queued before the tap.
    return EDEN_DSMOD_TRUE;
}

bool OpenFiles(Instance* in, const EdenDsmodHostApi* h) {
    if (in->painter) return true;
    const EdenDsmodHostApi host = *h;
    const ot1::RomRead read = [host](const char* path, uint64_t off, void* out, size_t n) { return host.read_romfs(host.userdata, path, off, out, n); };
    std::string err;
    if ((!in->files.ok() && !in->files.Open(read, err)) || !in->data.Load(in->files, "EN", err) || !in->areas.Load(in->files, in->data, err) || !in->tales.Load(in->files, in->data, err) ||
        !in->atlas.Load(in->files, in->data, err)) {
        Log(h, EDEN_DSMOD_LOG_ERROR, "game files: " + err);
        return false;
    }
    in->painter = std::make_unique<ot1::Painter>(in->files, in->data);
    Log(h, EDEN_DSMOD_LOG_INFO, "game files: " + std::to_string(in->files.count()) + " entries");
    std::lock_guard<std::mutex> lk(in->mu);
    in->files_ok = true;
    return true;
}

EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* h, const char* key, void* receiver, EdenDsmodImageSink sink) {
    auto* in = static_cast<Instance*>(p);
    if (!in || !h || !key || !sink) return EDEN_DSMOD_FALSE;
    const auto starts = [&](const char* with) { return std::strncmp(key, with, std::strlen(with)) == 0; };
    if (!starts(kPages) && !starts(kPins) && !starts(kNames) && !starts(kCards) && !starts(kWays) && !starts(kMarks) && std::strcmp(key, kLand) != 0) return EDEN_DSMOD_FALSE;
    try {
        if (!OpenFiles(in, h)) return EDEN_DSMOD_FALSE;
        const auto give = [&](const ffr::Canvas& c) {
            sink(receiver, uint32_t(c.w()), uint32_t(c.h()), c.pixels().data(), c.pixels().size());
            return EDEN_DSMOD_TRUE;
        };
        if (starts(kPins)) {
            ot1::PinLook look;
            return ot1::PinLook::Parse(key + std::strlen(kPins), look) ? give(in->painter->Pin(look)) : EDEN_DSMOD_FALSE;
        }
        if (starts(kWays)) {
            ot1::WayLook look;
            return ot1::WayLook::Parse(key + std::strlen(kWays), look) ? give(in->painter->WayTold(look)) : EDEN_DSMOD_FALSE;
        }
        if (starts(kMarks)) {
            ot1::MarkLook look;
            return ot1::MarkLook::Parse(key + std::strlen(kMarks), look) ? give(in->painter->Mark(look)) : EDEN_DSMOD_FALSE;
        }
        if (starts(kNames)) {
            const char* number = key + std::strlen(kNames);
            const size_t site = std::isdigit(static_cast<unsigned char>(*number)) ? size_t(std::atoi(number)) : in->atlas.sites().size();
            return site < in->atlas.sites().size() ? give(in->painter->PlaceName(in->atlas.sites()[site].name)) : EDEN_DSMOD_FALSE;
        }
        if (starts(kCards)) {
            ot1::GameState now;
            ot1::Spot spot;
            ot1::SpotFacts facts;
            {
                std::lock_guard<std::mutex> lk(in->mu);
                const ot1::Spot* open = in->card_key == key ? SpotOf(in->spots, in->map.pick) : nullptr;
                if (!open) return EDEN_DSMOD_FALSE;
                now = in->state, spot = *open, facts = in->card;
            }
            return give(in->painter->Card(now, in->atlas.sites()[size_t(spot.site)], spot, facts));
        }
        if (!starts(kPages)) return give(in->painter->Land());
        ot1::GameState s;
        ot1::Tab tab;
        ot1::PartyView party;
        ot1::AreaView view;
        ot1::Area area;
        ot1::TalesView told;
        ot1::Story story;
        ot1::Notice notice;
        ot1::BattleView fight;
        bool textured, ready;
        {
            std::lock_guard<std::mutex> lk(in->mu);
            if (in->page_key != key) return EDEN_DSMOD_FALSE;
            s = in->state;
            tab = in->tab;
            party = in->party;
            view = in->view;
            if (view.open) area = in->area;
            told = in->told;
            if (tab == ot1::kTales) story = in->story;
            notice = in->notice;
            fight = {in->enemy_page, in->reveal, in->fight.armed, in->fight.said};
            ready = !in->spots.empty();
            textured = in->textured;
        }
        in->painter->SetBlack(!textured);
        const auto draw = [&] {
            if (!InGame(s)) return in->painter->Waiting(in->reader_ok ? "Load a save to begin" : "This version of the game is not supported");
            if (s.battle.Active()) return in->painter->Battle(s, fight);
            if (tab == ot1::kJourney) return view.open ? in->painter->AreaPage(s, area, view) : in->painter->Journey(s);
            if (tab == ot1::kParty) return in->painter->Party(s, party);
            if (tab == ot1::kTales) return in->painter->TalesPage(s, story, told);
            return in->painter->MapPage(s, ready);
        };
        ffr::Canvas c = draw();
        if (notice.item) in->painter->Tell(c, notice);
        return give(c);
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi kApi{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, kTitle,
                              "OCTOPATH TRAVELER dual screen", EDEN_DSMOD_CAP_EXTENSIONS, &SupportsBuild, &Create, &Destroy, &Sample, &Tick};
const EdenDsmodModuleExtensions kExtensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, &Configure, &OnAction, &LoadImage};

} // namespace
DSMOD_SDK_EXPORT_MODULE(kApi)
DSMOD_SDK_EXPORT_EXTENSIONS(kExtensions)
