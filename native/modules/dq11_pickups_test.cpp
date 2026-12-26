// Host test for dq11_pickups and dq11_ink: made-up text and pictures, and the pinned tables' own consistency.
#include "dq11_pickups.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <set>

#include "dq11_ink.h"
#include "dq11_maps.h"
#include "dq11_ui.h"

using namespace dq11;

namespace {

void Put(std::vector<u8>& b, std::int32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<u8>(static_cast<u32>(v) >> (8 * i)));
}

void Names() {
    std::vector<u8> t;
    Put(t, 9);
    for (char c : std::string("iron ore")) t.push_back(static_cast<u8>(c));
    t.push_back(0);
    const u32 wide = static_cast<u32>(t.size());
    Put(t, -3); // UTF-16: U+00FC 'b' NUL
    for (int v : {0xFC, 0, 0x62, 0, 0, 0}) t.push_back(static_cast<u8>(v));
    assert(ItemName(t, 0) == "Iron ore");
    assert(ItemName(t, wide) == "\xC3\x9C" "b"); // a capital U with diaeresis
    assert(ItemName(t, static_cast<u32>(t.size())).empty() && ItemName(t, 0xFFFFFFFF).empty() && ItemName({}, 0).empty());
    std::vector<u8> cut(t.begin(), t.begin() + 8);
    assert(ItemName(cut, 0).empty()); // longer than the text
    std::vector<u8> bad;
    Put(bad, INT32_MIN);
    assert(ItemName(bad, 0).empty());
}

void Cards() {
    PickupPin p{kPot, 0, 0, 0, 80, {{-1, 0}, {-1, 0}, {-1, 0}}, false};
    assert(CardFor(p, {}).rows.size() == 1 && CardFor(p, {}).rows[0].name == "80 gold");
    p.gold = 0;
    assert(CardFor(p, {}).rows.at(0).name == "Contents unknown");
    p.items[0] = {0, 3}, p.items[1] = {1, 1};
    const Card two = CardFor(p, {});
    assert(two.rows.size() == 2 && two.rows[0].name == "Item" && two.rows[0].amount == "x3" && two.rows[1].amount.empty());
    p.monster = true, p.kind = kChest;
    assert(CardFor(p, {}).title == "Treasure chest" && CardFor(p, {}).rows.at(0).name == "A monster in disguise!");
    p = PickupPin{kService, 0, 0, 0, 0, {{-1, 0}, {-1, 0}, {-1, 0}}, false, 0};
    assert(CardFor(p, {}).title == "Shops and services" && CardFor(p, {}).rows.at(0).name == "Weapon shop");
    p.kind = kQuest;
    assert(CardFor(p, {}).title == "Quest" && QuestCard(p, {}, kQuestAccepted).title == "Quest - accepted" && QuestCard(p, {}, 5).title == "Quest - accepted");
    assert(QuestCard(p, {}, kQuestAchieved).title == "Quest - ready to hand in" && QuestCard(p, {}, kQuestDone).rows.at(0).name == "Quest");
    assert(std::string(PinPicture(p, kQuestOpen)) == "quest" && std::string(PinPicture(p, kQuestAccepted)) == "scroll" && std::string(PinPicture(p, kQuestAchieved)) == "quest");
    p.place = int(std::size(kQuests));
    assert(QuestCard(p, {}, kQuestOpen).rows.empty() && FindUi("scroll") >= 0);
    p.kind = kKinds;
    assert(CardFor(p, {}).rows.empty());
    for (const auto& pickup : kPickups) { // every card fits its window, and all its pictures are pinned
        const Card c = CardFor(pickup, {});
        assert(!c.rows.empty() && c.rows.size() <= std::size_t{kCardRows});
        for (const auto& row : c.rows) assert(FindUi(row.picture) >= 0);
        assert(FindUi(PinPicture(pickup)) >= 0);
        assert((pickup.place >= 0) == (pickup.kind >= kService) && pickup.place < int(pickup.kind == kQuest ? std::size(kQuests) : std::size(kPlaces)));
    }
}

void Tables() {
    std::set<u32> pictures;
    for (const auto& page : kPages) {
        assert(pictures.insert(page.picture).second && page.picture < std::size(kPictures));
        assert(page.first + page.count <= std::size(kPagePickups) && page.count <= u32(kMaxPins));
        // every pickup of a page can be seen with at least one of the picture's cameras
        std::set<int> seen;
        for (int c = 0; c < int(std::size(kCameras)); ++c)
            if (kCameras[c].picture == page.picture)
                for (const auto& pin : PagePins(int(page.picture), c)) {
                    assert(pin.x >= 0 && pin.x <= 1000 && pin.y >= 0 && pin.y <= 1000);
                    seen.insert(pin.pickup);
                }
        assert(seen.size() == page.count);
    }
    for (const auto& p : kPickups) {
        assert(p.kind < kKinds && p.gold >= 0);
        for (const auto& i : p.items) assert(i.item >= -1 && i.item < int(std::size(kItemNameAt)) && (i.item < 0 || i.count > 0));
    }
    std::set<int> asked; // every quest's giver is on a map
    for (const auto& page : kPages)
        for (u32 i = 0; i < page.count; ++i)
            if (const auto& p = kPickups[kPagePickups[page.first + i]]; p.kind == kQuest) asked.insert(p.place);
    assert(asked.size() == std::size(kQuests));
    for (const auto& q : kQuests) assert(q.name_at + 4 < kQuestText.raw);
    for (const auto& r : kRows)
        assert(r.camera < int(std::size(kCameras)) && (r.camera < 0 || kCameras[r.camera].picture == r.picture));
    for (const u32 at : kItemNameAt) assert(at + 4 < kItemText.raw);
    assert(PagePins(-1, 0).empty() && PagePins(0, -1).empty() && PagePins(0, 1 << 20).empty());
}

