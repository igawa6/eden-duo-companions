// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: the pages, drawn with the game's own window, icons and fonts. Every position here is also the
// manifest's (tools/octopath-traveler/gen_manifest.py).
#pragma once

#include <map>
#include <memory>
#include <string>

#include "ffr_draw.h"
#include "ot1_area.h"
#include "ot1_data.h"
#include "ot1_map.h"
#include "ot1_tales.h"

namespace ot1 {

constexpr int kW = 1240, kH = 1080, kTabY = 976;
constexpr int kEnemyCols = 4;
enum Tab { kJourney, kParty, kTales, kMap, kTabs };

// The Party page: the travelers at the left; at the right one of three views, with what is picked described under it.
enum View3 { kGear, kSkills, kItems, kViews };
constexpr int kRosterSlots = 8;                // tap areas at the left; up to four travelers take two each
constexpr int kGearTall = 7, kGearShort = 11;  // rows of the two row heights
constexpr int kSkillSlots = 20;                // 8 of the first job, 8 of the second, 4 support skills
constexpr int kItemRows = 16;                  // on a page of the bag, in two columns
struct PartyView {
    int member = -1;  // its index in the save; the first one when that one is not here
    int view = kGear;
    int gear = 0, skill = 0, pocket = 0, page = 0, item = 0;  // item -1: none is picked
    int holds = 0;      // the picked item's id: the pick stays on it when the bag changes
    bool touch = false;  // items can be used from here; a flag the runtime keeps between launches
    std::string said;    // what came of the last tap
    // The Gear view's list of what could be worn in the picked place instead
    bool gear_touch = false;  // the same switch for it
    bool change = false;      // it is open
    int pick = 0;             // the piece that is looked at, 0 for none
};
constexpr int kWearY = 692, kWearH = 62;                       // the button that does it
constexpr int kPieceRows = 9;                                  // on a page of that list
constexpr int kGearKeyX = 972, kGearKeyY = 824, kGearKeyW = 240;  // the switch; as tall as the other one
struct PiecePick {
    std::vector<Piece> all;
    int slot = 0, index = -1, page = 0, pages = 1, count = 0;  // index: of the picked one, -1 for none; count: on this page
    const Piece* Picked() const { return index < 0 ? nullptr : &all[size_t(index)]; }
};
constexpr int kUseY = 880, kUseH = 76, kUseStep = 196;  // the party under an item that can be used, from kPX + 12
constexpr int kUseKeyX = 1012, kUseKeyW = 200, kUseKeyH = 46;  // its switch, 8 under the top of the item's window:
constexpr int kItemTop[2] = {700, 762};                         // without and with the keys that turn the pages

// Journey's second view: the map the party is on. A list at the left, what is picked at the right.
constexpr int kAreaRows = 9;
struct AreaView {
    bool open = false;
    int page = 0, row = 0;
    bool contents = false;  // also the chests that are not opened, and what chests and people hold; a flag the runtime keeps between launches
    int find = 0;           // the chest that is being looked for (Box::number); 0: the list
};
// The way to every chest that is not opened, with `contents` on. The page itself stays still while the player walks: the arrows and
// distances of the list, and the marks on the radar, are pictures of their own that the manifest shows and moves.
constexpr int kBoxY = 424, kBoxMost = 14, kBoxTallMost = 9;  // rows: no map has more; up to kBoxTallMost they are tall
constexpr int BoxStep(int boxes) { return boxes > kBoxTallMost ? 33 : 48; }
constexpr int kWayW = 250, kWayH = 44, kFarW = 226, kFarH = 236;  // a row's picture, and the one beside the radar
constexpr int kRadarX = 756, kRadarY = 676, kRadarR = 200, kRadarSteps = 30, kMark = 64;
struct WayLook {
    enum Size { Low, Tall, Large } size = Tall;
    Way way;
    bool hidden = false, indoors = false, locked = false;  // locked: and nobody here can open it
    std::string Key() const;
    static bool Parse(const std::string& key, WayLook& out);
};
struct MarkLook {
    Box::Kind kind = Box::Chest;
    bool opened = false, picked = false;
    int beyond = -1;  // the direction, for one past the radar's edge
    std::string Key() const;
    static bool Parse(const std::string& key, MarkLook& out);
};

// The Tales page: one traveler's story by chapter, or the side stories.
constexpr int kStepRows = 18, kSideRows = 11;  // on a page of either list; the steps in two columns
struct TalesView {
    bool sides = false;
    int who = 0;                 // the character; 0: whose story is being played, else the first traveler
    int chapter = 0, page = -1, step = -1;  // 0 and -1: the latest
    int side_page = 0, side = 0;
    bool meet = false;  // also where to meet the travelers who have not joined; a flag the runtime keeps between launches
};
constexpr int kMeetX = 610, kMeetY = 540, kMeetW = 408, kMeetH = 60;  // its button (see gen_manifest.py)
// What a view comes to with what there is to show.
struct TalePick {
    const Tale* tale = nullptr;
    int index = 0, chapter = 0, page = 0, pages = 1, count = 0, step = 0;  // chapter 0: nothing has happened yet; count: on this page
};
TalePick Pick(const Story& story, const TalesView& v);
struct SidePick {
    int page = 0, pages = 1, count = 0, row = 0;
};
SidePick PickSide(const Story& story, const TalesView& v);

// The Battle page (see gen_manifest.py). Whatever is lit is there to be tapped: the entries of the game's menu, the boost, the weapons,
// and while an action is aimed the enemies' or the travelers' own cards.
constexpr int kActX = 32, kActY = 512, kActW = 384, kActH = 76, kActStepX = 396, kActStepY = 84;  // three columns, in reading order
constexpr int kActLargeH = 118, kActLargeStepY = 126;                                           // two rows, for six entries at most
constexpr int kStripY = 770, kStripH = 64;                                                       // the row under them:
constexpr int kBoostX = 130, kBoostW = 96, kBoostUpX = 392,  // less and more, the level between them
              kWeaponX = 664, kChipW = 84, kChipStep = 92;
struct BattleView {
    int page = 0;         // of the enemies
    bool reveal = false;  // their HP and weaknesses before the game has shown them
    int armed = -1;       // the menu's entry that was tapped once and happens with the next tap
    std::string said;     // what came of the last tap
};

// The Map page: the runtime pans and zooms the land's picture inside a frame, with a pin on it for every place. A tap on a pin opens
// a card over the map, on the side where the place is not.
constexpr int kMapX = 24, kMapY = 174, kMapW = 1192, kMapH = 792;
constexpr int kPin = 160;                             // a pin's picture; its icon is in the middle
constexpr int kCardW = 448, kCardH = 776, kCardY = 182;
constexpr int kCardLeft = 32, kCardRight = 760;       // its x on either side
constexpr int kCardStores = 5, kCardSides = 3;        // the most it lists
int CardHeight(const Spot& spot, const SpotFacts& facts);  // how much of the card's picture is used
struct PinLook {
    std::string icon;  // a label of Data::icons
    PlaceKind kind = PlaceKind::Field;
    bool here = false, goal = false, picked = false, side = false;
    int who[2] = {0, 0};  // the travelers with a chapter that begins there
    std::string Key() const;
    static bool Parse(const std::string& key, PinLook& out);
};

// What an item did, told at the top of whatever page is open for a few seconds.
struct Notice {
    struct Who {
        int character = 0;
        std::array<int, 2> hp{}, sp{};  // before and after
    };
    int item = 0;  // 0: there is nothing to tell
    int left = 0;  // how many are still in the bag
    std::vector<Who> who;
    enum Did { kUsed, kPutOn, kTookOff } did = kUsed;
    std::vector<std::pair<int, int>> stats;  // for equipment: which attribute, by how much
    bool Changed() const;
    uint64_t Hash() const;  // 0 for nothing
};

class Painter {
public:
    // Both are borrowed; they must outlive the painter.
    Painter(const GameFiles& files, const Data& data);
    void SetBlack(bool black) { black_ = black; }  // true black behind every page, or the game's soft texture
    ffr::Canvas Journey(const GameState& s);
    ffr::Canvas AreaPage(const GameState& s, const Area& a, const AreaView& v);
    ffr::Canvas Battle(const GameState& s, const BattleView& v);
    ffr::Canvas Party(const GameState& s, const PartyView& v);
    ffr::Canvas TalesPage(const GameState& s, const Story& story, const TalesView& v);
    ffr::Canvas MapPage(const GameState& s, bool ready);
    ffr::Canvas Land();
    ffr::Canvas Pin(const PinLook& look);
    ffr::Canvas WayTold(const WayLook& look);
    ffr::Canvas Mark(const MarkLook& look);
    ffr::Canvas PlaceName(const std::string& name);
    ffr::Canvas Card(const GameState& s, const Site& site, const Spot& spot, const SpotFacts& facts);
    void Tell(ffr::Canvas& c, const Notice& n);  // over the page's header
    ffr::Canvas Waiting(const std::string& line);  // before a game is loaded, or when the game's files cannot be read

private:
    using Canvas = ffr::Canvas;
    using Rgba = ffr::Rgba;
    struct Face {
        ffr::Font font;
        float scale = 1, ascent = .8f;  // the font's line height and ascender over its em
        void Load(const GameFiles& files, const std::string& name);
    };
    const Image& Art(const std::string& path);                    // a texture under Kingship/Content/UI/
    const Image& Tinted(const std::string& path, Rgba c);         // its shape in one colour
    float Write(Canvas& c, float x, float top, const std::string& s, float size, Rgba color, ffr::Align a = ffr::Align::Left, float max_width = 0);
    float Width(const std::string& s, float size) const;
    // One line that gets smaller letters instead of being cut.
    float Fit(Canvas& c, float x, float top, const std::string& s, float size, Rgba color, float max_width, ffr::Align a = ffr::Align::Left);
    std::vector<std::string> Wrap(const std::string& s, float size, float width) const;
    void Paragraph(Canvas& c, int x, int y, int w, int h, const std::string& s, float size, Rgba color);
    void Icon(Canvas& c, const Image& i, int x, int y, int w, int h, bool sharp = false, float alpha = 1);
    void Rule(Canvas& c, int x, int y, int w, Rgba color);
    void Window(Canvas& c, int x, int y, int w, int h, float alpha);
    void Bar(Canvas& c, int x, int y, int w, float part, Rgba color);
    void Background(Canvas& c);
    void Header(Canvas& c, const Place* p, int money);
    void TabBar(Canvas& c, int selected);
    void Commands(Canvas& c, const GameState& s, const BattleView& v);
    void Choices(Canvas& c, const GameState& s, const BattleView& v);
    void Aiming(Canvas& c, const BattleState& battle);
    std::string CommandName(const Command& choice) const;
    std::string CommandDetail(const Command& choice) const;
    void JourneyKeys(Canvas& c, const GameState& s, bool area);
    void Fact(Canvas& c, int x, int w, const std::string& label, const std::string& value, Rgba color);
    void Portrait32(Canvas& c, int character, int x, int y, int size, float alpha = 1);
    std::string Inside(const Box& b) const;  // what is in it, if that is known
    void BoxesView(Canvas& c, const Area& a, bool contents);
    void RadarView(Canvas& c, const GameState& s, const Box& b);
    void Arrow(Canvas& c, float x, float y, float r, int turn, Rgba color);
    void StoreView(Canvas& c, const GameState& s, const Store& store);
    void PersonView(Canvas& c, const Person& p, bool contents);
    void MemberCard(Canvas& c, int x, int y, const Member& m);
    void ReserveCard(Canvas& c, int x, int y, int w, const Member& m);
    void Key(Canvas& c, int x, int y, int w, int h, const std::string& label, bool on, float size = 26, bool dim = true);
    void RosterCard(Canvas& c, int y, const Member& m, bool large, bool on, bool tavern);
    void Row(Canvas& c, int x, int y, int w, int h, bool on);
    void PiecesView(Canvas& c, const GameState& s, const Member& m, const PartyView& v);
    void GearView(Canvas& c, const GameState& s, const Member& m, const PartyView& v);
    void SkillView(Canvas& c, const Member& m, int picked);
    void ItemView(Canvas& c, const GameState& s, const PartyView& v);
    void UseView(Canvas& c, int y, const Item& item, const GameState& s, const PartyView& v);
    void Detail(Canvas& c, int y, int h, const std::string& icon, const std::string& name, const std::string& note, const std::string& text);
    void TaleCard(Canvas& c, int y, const Tale& t, bool on);
    void TaleView(Canvas& c, const GameState& s, const TalePick& p, bool meet);
    void SidesView(Canvas& c, const Story& story, const SidePick& p);
    const Image& Portrait(const BattleUnit& unit);
    void TurnOrder(Canvas& c, const BattleState& battle, bool next);
    std::string UnitName(const BattleUnit& unit) const;
    void EnemyCard(Canvas& c, const BattleUnit& unit, int x, int width, bool active, bool reveal, int aimed);
    void PlayerCard(Canvas& c, const BattleUnit& unit, int x, int width, bool active, int aimed);
    void Aimed(Canvas& c, int x, int y, int w, int h, int aimed);

    const GameFiles& files_;
    const Data& data_;
    Face face_;
    std::map<std::string, Image> art_;
    std::map<int, Image> enemy_art_;
    std::vector<uint8_t> back_;
    bool black_ = true;
};

const Member* Chosen(const GameState& s, const PartyView& v);
std::vector<const Member*> Fighters(const GameState& s);  // the ones in the party, in its order
bool CanChange(const Data& data, const GameState& s, const Member& m, int slot);  // the party's gear only, as in the game's menu
PiecePick PickPiece(const Data& data, const GameState& s, const Member& m, const PartyView& v);
// An attribute as the list shows it: a weapon counts while its place is looked at.
int Shown(const Data& data, const Member& m, int slot, int stat);
// Brings the bag's page and row in line with what is in the bag now. The picked item, null for none.
const Item* Settle(const Data& data, const GameState& s, PartyView& v);
std::string Grouped(int n);            // 12,480
std::string Clock(int seconds);        // 31:07

} // namespace ot1
