// SPDX-License-Identifier: GPL-3.0-or-later
// Desktop test, no game data: the quests in progress, the tracked quest's objectives and the
// villagers, read from a made-up game memory laid out as 1.25.3 lays it out, with made-up quest
// and villager text in made-up game files (ddv_test_files.h).
#include "ddv_reader.h"
#include "ddv_test_files.h"
#include "ddv_text.h"
#include "ddv_world.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {
using u64 = std::uint64_t;
std::map<u64, std::vector<std::uint8_t>> mem;
std::map<std::string, double> nums;
std::map<std::string, std::string> texts;
int failures = 0;
u64 next_block = 0x5000000000;

std::vector<std::uint8_t>* Block(u64 at, std::size_t n, u64& o) {
    auto it = mem.upper_bound(at);
    if (it == mem.begin())
        return nullptr;
    --it;
    if (at + n > it->first + it->second.size())
        return nullptr;
    o = at - it->first;
    return &it->second;
}
EdenDsmodBool Mapped(void*, u64 at, u64 n) {
    u64 o;
    return Block(at, n, o) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}
EdenDsmodBool ReadM(void*, u64 at, void* out, std::size_t n) {
    u64 o;
    auto* v = Block(at, n, o);
    if (!v)
        return EDEN_DSMOD_FALSE;
    std::memcpy(out, v->data() + o, n);
    return EDEN_DSMOD_TRUE;
}
void PubI(void*, const char* k, std::int64_t v) {
    nums[k] = static_cast<double>(v);
}
void PubF(void*, const char* k, double v) {
    if (std::isfinite(v))
        nums[k] = v;
}
void PubT(void*, const char* k, const char* v) {
    texts[k] = v;
}
template <class T> void Put(u64 at, T v) {
    u64 o;
    auto* b = Block(at, sizeof v, o);
    if (!b) {
        std::printf("bad put %llx\n", static_cast<unsigned long long>(at));
        std::abort();
    }
    std::memcpy(b->data() + o, &v, sizeof v);
}
void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}
bool Near(double a, double b, double e = 0.01) {
    return std::abs(a - b) <= e;
}
void Fresh() {
    nums.clear(), texts.clear();
}

u64 Alloc(std::size_t n) {
    const u64 at = next_block;
    next_block += (n + 0xfff) & ~u64{0xfff};
    next_block += 0x1000; // a gap, so a read past the end fails
    mem[at] = std::vector<std::uint8_t>(n);
    return at;
}
std::map<std::string, u64> klasses;
u64 Klass(const std::string& name) {
    const auto it = klasses.find(name);
    if (it != klasses.end())
        return it->second;
    const u64 k = Alloc(0x100), s = Alloc(name.size() + 1);
    std::memcpy(mem[s].data(), name.c_str(), name.size() + 1);
    Put(k + ddv::off::ClassName, s);
    return klasses[name] = k;
}
u64 Obj(const std::string& klass, std::size_t size) {
    const u64 o = Alloc(size);
    Put(o, Klass(klass));
    return o;
}
u64 Str(const std::u16string& s) {
    const u64 o = Obj("String", 0x14 + 2 * s.size() + 2);
    Put(o + 0x10, static_cast<std::int32_t>(s.size()));
    std::memcpy(mem[o].data() + 0x14, s.data(), 2 * s.size());
    return o;
}
u64 Array(const std::vector<u64>& items) {
    const u64 a = Obj("Object[]", 0x20 + 8 * items.size() + 8);
    Put(a + 0x18, static_cast<std::int64_t>(items.size()));
    for (std::size_t i = 0; i < items.size(); ++i)
        Put(a + 0x20 + 8 * i, items[i]);
    return a;
}
u64 List(const std::vector<u64>& items) { // System.Collections.Generic.List<T>
    const u64 l = Obj("List`1", 0x28);
    Put(l + 0x10, Array(items));
    Put(l + 0x18, static_cast<std::int32_t>(items.size()));
    return l;
}
u64 Repeated(const std::vector<u64>& items) { // Google.Protobuf RepeatedField<T>: its List<T> at 0x10
    const u64 r = Obj("RepeatedField`1", 0x18);
    Put(r + 0x10, List(items));
    return r;
}