/// Levels the game loads moved or turned: the pins must be where the hero really meets them.
void MovedLevels() {
    const auto near = [](const char* row, Kind kind, float x, float y) {
        for (const auto& r : kRows)
            if (std::string_view(r.row) == row)
                for (const auto& pin : PagePins(int(r.picture), r.camera)) {
                    const auto& p = kPickups[pin.pickup];
                    if (p.kind == kind && std::hypot(p.x - x, p.y - y) < 300) return true;
                }
        return false;
    };
    assert(near("D01_3F_03", kSparkle, 3230, 36163)); // the summit's sparkle, met there on the device
    assert(near("D01_2F_01", kChest, -29100, 16930)); // the cavern's chest
    assert(near("M04_1F_01", kChest, -2847, -461));   // Gondolia is loaded turned half round
    // wells are pages of their own, far from the field they are dug in; two of them can share one picture
    assert(near("IDO_F02", kChest, 49980, -4078) && near("IDO_F02_Z", kChest, 49980, -4078) && !near("IDO_F15", kChest, 49980, -4078));
    assert(near("IDO_S11", kChest, 29975, -4103) && near("IDO_F01", kSparkle, -4, -4717) && !near("F01_1F_01", kSparkle, -4, -4717));
}

void Ink() {
    constexpr u32 n = 600;
    Image sheet{n, n, std::vector<u8>(n * n * 4)};
    const auto put = [&](Image& m, u32 x, u32 y, int r, int g, int b) {
        u8* p = m.rgba.data() + (y * n + x) * 4;
        p[0] = u8(r), p[1] = u8(g), p[2] = u8(b), p[3] = 255;
    };
    for (u32 y = 0; y < n; ++y)
        for (u32 x = 0; x < n; ++x) put(sheet, x, y, 108, 70, 6);
    Image page = sheet;
    for (u32 y = 200; y < 400; ++y)
        for (u32 x = 200; x < 400; ++x) put(page, x, y, 190, 160, 110); // land
    for (u32 y = 450; y < 500; ++y)
        for (u32 x = 100; x < 500; ++x) put(page, x, y, 70, 35, 5); // the shade below it: only the sheet itself tells it apart
    for (u32 y = 400; y < 450; ++y)
        for (u32 x = 280; x < 320; ++x) put(page, x, y, 120, 75, 40); // a brown road down to it
    for (u32 y = 270; y < 330; ++y)
        for (u32 x = 270; x < 330; ++x) put(page, x, y, 122, 79, 7); // a floor of the sheet's own colour, closed in by the land
    for (u32 y = 200; y < 300; ++y)
        for (u32 x = 440; x < 540; ++x) put(page, x, y, 168, 126, 38); // a floor of gold
    for (u32 y = 100; y < 108; ++y)
        for (u32 x = 100; x < 108; ++x) put(page, x, y, 120, 80, 32); // a faint speck
    const std::vector<std::vector<u8>> tiles{PaperTile(sheet), PaperTile(page), PaperTile(sheet)};
    const Paper paper = MakePaper(tiles);
    assert(paper.rgb.size() == kPaperSide * kPaperSide * 3);
    const auto at = [&](const Image& m, u32 x, u32 y) { return int(m.rgba[(y * n + x) * 4]); };
    Image cut = page;
    CutPaper(cut, paper);
    assert(at(cut, 50, 50) == 0 && at(cut, 599, 599) == 0 && at(cut, 104, 104) == 0); // black, to the edge, no speck
    assert(at(cut, 230, 230) == 190 && at(cut, 300, 300) == 122 && at(cut, 490, 250) == 168 && at(cut, 300, 425) == 120);
    assert(at(cut, 300, 475) > 0);
    Image plain = page;
    CutPaper(plain, {}); // without the sheet: by colour alone
    assert(at(plain, 50, 50) == 0 && at(plain, 230, 230) == 190);
    assert(PaperTile(Image{4, 4, std::vector<u8>(64)}).empty() && MakePaper({}).rgb.empty());
    // The sheet's compass is not on every page: a page without it stays black there, also next to land.
    Image marked = sheet;
    for (u32 y = 400; y < 460; ++y)
        for (u32 x = 200; x < 260; ++x) put(marked, x, y, 70, 45, 0);
    Image bare = page;
    CutPaper(bare, MakePaper(std::vector<std::vector<u8>>{PaperTile(marked), PaperTile(marked), PaperTile(marked)}));
    assert(at(bare, 230, 430) == 0 && at(bare, 230, 230) == 190);
    Image none{};
    CutPaper(none, paper);
}

} // namespace

int main() {
    Names();
    Cards();
    Tables();
    MovedLevels();
    Ink();
    std::puts("dq11 pickups: ok");
}
