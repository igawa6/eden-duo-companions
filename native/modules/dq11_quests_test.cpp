// Host test for dq11_quests: made-up texts and states.
#include "dq11_quests.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <set>

using namespace dq11;

namespace {
u32 Put(std::vector<u8>& t, const std::string& s) { // an FString of single bytes
    const u32 at = static_cast<u32>(t.size());
    const std::int32_t n = static_cast<std::int32_t>(s.size()) + 1;
    t.resize(at + 4), std::memcpy(t.data() + at, &n, 4);
    t.insert(t.end(), s.begin(), s.end()), t.push_back(0);
    return at;
}
u32 Put(std::vector<u8>& t, const std::u16string& s) { // and of double ones
    const u32 at = static_cast<u32>(t.size());
    const std::int32_t n = -static_cast<std::int32_t>(s.size()) - 1;
    t.resize(at + 4), std::memcpy(t.data() + at, &n, 4);
    for (const char16_t c : s) t.push_back(static_cast<u8>(c & 255)), t.push_back(static_cast<u8>(c >> 8));
    t.push_back(0), t.push_back(0);
    return at;
}
} // namespace

int main() {
    std::vector<u8> t;
    const u32 plain = Put(t, "one\r\n<color_yellow>two, <pc>!"), wide = Put(t, u"caf\u00e9 \u2013 <pc>"), lng = Put(t, std::string(400, 'a')), bad = Put(t, "a\x01"), open = Put(t, "a<b");
    assert(QuestText(t, plain, "Hero") == "one two, Hero!");
    assert(QuestText(t, wide, "Hero") == "caf\xC3\xA9 \xE2\x80\x93 Hero");
    assert(QuestText(t, lng, "").size() == 400);
    assert(QuestText(t, bad, "").empty() && QuestText(t, open, "") == "a");
    assert(QuestText(t, static_cast<u32>(t.size()), "").empty() && QuestText(t, 0xFFFFFFFF, "").empty() && QuestText({}, 0, "").empty());
    const std::vector<u8> cut(t.begin(), t.begin() + 10);
    assert(QuestText(cut, 0, "").empty()); // longer than the file
    assert(QuestAbout(t, -1, kQuestOpen, "").empty() && QuestAbout(t, 60, kQuestOpen, "").empty());

    std::vector<int> states(std::size(kQuests), kQuestUnknown);
    std::vector<bool> known(states.size(), true);
    states[1] = kQuestDone, states[2] = kQuestAccepted, states[3] = kQuestOpen, states[4] = kQuestAchieved, states[5] = 5, states[6] = kQuestOpen;
    known[6] = false;
    assert((ListQuests(states, kUnderWay, known) == std::vector<int>{4, 2, 5}));
    assert((ListQuests(states, kAvailable, known) == std::vector<int>{3}));
    assert((ListQuests(states, kFinished, known) == std::vector<int>{1}));
    assert(ListQuests({}, kFinished, known).empty() && ListQuests(states, kAvailable, {}).empty());
    assert(!QuestPaysShown(kQuestUnknown) && !QuestPaysShown(kQuestOpen) && QuestPaysShown(kQuestAccepted) && QuestPaysShown(5) && QuestPaysShown(kQuestAchieved) && QuestPaysShown(kQuestDone));
    assert(!std::strcmp(QuestStateName(5), "Accepted") && !std::strcmp(QuestStateName(kQuestDone), "Finished") && !*QuestStateName(kQuestUnknown));

    // the table: texts inside the file, each quest pays something, and its giver is marked on a map of the area
    std::set<std::string> no_map;
    for (std::size_t i = 0; i < std::size(kQuestInfo); ++i) {
        const auto& q = kQuestInfo[i];
        for (const u32 at : q.text_at) assert(at > kQuests[i].name_at && at + 4 < kQuestText.raw);
        assert((q.pays[0].item >= 0) != (q.words_at != 0) && q.words_at + 4 < kQuestText.raw);
        for (const auto& p : q.pays) assert(p.item == -1 || (p.item < static_cast<int>(std::size(kItems)) && p.count > 0));
        assert(q.area >= 0 && q.area < static_cast<int>(std::size(kAreas)));
        std::vector<int> maps;
        for (int r = 0; r < static_cast<int>(std::size(kRows)); ++r)
            if (AreaOfRow(r) == q.area) maps.push_back(r);
        const std::vector<Mark> all(std::size(kPickups), Mark::kHere), none(std::size(kPickups), Mark::kNone);
        const auto giver = FindGiver(static_cast<int>(i), q.area, all, maps);
        if (giver.pickup < 0) no_map.insert(kQuests[i].id);
        else assert(kPickups[giver.pickup].place == static_cast<int>(i) && giver.area == q.area && giver.picture >= 0);
        assert(FindGiver(static_cast<int>(i), q.area, none, maps).pickup < 0);
    }
    for (const auto& q : no_map) std::printf("no map for the giver of %s\n", q.c_str());
    assert(no_map.empty());
    return 0;
}
