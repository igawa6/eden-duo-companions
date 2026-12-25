// See dq11_pickups.h.
#include "dq11_pickups.h"

#include <cstring>

#include "dq11_maps.h"
#include "dq11_ui.h"

namespace dq11 {
namespace {

void Utf8(std::string& s, u32 c) {
    if (c < 0x80) {
        s += static_cast<char>(c);
    } else if (c < 0x800) {
        s += static_cast<char>(0xC0 | c >> 6);
        s += static_cast<char>(0x80 | (c & 63));
    } else {
        s += static_cast<char>(0xE0 | c >> 12);
        s += static_cast<char>(0x80 | (c >> 6 & 63));
        s += static_cast<char>(0x80 | (c & 63));
    }
}

} // namespace

std::vector<Pin> PagePins(int picture, int camera) {
    std::vector<Pin> out;
    if (picture < 0 || camera < 0 || camera >= static_cast<int>(std::size(kCameras))) return out;
    const auto& c = kCameras[camera];
    for (const auto& page : kPages) {
        if (page.picture != static_cast<u32>(picture)) continue;
        for (u32 i = 0; i < page.count && out.size() < std::size_t{kMaxPins}; ++i) {
            const int id = kPagePickups[page.first + i];
            const double u = (kPickups[id].x - double{c.cx}) / c.width + 0.5, v = (kPickups[id].y - double{c.cy}) / c.width + 0.5;
            if (u >= 0 && u <= 1 && v >= 0 && v <= 1) out.push_back({id, u * 1000.0, (1.0 - v) * 1000.0});
        }
    }
    return out;
}

std::string ItemName(std::span<const u8> text, u32 at) {
    std::string s;
    if (text.size() < 4 || at > text.size() - 4) return s;
    std::int32_t n = 0;
    std::memcpy(&n, text.data() + at, 4);
    if (n == 0 || n < -200 || n > 200) return s;
    const std::size_t size = n > 0 ? n : -2 * n, step = n > 0 ? 1 : 2;
    if (size > text.size() - 4 - at) return s;
    const u8* p = text.data() + at + 4;
    bool first = true;
    for (std::size_t i = 0; i + step < size; i += step) { // (the last character is the terminator)
        u32 c = step == 1 ? p[i] : p[i] | p[i + 1] << 8;
        if (c == '\n') c = ' '; // (in one description)
        if (c < 0x20 || (c >= 0xD800 && c < 0xE000)) return {};
        if (first && ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7))) c -= 0x20;
        first = false;
        Utf8(s, c);
    }
    return s;
}

namespace {
struct KindInfo {
    const char *title, *picture;
};
constexpr KindInfo kKindInfo[kKinds]{{"Treasure chest", "chest"}, {"Sparkly spot", "sparkle"}, {"Gathering spot", "gather"},
                                     {"Pot, barrel or wardrobe", "pot"}, {"Bookshelf", "book"},
                                     {"Shops and services", "weapon"}, {"Camps and travel", "camp"}, {"Quest", "quest"}};
bool IsPlace(const PickupPin& p) {
    return (p.kind == kService || p.kind == kTravel) && p.place >= 0 && p.place < static_cast<int>(std::size(kPlaces));
}
} // namespace

const char* PinPicture(const PickupPin& p, int state) {
    if (p.kind == kQuest) return state > kQuestOpen && state < kQuestAchieved ? "scroll" : "quest";
    return IsPlace(p) ? kPlaces[p.place].picture : p.kind < kKinds ? kKindInfo[p.kind].picture : "";
}

Card CardFor(const PickupPin& p, std::span<const u8> text, bool taken) {
    if (p.kind >= kKinds) return {};
    const auto& kind = kKindInfo[p.kind];
    Card c{std::string(kind.title) + (taken ? " - collected" : ""), {}};
    if (IsPlace(p)) {
        c.rows.push_back({kPlaces[p.place].name, "", kPlaces[p.place].picture});
    } else if (p.monster) {
        c.rows.push_back({"A monster in disguise!", "", kind.picture});
    } else if (p.kind == kQuest) {
        return QuestCard(p, {}, kQuestUnknown);
    } else if (p.kind == kBook) {
        c.rows.push_back({"Something to read", "", kind.picture});
    } else {
        for (const auto& it : p.items) {
            if (it.item < 0 || it.item >= static_cast<int>(std::size(kItemNameAt))) continue;
            std::string name = ItemName(text, kItemNameAt[it.item]);
            c.rows.push_back({name.empty() ? "Item" : std::move(name), it.count > 1 ? "x" + std::to_string(it.count) : "",
                              kUi[kItemIcon[it.item]].name});
        }
        if (c.rows.empty() && p.gold > 0) c.rows.push_back({std::to_string(p.gold) + " gold", "", "gold"});
        if (c.rows.empty()) c.rows.push_back({"Contents unknown", "", kind.picture});
    }
    return c;
}

Card QuestCard(const PickupPin& p, std::span<const u8> text, int state) {
    if (p.kind != kQuest || p.place < 0 || p.place >= static_cast<int>(std::size(kQuests))) return {};
    const char* how = state >= kQuestDone ? " - finished" : state >= kQuestAchieved ? " - ready to hand in" : state > kQuestOpen ? " - accepted" : state == kQuestOpen ? " - available" : "";
    std::string name = ItemName(text, kQuests[p.place].name_at);
    return {std::string("Quest") + how, {{name.empty() ? "Quest" : std::move(name), "", "scroll"}}};
}

} // namespace dq11