// Made-up game files: two quests, three villagers, one quest step.
constexpr std::int32_t QuestOne = 2070000001, QuestTwo = 2070000002, Bookkeeping = 2070000003;
constexpr std::int32_t Pat = 10000001, Sam = 10000002, Nobody = 10000003, Placeholder = 10000004;
const char* const StepKey = "Story/Quest_One.Story!Quest_One_Group01_Step01_Talk01_StepDescription";
ce_unity::RangeReader MadeUpFiles() {
    using namespace ddv_test;
    const auto zip = Zip({{"Character.locbin", LocTable({{"Made!Pat_DisplayName", "Pat Example"},
                                                          {"Made!Sam_DisplayName", "Sam Sample"},
                                                          {"Made!Ph_DisplayName", "{placeholder}"}})},
                          {"Story/Quest_One.locbin",
                           LocTable({{"Story!Quest_One_DisplayName", "A Made-Up Quest"},
                                     {"Story!Quest_One_Group01_Step01_Talk01_StepDescription",
                                      "Talk to {TargetNPC} about the <Lore>odd</Lore> thing you found."}})},
                          {"Story/Quest_Two.locbin", LocTable({{"Story!Quest_Two_DisplayName", "Caf\xC3\xA9 Days"}})}},
                         true);
    return Files({{std::string{ddv::LocZipPath}, zip},
                  {std::string{ddv::MissionList},
                   ItemList({{QuestOne, "Story!Quest_One", "Story/Quest_One.Story!Quest_One_DisplayName"},
                             {QuestTwo, "Story!Quest_Two", "Story/Quest_Two.Story!Quest_Two_DisplayName"},
                             {Bookkeeping, "Story!Ledger", ""}})},
                  {std::string{ddv::CharacterList},
                   ItemList({{Pat, "Made!Pat", "Character.Made!Pat_DisplayName"},
                             {Sam, "Made!Sam", "Character.Made!Sam_DisplayName"},
                             {Nobody, "Made!Nobody", ""},
                             {Placeholder, "Made!Ph", "Character.Made!Ph_DisplayName"}})}});
}
} // namespace

