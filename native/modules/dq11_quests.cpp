// See dq11_quests.h.
#include "dq11_quests.h"

#include <cstring>

namespace dq11 {

std::vector<int> ListQuests(const std::vector<int>& states, QuestList list, const std::vector<bool>& known) {
    std::vector<int> out;
    const auto add = [&](auto&& fits) {
        for (std::size_t i = 0; i < states.size() && i < std::size(kQuests); ++i)
            if (fits(states[i], i)) out.push_back(static_cast<int>(i));
    };
    if (list == kUnderWay) {
        add([](int s, std::size_t) { return s >= kQuestAchieved && s < kQuestDone; });
        add([](int s, std::size_t) { return s > kQuestOpen && s < kQuestAchieved; });
    } else if (list == kAvailable) {
        add([&](int s, std::size_t i) { return s == kQuestOpen && i < known.size() && known[i]; });
    } else {
        add([](int s, std::size_t) { return s >= kQuestDone; });
    }
    return out;
}

std::string QuestText(std::span<const u8> text, u32 at, std::string_view hero) {
    std::string s;
    if (text.size() < 4 || at > text.size() - 4) return s;
    std::int32_t n = 0;
    std::memcpy(&n, text.data() + at, 4);
    if (n == 0 || n < -2000 || n > 2000) return s;
    const std::size_t size = n > 0 ? n : -2 * n, step = n > 0 ? 1 : 2;
    if (size > text.size() - 4 - at) return s;
    const u8* p = text.data() + at + 4;
    std::string tag;
    bool in_tag = false;
    for (std::size_t i = 0; i + step < size; i += step) { // (the last character is the terminator)
        u32 c = step == 1 ? p[i] : p[i] | p[i + 1] << 8;
        if (c == '\r') continue;
        if (c == '\n') c = ' ';
        if (c < 0x20 || (c >= 0xD800 && c < 0xE000)) return {};
        if (in_tag) {
            if (c == '>') {
                if (tag == "pc") s += hero;
                in_tag = false;
            } else if (c < 0x80) {
                tag += static_cast<char>(c);
            }
        } else if (c == '<') {
            in_tag = true, tag.clear();
        } else {
            AddUtf8(s, c);
        }
    }
    return s;
}

std::string QuestAbout(std::span<const u8> text, int quest, int state, std::string_view hero) {
    if (quest < 0 || quest >= static_cast<int>(std::size(kQuestInfo))) return {};
    const int stage = state >= kQuestDone ? 3 : state >= kQuestAchieved ? 2 : state > kQuestOpen ? 1 : 0;
    return QuestText(text, kQuestInfo[quest].text_at[stage], hero);
}

bool QuestPaysShown(int state) { return state >= kQuestAccepted; }

const char* QuestStateName(int state) {
    return state >= kQuestDone ? "Finished" : state >= kQuestAchieved ? "Ready to hand in" : state > kQuestOpen ? "Accepted" : state == kQuestOpen ? "Available" : "";
}

QuestGiver FindGiver(int quest, int area, const std::vector<Mark>& marks, const std::vector<int>& maps) {
    for (const int row : maps)
        for (const auto& pin : PagePins(static_cast<int>(kRows[row].picture), kRows[row].camera)) {
            const auto& p = kPickups[pin.pickup];
            if (p.kind == kQuest && p.place == quest && static_cast<std::size_t>(pin.pickup) < marks.size() && marks[static_cast<std::size_t>(pin.pickup)] != Mark::kNone)
                return {area, pin.pickup, static_cast<int>(kRows[row].picture)};
        }
    return {};
}

} // namespace dq11
