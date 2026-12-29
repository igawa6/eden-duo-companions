// SPDX-License-Identifier: GPL-3.0-or-later
// Persona 4 Golden live companion. Structure and helpers follow the Persona 3 Portable module of
// github.com/igawa6/eden-duo-companions (GPL-3.0-or-later). The module reads game memory; three
// actions write to it (equip a stock Persona, change a worn item, use a healing item), each the
// values the game's own menu writes and each guarded in p4g_reader.h.
#include "p4g_art.h"
#include "p4g_font.h"
#include "p4g_help.h"
#include "p4g_labels.h"
#include "p4g_map.h"
#include "p4g_reader.h"
#include "core/mods/dsmod_module_extensions.h"
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <string_view>

namespace {
using namespace p4g;
using std::to_string;
constexpr u64 Title = UINT64_C(0x010062B01525C000);
constexpr char Build[] = "66B2B6D53549A6364A43F69E282E3882F4D7028E000000000000000000000000";
enum Page { Home = 1, Personas, SkillsPage, ItemsPage, EquipPage, StatusPage, LinksPage, QuestsPage, CalendarPage, MapPage, StartPage, BattlePage };
constexpr int ItemRows = 256, ChoiceRows = 96;

/// Camp sheet icon for a SKILL.TBL element byte.
int ElementIcon(int e) {
    if (e >= 0 && e <= 7) return 67 + e;
    if (e >= 8 && e <= 16) return e == 16 ? 75 : 78;
    return e < 0 ? 0 : 78;
}
int ItemIcon(int id) {
    static constexpr int page[]{52, 59, 61, 63, 64, 62, 80, 60, 84, 52};
    return id >= 0 && id < 2560 ? page[id / 256] : 0;
}
int WeatherIcon(int w) {
    static constexpr int icon[]{182, 179, 181, 184, 181, 190, 181, 190};
    return w >= 0 && w < 8 ? icon[w] : 181;
}
/// Affinity label sprites of the camp sheet, in the game's language; 499 is "?".
int AffinityIcon(int a) {
    static constexpr int icon[]{0, 493, 494, 495, 496, 492};
    return a < 0 ? 499 : icon[a];
}

struct Module {
    EdenDsmodHostApi host;
    const EdenDsmodHostApi file_host; // the create-time copy background reads use
    Reader reader;
    p4g_art::Library art;
    std::atomic<bool> font_russian{};
    std::future<std::shared_ptr<const p4g_help::Tables>> help_job;
    std::shared_ptr<const p4g_help::Tables> help;
    std::mutex map_lock;
    FloorMap map_floor;
    unsigned map_gen{};

    int page{Home}, member{}, persona_row{}, item_tab{}, item_row{-1}, slot{-1}, link_row{}, quest_row{}, month_shift{}, day_pick{-1};
    bool loaded{}, was_battle{}, was_dungeon{};
    int before_battle{Home};
    // What the last sample showed, for judging taps.
    Snapshot shown;
    std::vector<Item> items, choices;
    int choice_unit{}, choice_worn{};
    std::string note; int note_left{};
    struct Output { std::string key, text; int64_t value{}; bool is_text{}; };
    std::vector<Output> last;
    bool recording{};

    explicit Module(const EdenDsmodHostApi& h) : host(h), file_host(h), reader(h) {}