int main() {
    using namespace ddv;
    using namespace std::chrono_literals;
    const u64 main_base = 0x7a00000000;
    mem[main_base] = std::vector<std::uint8_t>(0xC000000);
    EdenDsmodHostApi h{};
    h.main_base = main_base;
    h.is_mapped = Mapped;
    h.read_memory = ReadM;
    h.publish_i64 = PubI;
    h.publish_f64 = PubF;
    h.publish_text = PubT;

    // --- the game's own on-screen text (UTF-16) as the bottom screen's font can draw it
    Check(GameText(u"Talk to Pat\u2019s friend \u2014 <color=#ff0>now</color>") == "Talk to Pat's friend - now",
          "curly quote, dash and tags");
    Check(GameText(u"Caf\u00e9 time!") == "Caf\xC3\xA9 time!", "Latin-1 kept as UTF-8");
    Check(GameText(u"Tea \u2615 time") == "Tea time", "glyphs the font lacks are dropped");
    Check(GameText(u"Two\nlines") == "Two lines", "a line break becomes a space");

    // --- the system root
    const u64 table = Alloc(8 * 21000);
    Put(main_base + off::TypeInfoTableVar, table);
    const u64 sys_klass = Klass("SystemRoot"), sys_statics = Alloc(0x100);
    Put(sys_klass + off::ClassStatics, sys_statics);
    Put(main_base + off::SystemRootClassVar, sys_klass);
    const u64 root = Obj("SystemRoot", 0x120);
    Put(sys_statics, root);
    Check(SystemRootInstance(h) == root, "the system root");

    // --- the quest list: SystemRoot._client -> MetaClient -> profile -> world_ -> missionSlots_
    const u64 client = Obj("Client", 0x70), meta = Obj("Client", 0x160), profile = Obj("Profile", 0xa0),
              world = Obj("ProfileWorld", 0xb0);
    Put(root + off::RootClient, client);
    Put(client + off::ClientMeta, meta);
    Put(meta + off::MetaProfile, profile);
    Put(profile + off::ProfileWorld, world);
    auto sub_step = [&](const std::u16string& key, std::int32_t status, std::int32_t npc, bool on_sub_step = false) {
        // 1.25.3 keeps the step text's key on the objective's data and leaves the sub-step's own
        // description empty; older data kept it on the sub-step
        const u64 data = Obj("MissionSubStepData", 0x70), objective = Obj("MissionObjective", 0xe0),
                  odata = Obj("MissionObjectiveData", 0x50), sub = Obj("MissionSubStep", 0x50);
        Put(data + off::SubStepDataDescription, Str(on_sub_step ? key : u""));
        Put(odata + off::ObjectiveDataDescription, Str(on_sub_step ? u"" : key));
        Put(objective + off::ObjectiveData, odata);
        Put(objective + off::ObjectiveStatus, status);
        Put(objective + off::ObjectiveTargetCharacter, npc);
        Put(sub + off::SubStepObjectives, Repeated({objective}));
        Put(sub + off::SubStepData, data);
        return sub;
    };
    auto slot = [&](std::int32_t id, std::int32_t state, std::int32_t klass, std::int32_t step_index,
                    std::vector<u64> subs) {
        const u64 s = Obj("MissionSlot", 0xb8), st = Obj("MissionStep", 0x50);
        Put(st + off::StepSubSteps, Repeated(subs));
        Put(st + off::StepIndex, step_index);
        Put(s + off::SlotMissionId, id);
        Put(s + off::SlotStepIndex, step_index);
        Put(s + off::SlotSteps, Repeated({st}));
        Put(s + off::SlotClass, klass);
        Put(s + off::SlotState, state);
        return s;
    };
    const std::u16string key16(StepKey, StepKey + std::strlen(StepKey));
    const u64 quest_one = slot(QuestOne, 2, 0, 0, {sub_step(key16, 3, Sam), sub_step(key16, 1, Pat)});
    const u64 done = slot(2070000009, 3, 1, 0, {});
    const u64 quest_two = slot(QuestTwo, 2, 1, 0, {});
    const u64 ledger = slot(Bookkeeping, 2, 1, 0, {sub_step(u"Story/Ledger.Story!Ledger_StepDescription", 1, 0, true)});
    // MapField<int, MissionQueue>: its LinkedList of KeyValuePair nodes, circular
    const u64 map = Obj("MapField`2", 0x20), linked = Obj("LinkedList`1", 0x30);
    const u64 q1 = Obj("MissionQueue", 0x20), q2 = Obj("MissionQueue", 0x20);
    Put(q1 + off::QueueSlots, Repeated({done, quest_one}));
    Put(q2 + off::QueueSlots, Repeated({quest_two, ledger}));
    const u64 n1 = Obj("LinkedListNode`1", 0x38), n2 = Obj("LinkedListNode`1", 0x38);
    Put(n1 + off::NodeNext, n2);
    Put(n2 + off::NodeNext, n1);
    Put(n1 + off::NodeValue, q1);
    Put(n2 + off::NodeValue, q2);
    Put(linked + off::LinkedHead, n1);
    Put(linked + off::LinkedCount, std::int32_t{2});
    Put(map + off::MapFieldList, linked);
    Put(world + off::WorldMissionSlots, map);

    std::vector<Quest> quests;
    Check(ReadQuests(h, root, quests), "reads the quest list");
    Check(quests.size() == 3, "only quests in progress");
    if (quests.size() == 3) {
        Check(quests[0].mission == QuestOne && quests[1].mission == QuestTwo && quests[2].mission == Bookkeeping,
              "save order kept");
        Check(quests[0].step_key == StepKey && quests[0].villager == Pat,
              "next step: the first one not done, its text key and its villager");
        Check(quests[1].step_key.empty() && quests[1].villager == 0, "no steps yet: no key");
        Check(quests[2].step_key == "Story/Ledger.Story!Ledger_StepDescription", "a key kept on the sub-step");
    }

    // --- the tracked quest: BaseUiRoot.Instance -> _menuStack -> _stack -> HudMenu -> _questTracker
    const u64 ui_klass = Klass("BaseUiRoot"), ui_statics = Alloc(0x100);
    Put(ui_klass + off::ClassStatics, ui_statics);
    Put(table + off::BaseUiRootTypeIndex * 8, ui_klass);
    const u64 ui = Obj("UiRoot", 0x420), stack = Obj("MenuStack", 0x58), hud = Obj("HudMenu", 0x200),
              other = Obj("InventoryMenu", 0x200), tracker = Obj("HudQuestTracker", 0x1a0);
    Put(ui_statics, ui);
    Put(ui + off::UiMenuStack, stack);
    Put(stack + off::MenuStackList, List({hud, other}));
    Put(hud + off::HudQuestTracker, tracker);
    Put(tracker + off::TrackerSlot, quest_one);
    auto info = [&](const std::u16string& text, bool completed, bool amount, float cur, float target, u64 objective) {
        const u64 d = Obj("DescriptionInfo", 0x40);
        Put(d + off::InfoDescription, Str(text));
        Put(d + off::InfoCompleted, static_cast<std::uint8_t>(completed));
        Put(d + off::InfoObjective, objective);
        if (amount) {
            Put(d + off::InfoCurrent, std::uint8_t{1});
            Put(d + off::InfoCurrent + 4, cur);
            Put(d + off::InfoTarget, std::uint8_t{1});
            Put(d + off::InfoTarget + 4, target);
        }
        return d;
    };
    const u64 talk = Obj("MissionObjective", 0xe0);
    Put(talk + off::ObjectiveTargetCharacter, Pat);
    Put(tracker + off::TrackerObjectives, List({info(u"Talk to Pat about the odd thing.", false, false, 0, 0, talk),
                                                info(u"Collect <ActivityItem>Wood</ActivityItem>", false, true, 2, 5, 0),
                                                info(u"Find the thing", true, false, 0, 0, 0)}));
    Tracked tr;
    Check(ReadTracked(h, tr), "reads the tracked quest");
    Check(tr.mission == QuestOne, "tracked quest id");
    Check(tr.objectives.size() == 3, "three objectives");
    if (tr.objectives.size() == 3) {
        Check(tr.objectives[0].text == "Talk to Pat about the odd thing." && !tr.objectives[0].done, "objective text");
        Check(tr.objectives[0].villager == Pat, "the villager it sends you to");
        Check(tr.objectives[1].text == "Collect Wood" && tr.objectives[1].has_amount && Near(tr.objectives[1].cur, 2) &&
                  Near(tr.objectives[1].target, 5),
              "count");
        Check(tr.objectives[2].done, "done objective");
    }

    // --- villagers: SystemRoot._systems (Dictionary<Type, System>) -> CharacterManager -> charactersInScene
    const u64 dict = Obj("Dictionary`2", 0x50), entries = Obj("Entry[]", 0x20 + 24 * 3);
    Put(entries + 0x18, std::int64_t{3});
    const u64 other_sys = Obj("WeatherManager", 0x40), chars = Obj("CharacterManager", 0x180);
    Put(entries + 0x20 + 0 * 24 + 16, other_sys);
    Put(entries + 0x20 + 1 * 24 + 0, std::int32_t{-1}); // a removed entry: never read
    Put(entries + 0x20 + 2 * 24 + 16, chars);
    Put(dict + off::DictEntries, entries);
    Put(dict + off::DictCount, std::int32_t{3});
    Put(root + off::RootSystems, dict);
    // a villager: CharacterInstance -> Data (item id) and _character -> <transform> -> the transform table
    const u64 hier = Alloc(0x40), local = Alloc(off::LocalStride * 4), parents = Alloc(16);
    Put(hier + off::HierarchyLocal, local);
    Put(hier + off::HierarchyParents, parents);
    const float scene_t[12]{0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0};
    const float pat_t[12]{-10.6f, 9.0f, 33.0968f, 0, 0, 0, 0, 1, 1, 1, 1, 0};
    std::memcpy(mem[local].data(), scene_t, sizeof scene_t);
    std::memcpy(mem[local].data() + 1 * off::LocalStride, pat_t, sizeof pat_t);
    Put(parents, std::int32_t{-1});
    Put(parents + 4, std::int32_t{0});
    auto villager = [&](std::int32_t id, bool loaded) {
        const u64 inst = Obj("CharacterInstance", 0x90), data = Obj("CharacterItemData", 0x40);
        Put(data + off::ItemId, id);
        Put(inst + off::InstanceData, data);
        if (loaded) {
            const u64 ch = Obj("Character", 0x360), t = Obj("Transform", 0x20), native = Alloc(0x40);
            Put(inst + off::InstanceCharacter, ch);
            Put(ch + off::CharacterTransform, t);
            Put(t + off::ObjectNative, native);
            Put(native + off::TransformHierarchy, hier);
            Put(native + off::TransformIndex, std::int32_t{1});
        }
        return inst;
    };
    // HashSet<CharacterInstance>: slots {hashCode, next, value}; a negative hashCode is a free slot
    const u64 set = Obj("HashSet`1", 0x40), slots = Obj("Slot[]", 0x20 + 16 * 3);
    Put(slots + 0x18, std::int64_t{3});
    Put(slots + 0x20 + 0 * 16, std::int32_t{5});
    Put(slots + 0x20 + 0 * 16 + 8, villager(Pat, true));
    Put(slots + 0x20 + 1 * 16, std::int32_t{-1});
    Put(slots + 0x20 + 1 * 16 + 8, villager(Sam, true));
    Put(slots + 0x20 + 2 * 16, std::int32_t{7});
    Put(slots + 0x20 + 2 * 16 + 8, villager(Nobody, false));
    Put(set + off::SetSlots, slots);
    Put(set + off::SetLastIndex, std::int32_t{3});
    Put(chars + off::CharsInScene, set);
    std::vector<Villager> vs;
    Check(ReadVillagers(h, root, vs), "reads the villagers");
    Check(vs.size() == 1 && vs[0].id == Pat && Near(vs[0].x, -10.6) && Near(vs[0].z, 33.0968),
          "only loaded villagers in live slots, at their place");
    double tx = 0, ty = 0, tz = 0;
    Check(!TransformPosition(h, 0, tx, ty, tz), "no transform");

    // --- published for the bottom screen. The player stands in the valley (one scene), at Pat's spot.
    const u64 avatar = Obj("PlayerAvatar", 0x260), scenes = Obj("SceneStack", 0x50), at = Obj("Transform", 0x20),
              at_native = Alloc(0x40);
    Put(root + off::RootAvatar, avatar);
    Put(avatar + off::AvatarTransform, at);
    Put(at + off::ObjectNative, at_native);
    Put(at_native + off::TransformHierarchy, hier);
    Put(at_native + off::TransformIndex, std::int32_t{1});
    Put(root + off::RootSceneStack, scenes);
    Put(scenes + off::SceneStackList, List({root}));
    // Sam stands next to Pat and comes after Pat in the game's set, and a villager whose name is a
    // placeholder too: Pat (ringed) must be published last so Pat's pin draws on top
    const u64 slots2 = Obj("Slot[]", 0x20 + 16 * 3);
    Put(slots2 + 0x18, std::int64_t{3});
    Put(slots2 + 0x20 + 0 * 16, std::int32_t{5});
    Put(slots2 + 0x20 + 0 * 16 + 8, villager(Pat, true));
    Put(slots2 + 0x20 + 1 * 16, std::int32_t{9});
    Put(slots2 + 0x20 + 1 * 16 + 8, villager(Sam, true));
    Put(slots2 + 0x20 + 2 * 16, std::int32_t{11});
    Put(slots2 + 0x20 + 2 * 16 + 8, villager(Placeholder, true));
    Put(set + off::SetSlots, slots2);
    Put(set + off::SetLastIndex, std::int32_t{3});

    {
        // Text not read yet: the map and the quest card (the game's own HUD text) already work;
        // quest names, the quest list and the villagers' pins wait for the text.
        Text text{MadeUpFiles()};
        Reader r{nullptr, &text};
        r.Sample(h);
        Check(nums["map.on"] == 1, "map on");
        Check(nums["q.on"] == 1 && nums["q.some"] == 1 && nums["q.n"] == 3 && texts["q.name"].empty(),
              "quest card before the text: objectives, no name yet");
        Check(nums["ql.n"] == 0 && nums["v.n"] == 0, "no rows or pins before the text");
        text.Start();
        Check(text.WaitIdle(5s), "text read");
        std::this_thread::sleep_for(1100ms);
        Fresh();
        r.Sample(h);
        Check(texts["q.name"] == "A Made-Up Quest", "quest card: the tracked quest's name, from the game's files");
        Check(texts["q.t0"] == "Talk to Pat about the odd thing." && texts["q.t1"] == "Collect Wood",
              "quest card: objectives");
        Check(texts["q.a0"].empty() && texts["q.a1"] == "2/5", "quest card: counts");
        Check(nums["q.open0"] == 1 && nums["q.done0"] == 0 && nums["q.done2"] == 1 && nums["q.open2"] == 0,
              "quest card: ticks");
        Check(nums["ql.n"] == 2 && texts["ql.name0"] == "A Made-Up Quest" && nums["ql.tracked0"] == 1 &&
                  texts["ql.name1"] == "Caf\xC3\xA9 Days" && nums["ql.tracked1"] == 0,
              "quest list: tracked first, nameless bookkeeping left out");
        Check(texts["ql.next0"] == "Talk to Pat Example about the odd thing you found.",
              "quest list: next step, cleaned, villager filled in");
        Check(texts["ql.next1"].empty(), "quest list: no next step");
        Check(nums["v.n"] == 2 && texts["v0.pic"] == "module:ddv:pin/10000002" &&
                  texts["v1.pic"] == "module:ddv:pin/10000001",
              "pins for named villagers; the ringed one last; no placeholder names");
        Check(Near(nums["v1.x"], nums["map.me_x"]) && Near(nums["v1.y"], nums["map.me_y"]),
              "a pin at the villager's map spot");
        Check(nums.count("t.x") && Near(nums["t.x"], nums["v1.x"]) && Near(nums["t.y"], nums["v1.y"]),
              "ring on the villager the quest sends you to");
        Check(nums["t.on"] == 1 && texts["t.pic"] == "file:img/ring.png", "ring shown, with its picture");
        // every tick sends the last reading again (the host clears the snapshot)
        Fresh();
        r.Sample(h);
        Check(nums["q.on"] == 1 && nums["ql.n"] == 2 && nums["v.n"] == 2 && texts["q.t1"] == "Collect Wood",
              "republished");
        // the objective that names Pat is done: no ring
        Put(tracker + off::TrackerObjectives, List({info(u"Talk to Pat.", true, false, 0, 0, talk)}));
        std::this_thread::sleep_for(600ms);
        Fresh();
        r.Sample(h);
        Check(nums.count("t.x") == 0 && nums.count("t.on") && nums["t.on"] == 0, "no ring once that objective is done");
        // indoors: villagers' own coordinates are another scene's, so no pins
        Put(scenes + off::SceneStackList, List({root, root}));
        std::this_thread::sleep_for(600ms);
        Fresh();
        r.Sample(h);
        Check(nums.count("v.n") && nums["v.n"] == 0 && nums.count("v0.x") == 0, "no villager pins indoors");
        Check(nums["q.on"] == 1, "the quest card stays indoors");
        // no HUD (title screen): no card
        Put(stack + off::MenuStackList, List({other}));
        std::this_thread::sleep_for(600ms);
        Fresh();
        r.Sample(h);
        Check(nums["q.on"] == 0 && nums["q.none"] == 0 && nums["q.some"] == 0, "no HUD, no quest card");
        // the HUD with nothing tracked
        Put(tracker + off::TrackerSlot, std::uint64_t{0});
        Put(tracker + off::TrackerObjectives, List({}));
        Put(stack + off::MenuStackList, List({hud}));
        std::this_thread::sleep_for(600ms);
        Fresh();
        r.Sample(h);
        Check(nums["q.on"] == 1 && nums["q.none"] == 1 && nums["q.some"] == 0 && nums["q.n"] == 0, "nothing tracked");
    }
    {
        // No text at all (files missing): the HUD's own lines still show, and nothing else waits.
        Put(scenes + off::SceneStackList, List({root}));
        Put(tracker + off::TrackerSlot, quest_one);
        Put(tracker + off::TrackerObjectives, List({info(u"Talk to Pat.", false, false, 0, 0, talk)}));
        Text text{ddv_test::Files({})};
        text.Start();
        Check(text.WaitIdle(5s) && text.state() == Text::State::Failed, "no files: no text");
        Reader r{nullptr, &text};
        Fresh();
        r.Sample(h);
        Check(nums["map.on"] == 1 && nums["q.on"] == 1 && texts["q.t0"] == "Talk to Pat." && texts["q.name"].empty(),
              "no text: map and HUD lines");
        Check(nums["ql.n"] == 0 && nums["v.n"] == 0 && nums["t.on"] == 0, "no text: no rows, pins or ring");
        Reader none; // no text reader at all (as 1.0.0)
        Fresh();
        none.Sample(h);
        Check(nums["map.on"] == 1 && nums["q.on"] == 1 && nums["ql.n"] == 0, "no text reader");
    }

    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