    bool Ru() const { return loaded ? reader.russian : font_russian || reader.russian; }
    void I(const std::string& key, int64_t v) {
        if (recording) last.push_back({key, {}, v, false});
        host.publish_i64(host.userdata, key.c_str(), v);
    }
    void T(const std::string& key, const std::string& v) {
        if (recording) last.push_back({key, v, 0, true});
        host.publish_text(host.userdata, key.c_str(), v.c_str());
    }
    std::string L(std::string_view key) const {
        for (const auto& l : p4g_labels::Labels) if (key == l.key) return Ru() ? l.ru : l.en;
        return {};
    }
    const p4g_help::Tables* Help() {
        if (help) return help.get();
        if (!help_job.valid()) {
            if (!file_host.read_romfs) return nullptr;
            help_job = std::async(std::launch::async, [h = file_host, ru = Ru()] {
                auto t = std::make_shared<p4g_help::Tables>();
                try { if (!p4g_help::Read(h, ru, *t)) *t = {}; } catch (...) { *t = {}; }
                return std::shared_ptr<const p4g_help::Tables>(t);
            });
        }
        if (help_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return nullptr;
        help = help_job.get();
        return help.get();
    }
    void Note(const std::string& text) { note = text; note_left = 90; }
    bool Report(Reader::Result r, const char* done, const char* refused) {
        const auto& n = p4g_labels::Notes[Ru()];
        switch (r) {
            case Reader::Result::Done: Note(done); return true;
            case Reader::Result::Busy: Note(n.busy); break;
            case Reader::Result::Changed: Note(n.changed); break;
            case Reader::Result::Refused: Note(refused); break;
            case Reader::Result::Failed: Note(n.failed); break;
        }
        return false;
    }

    bool Action(std::string_view a, int64_t arg) {
        const auto& n = p4g_labels::Notes[Ru()];
        auto pick = [&](int64_t limit, int& target) { if (arg < 0 || arg >= limit) return false; target = int(arg); return true; };
        if (a == "ui_open") {
            if (arg < Home || arg > MapPage) return false;
            page = arg == Home && was_battle ? int(BattlePage) : int(arg);
            item_row = slot = -1; month_shift = 0; day_pick = -1;
            return true;
        }
        if (a == "member_select") { slot = -1; return pick(int64_t(shown.members.size()), member); }
        if (a == "member_open") { if (!pick(int64_t(shown.members.size()), member)) return false; page = StatusPage; return true; }
        if (a == "persona_select") return pick(int64_t(shown.stock.size()), persona_row);
        if (a == "item_tab") { item_row = -1; return pick(Reader::Tabs, item_tab); }
        if (a == "item_pick") { if (arg == item_row) { item_row = -1; return true; } return pick(int64_t(items.size()), item_row); }
        if (a == "link_select") return pick(23, link_row);
        if (a == "quest_select") return pick(128, quest_row);
        if (a == "slot_pick") { if (arg == slot) { slot = -1; return true; } choices.clear(); return pick(3, slot); }
        if (a == "month_shift") { month_shift += arg ? 1 : -1; day_pick = -1; return true; }
        if (a == "day_pick") return pick(42, day_pick);
        // Writes: only what the last sample showed, on its own page.
        if (a == "persona_equip" && page == Personas && size_t(persona_row) < shown.stock.size()) {
            const auto& p = shown.stock[size_t(persona_row)];
            return Report(reader.EquipPersona(p.slot, p.id), n.equipped, n.refused);
        }
        if (a == "equip_choose" && page == EquipPage && slot >= 0 && arg >= 0 && size_t(arg) < choices.size()) {
            const bool ok = Report(reader.Equip(choice_unit, slot, choice_worn, choices[size_t(arg)].id), n.worn, n.refused);
            if (ok) { slot = -1; choices.clear(); }
            return ok;
        }
        if (a == "item_use" && page == ItemsPage && item_tab == 0 && item_row >= 0 && size_t(item_row) < items.size() && arg >= 0 && arg < shown.party)
            return Report(reader.UseItem(items[size_t(item_row)].id, shown.members[size_t(arg)].id), n.used, n.refused_item);
        return false;
    }

    // ---- publishing ------------------------------------------------------------------------
    std::string Ailments(u32 status) const {
        std::string out;
        for (const auto& a : p4g_labels::Ailments) if (status & a.bit) {
            if (!out.empty()) out += ", ";
            out += Ru() ? a.ru : a.en;
            if (a.bit == KnockedOut) break;
        }
        return out;
    }
    void PublishStages(const std::string& p, const std::array<u8, 3>& buffs) {
        const auto s = Stages(buffs);
        for (int k = 0; k < 3; ++k) { I(p + ".buff." + to_string(k), s[size_t(k)]); }
    }
    /// The hero has no name until the player enters one.
    std::string MemberName(const Member& m) const { return !m.name.empty() ? m.name : m.id == 1 ? (Ru() ? "Герой" : "Hero") : "#" + to_string(m.id); }
    void Vitals(const std::string& p, const Member& m) {
        I(p + ".present", 1); I(p + ".unit", m.id); T(p + ".name", MemberName(m)); I(p + ".level", m.level);
        T(p + ".lv", (Ru() ? "Ур. " : "Lv ") + to_string(m.level));
        I(p + ".hp", m.hp); I(p + ".max_hp", m.max_hp); I(p + ".sp", m.sp); I(p + ".max_sp", m.max_sp);
        T(p + ".ailment", Ailments(m.status)); I(p + ".ko", m.status & KnockedOut || m.hp == 0);
        PublishStages(p, m.buffs);
    }
    void Common() {
        I("ui.page", page); I("ui.member", member); I("ui.battle", was_battle); I("ui.dungeon", was_dungeon);
        for (const auto& l : p4g_labels::Labels) T(std::string("l.") + l.key, Ru() ? l.ru : l.en);
        for (int d = 0; d < 7; ++d) T("l.wd." + to_string(d), p4g_labels::Weekdays[Ru()][d]);
        for (int k = 0; k < 3; ++k) T("l.stage." + to_string(k), p4g_labels::Stages[Ru()][k]);
        T("l.nav.home", L(was_battle ? "nav.12" : "nav.1"));
        I("note.on", note_left > 0); T("note.text", note_left > 0 ? note : "");
        if (note_left > 0) --note_left;
    }
    /// One line in the runtime's log whenever the reason changes (at most 200 a session).
    void Log(const std::string& why) {
        if (why == logged || log_left <= 0) return;
        logged = why; --log_left;
        if (host.log) host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("P4G: " + why + reader.Describe()).c_str());
    }
    std::string logged; int log_left = 200;
    void Unavailable(const std::string& why) {
        T("why", why); Log(why);
        const int s = reader.last_sequence;
        if ((s >= 0 && s < 3) || s == 12 || why == "unsupported game version") { loaded = false; last.clear(); }
        if (!loaded) {
            const int keep = page; page = StartPage; Common(); page = keep;
            I("live.ready", 0); I("live.paused", 0);
            T("status", why == "unsupported game version" ? (Ru() ? "Эта версия игры не поддерживается: нужна 1.0.2" : "This game version is not supported: 1.0.2 is needed")
                      : why.starts_with("only the") ? "Set the game language to English" : L("start"));
            return;
        }
        // In game, but the state is changing hands (loading, scene change): keep the last picture.
        const int was = page;
        for (const auto& o : last) {
            if (o.is_text) host.publish_text(host.userdata, o.key.c_str(), o.text.c_str());
            else host.publish_i64(host.userdata, o.key.c_str(), o.value);
        }
        page = was; Common(); I("live.paused", 1);
    }
    template<class F> void Section(const char* ready, F&& body) {
        try { body(); I(ready, 1); } catch (const std::exception& e) { I(ready, 0); T("why", e.what()); }
    }
    void Sample() {
        Snapshot v; std::string why;
        if (!reader.Sample(v, why)) { Unavailable(why); return; }
        Log("ready");
        loaded = true;
        if (v.battle && !was_battle) { before_battle = page; page = BattlePage; }
        if (!v.battle && was_battle && page == BattlePage) page = before_battle;
        if (v.dungeon && !was_dungeon && page == Home) page = MapPage;
        if (!v.dungeon && was_dungeon && page == MapPage) page = Home;
        was_battle = v.battle; was_dungeon = v.dungeon;
        member = std::clamp(member, 0, int(v.members.size()) - 1);
        persona_row = std::clamp(persona_row, 0, std::max(0, int(v.stock.size()) - 1));
        shown = v;
        last.clear(); recording = true;
        try { Publish(v); } catch (const std::exception& e) { T("why", e.what()); }
        recording = false;
    }
    void Publish(const Snapshot& v) {
        const bool ru = Ru();
        Common();
        I("live.ready", 1); I("live.paused", 0); I("live.quiet", v.quiet); T("status", "");
        const auto [month, date] = MonthDay(v.day);
        const auto today = reader.Day(v.day, v.time, true);
        const std::string two = (date < 10 ? "0" : "") + to_string(date), mm = (month < 10 ? "0" : "") + to_string(month);
        T("live.date", ru ? two + "." + mm : to_string(month) + "/" + to_string(date));
        T("live.weekday", p4g_labels::Weekdays[ru][Weekday(v.day)]); I("live.holiday", v.holiday);
        T("live.time", v.time < 6 ? p4g_labels::Times[ru][v.time] : "");
        I("live.weather", WeatherIcon(today.weather)); T("live.weather_name", p4g_labels::Weather[ru][today.weather]);
        T("live.money", Grouped(v.money) + (ru ? " иен" : " yen"));
        try { T("live.place", reader.Place()); } catch (const std::exception&) { T("live.place", ""); }
        for (size_t i = 0; i < v.members.size() && i < 8; ++i) {
            const auto p = "member." + to_string(i);
            Vitals(p, v.members[i]); I(p + ".party", int(i) < v.party); I(p + ".selected", int(i) == member);
        }
        I("member.count", int64_t(v.members.size())); I("party.count", v.party);
        const Member& m = v.members[size_t(member)];
        switch (page) {
            case Home: Section("home.ready", [&] { NextEvent(v); }); break;
            case Personas: PublishPersonas(v); break;
            case SkillsPage: Section("skill.ready", [&] { PublishSkills("skill.", m, m.persona); T("skill.persona", m.persona.id ? reader.PersonaName(m.persona.id) : ""); }); break;
            case ItemsPage: Section("item.ready", [&] { PublishItems(v); }); break;
            case EquipPage: Section("equip.ready", [&] { PublishEquip(m); }); break;
            case StatusPage: Section("stat.ready", [&] { PublishStatus(v, m); }); break;
            case LinksPage: Section("link.ready", [&] { PublishLinks(); }); break;
            case QuestsPage: Section("quest.ready", [&] { PublishQuests(); }); break;
            case CalendarPage: Section("cal.ready", [&] { PublishCalendar(v); }); break;
            case MapPage: Section("map.ready", [&] { PublishMap(); }); break;
            case BattlePage: Section("battle.ready", [&] { PublishBattle(); }); break;
            default: break;
        }
    }
    static std::string Grouped(int n) {
        auto s = to_string(n);
        for (int i = int(s.size()) - 3; i > (n < 0); i -= 3) s.insert(size_t(i), " ");
        return s;
    }
    static int DayOf(int month, int day) { return MonthStart(month) + day - 1; }
    void NextEvent(const Snapshot& v) {
        int k = 0;
        std::vector<std::pair<int, std::string>> ahead;
        for (const auto& e : reader.Events()) if (const int d = DayOf(e.month, e.day); d >= v.day && d <= v.day + 21) ahead.emplace_back(d, e.name);
        std::stable_sort(ahead.begin(), ahead.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [d, name] : ahead) {
            if (k >= 3) break;
            const auto [mo, da] = MonthDay(d);
            const auto p = "next." + to_string(k++);
            I(p + ".present", 1); T(p + ".name", name);
            T(p + ".date", Ru() ? (da < 10 ? "0" : "") + to_string(da) + "." + (mo < 10 ? "0" : "") + to_string(mo) : to_string(mo) + "/" + to_string(da));
        }
        I("next.count", k);
    }
    void PublishSkills(const std::string& prefix, const Member& m, const PersonaRow& p) {
        const auto rows = reader.Skills(m, p);
        const auto* h = Help();
        for (size_t i = 0; i < rows.size() && i < 9; ++i) {
            const auto k = prefix + to_string(i);
            const auto& s = rows[i];
            I(k + ".present", 1); T(k + ".name", s.name); I(k + ".icon", ElementIcon(s.element));
            T(k + ".cost", s.cost ? to_string(s.cost) + " " + L(s.type == 1 ? "hp" : "sp") : "");
            if (h) T(k + ".help", h->Skill(s.id));
        }
        I(prefix + "count", int64_t(std::min<size_t>(rows.size(), 9)));
    }
    void PublishPersonas(const Snapshot& v) {
        for (size_t i = 0; i < v.stock.size(); ++i) {
            const auto& p = v.stock[i];
            const auto k = "persona." + to_string(i);
            I(k + ".present", 1); T(k + ".name", reader.PersonaName(p.id)); T(k + ".lv", to_string(p.level));
            I(k + ".active", p.slot == v.equipped); I(k + ".picked", int(i) == persona_row);
        }
        T("persona.space", to_string(v.stock.size()) + " / " + to_string(v.capacity));
        if (v.stock.empty()) { I("pd.ready", 0); return; }
        Section("pd.ready", [&] {
            const auto& p = v.stock[size_t(persona_row)];
            const auto info = reader.Info(v.members[0], p);
            I("pd.id", p.id); T("pd.name", reader.PersonaName(p.id)); T("pd.arcana", reader.ArcanaName(info.arcana));
            T("pd.lv", (Ru() ? "Ур. " : "Lv ") + to_string(p.level));
            T("pd.next", info.next_exp >= 0 ? L("next_exp") + ": " + Grouped(info.next_exp) : "");
            for (int s = 0; s < 5; ++s) I("pd.stat." + to_string(s), p.stats[size_t(s)]);
            PublishAffinity("pd.aff.", info.affinity);
            PublishSkills("pd.skill.", v.members[0], p);
            T("pd.nextskill", info.next_skill ? L("next_skill") + " (" + (Ru() ? "ур. " : "Lv ") + to_string(info.next_level) + "): " + reader.SkillName(info.next_skill) : "");
            I("pd.active", p.slot == v.equipped); I("pd.can_equip", p.slot != v.equipped);
        });
    }
    void PublishAffinity(const std::string& prefix, const std::array<int, 7>& a) {
        for (int k = 0; k < 7; ++k) { I(prefix + to_string(k), AffinityIcon(a[size_t(k)])); I(prefix + to_string(k) + ".kind", a[size_t(k)] < 0 ? 6 : a[size_t(k)]); }
    }
    void PublishItems(const Snapshot& v) {
        items = reader.Items(item_tab);
        if (item_row >= int(items.size())) item_row = -1;
        const int shown_rows = std::min(int(items.size()), ItemRows);
        for (int i = 0; i < shown_rows; ++i) {
            const auto k = "item." + to_string(i);
            const auto& it = items[size_t(i)];
            I(k + ".present", 1); T(k + ".name", it.name); T(k + ".count", to_string(it.count)); I(k + ".icon", ItemIcon(it.id)); I(k + ".picked", i == item_row);
        }
        I("item.count", shown_rows); I("item.tab", item_tab); I("item.empty", items.empty());
        I("it.on", item_row >= 0);
        if (item_row < 0) return;
        const auto& it = items[size_t(item_row)];
        T("it.name", it.name); I("it.icon", ItemIcon(it.id)); T("it.count", "x " + to_string(it.count));
        if (const auto* h = Help()) T("it.help", h->Item(it.id));
        const auto info = reader.ItemInfo(it.id);
        T("it.stats", Stats(it.id, info));
        const auto heal = item_tab == 0 ? reader.HealingFor(it.id) : std::nullopt;
        I("it.usable", heal.has_value() && item_tab == 0); I("it.all", heal && heal->all); I("it.one", heal && !heal->all);
        if (heal) for (int i = 0; i < v.party && i < 4; ++i) {
            const auto& m = v.members[size_t(i)];
            const bool ok = Apply(*heal, m.hp, m.sp, m.status, m.max_hp, m.max_sp).changed;
            I("it.ok." + to_string(i), ok); I("it.off." + to_string(i), !ok); I("it.mem." + to_string(i), 1);
        }
    }
    std::string Stats(int id, const ItemRecord& r) const {
        const bool ru = Ru();
        if (id / 256 == 0 || id / 256 == 9) return (ru ? "Атака " : "Atk ") + to_string(r.attack) + "   " + (ru ? "Точность " : "Hit ") + to_string(r.hit);
        if (id / 256 == 1) return (ru ? "Защита " : "Def ") + to_string(r.defense) + "   " + (ru ? "Уклонение " : "Evade ") + to_string(r.evade);
        return {};
    }
    void PublishEquip(const Member& m) {
        const auto* h = Help();
        for (int s = 0; s < 4; ++s) {
            const auto k = "equip." + to_string(s);
            const int id = m.equip[size_t(s)];
            T(k + ".name", s == 3 && id == EmptyCostume ? (Ru() ? "По умолчанию" : "Default") : reader.ItemName(id));
            T(k + ".stats", id >= 0 && id < 2560 ? Stats(id, reader.ItemInfo(id)) : ""); I(k + ".icon", ItemIcon(id)); I(k + ".picked", s == slot);
            if (h && id != EmptyCostume) T(k + ".help", h->Item(id));
        }
        I("eqc.on", slot >= 0);
        if (slot < 0) { choices.clear(); return; }
        choices = reader.Choices(m, slot);
        choice_unit = m.id; choice_worn = m.equip[size_t(slot)];
        const int rows = std::min(int(choices.size()), ChoiceRows);
        for (int i = 0; i < rows; ++i) {
            const auto& c = choices[size_t(i)];
            const auto k = "eqc." + to_string(i);
            I(k + ".present", 1); T(k + ".name", c.name); T(k + ".stats", Stats(c.id, reader.ItemInfo(c.id)));
            I(k + ".icon", ItemIcon(c.id)); I(k + ".worn", i == 0); T(k + ".count", i ? "x " + to_string(c.count) : "");
        }
        I("eqc.count", rows);
    }
    void PublishStatus(const Snapshot& v, const Member& m) {
        T("stat.persona", m.persona.id ? reader.PersonaName(m.persona.id) : "");
        const auto bonus = reader.StatBonuses(m);
        for (int s = 0; s < 5; ++s) {
            I("stat." + to_string(s), m.persona.id ? std::clamp(m.persona.stats[size_t(s)] + bonus[size_t(s)], 0, 99) : 0);
            T("stat." + to_string(s) + ".bonus", bonus[size_t(s)] ? "+" + to_string(bonus[size_t(s)]) : "");
        }
        int next = -1;
        if (m.id == 1) next = reader.HeroNextExp(m);
        if (m.persona.id) {
            const auto info = reader.Info(m, m.persona);
            PublishAffinity("stat.aff.", info.affinity);
            T("stat.arcana", reader.ArcanaName(info.arcana));
            if (m.id != 1) next = info.next_exp;
        }
        T("stat.next", next >= 0 ? L("next_exp") + ": " + Grouped(next) : "");
        I("stat.hero", m.id == 1);
        if (m.id != 1) { PublishSkills("stat.skill.", m, m.persona); return; }
        const auto social = reader.SocialStats(v);
        for (size_t s = 0; s < social.size(); ++s) {
            const auto k = "social." + to_string(s);
            T(k + ".name", social[s].name); T(k + ".title", social[s].title); I(k + ".rank", social[s].rank);
        }
    }
    void PublishLinks() {
        const auto links = reader.Links();
        link_row = std::clamp(link_row, 0, std::max(0, int(links.size()) - 1));
        for (size_t i = 0; i < links.size(); ++i) {
            const auto& l = links[i];
            const auto k = "link." + to_string(i);
            I(k + ".present", 1); T(k + ".name", l.name); T(k + ".arcana", l.arcana_name); I(k + ".rank", l.rank); T(k + ".rank_text", to_string(l.rank));
            I(k + ".status", l.status); I(k + ".picked", int(i) == link_row);
        }
        I("link.count", int64_t(links.size())); I("link.empty", links.empty());
        I("ld.on", !links.empty());
        if (links.empty()) return;
        const auto& l = links[size_t(link_row)];
        static constexpr const char* state[2][4]{{"", "MAX", "Reversed", "Broken"}, {"", "МАКС.", "Перевёрнута", "Разорвана"}};
        T("ld.name", l.name); T("ld.arcana", l.arcana_name); I("ld.rank", l.rank); T("ld.rank_text", L("rank") + " " + to_string(l.rank));
        T("ld.status", state[Ru()][l.status]); I("ld.card", l.arcana - 1); I("ld.upright", l.status != 2); I("ld.reversed", l.status == 2);
        if (const auto* h = Help()) T("ld.help", h->Link(l.id, l.rank, l.status));
    }
    void PublishQuests() {
        const auto quests = reader.Quests();
        quest_row = std::clamp(quest_row, 0, std::max(0, int(quests.size()) - 1));
        int open = 0;
        for (size_t i = 0; i < quests.size(); ++i) {
            const auto& q = quests[i];
            const auto k = "quest." + to_string(i);
            I(k + ".present", 1); T(k + ".name", q.name); T(k + ".number", to_string(q.number)); I(k + ".done", q.done); I(k + ".new", q.fresh && !q.done);
            I(k + ".picked", int(i) == quest_row); open += !q.done;
        }
        I("quest.count", int64_t(quests.size())); I("quest.empty", quests.empty()); I("qd.on", !quests.empty());
        T("quest.header", (Ru() ? "Активных: " : "Open: ") + to_string(open) + "   " + (Ru() ? "Выполнено: " : "Done: ") + to_string(quests.size() - size_t(open)));
        if (quests.empty()) return;
        const auto& q = quests[size_t(quest_row)];
        T("qd.name", q.name); T("qd.number", (Ru() ? "\xC2\xB9 " : "No. ") + to_string(q.number)); I("qd.done", q.done);
        if (const auto* h = Help()) T("qd.help", h->Quest(q.id));
    }
    void PublishCalendar(const Snapshot& v) {
        const auto [now, date] = MonthDay(v.day);
        const int index = (now + 8) % 12; // April = 0
        month_shift = std::clamp(month_shift, -index, 11 - index);
        const int month = (now - 1 + month_shift + 12) % 12 + 1, start = MonthStart(month), length = MonthLength(month), lead = Weekday(start);
        const auto events = reader.Events();
        T("cal.title", std::string(p4g_labels::Months[Ru()][month - 1]) + " " + (month >= 4 ? "2011" : "2012"));
        I("cal.back", index + month_shift > 0); I("cal.forward", index + month_shift < 11);
        if (day_pick >= 0 && (day_pick < lead || day_pick >= lead + length)) day_pick = -1;
        const int picked = day_pick >= 0 ? day_pick : month == now ? lead + date - 1 : -1;
        std::string detail;
        for (int c = lead; c < lead + length && c < 42; ++c) {
            const int day = start + c - lead;
            const auto k = "cal." + to_string(c);
            const auto info = reader.Day(day, 3, day == v.day);
            I(k + ".present", 1); T(k + ".text", to_string(c - lead + 1)); I(k + ".today", day == v.day); I(k + ".holiday", info.holiday); I(k + ".past", day < v.day);
            I(k + ".picked", c == picked);
            // The forecast the TV gives covers a few days; later weather stays hidden.
            if (day >= v.day && day <= v.day + 5) I(k + ".weather", WeatherIcon(info.weather));
            std::string names;
            for (const auto& e : events) if (e.month == month && e.day == c - lead + 1) names += (names.empty() ? "" : "; ") + e.name;
            I(k + ".event", !names.empty());
            if (c == picked) detail = names;
        }
        if (picked >= 0) {
            const int d = picked - lead + 1, day = start + d - 1;
            T("cal.day", to_string(d) + " " + (Ru() ? std::array{"января", "февраля", "марта", "апреля", "мая", "июня", "июля", "августа", "сентября", "октября", "ноября", "декабря"}[size_t(month - 1)]
                                                    : p4g_labels::Months[0][month - 1]) + ", " + p4g_labels::Weekdays[Ru()][Weekday(day)] +
                         (day >= v.day && day <= v.day + 5 ? std::string(", ") + p4g_labels::Weather[Ru()][reader.Day(day, 3, day == v.day).weather] : ""));
        }
        T("cal.detail", detail);
    }
    void PublishMap() {
        const auto m = reader.Map();
        {
            std::scoped_lock guard{map_lock};
            if (!map_gen || !p4g_map::SamePicture(m, map_floor)) ++map_gen;
            map_floor = m;
        }
        const auto k = p4g_map::Leader(m);
        T("map.key", "module:p4g:map/" + to_string(map_gen));
        I("map.px", k.x); I("map.py", k.y); I("map.rot", k.degrees);
        auto place = [&](const std::string& p, const FloorMap::Icon& icon) { const auto q = p4g_map::Place(m, icon.x, icon.z); I(p + ".on", 1); I(p + ".x", q.x); I(p + ".y", q.y); };
        for (size_t i = 0; i < m.chests.size() && i < 8; ++i) place("map.chest." + to_string(i), m.chests[i]);
        for (size_t i = 0; i < m.shadows.size() && i < 15; ++i) place("map.shadow." + to_string(i), m.shadows[i]);
        I("map.chests", int64_t(m.chests.size())); I("map.shadows", int64_t(m.shadows.size()));
    }
    void PublishBattle() {
        const auto enemies = reader.Enemies();
        size_t i = 0;
        for (const auto& e : enemies) {
            if (i >= 5) break;
            const auto k = "en." + to_string(i++);
            I(k + ".present", 1); T(k + ".name", e.name.empty() ? "#" + to_string(e.id) : e.name);
            T(k + ".info", (Ru() ? "Ур. " : "Lv ") + (e.secret ? "?" : to_string(e.level)) + (e.arcana.empty() ? "" : "   " + e.arcana));
            I(k + ".hp", e.hidden ? 1 : e.hp); I(k + ".max_hp", e.hidden ? 1 : e.max_hp); T(k + ".hp_text", e.hidden || e.secret ? "???" : to_string(e.hp) + " / " + to_string(e.max_hp));
            T(k + ".ailment", Ailments(e.status)); PublishStages(k, e.buffs); PublishAffinity(k + ".aff.", e.affinity);
        }
        I("en.count", int64_t(i)); I("en.empty", i == 0);
    }
};

EdenDsmodBool Bool(bool v) { return v ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE; }
// A repacked game may report no build ID; the code fingerprints decide in the end.
bool NoBuild(const char* s) { return *s && std::string_view(s).find_first_not_of('0') == std::string_view::npos; }
EdenDsmodBool Supports(const char* s) { return Bool(s && (!std::strcmp(s, Build) || NoBuild(s))); }
void* Create(const EdenDsmodHostApi* h, const char*) {
    if (!h || h->title_id != Title || !h->read_memory || !h->is_mapped || !h->publish_i64 || !h->publish_text) return nullptr;
    try { return new Module(*h); } catch (...) { return nullptr; }
}
void Destroy(void* p) { delete static_cast<Module*>(p); }
void Sample(void* p, const EdenDsmodHostApi* h) {
    if (!p || !h) return;
    auto* m = static_cast<Module*>(p);
    try { m->host = *h; m->reader.UpdateHost(*h); m->Sample(); }
    catch (...) { m->recording = false; try { m->I("live.ready", 0); } catch (...) {} }
}
void Tick(void*, const EdenDsmodHostApi*) {}
void Configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool OnAction(void* p, const char* action, int64_t arg) {
    try { return Bool(p && action && static_cast<Module*>(p)->Action(action, arg)); } catch (...) { return EDEN_DSMOD_FALSE; }
}
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* h, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try {
        if (!p || !h || !key || !sink) return EDEN_DSMOD_FALSE;
        auto* m = static_cast<Module*>(p);
        const std::string_view k{key};
        if (k == "module:p4g_font") {
            p4g_font::Result font;
            if (!p4g_font::Load(*h, font)) return EDEN_DSMOD_FALSE;
            m->font_russian = font.russian;
            sink(receiver, font.atlas.width, font.atlas.height, font.atlas.rgba.data(), font.atlas.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        p4g_art::Image image;
        if (k.starts_with("module:p4g:map/")) {
            std::scoped_lock guard{m->map_lock};
            if (!m->map_gen || k != "module:p4g:map/" + to_string(m->map_gen)) return EDEN_DSMOD_FALSE;
            image = p4g_map::Render(m->map_floor);
        } else if (!m->art.Load(*h, k, image)) return EDEN_DSMOD_FALSE;
        sink(receiver, image.w, image.h, image.rgba.data(), image.rgba.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) { return EDEN_DSMOD_FALSE; }
}
// The package's `font` file (magic "P4GFONT") stands for the metrics of the romfs font.
EdenDsmodBool DecodeFont(void* p, const uint8_t* bytes, size_t size, void* receiver, EdenDsmodFontSink sink) {
    try {
        if (!p || !sink || !bytes || size < 7 || std::memcmp(bytes, "P4GFONT", 7)) return EDEN_DSMOD_FALSE;
        auto* m = static_cast<Module*>(p);
        p4g_font::Result font;
        if (!p4g_font::Load(m->file_host, font)) return EDEN_DSMOD_FALSE;
        m->font_russian = font.russian;
        std::vector<EdenDsmodFontGlyph> glyphs(font.atlas.glyphs.size());
        for (size_t i = 0; i < glyphs.size(); ++i) { const auto& g = font.atlas.glyphs[i]; glyphs[i] = {g.x, g.y, g.w, g.h, g.bearing_x, g.bearing_y, g.advance}; }
        sink(receiver, font.atlas.line_height, p4g_font::First, glyphs.data(), uint32_t(glyphs.size()));
        return EDEN_DSMOD_TRUE;
    } catch (...) { return EDEN_DSMOD_FALSE; }
}
const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, Title, "Persona 4 Golden live companion",
    EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN | EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ, &Supports, &Create, &Destroy, &Sample, &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, &Configure, &OnAction, &LoadImage};
const EdenDsmodFontExtensions FontExtensions{EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH, &DecodeFont};
}
#define EXPORT extern "C" __attribute__((visibility("default")))
EXPORT const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t version, uint64_t hash) { return version == EDEN_DSMOD_MODULE_ABI_VERSION && hash == EDEN_DSMOD_MODULE_ABI_HASH ? &Api : nullptr; }
EXPORT const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t version, uint64_t hash) { return version == EDEN_DSMOD_EXT_VERSION && hash == EDEN_DSMOD_EXT_HASH ? &Extensions : nullptr; }
EXPORT const EdenDsmodFontExtensions* eden_dsmod_get_font_extensions(uint32_t version, uint64_t hash) { return version == EDEN_DSMOD_FONT_EXT_VERSION && hash == EDEN_DSMOD_FONT_EXT_HASH ? &FontExtensions : nullptr; }
