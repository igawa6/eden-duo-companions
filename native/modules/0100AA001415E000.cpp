// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
//
// FINAL FANTASY VI (Pixel Remaster) dual-screen companion module, title 0100AA001415E000, version 1.0.1.
//
// Reads the game's own singletons (Unity 2020.3 IL2CPP, metadata v27) and publishes the party, gil,
// play time, counters, the current place, status effects and maximum HP/MP for the package's pages, and
// during a fight the enemies, the party's battle values, the ATB gauges and the command menu's state.
// Read only, except for one option (0.7.0): "Hide battle menu on top". The package's guest helper
// (native/helper/ff6_guest_helper.S, a format-2 load plan) then keeps the game's battle menu windows
// invisible on the first screen while the module renews a lease in the helper's mailbox; the module
// only sets that option word and the lease (see ServiceHelper). With the option off, or without the
// helper, it writes nothing to the game and needs no guest calls. Battle input (0.4.0) is the
// pattern of the FINAL FANTASY RESONANCE companion: a tap on a command, spell, item or target runs a
// module action; each sample the module compares the game's own cursor with the wanted entry and
// publishes one press request (bc.drv.*), which the manifest's gated button actions send, until the
// cursor is on the entry, then A. Nothing is written to the game. Every read goes through the
// host's read_memory and every pointer is checked; a value that cannot be read is not published, or
// is published in its "not ready" state, and no loop here is unbounded.
//
// Reference pages (0.5.0): items, key items, espers and each party member's magic as paged lists on the
// bottom screen. The module reads them from UserDataManager (see StepReference) at most every 500 ms
// and never during a fight; module actions ref_tab, ref_char, ref_page and ref_sel move the page.
//
// Every address below was found for main build e77331aa7883b5886f853491d38d61ef (v458752) with
// Il2CppDumper and checked against the game's own getters by disassembly:
//   UserDataManager$$Instance      0x1d45210  class slot main+0x44e4e58, static_fields +0xB8, instance +0x0
//   UserDataManager$$get_OwendGil  0x1d46c70  saveData(+0xB0) +0x30 (int)
//   UserDataManager$$get_PlayTime  0x1d46cf0  saveData +0x38 (double, seconds)
//   UserDataManager$$get_Steps     0x1d46db0  saveData +0xC0 (int)
//   UserDataManager$$get_corpsList 0x1d472f0  +0x50 (List<Corps>)
//   Corps$$get_Id / get_CharacterId           saveData(+0x10) +0x10 / +0x14
//   OwnedCharacterData$$get_Id / get_Name     saveData(+0x90) +0x10 / +0x20 (System.String)
//   OwnedCharacterData$$get_Parameter         +0x88 (CharacterParameterBase: level 0x10, hp 0x14, mp 0x18)
//   UserDataManager lists (0.5.0): normalOwnedItems +0x10 and importantOwendItems +0x18 (Dictionary<int, OwnedItemData>),
//                      OwnedMagicStoneList +0x48 (List<int> of Content ids). OwnedItemData: saveData +0x80 (count +0x14),
//                      Content row +0x88, SortId +0x20. OwnedCharacterData: ownedAbilityList +0x10, saveData magicStoneId +0x98.
//                      OwnedAbility: Ability row +0x10, Content row +0x18, saveData +0x20 (SkillLevel +0x18, 100 = learned).
//   MessageManager     class slot main+0x44DEF68, messageDictionary +0x18 (Dictionary<string,string>)
//   MasterManager      class slot main+0x44DEF50, masterList +0x18 (Dictionary<DataType,DataElementBase>)
//   BattlePlugManager  class slot main+0x44E0700, isBattle +0x10 (bool)
//   BattleUIManager    SingletonMonoBehaviour<BattleUIManager> slot main+0x44DEE38 (statics +0xB8, instance +0x0),
//                      controller (Last.UI.KeyInput.BattleMenuController) +0xA0, its IsAuto +0x19 (bool). The game's own
//                      BattleUIManager$$IsAuto (0x22be470) reads exactly this; the Y press flips it in
//                      BattleMenuController$$UpdateController (0x228a67c) and BattleMenuController$$SetIsAuto (0x228a950).
//   Battle (notes-battle.md): BattlePlugManager +0x70 BattleStatusControl, +0x18 its Info, whose +0x10 / +0x18
//     are List<BattlePlayerData> / List<BattleEnemyData>; a unit's +0x30 BattleUnitDataInfo has the parameter
//     at +0x10; a player's OwnedCharacterData is +0x60, an enemy's Monster row +0x60, IsRemove +0x3A.
//     BattlePlugManager +0x78 is the BattleProgress: class BattleProgressATBFF6 (slot main+0x44E0720) keeps
//     Dictionary<unit,float> +0x28 with the 0..100 gauges, BattleProgressTurn (slot main+0x44E0728) has none.
//     SystemConfig (slot main+0x44E47B8) +0x10 is Wait (0) or Active (1). BattleMenuController: state machine
//     +0x40, SelectedTarget +0x48, its BattleInfomationController +0x30 with its own state machine +0x98.
//   PlayerCharacterParameter: saveData +0x180, Parameters +0x190, CurrentConditionList +0x88;
//     NaturalMaxHp/Mp (0x1C3AB00 / 0x1C3AC20) and ConfirmedMaxHp/Mp (0x1C4E8B0 / 0x1C4E9F0), here without
//     the passive-ability percentage, which only a battle-side reader could add exactly.
// supports_build and create refuse any other build (all 32 bytes of the build ID are compared), so these
// addresses never run on a build they were not found in. On another build the host publishes module_error
// and the waiting page says which update the companion needs.

#include <cmath>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <chrono>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "ff6_helper_mailbox.h"
#include "0100AA001415E000_unity.h"

namespace {

constexpr uint64_t kTitleId = UINT64_C(0x0100AA001415E000);
// Main NSO build ID of update v458752: 16 bytes, then zeros to the full 32.
constexpr char kBuildHex[] = "E77331AA7883B5886F853491D38D61EF00000000000000000000000000000000";
constexpr uint8_t kBuildId[32] = {0xE7, 0x73, 0x31, 0xAA, 0x78, 0x83, 0xB5, 0x88, 0x6F, 0x85, 0x34,
                                  0x91, 0xD3, 0x8D, 0x61, 0xEF};

constexpr uint64_t kUserDataManagerClassSlot = 0x44E4E58; // main-relative
constexpr uint64_t kMessageManagerClassSlot = 0x44DEF68;
constexpr uint64_t kMasterManagerClassSlot = 0x44DEF50;
constexpr uint64_t kBattlePlugManagerClassSlot = 0x44E0700;
constexpr uint64_t kBattleUiManagerClassSlot = 0x44DEE38;
// Field minimap marker: SingletonMonoBehaviour<MapUIManager> slot main+0x44DEF48 (same layout as BattleUIManager's),
// MapUIManager +0x1D0 playerMonitor (GpsPlayerMonitor : GpsEntityMonitor), whose +0x18 is the player's FieldEntity and
// +0x20 / +0x24 the marker's UI position (floats x, y; y grows downwards on the screen, checked on the phone) that GetMinimapPosition (0x1c59210) last stored: the player's
// position minus the minimap camera's, which the game clamps at the map's edge, so the marker leaves the centre there.
// FieldEntity +0x58 / +0x5C is directionVector (floats); GpsPlayerMonitor$$GetDirection (0x1c59700) ->
// GpsEntityMonitor$$GetDirection (0x1cff650) turns it into the arrow's 0..3: x < 0 left (3), else y < 0 down (2),
// else x > 0 right (1), else up (0), and the game reports 0 while GpsPlayerMonitor's [monitor+0x10] handle says the player rides.
constexpr uint64_t kMapUiManagerClassSlot = 0x44DEF48;
constexpr uint32_t kMapUiPlayerMonitor = 0x1D0;
constexpr uint32_t kMonitorEntity = 0x18;
constexpr uint32_t kMonitorUiPos = 0x20;
// Scrolling the picture between copies. The minimap camera sits at the player's position plus a constant,
// clamped at the map's edge, so its place is (player - uiPos.x, player + uiPos.y) (GetMinimapPosition 0x1c59210 stores
// uiPos = (player.x - cam.x, cam.y - player.y)). The player's position is a Transform value (native memory), but the
// main camera keeps a managed copy: monitor +0x10 (Handle: the Last.Map.FieldController) +0x138 cameraFollowing, whose
// +0x50 targetPosition (Vector3) = target entity position + mapScrollOffset + offsetPosition, written every frame by
// CameraFollowing.UpdateController (0x250a370); +0x70 is its TargetEntity, +0x2C (CameraController) offsetPosition
// (screen shake) and FieldController +0x1D0 mapScrollOffset (Vector2, the argument of UpdateController).
constexpr uint32_t kMonitorHandle = 0x10;
constexpr uint32_t kFieldCameraFollowing = 0x138;
constexpr uint32_t kFieldMapScroll = 0x1D0;
constexpr uint32_t kCamTargetPosition = 0x50;
constexpr uint32_t kCamOffsetPosition = 0x2C;
constexpr uint32_t kCamTargetEntity = 0x70;
constexpr uint32_t kEntityDirection = 0x58;
constexpr uint64_t kClassStaticFields = 0xB8;

// UserDataManager
constexpr uint64_t kUdmOwnedCharacterList = 0x30;
constexpr uint64_t kUdmCorpsList = 0x50;
constexpr uint64_t kUdmAreaType = 0x78;
constexpr uint64_t kUdmAreaId = 0x7C;
constexpr uint64_t kUdmMapId = 0x80;
constexpr uint64_t kUdmSaveData = 0xB0;

// UserSaveData
constexpr uint64_t kSaveGil = 0x30;
constexpr uint64_t kSavePlayTime = 0x38;
constexpr uint64_t kSaveEscapes = 0xA8;
constexpr uint64_t kSaveBattles = 0xAC;
constexpr uint64_t kSaveChests = 0xB4;
constexpr uint64_t kSaveSteps = 0xC0;
constexpr uint64_t kSaveSaves = 0xC4;
constexpr uint64_t kSaveKills = 0xC8;

// List<T>, T[], System.String, Dictionary<K,V> (64-bit IL2CPP)
constexpr uint64_t kListItems = 0x10;
constexpr uint64_t kListSize = 0x18;
constexpr uint64_t kArrayLength = 0x18;
constexpr uint64_t kArrayFirst = 0x20;
constexpr uint64_t kStringLength = 0x10;
constexpr uint64_t kStringChars = 0x14;
constexpr uint64_t kDictBuckets = 0x10;
constexpr uint64_t kDictEntries = 0x18;
constexpr uint64_t kDictCount = 0x20;
constexpr uint64_t kEntrySize = 0x18; // hashCode +0, next +4, key +8, value +0x10

// Corps -> CorpsSaveData
constexpr uint64_t kCorpsSaveData = 0x10;
constexpr uint64_t kCorpsRow = 0x10;
constexpr uint64_t kCorpsCharacterId = 0x14;

// OwnedCharacterData
constexpr uint64_t kCharStatusRow = 0x80; // cached CharacterStatus master row
constexpr uint64_t kCharParameter = 0x88;
constexpr uint64_t kCharSaveData = 0x90;
constexpr uint64_t kCharSaveId = 0x10;
constexpr uint64_t kCharSaveStatusId = 0x14;
constexpr uint64_t kCharSaveName = 0x20;

// PlayerCharacterParameter (CharacterParameterBase first)
constexpr uint64_t kParamLevel = 0x10;
constexpr uint64_t kParamHp = 0x14;
constexpr uint64_t kParamMp = 0x18;
constexpr uint64_t kParamBaseMaxHp = 0x1C;
constexpr uint64_t kParamBaseMaxMp = 0x20;
constexpr uint64_t kParamTempMaxHp = 0xBC;
constexpr uint64_t kParamTempMaxMp = 0xC0;
constexpr uint64_t kParamConditionList = 0x88;
constexpr uint64_t kParamSaveData = 0x180;
constexpr uint64_t kParamParameters = 0x190; // Dictionary<ParameterBase.Type, ParameterBase>
constexpr uint64_t kParamSaveExtraHp = 0x2C;
constexpr uint64_t kParamSaveExtraMp = 0x30;
constexpr int32_t kParameterTypeEquipment = 4;
constexpr uint64_t kParameterBaseMaxHp = 0x14;
constexpr uint64_t kParameterBaseMaxMp = 0x18;

// MessageManager, MasterManager, BattlePlugManager
constexpr uint64_t kMessageDictionary = 0x18;
constexpr uint64_t kMasterList = 0x18;
constexpr uint64_t kMasterDataList = 0x20; // DataElement<T>.DataList
constexpr uint64_t kBattleIsBattle = 0x10;
constexpr uint64_t kBattleUiController = 0xA0; // BattleUIManager -> BattleMenuController
constexpr uint64_t kMenuIsAuto = 0x19;       // BattleMenuController.<IsAuto>k__BackingField

// MasterBase rows: strings at +0x10 (string[]), ints at +0x18 (int[])
constexpr uint64_t kRowStrings = 0x10;
constexpr uint64_t kRowInts = 0x18;
constexpr int32_t kDataTypeMap = 0;
constexpr int32_t kDataTypeArea = 1;
constexpr int32_t kDataTypeCharacterStatus = 17;
constexpr int kMapTitleString = 2;
constexpr int kMapAreaIdInt = 11;
constexpr int kAreaNameString = 0;
constexpr int kNameString = 0; // CharacterStatus / Condition mes_id_name
constexpr int kConditionTypeInt = 1;

// Battle
constexpr uint64_t kSystemConfigClassSlot = 0x44E47B8;
constexpr uint64_t kProgressAtbClassSlot = 0x44E0720;
constexpr uint64_t kProgressTurnClassSlot = 0x44E0728;
constexpr uint64_t kBpmStatusControl = 0x70;
constexpr uint64_t kBpmProgress = 0x78;
constexpr uint64_t kStatusControlInfo = 0x18;
constexpr uint64_t kInfoPlayers = 0x10;
constexpr uint64_t kInfoEnemies = 0x18;
constexpr uint64_t kInfoAllUnits = 0x28;   // List<BattleUnitData>: players and enemies
constexpr uint64_t kUnitInfo = 0x30;       // BattleUnitData -> BattleUnitDataInfo
constexpr uint64_t kUnitInfoParam = 0x10;  // -> CharacterParameterBase
constexpr uint64_t kUnitIsRemove = 0x3A;   // byte
constexpr uint64_t kUnitOwned = 0x60;      // BattlePlayerData -> OwnedCharacterData; BattleEnemyData -> Monster
constexpr uint64_t kProgressGauges = 0x28; // BattleProgressATB: Dictionary<BattleUnitData, float>
constexpr uint64_t kConfigAtbType = 0x10;  // SystemConfig.ATBBattleType: Wait 0, Active 1
constexpr uint64_t kMenuInfo = 0x30;       // BattleMenuController -> BattleInfomationController
constexpr uint64_t kMenuStateMachine = 0x40;
constexpr uint64_t kMenuSelected = 0x48;
constexpr uint64_t kInfoStateMachine = 0x98;
constexpr uint64_t kMachineCurrent = 0x10; // StateMachine -> current State
constexpr uint64_t kStateTag = 0x10;       // State.Tag (int)
constexpr int32_t kMenuCommandSelecting = 2;
constexpr int kMaxUnits = 8;               // list sizes above this are not a battle's
constexpr int kMaxEnemies = 6;
constexpr int kMaxAllUnits = 16;          // the all-units list (fallback)
constexpr int kMaxGauges = 32;
constexpr int32_t kCapEnemyHp = 9999999;
constexpr size_t kEnemyNameChars = 14;

constexpr const char* kUnnamed = "??????"; // what the game shows for a name not chosen yet
constexpr int kMaxParty = 4;
constexpr int kMaxOwned = 64;
constexpr int kMaxCorps = 16;
constexpr int kMaxConditions = 32;

constexpr int kCapHp = 9999;
constexpr int kCapMp = 999;

// Text limits (characters shown).
constexpr size_t kNameChars = 16;
constexpr size_t kLocationChars = 40;
constexpr size_t kStatusLineChars = 48;
constexpr size_t kStatusNameChars = 24;
constexpr size_t kTextChars = 64;      // what the message cache keeps
constexpr uint32_t kReadUnits = 256;   // longest string read from the game
constexpr size_t kKeyChars = 96;       // longest message id read

// Bounds on everything read from the game's dictionaries.
constexpr int32_t kMaxDictSlots = 1 << 20;
constexpr int kMaxChain = 64;
constexpr int32_t kMaxScan = 200000;
constexpr int32_t kScanChunk = 32;
constexpr size_t kMaxCachedTexts = 2048;
constexpr uint32_t kRetrySamples = 300;

struct Entry24 {
    int32_t hash;
    int32_t next;
    uint64_t key;
    uint64_t value;
};
static_assert(sizeof(Entry24) == kEntrySize, "Dictionary entry layout");

struct Dict {
    uint64_t buckets = 0;
    uint64_t entries = 0;
    int32_t nbuckets = 0;
    int32_t nentries = 0;
    int32_t count = 0; // used slots (live and freed), at most nentries
};

// The classic non-randomised Mono string hash (String.GetHashCode, 0x2ABBC20), masked the way
// Dictionary stores it.
int32_t MonoHash(const uint16_t* s, size_t n) {
    uint32_t h1 = 5381, h2 = 5381;
    for (size_t i = 0; i < n; i += 2) {
        h1 = ((h1 << 5) + h1) ^ s[i];
        if (i + 1 >= n) break;
        h2 = ((h2 << 5) + h2) ^ s[i + 1];
    }
    return static_cast<int32_t>((h1 + h2 * 1566083941u) & 0x7FFFFFFFu);
}

// What the page can draw: its built-in font has letters, digits and  : - . / % + ,  and a space.
// Full-width forms (U+FF01..U+FF5E) fold to ASCII first, markup the game embeds (<...>, {...},
// [...]) is dropped with its contents, whitespace and the ideographic space collapse to one space,
// everything else is dropped. `has_letter` tells whether anything but punctuation is left: a name
// not chosen yet reads as "??????" in the game (Terra in the opening), so '?' is kept (the page's
// font has it) and counts as punctuation.
std::string CleanUnits(const uint16_t* units, size_t n, size_t cap, bool* has_letter = nullptr) {
    std::string out;
    bool pending_space = false;
    bool letter = false;
    for (size_t i = 0; i < n && out.size() < cap; ++i) {
        uint32_t c = units[i];
        if (c == 0) break;
        if (c >= 0xFF01 && c <= 0xFF5E) c -= 0xFEE0;
        if (c == '<' || c == '{' || c == '[') {
            const uint32_t close = c == '<' ? '>' : (c == '{' ? '}' : ']');
            size_t j = i + 1;
            while (j < n) {
                uint32_t d = units[j];
                if (d >= 0xFF01 && d <= 0xFF5E) d -= 0xFEE0;
                if (d == close) break;
                ++j;
            }
            if (j < n) i = j; // skip the tag; an unclosed bracket only drops itself
            continue;
        }
        if (c == 0x3000 || c == 0xA0 || c == '\t' || c == '\n' || c == '\r' || c == ' ') {
            pending_space = !out.empty();
            continue;
        }
        const bool alnum = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        const bool punct = c == '.' || c == '-' || c == ':' || c == '/' || c == '%' || c == '+' || c == ',' || c == '?';
        if (!alnum && !punct) continue;
        if (pending_space) {
            if (out.size() + 1 >= cap) break;
            out.push_back(' ');
            pending_space = false;
        }
        out.push_back(static_cast<char>(c));
        letter = letter || alnum;
    }
    if (has_letter) *has_letter = letter;
    return out;
}

struct Reader {
    const EdenDsmodHostApi* host;

    bool Sane(uint64_t address) const {
        return address >= 0x1000 && address < (UINT64_C(1) << 48) && (address & 3) == 0;
    }
    bool Read(uint64_t address, void* out, size_t size) const {
        if (!Sane(address)) return false;
        return host->read_memory(host->userdata, address, out, size) == EDEN_DSMOD_TRUE;
    }
    uint64_t Ptr(uint64_t address) const {
        uint64_t v = 0;
        return Read(address, &v, sizeof(v)) && Sane(v) ? v : 0;
    }
    bool S32(uint64_t address, int32_t& out) const { return Read(address, &out, sizeof(out)); }
    bool F64(uint64_t address, double& out) const { return Read(address, &out, sizeof(out)); }

    // The singleton behind a class slot: slot -> Il2CppClass -> static fields -> instance.
    uint64_t Singleton(uint64_t slot) const {
        const uint64_t cls = Ptr(host->main_base + slot);
        const uint64_t statics = cls ? Ptr(cls + kClassStaticFields) : 0;
        return statics ? Ptr(statics) : 0;
    }

    // The UTF-16 units of a managed string, at most `max`.
    bool Units(uint64_t object, uint16_t* out, uint32_t max, uint32_t& n) const {
        n = 0;
        int32_t length = 0;
        if (!object || !S32(object + kStringLength, length) || length < 0) return false;
        uint32_t take = static_cast<uint32_t>(length);
        if (take > max) take = max;
        if (take && !Read(object + kStringChars, out, take * 2u)) return false;
        n = take;
        return true;
    }

    // A managed string as the drawable text (CleanUnits); false when nothing readable is left.
    bool Text(uint64_t object, size_t cap, std::string& out, bool* has_letter = nullptr) const {
        out.clear();
        if (has_letter) *has_letter = false;
        uint16_t units[kReadUnits];
        uint32_t n = 0;
        if (!Units(object, units, kReadUnits, n)) return false;
        out = CleanUnits(units, n, cap, has_letter);
        return true;
    }

    // A message id or other plain key: printable ASCII only.
    bool Key(uint64_t object, char* out, size_t out_size) const {
        out[0] = '\0';
        uint16_t units[kKeyChars];
        uint32_t n = 0;
        if (!Units(object, units, static_cast<uint32_t>(kKeyChars), n) || n == 0 || n >= out_size) return false;
        int32_t length = 0;
        if (!S32(object + kStringLength, length) || static_cast<uint32_t>(length) != n) return false;
        for (uint32_t i = 0; i < n; ++i) {
            if (units[i] < 0x20 || units[i] > 0x7E) return false;
            out[i] = static_cast<char>(units[i]);
        }
        out[n] = '\0';
        return true;
    }

    // List<T>: element pointers and the live count, bounded.
    int Elements(uint64_t list, uint64_t* out, int max) const {
        if (!list) return 0;
        int32_t size = 0;
        if (!S32(list + kListSize, size) || size <= 0) return 0;
        const uint64_t items = Ptr(list + kListItems);
        if (!items) return 0;
        int n = size < max ? size : max;
        for (int i = 0; i < n; ++i) out[i] = Ptr(items + kArrayFirst + 8u * i);
        return n;
    }

    // ---- Dictionary<K,V> ----
    bool Open(uint64_t dict, Dict& d) const {
        d = Dict{};
        if (!dict) return false;
        d.buckets = Ptr(dict + kDictBuckets);
        d.entries = Ptr(dict + kDictEntries);
        int32_t count = 0;
        if (!d.buckets || !d.entries || !S32(dict + kDictCount, count) ||
            !S32(d.buckets + kArrayLength, d.nbuckets) || !S32(d.entries + kArrayLength, d.nentries)) {
            return false;
        }
        if (count <= 0 || d.nbuckets <= 0 || d.nbuckets > kMaxDictSlots || d.nentries <= 0 ||
            d.nentries > kMaxDictSlots) {
            return false;
        }
        d.count = count < d.nentries ? count : d.nentries;
        return true;
    }
    bool At(const Dict& d, int32_t index, Entry24& e) const {
        if (index < 0 || index >= d.count) return false;
        return Read(d.entries + kArrayFirst + kEntrySize * static_cast<uint64_t>(index), &e, sizeof(e));
    }
    // Walks the bucket chain of `hash`; `match` decides on the entry.
    template <class Match>
    bool Chain(const Dict& d, int32_t hash, Match match, Entry24& out) const {
        int32_t i = -1;
        const uint64_t slot = static_cast<uint32_t>(hash) % static_cast<uint32_t>(d.nbuckets);
        if (!S32(d.buckets + kArrayFirst + 4u * slot, i)) return false;
        for (int guard = 0; i >= 0 && guard < kMaxChain; ++guard) {
            Entry24 e;
            if (!At(d, i, e)) return false;
            if (e.hash == hash && match(e)) {
                out = e;
                return true;
            }
            i = e.next;
        }
        return false;
    }
    // Visits live entries in chunks of kScanChunk (one read each), at most kMaxScan of them;
    // `visit` returns true to stop.
    template <class Visit>
    bool Scan(const Dict& d, Visit visit) const {
        const int32_t limit = d.count < kMaxScan ? d.count : kMaxScan;
        Entry24 chunk[kScanChunk];
        for (int32_t base = 0; base < limit; base += kScanChunk) {
            int32_t n = limit - base;
            if (n > kScanChunk) n = kScanChunk;
            if (!Read(d.entries + kArrayFirst + kEntrySize * static_cast<uint64_t>(base), chunk,
                      kEntrySize * static_cast<size_t>(n))) {
                return false;
            }
            for (int32_t k = 0; k < n; ++k) {
                if (chunk[k].hash < 0) continue; // a freed slot
                if (visit(chunk[k])) return true;
            }
        }
        return false;
    }

    // Dictionary<int-or-enum, reference>: the bucket chain first (an int hashes to itself), then a
    // bounded scan, which also covers an enum key that hashes differently.
    bool FindInt(uint64_t dict, int32_t key, uint64_t& value) const {
        Dict d;
        if (!Open(dict, d)) return false;
        Entry24 e;
        const auto same = [key](const Entry24& x) { return static_cast<int32_t>(x.key & 0xFFFFFFFFu) == key; };
        if (key >= 0 && Chain(d, key, same, e)) {
            value = Sane(e.value) ? e.value : 0;
            return value != 0;
        }
        bool found = false;
        Scan(d, [&](const Entry24& x) {
            if (!same(x)) return false;
            value = Sane(x.value) ? x.value : 0;
            found = value != 0;
            return true;
        });
        return found;
    }

    bool StringIs(uint64_t object, const uint16_t* want, uint32_t n) const {
        if (!Sane(object)) return false;
        int32_t length = 0;
        if (!S32(object + kStringLength, length) || length != static_cast<int32_t>(n)) return false;
        uint16_t have[kKeyChars];
        if (n > kKeyChars) return false;
        if (n && !Read(object + kStringChars, have, n * 2u)) return false;
        return n == 0 || memcmp(have, want, n * 2u) == 0;
    }

    // Dictionary<string, reference> by exact key. `use_hash` picks the bucket chain; otherwise a
    // bounded scan compares every key.
    bool FindString(const Dict& d, const uint16_t* key, uint32_t n, bool use_hash, uint64_t& value) const {
        Entry24 e;
        if (use_hash) {
            const int32_t hash = MonoHash(key, n);
            if (!Chain(d, hash, [&](const Entry24& x) { return StringIs(x.key, key, n); }, e)) return false;
            value = Sane(e.value) ? e.value : 0;
            return value != 0;
        }
        bool found = false;
        Scan(d, [&](const Entry24& x) {
            if (!StringIs(x.key, key, n)) return false;
            value = Sane(x.value) ? x.value : 0;
            found = value != 0;
            return true;
        });
        return found;
    }

    // Master rows: strings at +0x10 and ints at +0x18, both arrays with the length at +0x18.
    bool RowString(uint64_t row, int index, char* key, size_t key_size) const {
        key[0] = '\0';
        const uint64_t array = row ? Ptr(row + kRowStrings) : 0;
        int32_t length = 0;
        if (!array || !S32(array + kArrayLength, length) || index < 0 || index >= length) return false;
        return Key(Ptr(array + kArrayFirst + 8u * static_cast<uint64_t>(index)), key, key_size);
    }
    bool RowInt(uint64_t row, int index, int32_t& out) const {
        const uint64_t array = row ? Ptr(row + kRowInts) : 0;
        int32_t length = 0;
        if (!array || !S32(array + kArrayLength, length) || index < 0 || index >= length) return false;
        return S32(array + kArrayFirst + 4u * static_cast<uint64_t>(index), out);
    }
    // DataList row: masterList[type] -> DataElement -> DataList[id].
    uint64_t MasterRow(uint64_t master_list, int32_t type, int32_t id) const {
        uint64_t element = 0, row = 0;
        if (!FindInt(master_list, type, element)) return 0;
        const uint64_t data_list = Ptr(element + kMasterDataList);
        if (!data_list || !FindInt(data_list, id, row)) return 0;
        return row;
    }
};

// ---- Message texts ----
struct Cached {
    std::string text;
    bool found = false;
    uint32_t retry = 0;
};

struct Messages {
    uint64_t dict = 0, entries = 0;
    int32_t count = 0;
    int mode = 0; // 0 undecided, 1 bucket lookup, 2 linear scan
    uint32_t epoch = 0;
    bool ready = false; // this sample
    Dict view;
    std::unordered_map<std::string, Cached> texts;
};

void Log(const EdenDsmodHostApi* host, const char* message) {
    if (host && host->log) host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, message);  // one-off diagnostics (lookup path, a new map's keys): hosts that keep only warnings still show them
}

// Hash a live entry's own key and compare it with the stored hash. Three agreeing entries choose
// the bucket lookup; any disagreement the linear scan. No live entry yet: undecided.
int SelfTest(const Reader& r, const Dict& d) {
    int tested = 0;
    const int32_t limit = d.count < 512 ? d.count : 512;
    for (int32_t i = 0; i < limit && tested < 3; ++i) {
        Entry24 e;
        if (!r.At(d, i, e)) return 0;
        if (e.hash < 0 || !r.Sane(e.key)) continue;
        uint16_t units[kKeyChars];
        uint32_t n = 0;
        int32_t length = 0;
        if (!r.S32(e.key + kStringLength, length) || length <= 0 || length > static_cast<int32_t>(kKeyChars)) continue;
        if (!r.Units(e.key, units, static_cast<uint32_t>(kKeyChars), n) || n != static_cast<uint32_t>(length)) continue;
        if (MonoHash(units, n) != e.hash) return 2;
        ++tested;
    }
    return tested >= 1 ? 1 : 0;
}

// Once per sample: find the dictionary, drop the cache when it is a different one (a language
// change or reload), and pick the lookup path once per dictionary.
void Refresh(const Reader& r, Messages& m) {
    m.ready = false;
    const uint64_t manager = r.Singleton(kMessageManagerClassSlot);
    const uint64_t dict = manager ? r.Ptr(manager + kMessageDictionary) : 0;
    Dict d;
    if (!r.Open(dict, d)) return;
    if (dict != m.dict || d.entries != m.entries || d.count != m.count) {
        m.texts.clear();
        m.mode = 0;
        ++m.epoch;
        m.dict = dict;
        m.entries = d.entries;
        m.count = d.count;
    }
    if (m.mode == 0) {
        m.mode = SelfTest(r, d);
        if (m.mode == 1) {
            Log(r.host, "FF6 companion: message lookup by hash (self-test passed)");
        } else if (m.mode == 2) {
            Log(r.host, "FF6 companion: message lookup by linear scan (hash self-test failed)");
        }
    }
    if (m.mode == 0) return;
    m.view = d;
    m.ready = true;
}

// The text of a message id, cleaned; false when it is empty or unknown.
bool Message(const Reader& r, Messages& m, uint32_t now, const char* key, std::string& out) {
    out.clear();
    if (!key || !key[0] || !m.ready) return false;
    const auto it = m.texts.find(key);
    if (it != m.texts.end()) {
        if (it->second.found || now < it->second.retry) {
            out = it->second.text;
            return !out.empty();
        }
    }
    uint16_t units[kKeyChars];
    uint32_t n = 0;
    for (; key[n] && n < kKeyChars; ++n) units[n] = static_cast<uint8_t>(key[n]);
    if (key[n]) return false;
    Cached entry;
    uint64_t value = 0;
    if (r.FindString(m.view, units, n, m.mode == 1, value)) {
        entry.found = true;
        r.Text(value, kTextChars, entry.text);
    } else {
        entry.retry = now + kRetrySamples;
    }
    if (m.texts.size() >= kMaxCachedTexts) m.texts.clear();
    out = entry.text;
    m.texts[key] = std::move(entry);
    return !out.empty();
}

std::string Cap(const std::string& text, size_t cap) {
    if (text.size() <= cap) return text;
    std::string cut = text.substr(0, cap);
    while (!cut.empty() && cut.back() == ' ') cut.pop_back();
    return cut;
}

// ---- Location ----
struct Location {
    int32_t map_id = -1;
    uint32_t epoch = ~0u;
    uint32_t retry = 0;
    bool done = false;
    std::string area, map, text;
    int32_t logged_map = -1;
    std::string logged_sig;
};

void ResolveLocation(const Reader& r, Messages& m, Location& loc, uint32_t now, int32_t map_id) {
    if (map_id == loc.map_id && loc.epoch == m.epoch && (loc.done || now < loc.retry)) return;
    loc.map_id = map_id;
    loc.epoch = m.epoch;
    loc.done = false;
    loc.retry = now + 60;
    loc.area.clear();
    loc.map.clear();
    loc.text.clear();

    const uint64_t master = r.Singleton(kMasterManagerClassSlot);
    const uint64_t master_list = master ? r.Ptr(master + kMasterList) : 0;
    const uint64_t map_row = master_list ? r.MasterRow(master_list, kDataTypeMap, map_id) : 0;
    char map_key[kKeyChars] = "", area_key[kKeyChars] = "";
    int32_t area_id = -1;
    bool have_area_row = false;
    if (map_row) {
        r.RowString(map_row, kMapTitleString, map_key, sizeof(map_key));
        if (r.RowInt(map_row, kMapAreaIdInt, area_id)) {
            const uint64_t area_row = r.MasterRow(master_list, kDataTypeArea, area_id);
            if (area_row) {
                have_area_row = true;
                r.RowString(area_row, kAreaNameString, area_key, sizeof(area_key));
            }
        }
    }
    std::string area, map;
    if (m.ready) {
        Message(r, m, now, area_key, area);
        Message(r, m, now, map_key, map);
    }
    loc.area = Cap(area, kLocationChars);
    loc.map = Cap(map, kLocationChars);
    if (!loc.area.empty() && !loc.map.empty() && loc.area != loc.map) {
        loc.text = loc.area + " - " + loc.map;
    } else {
        loc.text = loc.area.empty() ? loc.map : loc.area;
    }
    loc.done = map_row && have_area_row && m.ready;

    // Once per new place (and again if its texts change): the raw keys, for checking on a device.
    char sig[3 * kKeyChars + 96];
    snprintf(sig, sizeof(sig), "map=%d area_id=%d map_key='%s' area_key='%s' map='%s' area='%s' row=%d/%d",
             map_id, area_id, map_key, area_key, loc.map.c_str(), loc.area.c_str(), map_row ? 1 : 0,
             have_area_row ? 1 : 0);
    if (map_id != loc.logged_map || loc.logged_sig != sig) {
        loc.logged_map = map_id;
        loc.logged_sig = sig;
        char line[sizeof(sig) + 32];
        snprintf(line, sizeof(line), "FF6 companion: location %s", sig);
        Log(r.host, line);
    }
}

// ---- Party ----
const char* ConditionLabel(int32_t type) {
    switch (type) {
    case 6: return "Mute";
    case 7: return "Sleep";
    case 8: return "Paralyze";
    case 9: return "Dark";
    case 10: return "Poison";
    case 11: return "Petrify";
    case 12: return "Confuse";
    case 13: return "Vanish";
    case 14: return "Image";
    case 15: return "Haste";
    case 16: return "Slow";
    case 17: return "Stop";
    case 25: return "Regen";
    case 34: return "Zombie";
    case 401: return "Imp";
    case 402: return "Frog";
    case 403: return "Pig";
    case 404: return "Doom";
    case 406: return "Curse";
    case 409: return "Float";
    case 410: return "Berserk";
    case 412: return "Shell";
    case 413: return "Reflect";
    case 423: return "Protect";
    case 602: return "Reraise";
    default: return nullptr;
    }
}

// The name the player sees: the saved name, else the character's default name through the
// message table. Empty when neither is available.
std::string CharacterName(const Reader& r, Messages& m, uint32_t now, uint64_t character, uint64_t osave,
                          uint64_t master_list) {
    std::string name;
    bool letter = false;
    if (osave && r.Text(r.Ptr(osave + kCharSaveName), kNameChars, name, &letter) && letter) return name;
    uint64_t status = r.Ptr(character + kCharStatusRow);
    int32_t status_id = 0;
    if (!status && osave && master_list && r.S32(osave + kCharSaveStatusId, status_id) && status_id > 0) {
        status = r.MasterRow(master_list, kDataTypeCharacterStatus, status_id);
    }
    char key[kKeyChars];
    if (!status || !r.RowString(status, kNameString, key, sizeof(key))) return std::string();
    std::string text;
    if (!Message(r, m, now, key, text)) return std::string();
    return Cap(text, kNameChars);
}

// Names of the member's current status effects, joined, and how many there are. Dying and
// UnableFight are battle markers (KO is read from HP).
std::string StatusLine(const Reader& r, Messages& m, uint32_t now, uint64_t param, int& count) {
    count = 0;
    uint64_t conds[kMaxConditions];
    const int n = r.Elements(r.Ptr(param + kParamConditionList), conds, kMaxConditions);
    std::string line;
    std::vector<std::string> seen;
    for (int i = 0; i < n; ++i) {
        const uint64_t cond = conds[i];
        if (!cond) continue;
        const uint64_t ints = r.Ptr(cond + kRowInts);
        int32_t length = 0, type = 0;
        if (!ints || !r.S32(ints + kArrayLength, length) || length <= kConditionTypeInt ||
            !r.S32(ints + kArrayFirst + 4u * kConditionTypeInt, type)) {
            continue;
        }
        if (type == 0 || type == 4 || type == 5) continue;
        std::string name;
        char key[kKeyChars];
        if (r.RowString(cond, kNameString, key, sizeof(key))) Message(r, m, now, key, name);
        name = Cap(name, kStatusNameChars);
        if (name.empty()) {
            const char* label = ConditionLabel(type);
            if (!label) continue; // an internal marker with no name
            name = label;
        }
        bool duplicate = false;
        for (const auto& s : seen) duplicate = duplicate || s == name;
        if (duplicate) continue;
        seen.push_back(name);
        ++count;
        if (line.empty()) {
            line = Cap(name, kStatusLineChars);
        } else if (line.size() + 2 + name.size() <= kStatusLineChars) {
            line += ", ";
            line += name;
        }
    }
    return line;
}

int32_t Clamp(int64_t v, int32_t lo, int32_t hi) { return static_cast<int32_t>(v < lo ? lo : (v > hi ? hi : v)); }

// Maximum HP or MP without the passive-ability percentage:
//   natural   = clamp(0, cap, saveData extra + base maximum)
//   confirmed = min(cap, natural + temporary + Parameters[Equipment] term)
// A term that cannot be read is left out.
int32_t MaxValue(const Reader& r, uint64_t param, uint64_t base_off, uint64_t extra_off, uint64_t temp_off,
                 uint64_t entry_off, int32_t cap) {
    int32_t base = 0, extra = 0, temp = 0, equip = 0;
    r.S32(param + base_off, base);
    const uint64_t sd = r.Ptr(param + kParamSaveData);
    if (!sd || !r.S32(sd + extra_off, extra)) extra = 0;
    r.S32(param + temp_off, temp);
    uint64_t value = 0;
    if (r.FindInt(r.Ptr(param + kParamParameters), kParameterTypeEquipment, value) &&
        !r.S32(value + entry_off, equip)) {
        equip = 0;
    }
    const int32_t natural = Clamp(static_cast<int64_t>(extra) + base, 0, cap);
    return Clamp(static_cast<int64_t>(natural) + temp + equip, 0, cap);
}

// ---- Battle input: what the game's own menus offer, and the taps that walk its cursor there ----
constexpr uint64_t kInfoCommand = 0x40;        // BattleInfomationController -> BattleCommandSelectController
constexpr uint64_t kInfoTarget = 0x48;         // -> BattleTargetSelectController
constexpr uint64_t kInfoItem = 0x50;           // -> BattleItemInfomationController
constexpr uint64_t kInfoAbility = 0x70;        // -> BattleQuantityAbilityInfomationController
constexpr uint64_t kCmdContentList = 0x40;     // List<BattleCommandSelectContentController>
constexpr uint64_t kCmdTabMachine = 0x48;      // tab state machine: Change 1, Normal 2, Defence 3, Manipulate 4
constexpr uint64_t kCmdCursor = 0x68;          // Cursor; its index at +0x18
constexpr uint64_t kCmdContentEnabled = 0x30;  // byte
constexpr uint64_t kCursorIndex = 0x18;
constexpr uint64_t kAbilityCommand = 0x40;     // the Command that opened the list
constexpr uint64_t kAbilityCursors = 0x68;     // List<Cursor>
constexpr uint64_t kAbilityCursorSel = 0x70;   // int: which cursor
constexpr uint64_t kAbilityMachine = 0x78;     // quantity state machine: UseSelect 2
constexpr uint64_t kAbilityData = 0x80;        // List<OwnedAbility>
constexpr uint64_t kAbilityContents = 0x88;    // List<BattleAbilityInfomationContentController>
constexpr uint64_t kAbilityContentEnabled = 0x28;  // byte
constexpr uint64_t kOwnedAbilityRow = 0x10, kOwnedAbilityContent = 0x18, kOwnedAbilitySave = 0x20;
constexpr uint64_t kAbilitySaveName = 0x20;    // custom name (string), usually null
constexpr int kAbilityUseValueInt = 8;
constexpr uint64_t kItemMachine = 0x50;        // item state machine: UseSelect 1
constexpr uint64_t kItemCursor = 0xB0;
constexpr uint64_t kItemDisplay = 0xE0;        // List<ItemListContentData>
constexpr uint64_t kItemMachineMode = 0xE8;    // byte: the throw / machine list (3 columns)
constexpr uint64_t kItemRowName = 0x20, kItemRowCount = 0x38;
constexpr uint64_t kTargetMachine = 0xE0, kTargetCursor = 0xD8, kTargetPlayers = 0xA0, kTargetEnemyId = 0x128;
constexpr uint64_t kUnitUniqueId = 0x68;
constexpr int kMonsterCursorX = 1, kMonsterCursorY = 2;
constexpr int kCmdSlots = 8;
constexpr int kEntrySlots = 18;                // 3 columns x 6 rows: the page of a 3-column list (magic, machine items)
constexpr int kItemSlots = 14;                 // 2 columns x 7 rows: the page of the item list
// Whole rows only, so a page never cuts a row of the game's grid.
constexpr int PageSlots(int cols) { return cols == 3 ? kEntrySlots : kItemSlots; }
constexpr int kMaxEntries = 99;
constexpr uint64_t kPressSpacingMs = 320;      // the game wants >= 250 ms between cursor steps

enum Btn { kBtnNone = -1, kBtnA, kBtnB, kBtnUp, kBtnDown, kBtnLeft, kBtnRight, kBtnCount };
const char* const kBtnPoints[kBtnCount] = {"bc.drv.a", "bc.drv.b", "bc.drv.up", "bc.drv.down", "bc.drv.left", "bc.drv.right"};

struct ListEntry {
    std::string name;
    bool enabled = true;
    int cost = -1;
};

struct EnemyPos {
    int32_t uid = 0, x = 0, y = 0;
};

// What the player can choose now, read from the game each sample.
struct BattleInput {
    int mode = 0;  // 0 nothing to choose, 1 commands, 2 spells and abilities, 3 items, 4 targets, 5 another screen (Back only)
    uint64_t active = 0;
    std::string title;
    int cursor = -1, count = 0, cols = 1, tab = 0, slots = kEntrySlots;
    bool wrap = false;
    std::vector<ListEntry> cmds;  // mode 1
    int first = 0;                // the index of ents[0] in the whole list
    std::vector<ListEntry> ents;  // modes 2 and 3: the page shown
    int tstate = 0;               // mode 4: the target controller's state
    int enemy_tap = 0;            // mode 4: 1 pick one, 2 a group (a tap confirms), 0 none
    int party_tap = 0;
    int32_t cur_uid = 0;
    int cur_player = -1;
    std::vector<EnemyPos> enemies;
    int party_tidx[kMaxParty] = {-1, -1, -1, -1};
    int party_n = 0;
};

struct Drive {
    int kind = 0;  // 0 idle, 1 an entry of the open list, 2 an enemy, 3 a party member, 4 confirm a group, 5 back
    int want = -1;
    int32_t uid = 0;
    int mode = 0, count = 0;
    uint64_t active = 0;
    uint64_t start = 0, next = 0, sent = 0;
    int presses = 0, stuck = 0, last_dir = -1, last_pos = -1, last_dist = -1, bad = 0;
};

// ---- Reference pages ----
constexpr int kRefRows = 20;            // entries on a page (2 columns of 10)
constexpr int kRefTabs = 4;             // Items, Key items, Espers, Magic
constexpr uint64_t kRefIntervalMs = 500;
constexpr uint64_t kUdmNormalItems = 0x10;
constexpr uint64_t kUdmImportantItems = 0x18;
constexpr uint64_t kUdmMagicStones = 0x48;
constexpr uint64_t kItemSortId = 0x20;
constexpr uint64_t kItemSaveData = 0x80;
constexpr uint64_t kItemContent = 0x88;
constexpr uint64_t kItemSaveCount = 0x14;
constexpr uint64_t kCharAbilityList = 0x10;
constexpr uint64_t kCharSaveMagicStone = 0x98;
constexpr uint64_t kAbilitySaveLevel = 0x18;
constexpr int kContentIdInt = 0;
constexpr int kContentTypeInt = 2;
constexpr int kContentDescriptionString = 2;
constexpr int32_t kContentTypeItem = 1;
constexpr int32_t kDataTypeContent = 7;
constexpr int32_t kDataTypeCommand = 15;
constexpr int32_t kDataTypeAbilityGroup = 32;
constexpr int32_t kMagicCommandId = 7;
constexpr int kCommandLevelInt = 1;
constexpr int kCommandAbilityGroupInt = 7;
constexpr int kAbilityGroupIdInt = 1;
constexpr int kAbilityGroupTypeInt = 2;
constexpr int kAbilitySortInt = 1;
constexpr int kAbilityLevelInt = 2;
constexpr int kAbilityTypeInt = 4;
constexpr int kMaxRefEntries = 600;
constexpr int kMaxAbilities = 512;
constexpr int kMaxMagicTypes = 8;
constexpr int32_t kSkillLearned = 100;
constexpr size_t kRefNameChars = 24;
constexpr size_t kRefDescChars = 200;

struct RefRow {
    std::string name, tag;
    uint64_t content = 0; // the Content row, for the description
};

struct RefState {
    int tab = 0, chr = 0, page = 0, sel = -1;
    bool dirty = true;
    uint64_t next_ms = 0;
    int total = 0;
    std::vector<RefRow> rows;   // the page shown
    std::string title, desc;
    int32_t magic_level = 0;
    std::vector<int32_t> magic_types;
    uint64_t party_chars[kMaxParty] = {};
    std::string party_names[kMaxParty];
    int party_n = 0;
    int logged_key = -1;        // the (tab, count, member) last logged
};

// ---- Field minimap (texture readback, runtime 24) ----
// The game draws the field minimap with CameraFieldMinimapRT into a 1024 x 1024 RGBA8 render texture (the
// rendered area is a square of about 592 texels, one texel per world unit, around the party; the rest of
// the texture is black) and shows a MapConstants.MinimapSize (544 x 544) crop of it, tinted, in the corner.
// The module asks the host for a CPU copy of that texture a few times a second while a game is loaded and no
// fight runs, cuts the 592 x 592 square out and serves it to the Map page as the image "module:ff6map:<n>"
// (n changes with every new picture, which reloads the page's image). Read only: nothing is written to the
// game. The party is at the centre of the picture the game renders, so the page draws its marker there.
constexpr uint32_t kMapTexSide = 1024;
constexpr uint32_t kMapTexBytes = kMapTexSide * kMapTexSide * 4;
constexpr uint32_t kMapView = 592;  // the square the game renders, in texels
constexpr uint32_t kMapShown = 512;  // the part of it the page shows; the rest (40 texels a side) is the margin the picture slides over
constexpr uint32_t kMapSelector = EDEN_DSMOD_TEXTURE_REQUIRE_RENDER_TARGET | EDEN_DSMOD_TEXTURE_REQUIRE_REDRAWN;
constexpr uint32_t kMapIntervalMs = 150;
constexpr int kMapWaiting = 0, kMapOk = 1, kMapNotFound = 2, kMapUnsupported = 3, kMapNone = 4;
constexpr int32_t kAreaWorldMap = 0;  // MapConstants.AreaType.WorldMap (UserDataManager.CurrentAreaType); the field minimap is not drawn there
constexpr uint64_t kMapSettleMs = 4000;
// The world map (1.0.0). On the world map the game shows no render texture but GpsOverlayController's static 800 x 800 sprite
// (GpsOverlayController.GpsUiSize; BC3 on the Switch, so a plain readback cannot name it) and a player dot at GpsEntityMonitor.GetGpsPosition(),
// which the game keeps in the monitor's uiPositoin (+0x20 / +0x24), in that 800 unit space (notes-minimap.md section 9). The picture is read
// once a session with the Peanuts extension flag that decodes block-compressed textures; a host that does not know it (Eden's own runtime)
// answers INVALID and the page keeps "No map here" on the world map.
constexpr uint32_t kWorldSide = 800;
constexpr uint32_t kWorldBytes = kWorldSide * kWorldSide * 4;

// The waiting page's picture (1.0.1): the game's own gallery illustration of Terra on the Magitek armor over Narshe
// (Amano), read from the player's romfs when the page asks for it, so the package carries no game art. The bundle holds
// one Texture2D (1728 x 972, BC3, block-linear); the opaque 1322 columns in its middle are served.
constexpr char kArtKey[] = "module:ff6art:";
constexpr char kArtBundle[] = "romfs:/Data/StreamingAssets/aa/Switch/gl_ff6_c002_c00_assets_all.bundle";

bool LoadArt(const EdenDsmodHostApi* host, std::vector<uint8_t>& out, uint32_t& w, uint32_t& h) {
    if (!host || !host->read_romfs) return false;
    const uint64_t size = host->read_romfs(host->userdata, kArtBundle, 0, nullptr, 0);
    if (size == 0 || size > (8u << 20)) return false;
    const ff6_unity::ReadAt read = [host](uint64_t at, void* dst, size_t n) {
        return host->read_romfs(host->userdata, kArtBundle, at, dst, n);
    };
    ff6_unity::Bundle bundle;
    ff6_unity::Texture tex;
    std::vector<uint8_t> rgba;
    if (!ff6_unity::ReadBundle(size, read, bundle) || !ff6_unity::BundleTexture(bundle, tex, rgba)) return false;
    bundle = {};
    h = static_cast<uint32_t>(tex.height);
    return ff6_unity::CropOpaqueColumns(rgba, static_cast<uint32_t>(tex.width), h, out, w);
}
// EDEN_DSMOD_TEXTURE_DECODE_BLOCKS (bit 4): a Peanuts Native extension to the texture readback flags. It is not in Eden's
// dsmod_module_extensions.h, so it is defined here and the module builds against Eden's own headers; Eden Duo rejects the unknown
// flag with INVALID and the module then stops asking and the page keeps "No map here" on the world map.
constexpr uint32_t kTexDecodeBlocks = 1u << 4;
constexpr int kMapWorld = 5;
constexpr uint64_t kWorldRetryMs = 1000;
constexpr uint32_t kWorldFailuresBeforeNone = 6;

struct MapView {
    EdenDsmodHostTextureApi api{};
    bool configured = false;
    uint64_t ticket = 0;
    uint64_t next_ms = 0;
    uint32_t failures = 0;         // requests in a row that found no picture
    uint32_t logged = 0;           // bit per kind of failure already logged
    int state = -1;
    std::vector<uint8_t> buffer;   // poll target (the whole texture)
    std::mutex mutex;              // guards shown / key_n against load_image (asset worker)
    std::vector<uint8_t> shown;    // kMapView^2 RGBA, the picture the key names
    uint64_t key_n = 0;
    int dir = 0;                   // the arrow the game draws: 0 up, 1 right, 2 down, 3 left (the last one read)
    float mark_x = 0, mark_y = 0;  // the marker's offset from the picture's centre in texels, y down
    // The minimap camera's place in world units (x right, y up), this sample; not ok when it cannot be derived.
    bool cam_ok = false;
    double cam_x = 0, cam_y = 0;
    bool req_ok = false;           // the camera when the pending request was issued (the copy is taken at the next present)
    double req_x = 0, req_y = 0;
    bool shown_ok = false;         // the camera of the pixels of `shown`: the camera sampled when its request was issued (guarded by `mutex` with shown)
    double shown_x = 0, shown_y = 0;
    bool served_ok = false;        // the same for the picture LoadImage last handed to the page: the page slides that one
    double served_x = 0, served_y = 0;
    double view_x = 0.5, view_y = 0.5;  // the window's centre last published, as fractions of the picture
    // Scene changes: the game keeps its field minimap render target resident after it stops drawing it (on the world map,
    // in the airship), and the host's REDRAWN flag is sticky, so a copy of it is the last town's picture. A new scene's copies are
    // taken only once they differ from the last picture shown (or after kMapSettleMs).
    int64_t scene = -1;
    bool settling = false;
    uint64_t settle_until = 0, pre_hash = 0;
    // The world map's picture (guarded by `mutex` with `world`): read once, the same for the whole session.
    uint64_t wticket = 0, wnext_ms = 0;
    uint32_t wfailures = 0;
    bool world_ok = false;         // `world` holds the picture
    bool world_denied = false;     // the host refused the request outright (INVALID: no block decoding): never asked again
    std::vector<uint8_t> world;    // kWorldSide^2 RGBA, rows top down as the picture is drawn
    std::vector<uint8_t> wtmp;     // poll target
    float world_x = 0, world_y = 0;  // the game's dot on it, in its 800 unit space (the monitor's uiPositoin)
    bool world_pos_ok = false;
};

struct Instance {
    int frames;
    uint32_t samples;
    Messages messages;
    Location location;
    uint32_t warned; // one bit per battle chain that has logged its first failure
    BattleInput bi;  // what the battle menus offer now (read each sample)
    Drive drive;     // the tap being walked to the game's cursor
    int press = kBtnNone;  // the press requested this sample
    int page = 0, last_cursor = -2, last_mode = 0;  // the list page shown
    RefState ref;
    bool in_battle = false;
    int32_t area_type = -1, map_id_now = -1;  // this sample's; -1 without a game
    bool ready = false;  // a game with a party is loaded
    MapView map;
    uint64_t udm = 0, master_list = 0; // this sample; 0 when no game is loaded
    // The guest helper's mailbox (Configure); not ok when the plan was not installed for this build.
    struct HelperIo {
        void* userdata = nullptr;
        EdenDsmodBool (*load_u32)(void*, uint32_t, uint32_t*) = nullptr;
        EdenDsmodBool (*store_u32)(void*, uint32_t, uint32_t) = nullptr;
        bool ok = false;
    } helper;
    uint32_t helper_hb = 0, helper_hb_samples = 0;  // the last heartbeat and the samples since it moved
    int hide_last = -1;                             // the option as last logged (-1 = not yet)
    uint32_t hide_held_last = 0xFFFFFFFFu;          // the helper's held mask as last logged
    bool detached = false;                          // Destroy ran: the lease is not renewed any more
    bool art = false;                               // the gallery bundle is in the romfs (ff6.art)
    uint32_t art_probes = 0;                        // samples spent looking for it
    std::atomic<bool> art_failed{false};            // the bundle is there but did not decode: the 1.0.0 card instead
};

void PublishInt(const EdenDsmodHostApi* host, const char* name, int64_t value) {
    host->publish_i64(host->userdata, name, value);
}

void PublishText(const EdenDsmodHostApi* host, const char* name, const char* value) {
    host->publish_text(host->userdata, name, value);
}

// ---- Hide battle menu on top (0.7.0) ----
// The only thing this module ever sets in the game's process, and only through the helper's mailbox:
// the option bit and the lease. The helper does the rest (and gives the windows back when the option
// is off, the lease runs out or the game restarts).
bool HelperLoad(const Instance& self, uint32_t offset, uint32_t& value) {
    return self.helper.ok && self.helper.load_u32(self.helper.userdata, offset, &value) == EDEN_DSMOD_TRUE;
}
bool HelperStore(const Instance& self, uint32_t offset, uint32_t value) {
    return self.helper.ok && self.helper.store_u32(self.helper.userdata, offset, value) == EDEN_DSMOD_TRUE;
}

// Every sample: the option word, the lease, and the values the page binds. ff6.hide_state: 0 helper
// not available (plan not installed, or the game is not running frames), 1 option off, 2 option on.
void ServiceHelper(Instance& self, const EdenDsmodHostApi* host) {
    namespace hm = ff6_helper_mailbox;
    int state = 0;
    uint32_t held = 0, game_state = 0xFFFFFFFFu;
    if (!self.helper.ok && self.hide_last == -1) {
        self.hide_last = 0;
        Log(host, "FF6 companion: no helper mailbox (the load plan is not installed for this build): hide option unavailable");
    }
    if (self.helper.ok) {
        uint32_t hb = 0;
        if (HelperLoad(self, hm::OffHeartbeat, hb)) {
            if (hb != self.helper_hb) {
                self.helper_hb = hb;
                self.helper_hb_samples = 0;
            } else if (self.helper_hb_samples < 1000000) {
                ++self.helper_hb_samples;
            }
            const bool on = host->get_i64 && host->get_i64(host->userdata, "@flag:ff6.hide_menu", 0) != 0;
            const bool want = on && !self.detached;
            HelperStore(self, hm::OffHideLease, hb + hm::HideLeaseFrames);
            HelperStore(self, hm::OffHideOn, want ? 1u : 0u);
            // The helper counts frames of MainGame.LateUpdate; a count that does not move for two
            // seconds of samples is a game that is not running frames (loading): not available.
            state = hb != 0 && self.helper_hb_samples < 120 ? (want ? 2 : 1) : 0;
            HelperLoad(self, hm::OffDiagHeld, held);
            HelperLoad(self, hm::OffDiagState, game_state);
            if (self.hide_last != (want ? 1 : 0)) {
                self.hide_last = want ? 1 : 0;
                Log(host, want ? "FF6 companion: hide battle menu on top: on" : "FF6 companion: hide battle menu on top: off");
            }
            if (held != self.hide_held_last) {
                self.hide_held_last = held;
                char line[96];
                snprintf(line, sizeof(line), "FF6 companion: battle menu windows held 0x%02X (info state %d)", held,
                         static_cast<int>(game_state));
                Log(host, line);
            }
        }
    }
    PublishInt(host, "ff6.hide_state", state);
    PublishInt(host, "ff6.menu_hidden", held);
}

// Gives the windows back at once (Destroy): option off, lease at the current heartbeat.
void DetachHelper(Instance& self) {
    namespace hm = ff6_helper_mailbox;
    uint32_t hb = 0;
    if (HelperLoad(self, hm::OffHeartbeat, hb)) HelperStore(self, hm::OffHideLease, hb);
    HelperStore(self, hm::OffHideOn, 0);
    self.detached = true;
}

// ---- Battle ----
// One byte of a guest object (Reader::Sane wants 4-byte alignment, so the aligned word is read).
bool ByteAt(const Reader& r, uint64_t address, uint8_t& out) {
    uint32_t word = 0;
    if (!r.Read(address & ~UINT64_C(3), &word, sizeof(word))) return false;
    out = static_cast<uint8_t>((word >> (8 * (address & 3))) & 0xFF);
    return true;
}

// StateMachine<T> -> current State -> Tag; false when the machine is not set up.
bool StateTagOf(const Reader& r, uint64_t machine, int32_t& tag) {
    const uint64_t current = machine ? r.Ptr(machine + kMachineCurrent) : 0;
    return current && r.S32(current + kStateTag, tag);
}

void WarnOnce(Instance& self, const EdenDsmodHostApi* host, uint32_t bit, const char* message) {
    if (self.warned & bit) return;
    self.warned |= bit;
    Log(host, message);
}

void PublishBattleNone(const EdenDsmodHostApi* host) {
    char key[48];
    PublishInt(host, "battle.active", 0);
    PublishInt(host, "battle.mode", 0);
    PublishInt(host, "battle.wait", 0);
    PublishInt(host, "battle.menu", 0);
    PublishInt(host, "battle.sub", 0);
    PublishInt(host, "battle.atb_max", 100);
    PublishText(host, "battle.active_name", "");
    for (int k = 0; k < kMaxEnemies; ++k) {
        snprintf(key, sizeof(key), "enemy%d.present", k);
        PublishInt(host, key, 0);
    }
    for (int k = 0; k < kMaxParty; ++k) {
        snprintf(key, sizeof(key), "bparty%d.present", k);
        PublishInt(host, key, 0);
        snprintf(key, sizeof(key), "bparty%d.active", k);
        PublishInt(host, key, 0);
        snprintf(key, sizeof(key), "bparty%d.has_mp", k);
        PublishInt(host, key, 0);
    }
}

struct GaugeEntry {
    uint64_t unit;
    float value;
};

struct EnemyRow {
    std::string name, status;
    int32_t hp, max_hp;
    int status_n;
    int32_t uid, x, y;  // BattleEnemyData.UniqueId and the Monster row's cursor position
};

// ---- Battle input ----
uint64_t NowMs() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// The List<T> element at `index` (a pointer), 0 when out of range.
uint64_t ListAt(const Reader& r, uint64_t list, int index) {
    int32_t size = 0;
    if (!list || index < 0 || !r.S32(list + kListSize, size) || index >= size) return 0;
    const uint64_t items = r.Ptr(list + kListItems);
    return items ? r.Ptr(items + kArrayFirst + 8u * static_cast<uint64_t>(index)) : 0;
}

int ListSize(const Reader& r, uint64_t list) {
    int32_t size = 0;
    return list && r.S32(list + kListSize, size) && size > 0 && size <= kMaxEntries ? size : 0;
}

bool FlagAt(const Reader& r, uint64_t address, bool fallback) {
    uint8_t b = 0;
    return ByteAt(r, address, b) ? b != 0 : fallback;
}

// The game's own name of a Command or Content row (its first string is the message id).
std::string RowName(const Reader& r, Messages& m, uint32_t now, uint64_t row) {
    char key[kKeyChars];
    std::string text;
    if (row && r.RowString(row, kNameString, key, sizeof(key))) Message(r, m, now, key, text);
    return text.empty() ? std::string("?") : Cap(text, 18);
}

// The entries of the page shown of a spell / ability or item list.
void ReadWindow(const Reader& r, Messages& m, uint32_t now, uint64_t info, BattleInput& b) {
    b.ents.clear();
    for (int i = b.first; i < b.count && i < b.first + b.slots; ++i) {
        ListEntry e;
        if (b.mode == 2) {
            const uint64_t ac = r.Ptr(info + kInfoAbility);
            const uint64_t owned = ListAt(r, r.Ptr(ac + kAbilityData), i);
            if (owned) {
                bool letter = false;
                std::string custom;
                const uint64_t save = r.Ptr(owned + kOwnedAbilitySave);
                if (save && r.Text(r.Ptr(save + kAbilitySaveName), 18, custom, &letter) && letter) e.name = custom;
                if (e.name.empty()) e.name = RowName(r, m, now, r.Ptr(owned + kOwnedAbilityContent));
                int32_t cost = 0;
                const uint64_t arow = r.Ptr(owned + kOwnedAbilityRow);
                const bool got = r.RowInt(arow, kAbilityUseValueInt, cost);
                if (got && cost > 0) e.cost = cost;  // no tag for a free ability (Magitek)
            }
            const uint64_t content = ListAt(r, r.Ptr(ac + kAbilityContents), i);
            e.enabled = content ? FlagAt(r, content + kAbilityContentEnabled, true) : true;
        } else {
            const uint64_t ic = r.Ptr(info + kInfoItem);
            const uint64_t row = ListAt(r, r.Ptr(ic + kItemDisplay), i);
            bool letter = false;
            if (row) r.Text(r.Ptr(row + kItemRowName), 20, e.name, &letter);
            int32_t n = 0;
            if (row && r.S32(row + kItemRowCount, n) && n > 0 && n < 1000) e.cost = n;
        }
        if (e.name.empty()) e.name = "?";
        b.ents.push_back(std::move(e));
    }
}

// The command menu, spell list, item list or target choice the game has open for the active character.
// `party` are the battle party's units in the order the page shows them.
void ReadInput(Instance& self, const Reader& r, uint32_t now, uint64_t menu, int32_t menu_state, int32_t sub_state,
               uint64_t selected, const std::string& active_name, const uint64_t* party, int party_n,
               const std::vector<EnemyRow>& rows) {
    BattleInput& b = self.bi;
    b = BattleInput{};
    const uint64_t info = menu ? r.Ptr(menu + kMenuInfo) : 0;
    if (!info || menu_state != kMenuCommandSelecting || !selected) {
        self.last_mode = 0;
        return;
    }
    b.active = selected;
    char buf[160];
    switch (sub_state) {
    case 1: {
        b.mode = 1;
        const uint64_t cs = r.Ptr(info + kInfoCommand);
        int32_t tab = 0;
        StateTagOf(r, r.Ptr(cs + kCmdTabMachine), tab);
        b.tab = tab;
        const uint64_t list = r.Ptr(cs + (tab == 1 ? 0x88 : tab == 3 ? 0x90 : tab == 4 ? 0x98 : 0x80));
        b.count = ListSize(r, list);
        const uint64_t cursor = r.Ptr(cs + kCmdCursor);
        int32_t cur = -1;
        if (!cursor || !r.S32(cursor + kCursorIndex, cur)) cur = -1;
        b.cursor = cur;
        b.wrap = true;
        const uint64_t contents = r.Ptr(cs + kCmdContentList);
        for (int i = 0; i < b.count && i < kCmdSlots; ++i) {
            ListEntry e;
            e.name = RowName(r, self.messages, now, ListAt(r, list, i));
            const uint64_t content = ListAt(r, contents, i);
            e.enabled = content ? FlagAt(r, content + kCmdContentEnabled, true) : true;
            b.cmds.push_back(std::move(e));
        }
        snprintf(buf, sizeof(buf), "%s  %s", active_name.c_str(),
                 tab == 1 ? "Change" : tab == 3 ? "Defend" : tab == 4 ? "Control" : "Commands");
        b.title = buf;
        break;
    }
    case 4: {
        const uint64_t ac = r.Ptr(info + kInfoAbility);
        int32_t q = 0;
        if (!ac || !StateTagOf(r, r.Ptr(ac + kAbilityMachine), q) || q != 2) {
            b.mode = 5;
            break;
        }
        b.mode = 2;
        b.cols = 3;
        b.count = ListSize(r, r.Ptr(ac + kAbilityData));
        int32_t sel = 0, cur = -1;
        const uint64_t cursor = r.S32(ac + kAbilityCursorSel, sel) ? ListAt(r, r.Ptr(ac + kAbilityCursors), sel) : 0;
        if (!cursor || !r.S32(cursor + kCursorIndex, cur)) cur = -1;
        b.cursor = cur;
        b.title = active_name + "  " + RowName(r, self.messages, now, r.Ptr(ac + kAbilityCommand));
        break;
    }
    case 2: {
        const uint64_t ic = r.Ptr(info + kInfoItem);
        int32_t q = 0;
        if (!ic || !StateTagOf(r, r.Ptr(ic + kItemMachine), q) || q != 1) {
            b.mode = 5;
            break;
        }
        b.mode = 3;
        b.cols = FlagAt(r, ic + kItemMachineMode, false) ? 3 : 2;
        b.count = ListSize(r, r.Ptr(ic + kItemDisplay));
        int32_t cur = -1;
        const uint64_t cursor = r.Ptr(ic + kItemCursor);
        if (!cursor || !r.S32(cursor + kCursorIndex, cur)) cur = -1;
        b.cursor = cur;
        b.title = active_name + "  Items";
        break;
    }
    case 3:
    case 5:
    case 6: {
        b.mode = 4;
        const uint64_t tc = r.Ptr(info + kInfoTarget);
        int32_t ts = 0, cur = -1;
        StateTagOf(r, r.Ptr(tc + kTargetMachine), ts);
        b.tstate = ts;
        const uint64_t cursor = r.Ptr(tc + kTargetCursor);
        if (!cursor || !r.S32(cursor + kCursorIndex, cur)) cur = -1;
        b.cur_player = cur;
        r.S32(tc + kTargetEnemyId, b.cur_uid);
        // States: 1 / 8 players, 2 / 9 all players, 3 / 10 enemies, 4 / 11 all enemies, 5 everyone
        b.party_tap = (ts == 1 || ts == 8) ? 1 : (ts == 2 || ts == 9 || ts == 5) ? 2 : 0;
        b.enemy_tap = (ts == 3 || ts == 10) ? 1 : (ts == 4 || ts == 11 || ts == 5) ? 2 : 0;
        // The party members the game's target list holds, in its order (read as a List<BattlePlayerData> when it is one)
        uint64_t listed[kMaxUnits];
        int nl = 0;
        const uint64_t plist = r.Ptr(tc + kTargetPlayers);
        if (plist && ListSize(r, plist) > 0) nl = r.Elements(plist, listed, kMaxUnits);
        bool known = nl > 0;
        for (int i = 0; i < nl && known; ++i) {
            bool in_party = false;
            for (int k = 0; k < party_n; ++k) in_party = in_party || party[k] == listed[i];
            known = in_party;
        }
        b.party_n = party_n;
        for (int k = 0; k < party_n && k < kMaxParty; ++k) {
            b.party_tidx[k] = known ? -1 : k;
            for (int i = 0; i < nl && known; ++i)
                if (listed[i] == party[k]) b.party_tidx[k] = i;
        }
        for (const auto& row : rows) b.enemies.push_back(EnemyPos{row.uid, row.x, row.y});
        b.title = active_name + "  Target";
        break;
    }
    default:
        b.mode = 5;
        break;
    }
    // The page shown is the one the game's cursor is on, and it follows the cursor whenever the cursor moves (a turned page
    // stays until then). Pages hold whole rows of the game's grid.
    if (b.mode == 2 || b.mode == 3) {
        b.slots = PageSlots(b.cols);
        const int pages = b.count > 0 ? (b.count + b.slots - 1) / b.slots : 1;
        const int cur_page = b.cursor >= 0 ? b.cursor / b.slots : 0;
        if (b.mode != self.last_mode || b.cursor != self.last_cursor) self.page = cur_page;
        self.last_cursor = b.cursor;
        if (self.page >= pages) self.page = pages - 1;
        if (self.page < 0) self.page = 0;
        b.first = self.page * b.slots;
        ReadWindow(r, self.messages, now, info, b);
        if (pages > 1) {  // the page counter only where there is more than one page
            snprintf(buf, sizeof(buf), "%s  %d/%d", b.title.c_str(), self.page + 1, pages);
            b.title = buf;
        }
    }
    self.last_mode = b.mode;
}

// One step of a tap's drive (every sample while one runs): compare the game's cursor with the wanted entry and decide
// the one press for this sample. Each press waits for the cursor to move (or 700 ms) and keeps the game's >= 250 ms spacing.
void StepDrive(Instance& self) {
    Drive& d = self.drive;
    self.press = kBtnNone;
    if (!d.kind) return;
    const BattleInput& b = self.bi;
    const uint64_t now = NowMs();
    const uint64_t limit = d.kind == 1 && d.mode >= 2 ? 10000 : 6000;
    if (b.mode == 0 || now - d.start > limit || (d.kind != 5 && (b.mode != d.mode || b.active != d.active))) {
        d = Drive{};
        return;
    }
    if (now < d.next) return;
    auto finish = [&](int btn) {
        self.press = btn;
        d = Drive{};
    };
    auto press = [&](int dir, int pos, int dist) {
        self.press = kBtnUp + dir;
        d.next = now + kPressSpacingMs;
        d.sent = now;
        d.last_dir = dir, d.last_pos = pos, d.last_dist = dist;
        ++d.presses;
    };
    enum { kUp, kDown, kLeft, kRight };
    switch (d.kind) {
    case 5:
        finish(kBtnB);
        return;
    case 4:
        if (b.mode == 4 && (b.enemy_tap == 2 || b.party_tap == 2)) finish(kBtnA);
        else d = Drive{};
        return;
    case 1: {
        if (b.cursor < 0 || b.count != d.count || d.want >= b.count || d.presses > b.count + 10) {
            d = Drive{};
            return;
        }
        if (b.cursor == d.want) {
            finish(kBtnA);
            return;
        }
        if (d.presses > 0 && b.cursor == d.last_pos) {
            if (now - d.sent < 700) return;  // the cursor has not moved yet
            if (++d.stuck >= 3) {
                d = Drive{};
                return;
            }
        } else {
            d.stuck = 0;
        }
        int dir;
        if (b.wrap) {  // the command list wraps: the shorter way round
            const int n = b.count, fwd = (d.want - b.cursor + n) % n;
            dir = fwd <= n - fwd ? kDown : kUp;
        } else {  // 3 (spells) or 2 (items) columns, row-major: Up / Down move a row, Left / Right one entry
            const int diff = d.want - b.cursor;
            dir = diff >= b.cols ? kDown : diff <= -b.cols ? kUp : diff > 0 ? kRight : kLeft;
        }
        press(dir, b.cursor, 0);
        return;
    }
    default:
        break;
    }
    // Targets: the direction that moves the game's cursor is not known beforehand (the enemies are placed on the screen,
    // the party's order is the game's), so press one, read the cursor back and keep the directions that got closer.
    int pos = 0, dist = 0, order[4] = {kDown, kRight, kUp, kLeft};
    if (d.kind == 2) {
        const EnemyPos* want = nullptr;
        const EnemyPos* cur = nullptr;
        for (const auto& e : b.enemies) {
            if (e.uid == d.uid) want = &e;
            if (e.uid == b.cur_uid) cur = &e;
        }
        if (!want || b.enemy_tap != 1) {
            d = Drive{};
            return;
        }
        if (b.cur_uid == d.uid) {
            finish(kBtnA);
            return;
        }
        pos = b.cur_uid;
        if (cur) {
            const int dx = want->x - cur->x, dy = want->y - cur->y;
            dist = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
            const int v = dy > 0 ? kDown : kUp, h = dx > 0 ? kRight : kLeft;
            if ((dy < 0 ? -dy : dy) >= (dx < 0 ? -dx : dx)) {
                order[0] = v, order[1] = h, order[2] = h ^ 1, order[3] = v ^ 1;
            } else {
                order[0] = h, order[1] = v, order[2] = v ^ 1, order[3] = h ^ 1;
            }
        } else {
            dist = 1000;
        }
    } else {
        int want = -1;
        for (int k = 0; k < b.party_n && k < kMaxParty; ++k)
            if (k == d.want) want = b.party_tidx[k];
        if (want < 0 || b.party_tap != 1 || b.cur_player < 0) {
            d = Drive{};
            return;
        }
        if (b.cur_player == want) {
            finish(kBtnA);
            return;
        }
        pos = b.cur_player;
        dist = want > b.cur_player ? want - b.cur_player : b.cur_player - want;
        if (want < b.cur_player) order[0] = kUp, order[1] = kLeft, order[2] = kDown, order[3] = kRight;
    }
    if (d.presses > 14) {
        d = Drive{};
        return;
    }
    if (d.presses > 0) {
        if (pos == d.last_pos && now - d.sent < 700) return;  // the cursor has not moved yet
        if (dist >= d.last_dist) d.bad |= 1 << d.last_dir;    // that direction did not get closer
    }
    int dir = -1;
    for (int i = 0; i < 4 && dir < 0; ++i)
        if (!((d.bad >> order[i]) & 1)) dir = order[i];
    if (dir < 0) {
        d.bad = 0;
        dir = order[0];
    }
    press(dir, pos, dist);
}

void PublishInput(const Instance& self, const EdenDsmodHostApi* host) {
    const BattleInput& b = self.bi;
    char key[48];
    PublishInt(host, "bc.mode", b.mode);
    PublishInt(host, "bc.panel", b.mode >= 1 && b.mode <= 3);
    PublishInt(host, "bc.cmd", b.mode == 1);
    PublishInt(host, "bc.target", b.mode == 4 ? 1 : 0);
    PublishInt(host, "bc.tabs", b.mode == 1);
    PublishInt(host, "bc.list", b.mode == 2 || b.mode == 3);
    PublishInt(host, "bc.back", b.mode >= 2);
    const int pages = (b.mode == 2 || b.mode == 3) && b.count > 0 ? (b.count + b.slots - 1) / b.slots : 1;
    PublishInt(host, "bc.paged", pages > 1);
    PublishInt(host, "bc.empty", (b.mode == 2 || b.mode == 3) && b.count == 0 ? 1 : 0);
    PublishText(host, "bc.title", b.title.c_str());
    for (int k = 0; k < kCmdSlots; ++k) {
        const bool have = b.mode == 1 && k < static_cast<int>(b.cmds.size());
        snprintf(key, sizeof(key), "cmd%d.present", k); PublishInt(host, key, have);
        snprintf(key, sizeof(key), "cmd%d.cur", k);     PublishInt(host, key, have && b.cursor == k);
        snprintf(key, sizeof(key), "cmd%d.off", k);     PublishInt(host, key, have && !b.cmds[k].enabled);
        if (have) {
            snprintf(key, sizeof(key), "cmd%d.name", k); PublishText(host, key, b.cmds[k].name.c_str());
        }
    }
    // The two grids: "ent" is the 3-column page (magic, machine items), "itm" the 2-column item page.
    for (int g = 0; g < 2; ++g) {
        const char* prefix = g == 0 ? "ent" : "itm";
        const int slots = g == 0 ? kEntrySlots : kItemSlots;
        const bool use = (b.mode == 2 || b.mode == 3) && (b.cols == 3) == (g == 0);
        for (int k = 0; k < slots; ++k) {
            const bool have = use && k < static_cast<int>(b.ents.size());
            snprintf(key, sizeof(key), "%s%d.present", prefix, k); PublishInt(host, key, have);
            snprintf(key, sizeof(key), "%s%d.cur", prefix, k);     PublishInt(host, key, have && b.cursor == b.first + k);
            snprintf(key, sizeof(key), "%s%d.off", prefix, k);     PublishInt(host, key, have && !b.ents[k].enabled);
            if (have) {
                snprintf(key, sizeof(key), "%s%d.name", prefix, k); PublishText(host, key, b.ents[k].name.c_str());
                // the right-hand tag: a spell's MP cost, an item's count
                char tag[16] = "";
                if (b.ents[k].cost >= 0) snprintf(tag, sizeof(tag), b.mode == 2 ? "%d" : "x%d", b.ents[k].cost);
                snprintf(key, sizeof(key), "%s%d.tag", prefix, k); PublishText(host, key, tag);
            }
        }
    }
    for (int k = 0; k < kMaxEnemies; ++k) {
        const bool have = b.mode == 4 && b.enemy_tap && k < static_cast<int>(b.enemies.size());
        snprintf(key, sizeof(key), "enemy%d.tap", k); PublishInt(host, key, have);
        snprintf(key, sizeof(key), "enemy%d.cur", k);
        PublishInt(host, key, have && (b.enemy_tap == 2 || b.enemies[k].uid == b.cur_uid));
    }
    for (int k = 0; k < kMaxParty; ++k) {
        const bool have = b.mode == 4 && b.party_tap && k < b.party_n;
        snprintf(key, sizeof(key), "bparty%d.tap", k); PublishInt(host, key, have);
        snprintf(key, sizeof(key), "bparty%d.cur", k);
        PublishInt(host, key, have && (b.party_tap == 2 || (b.party_tidx[k] >= 0 && b.party_tidx[k] == b.cur_player)));
    }
    for (int k = 0; k < kBtnCount; ++k) PublishInt(host, kBtnPoints[k], self.press == k);
}

void SampleBattle(Instance& self, const EdenDsmodHostApi* host, const Reader& r, uint32_t now,
                  uint64_t master_list) {
    const uint64_t bpm = r.Singleton(kBattlePlugManagerClassSlot);
    uint8_t flag = 0;
    if (!bpm || !ByteAt(r, bpm + kBattleIsBattle, flag) || flag != 1) {
        PublishBattleNone(host);
        return;
    }
    const uint64_t status_control = r.Ptr(bpm + kBpmStatusControl);
    const uint64_t info = status_control ? r.Ptr(status_control + kStatusControlInfo) : 0;
    const uint64_t player_list = info ? r.Ptr(info + kInfoPlayers) : 0;
    const uint64_t enemy_list = info ? r.Ptr(info + kInfoEnemies) : 0;
    int32_t player_size = 0, enemy_size = 0;
    if (!player_list || !enemy_list || !r.S32(player_list + kListSize, player_size) ||
        !r.S32(enemy_list + kListSize, enemy_size) || player_size < 1 || player_size > kMaxUnits ||
        enemy_size < 0 || enemy_size > kMaxUnits) {
        // The lists are empty between the battle flag and the battle's set-up and again at its end,
        // so only a chain that is broken further up is logged.
        if (!info) WarnOnce(self, host, 1u << 1, "FF6 companion: battle status chain not readable (first time)");
        PublishBattleNone(host);
        return;
    }
    uint64_t players[kMaxUnits], enemies[kMaxUnits];
    const int np = r.Elements(player_list, players, kMaxUnits);
    const int ne = r.Elements(enemy_list, enemies, kMaxUnits);

    // The mode: the class of the progress object. ATB 1, Turn 2, unknown 0.
    int mode = 0;
    const uint64_t progress = r.Ptr(bpm + kBpmProgress);
    const uint64_t progress_class = progress ? r.Ptr(progress) : 0;
    if (progress_class) {
        if (progress_class == r.Ptr(host->main_base + kProgressAtbClassSlot)) {
            mode = 1;
        } else if (progress_class == r.Ptr(host->main_base + kProgressTurnClassSlot)) {
            mode = 2;
        }
    }
    if (mode == 0) WarnOnce(self, host, 1u << 2, "FF6 companion: battle progress class not recognised (first time)");
    GaugeEntry gauges[kMaxGauges];
    int gauge_n = 0;
    if (mode == 1) {
        Dict d;
        if (r.Open(r.Ptr(progress + kProgressGauges), d)) {
            r.Scan(d, [&](const Entry24& e) {
                if (gauge_n >= kMaxGauges) return true;
                float f = 0;
                const uint32_t bits = static_cast<uint32_t>(e.value & 0xFFFFFFFFu);
                memcpy(&f, &bits, sizeof(f));
                gauges[gauge_n++] = GaugeEntry{e.key, f};
                return false;
            });
        } else {
            // An empty dictionary is normal before the first gauge is created.
            WarnOnce(self, host, 1u << 3, "FF6 companion: ATB gauge dictionary empty or unreadable (first time)");
        }
    }

    // Wait (the gauges stop while a list is open) or Active.
    int wait = 0;
    {
        const uint64_t config = r.Singleton(kSystemConfigClassSlot);
        int32_t type = 1;
        if (config && r.S32(config + kConfigAtbType, type) && type == 0) wait = 1;
    }

    // The command menu: its state, the character it is open for and the information controller's state.
    int32_t menu_state = 0, sub_state = 0;
    uint64_t selected = 0, menu = 0;
    {
        const uint64_t ui = r.Singleton(kBattleUiManagerClassSlot);
        menu = ui ? r.Ptr(ui + kBattleUiController) : 0;
        if (menu) {
            if (!StateTagOf(r, r.Ptr(menu + kMenuStateMachine), menu_state)) menu_state = 0;
            const uint64_t menu_info = r.Ptr(menu + kMenuInfo);
            if (!menu_info || !StateTagOf(r, r.Ptr(menu_info + kInfoStateMachine), sub_state)) sub_state = 0;
            if (menu_state == kMenuCommandSelecting) selected = r.Ptr(menu + kMenuSelected);
        } else {
            WarnOnce(self, host, 1u << 4, "FF6 companion: battle menu controller not readable (first time)");
        }
    }

    char key[48];
    PublishInt(host, "battle.active", 1);
    PublishInt(host, "battle.mode", mode);
    PublishInt(host, "battle.wait", wait);
    PublishInt(host, "battle.menu", menu_state);
    PublishInt(host, "battle.sub", sub_state);
    PublishInt(host, "battle.atb_max", 100);

    // The party.
    std::string active_name;
    uint64_t party_units[kMaxParty] = {};
    int shown = 0;
    for (int k = 0; k < np && shown < kMaxParty; ++k) {
        const uint64_t unit = players[k];
        const uint64_t owned = unit ? r.Ptr(unit + kUnitOwned) : 0;
        const uint64_t param = owned ? r.Ptr(owned + kCharParameter) : 0;
        if (!param) continue;
        const uint64_t osave = r.Ptr(owned + kCharSaveData);
        std::string name = CharacterName(r, self.messages, now, owned, osave, master_list);
        if (name.empty()) name = kUnnamed;
        int32_t hp = 0, mp = 0;
        r.S32(param + kParamHp, hp);
        r.S32(param + kParamMp, mp);
        int32_t max_hp = MaxValue(r, param, kParamBaseMaxHp, kParamSaveExtraHp, kParamTempMaxHp,
                                  kParameterBaseMaxHp, kCapHp);
        int32_t max_mp = MaxValue(r, param, kParamBaseMaxMp, kParamSaveExtraMp, kParamTempMaxMp,
                                  kParameterBaseMaxMp, kCapMp);
        if (max_hp < hp) max_hp = Clamp(hp, 0, kCapHp);
        if (max_mp < mp) max_mp = Clamp(mp, 0, kCapMp);
        int hp_state = 0;
        if (hp < 1) {
            hp_state = 3;
        } else if (static_cast<int64_t>(hp) * 4 <= max_hp) {
            hp_state = 2;
        } else if (static_cast<int64_t>(hp) * 2 <= max_hp) {
            hp_state = 1;
        }
        int status_n = 0;
        const std::string status = StatusLine(r, self.messages, now, param, status_n);
        int atb = 0;
        if (mode == 1) {
            for (int g = 0; g < gauge_n; ++g) {
                if (gauges[g].unit == unit) {
                    const float f = gauges[g].value;
                    atb = f >= 100.0f ? 100 : (f > 0.0f ? static_cast<int>(f) : 0);
                    break;
                }
            }
        }
        const bool active = selected != 0 && selected == unit;
        if (active) active_name = name;
        party_units[shown] = unit;
        snprintf(key, sizeof(key), "bparty%d.present", shown); PublishInt(host, key, 1);
        snprintf(key, sizeof(key), "bparty%d.hp", shown);      PublishInt(host, key, hp);
        snprintf(key, sizeof(key), "bparty%d.max_hp", shown);  PublishInt(host, key, max_hp);
        snprintf(key, sizeof(key), "bparty%d.mp", shown);      PublishInt(host, key, mp);
        snprintf(key, sizeof(key), "bparty%d.max_mp", shown);  PublishInt(host, key, max_mp);
        snprintf(key, sizeof(key), "bparty%d.has_mp", shown);  PublishInt(host, key, max_mp > 0 ? 1 : 0);
        snprintf(key, sizeof(key), "bparty%d.hp_state", shown); PublishInt(host, key, hp_state);
        snprintf(key, sizeof(key), "bparty%d.atb", shown);     PublishInt(host, key, atb);
        snprintf(key, sizeof(key), "bparty%d.active", shown);  PublishInt(host, key, active ? 1 : 0);
        snprintf(key, sizeof(key), "bparty%d.status_n", shown); PublishInt(host, key, status_n);
        snprintf(key, sizeof(key), "bparty%d.status", shown);  PublishText(host, key, status.c_str());
        snprintf(key, sizeof(key), "bparty%d.name", shown);    PublishText(host, key, name.c_str());
        ++shown;
    }
    for (int k = shown; k < kMaxParty; ++k) {
        snprintf(key, sizeof(key), "bparty%d.present", k);  PublishInt(host, key, 0);
        snprintf(key, sizeof(key), "bparty%d.active", k);   PublishInt(host, key, 0);
        snprintf(key, sizeof(key), "bparty%d.status_n", k); PublishInt(host, key, 0);
        snprintf(key, sizeof(key), "bparty%d.has_mp", k);   PublishInt(host, key, 0);
    }
    PublishText(host, "battle.active_name", active_name.c_str());
    if (shown == 0) WarnOnce(self, host, 1u << 5, "FF6 companion: no battle party member readable (first time)");

    // The enemies still in the fight (not removed, HP above 0); several of one kind get A, B, ...
    std::vector<EnemyRow> rows;
    uint64_t candidates[kMaxAllUnits];
    int nc = 0;
    for (int k = 0; k < ne; ++k) candidates[nc++] = enemies[k];
    if (enemy_size == 0 || ne == 0) {
        // Fallback: the list of every unit (+0x28) minus the players. Only used when the enemy list
        // itself is empty, so a healthy list is never second-guessed.
        const uint64_t unit_list = info ? r.Ptr(info + kInfoAllUnits) : 0;
        uint64_t all[kMaxAllUnits];
        const int na = r.Elements(unit_list, all, kMaxAllUnits);
        for (int k = 0; k < na && nc < kMaxAllUnits; ++k) {
            bool is_player = false;
            for (int j = 0; j < np; ++j) is_player = is_player || players[j] == all[k];
            if (!is_player) {
                candidates[nc++] = all[k];
            }
        }
    }
    for (int k = 0; k < nc && static_cast<int>(rows.size()) < kMaxEnemies; ++k) {
        const uint64_t unit = candidates[k];
        if (!unit) continue;
        uint8_t removed = 0;
        ByteAt(r, unit + kUnitIsRemove, removed);
        if (removed != 0) continue;
        const uint64_t unit_info = r.Ptr(unit + kUnitInfo);
        const uint64_t param = unit_info ? r.Ptr(unit_info + kUnitInfoParam) : 0;
        if (!param) continue;
        int32_t hp = 0, base = 0, temp = 0;
        const bool have_hp = r.S32(param + kParamHp, hp);
        if (!have_hp || hp < 1) continue;
        r.S32(param + kParamBaseMaxHp, base);
        r.S32(param + kParamTempMaxHp, temp);
        EnemyRow row;
        row.hp = hp;
        row.max_hp = Clamp(static_cast<int64_t>(base) + temp, hp, kCapEnemyHp);
        char name_key[kKeyChars];
        if (r.RowString(r.Ptr(unit + kUnitOwned), kNameString, name_key, sizeof(name_key))) {
            Message(r, self.messages, now, name_key, row.name);
        }
        row.name = Cap(row.name, kEnemyNameChars);
        if (row.name.empty()) row.name = "Enemy";
        row.status = StatusLine(r, self.messages, now, param, row.status_n);
        row.uid = row.x = row.y = 0;
        r.S32(unit + kUnitUniqueId, row.uid);
        r.RowInt(r.Ptr(unit + kUnitOwned), kMonsterCursorX, row.x);
        r.RowInt(r.Ptr(unit + kUnitOwned), kMonsterCursorY, row.y);
        rows.push_back(std::move(row));
    }
    for (size_t i = 0; i < rows.size(); ++i) {
        int same = 0, before = 0;
        for (size_t j = 0; j < rows.size(); ++j) {
            if (rows[j].name != rows[i].name) continue;
            ++same;
            if (j < i) ++before;
        }
        if (same > 1) rows[i].name += std::string(" ") + static_cast<char>('A' + before % 26);
    }
    for (int k = 0; k < kMaxEnemies; ++k) {
        const bool have = k < static_cast<int>(rows.size());
        snprintf(key, sizeof(key), "enemy%d.present", k);
        PublishInt(host, key, have ? 1 : 0);
        snprintf(key, sizeof(key), "enemy%d.st", k);
        PublishInt(host, key, have && rows[k].status_n > 0 ? 1 : 0);
        if (!have) continue;
        snprintf(key, sizeof(key), "enemy%d.hp", k);       PublishInt(host, key, rows[k].hp);
        snprintf(key, sizeof(key), "enemy%d.max_hp", k);   PublishInt(host, key, rows[k].max_hp);
        snprintf(key, sizeof(key), "enemy%d.status_n", k); PublishInt(host, key, rows[k].status_n);
        snprintf(key, sizeof(key), "enemy%d.status", k);   PublishText(host, key, rows[k].status.c_str());
        snprintf(key, sizeof(key), "enemy%d.name", k);     PublishText(host, key, rows[k].name.c_str());
    }
    // Row layout of the enemies window: 1 = up to two enemies (wide rows), 2 = three or four, 3 = five or six.
    PublishInt(host, "enemy.layout", rows.size() <= 2 ? 1 : (rows.size() <= 4 ? 2 : 3));
    ReadInput(self, r, now, menu, menu_state, sub_state, selected, active_name, party_units, shown, rows);
}

// ---- Reference pages: items, key items, espers, magic ----
struct ItemKey {
    uint64_t object;
    int32_t type, sort, id;
};

// Entries of Dictionary<int, OwnedItemData> that hold something, with the keys the list is ordered by.
// `consumables` keeps only Content type Item (weapons and armour belong to the equipment menu).
void CollectItems(const Reader& r, uint64_t dict, bool consumables, bool need_count, std::vector<ItemKey>& out) {
    out.clear();
    Dict d;
    if (!r.Open(dict, d)) return;
    r.Scan(d, [&](const Entry24& e) {
        if (static_cast<int>(out.size()) >= kMaxRefEntries) return true;
        if (!r.Sane(e.value)) return false;
        const uint64_t content = r.Ptr(e.value + kItemContent);
        if (!content) return false;
        ItemKey k{e.value, 0, 0, 0};
        if (!r.RowInt(content, kContentTypeInt, k.type) || !r.RowInt(content, kContentIdInt, k.id)) return false;
        if (consumables && k.type != kContentTypeItem) return false;
        if (need_count) {
            int32_t n = 0;
            const uint64_t save = r.Ptr(e.value + kItemSaveData);
            if (!save || !r.S32(save + kItemSaveCount, n) || n <= 0) return false;
        }
        r.S32(e.value + kItemSortId, k.sort);
        out.push_back(k);
        return false;
    });
    std::sort(out.begin(), out.end(), [](const ItemKey& a, const ItemKey& b) {
        if (a.type != b.type) return a.type < b.type;
        if (a.sort != b.sort) return a.sort < b.sort;
        return a.id < b.id;
    });
}

// The message of a Content row's name (cached) or description (read in full, not cached).
std::string ContentName(const Reader& r, Messages& m, uint32_t now, uint64_t content) {
    char key[kKeyChars];
    std::string text;
    if (content && r.RowString(content, kNameString, key, sizeof(key))) Message(r, m, now, key, text);
    return Cap(text, kRefNameChars);
}

std::string ContentDescription(const Reader& r, Messages& m, uint64_t content) {
    std::string out;
    char key[kKeyChars];
    if (!content || !m.ready || !r.RowString(content, kContentDescriptionString, key, sizeof(key))) return out;
    uint16_t units[kKeyChars];
    uint32_t n = 0;
    for (; key[n] && n < kKeyChars; ++n) units[n] = static_cast<uint8_t>(key[n]);
    uint64_t value = 0;
    if (key[n] || !r.FindString(m.view, units, n, m.mode == 1, value)) return out;
    r.Text(value, kRefDescChars, out);
    return out;
}

// What counts as magic: the Magic command's ability group names the ability types, and an ability
// belongs when its type is one of them and its level is within the command's level (the check the game's
// own AbilityFilter.GetAbilityList makes). Found once; false until the master tables are loaded.
bool EnsureMagicTypes(const Reader& r, uint64_t master_list, RefState& s) {
    if (!s.magic_types.empty()) return true;
    const uint64_t command = r.MasterRow(master_list, kDataTypeCommand, kMagicCommandId);
    int32_t group = 0;
    if (!command || !r.RowInt(command, kCommandLevelInt, s.magic_level) ||
        !r.RowInt(command, kCommandAbilityGroupInt, group)) {
        return false;
    }
    uint64_t element = 0;
    if (!r.FindInt(master_list, kDataTypeAbilityGroup, element)) return false;
    Dict d;
    if (!r.Open(r.Ptr(element + kMasterDataList), d)) return false;
    r.Scan(d, [&](const Entry24& e) {
        int32_t g = 0, t = 0;
        if (!r.Sane(e.value) || !r.RowInt(e.value, kAbilityGroupIdInt, g) || g != group ||
            !r.RowInt(e.value, kAbilityGroupTypeInt, t)) {
            return false;
        }
        if (static_cast<int>(s.magic_types.size()) < kMaxMagicTypes) s.magic_types.push_back(t);
        return static_cast<int>(s.magic_types.size()) >= kMaxMagicTypes;
    });
    return !s.magic_types.empty();
}

struct SpellKey {
    uint64_t ability;
    int32_t sort, level;
};

void CollectSpells(const Reader& r, RefState& s, uint64_t character, std::vector<SpellKey>& out) {
    out.clear();
    const uint64_t list = r.Ptr(character + kCharAbilityList);
    int32_t size = 0;
    const uint64_t items = list ? r.Ptr(list + kListItems) : 0;
    if (!items || !r.S32(list + kListSize, size) || size <= 0) return;
    if (size > kMaxAbilities) size = kMaxAbilities;
    for (int i = 0; i < size; ++i) {
        const uint64_t ability = r.Ptr(items + kArrayFirst + 8u * static_cast<uint64_t>(i));
        const uint64_t row = ability ? r.Ptr(ability + kOwnedAbilityRow) : 0;
        int32_t type = 0, lv = 0, sort = 0, level = 0;
        if (!row || !r.RowInt(row, kAbilityTypeInt, type)) continue;
        bool is_magic = false;
        for (const int32_t t : s.magic_types) is_magic = is_magic || t == type;
        if (!is_magic) continue;
        if (r.RowInt(row, kAbilityLevelInt, lv) && lv > s.magic_level) continue;
        const uint64_t save = r.Ptr(ability + kOwnedAbilitySave);
        if (!save || !r.S32(save + kAbilitySaveLevel, level) || level <= 0) continue;
        r.RowInt(row, kAbilitySortInt, sort);
        out.push_back({ability, sort, level});
    }
    // Learned spells first (the game lists those), then the ones still being learned.
    std::sort(out.begin(), out.end(), [](const SpellKey& a, const SpellKey& b) {
        const bool la = a.level >= kSkillLearned, lb = b.level >= kSkillLearned;
        if (la != lb) return la;
        return a.sort < b.sort;
    });
}

void PublishReference(const EdenDsmodHostApi* host, const RefState& s) {
    char key[48];
    const int pages = s.total > 0 ? (s.total + kRefRows - 1) / kRefRows : 1;
    char pg[32];
    snprintf(pg, sizeof(pg), "Page %d / %d", s.page + 1, pages);
    PublishInt(host, "ref.tab", s.tab);
    PublishInt(host, "ref.is_magic", s.tab == 3 ? 1 : 0);
    PublishInt(host, "ref.not_magic", s.tab == 3 ? 0 : 1);
    for (int t = 0; t < kRefTabs; ++t) {
        snprintf(key, sizeof(key), "ref.t%d", t);
        PublishInt(host, key, s.tab == t ? 1 : 0);
    }
    for (int k = 0; k < kMaxParty; ++k) {
        const bool have = k < s.party_n;
        snprintf(key, sizeof(key), "ref.c%d.present", k); PublishInt(host, key, have && s.tab == 3 ? 1 : 0);
        snprintf(key, sizeof(key), "ref.c%d.sel", k);     PublishInt(host, key, have && s.tab == 3 && s.chr == k ? 1 : 0);
        snprintf(key, sizeof(key), "ref.c%d.name", k);    PublishText(host, key, have ? s.party_names[k].c_str() : "");
    }
    PublishInt(host, "ref.page", s.page + 1);
    PublishInt(host, "ref.pages", pages);
    PublishInt(host, "ref.has_prev", s.page > 0 ? 1 : 0);
    PublishInt(host, "ref.has_next", s.page + 1 < pages ? 1 : 0);
    PublishInt(host, "ref.count", s.total);
    PublishInt(host, "ref.empty", s.total == 0 ? 1 : 0);
    PublishText(host, "ref.pg", pg);
    PublishText(host, "ref.title", s.title.c_str());
    PublishText(host, "ref.desc", s.sel >= 0 ? s.desc.c_str() : "");
    PublishInt(host, "ref.has_desc", s.sel >= 0 && !s.desc.empty() ? 1 : 0);
    for (int i = 0; i < kRefRows; ++i) {
        const bool have = i < static_cast<int>(s.rows.size());
        snprintf(key, sizeof(key), "rl%d.present", i); PublishInt(host, key, have ? 1 : 0);
        snprintf(key, sizeof(key), "rl%d.sel", i);     PublishInt(host, key, have && s.sel == i ? 1 : 0);
        snprintf(key, sizeof(key), "rl%d.name", i);    PublishText(host, key, have ? s.rows[i].name.c_str() : "");
        snprintf(key, sizeof(key), "rl%d.tag", i);     PublishText(host, key, have ? s.rows[i].tag.c_str() : "");
    }
}

// Rebuilds the page shown; runs when a tap changed something and otherwise every kRefIntervalMs, never in a
// fight (the lists are not on screen then and the battle sample stays light).
void StepReference(Instance& self, const EdenDsmodHostApi* host) {
    RefState& s = self.ref;
    if (self.in_battle || !self.udm) return;
    const uint64_t now_ms = NowMs();
    // The runtime clears the snapshot every tick, so the last built page is published on every sample and
    // only rebuilt when a tap changed something or kRefIntervalMs passed.
    if (!s.dirty && now_ms < s.next_ms) {
        PublishReference(host, s);
        return;
    }
    s.dirty = false;
    s.next_ms = now_ms + kRefIntervalMs;

    const Reader r{host};
    Messages& m = self.messages;
    const uint32_t now = self.samples;
    if (s.tab < 0 || s.tab >= kRefTabs) s.tab = 0;
    s.rows.clear();
    s.total = 0;
    static const char* const kTitles[kRefTabs] = {"Items", "Key items", "Espers", "Magic"};
    const int first = s.page * kRefRows;

    if (s.tab == 0 || s.tab == 1) {
        std::vector<ItemKey> keys;
        CollectItems(r, r.Ptr(self.udm + (s.tab == 0 ? kUdmNormalItems : kUdmImportantItems)), s.tab == 0,
                     s.tab == 0, keys);
        s.total = static_cast<int>(keys.size());
        if (first >= s.total && s.page > 0) { s.page = 0; s.sel = -1; }
        for (int i = s.page * kRefRows; i < s.total && static_cast<int>(s.rows.size()) < kRefRows; ++i) {
            const uint64_t content = r.Ptr(keys[i].object + kItemContent);
            RefRow row;
            row.content = content;
            row.name = ContentName(r, m, now, content);
            if (row.name.empty()) row.name = "?";
            int32_t n = 0;
            const uint64_t save = r.Ptr(keys[i].object + kItemSaveData);
            if (s.tab == 0 && save && r.S32(save + kItemSaveCount, n) && n > 0) {
                char tag[16];
                snprintf(tag, sizeof(tag), "x%d", n);
                row.tag = tag;
            }
            s.rows.push_back(std::move(row));
        }
    } else if (s.tab == 2) {
        // Espers: the Content ids in OwnedMagicStoneList, in id order; the tag is who has it equipped.
        std::vector<int32_t> ids;
        const uint64_t list = r.Ptr(self.udm + kUdmMagicStones);
        int32_t size = 0;
        const uint64_t items = list ? r.Ptr(list + kListItems) : 0;
        if (items && r.S32(list + kListSize, size) && size > 0) {
            if (size > kMaxRefEntries) size = kMaxRefEntries;
            for (int i = 0; i < size; ++i) {
                int32_t id = 0;
                if (r.S32(items + kArrayFirst + 4u * static_cast<uint64_t>(i), id) && id > 0) ids.push_back(id);
            }
        }
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        s.total = static_cast<int>(ids.size());
        if (first >= s.total && s.page > 0) { s.page = 0; s.sel = -1; }
        uint64_t owned[kMaxOwned];
        const int owned_count = r.Elements(r.Ptr(self.udm + kUdmOwnedCharacterList), owned, kMaxOwned);
        for (int i = s.page * kRefRows; i < s.total && static_cast<int>(s.rows.size()) < kRefRows; ++i) {
            RefRow row;
            row.content = r.MasterRow(self.master_list, kDataTypeContent, ids[i]);
            row.name = ContentName(r, m, now, row.content);
            if (row.name.empty()) row.name = "?";
            for (int j = 0; j < owned_count && row.tag.empty(); ++j) {
                const uint64_t osave = r.Ptr(owned[j] + kCharSaveData);
                int32_t equipped = 0;
                if (osave && r.S32(osave + kCharSaveMagicStone, equipped) && equipped == ids[i]) {
                    row.tag = CharacterName(r, m, now, owned[j], osave, self.master_list);
                }
            }
            s.rows.push_back(std::move(row));
        }
    } else {
        if (s.chr < 0 || s.chr >= s.party_n) s.chr = 0;
        const uint64_t character = s.chr < s.party_n ? s.party_chars[s.chr] : 0;
        std::vector<SpellKey> spells;
        if (character && EnsureMagicTypes(r, self.master_list, s)) CollectSpells(r, s, character, spells);
        s.total = static_cast<int>(spells.size());
        if (first >= s.total && s.page > 0) { s.page = 0; s.sel = -1; }
        for (int i = s.page * kRefRows; i < s.total && static_cast<int>(s.rows.size()) < kRefRows; ++i) {
            const uint64_t ability = spells[i].ability;
            RefRow row;
            row.content = r.Ptr(ability + kOwnedAbilityContent);
            const uint64_t save = r.Ptr(ability + kOwnedAbilitySave);
            bool letter = false;
            std::string custom;
            if (save && r.Text(r.Ptr(save + kAbilitySaveName), 18, custom, &letter) && letter) row.name = custom;
            if (row.name.empty()) row.name = ContentName(r, m, now, row.content);
            if (row.name.empty()) row.name = "?";
            char tag[16] = "";
            if (spells[i].level >= kSkillLearned) {
                int32_t cost = 0;
                if (r.RowInt(r.Ptr(ability + kOwnedAbilityRow), kAbilityUseValueInt, cost) && cost >= 0) {
                    snprintf(tag, sizeof(tag), "MP %d", cost);
                }
            } else {
                snprintf(tag, sizeof(tag), "%d%%", spells[i].level);
            }
            row.tag = tag;
            s.rows.push_back(std::move(row));
        }
    }

    char title[64];
    if (s.tab == 3) {
        snprintf(title, sizeof(title), "%s: %d", s.chr < s.party_n ? s.party_names[s.chr].c_str() : "Magic", s.total);
    } else {
        snprintf(title, sizeof(title), "%s: %d", kTitles[s.tab], s.total);
    }
    s.title = title;
    if (s.sel >= static_cast<int>(s.rows.size())) s.sel = -1;
    s.desc = s.sel >= 0 ? ContentDescription(r, m, s.rows[s.sel].content) : std::string();
    {
        const int key = s.tab * 100000 + s.total * 8 + (s.tab == 3 ? s.chr : 0);
        if (key != s.logged_key) {
            s.logged_key = key;
            char line[120];
            snprintf(line, sizeof(line), "FF6 companion: reference tab %d lists %d entries (magic types %d, member %d)", s.tab,
                     s.total, static_cast<int>(s.magic_types.size()), s.chr);
            Log(host, line);
        }
    }
    PublishReference(host, s);
}

void Sample(Instance& self, const EdenDsmodHostApi* host) {
    const Reader r{host};
    const uint32_t now = ++self.samples;
    self.bi = BattleInput{};
    self.udm = 0;
    self.master_list = 0;
    self.in_battle = false;
    self.ready = false;

    // The battle flag does not depend on a loaded game.
    {
        const uint64_t battle = r.Singleton(kBattlePlugManagerClassSlot);
        uint8_t flag = 0;
        const bool known = battle && r.Read(battle + kBattleIsBattle, &flag, 1);
        PublishInt(host, "ff6.in_battle", known && flag == 1 ? 1 : 0);
        self.in_battle = known && flag == 1;
        if (!self.in_battle) self.last_mode = 0;  // a new fight starts on the cursor's page

        // Auto-battle: the battle menu's own IsAuto flag. Only meaningful while a battle runs.
        int auto_on = 0;
        if (known && flag == 1) {
            const uint64_t ui = r.Singleton(kBattleUiManagerClassSlot);
            const uint64_t menu = ui ? r.Ptr(ui + kBattleUiController) : 0;
            // Reader::Sane wants 4-byte alignment, so read the word at +0x18 and take its byte 1.
            uint32_t word = 0;
            if (menu && r.Read(menu + (kMenuIsAuto & ~UINT64_C(3)), &word, sizeof(word)) &&
                ((word >> (8 * (kMenuIsAuto & 3))) & 0xFF) == 1)
                auto_on = 1;
        }
        PublishInt(host, "ff6.auto_battle", auto_on);
    }

    const uint64_t udm = r.Singleton(kUserDataManagerClassSlot);
    const uint64_t save = udm ? r.Ptr(udm + kUdmSaveData) : 0;
    self.area_type = self.map_id_now = -1;
    if (!udm || !save) {
        PublishInt(host, "ff6.ready", 0);
        PublishInt(host, "party.count", 0);
        PublishInt(host, "loc.valid", 0);
        PublishBattleNone(host);
        return;
    }

    int32_t v = 0;
    PublishInt(host, "gil", r.S32(save + kSaveGil, v) ? v : 0);
    PublishInt(host, "steps", r.S32(save + kSaveSteps, v) ? v : 0);
    PublishInt(host, "battles", r.S32(save + kSaveBattles, v) ? v : 0);
    PublishInt(host, "escapes", r.S32(save + kSaveEscapes, v) ? v : 0);
    PublishInt(host, "chests", r.S32(save + kSaveChests, v) ? v : 0);
    PublishInt(host, "kills", r.S32(save + kSaveKills, v) ? v : 0);
    PublishInt(host, "saves", r.S32(save + kSaveSaves, v) ? v : 0);
    PublishInt(host, "area.type", r.S32(udm + kUdmAreaType, v) ? v : 0);
    self.area_type = r.S32(udm + kUdmAreaType, v) ? v : -1;
    PublishInt(host, "area.id", r.S32(udm + kUdmAreaId, v) ? v : 0);
    int32_t map_id = 0;
    const bool have_map = r.S32(udm + kUdmMapId, map_id);
    PublishInt(host, "map.id", have_map ? map_id : 0);
    self.map_id_now = have_map ? map_id : -1;

    double seconds = 0;
    if (!r.F64(save + kSavePlayTime, seconds) || !(seconds >= 0) || seconds > 1e9) seconds = 0;
    const int64_t total = static_cast<int64_t>(seconds);
    char clock[32];
    snprintf(clock, sizeof(clock), "%lld:%02lld:%02lld", static_cast<long long>(total / 3600),
             static_cast<long long>(total / 60 % 60), static_cast<long long>(total % 60));
    PublishInt(host, "play.seconds", total);
    PublishText(host, "play.text", clock);

    // The message table and the master tables back the names, the place and the status effects.
    Refresh(r, self.messages);
    const uint64_t master = r.Singleton(kMasterManagerClassSlot);
    const uint64_t master_list = master ? r.Ptr(master + kMasterList) : 0;
    self.udm = udm;
    self.master_list = master_list;
    for (int k = 0; k < kMaxParty; ++k) self.ref.party_chars[k] = 0;

    if (have_map) {
        ResolveLocation(r, self.messages, self.location, now, map_id);
    } else {
        self.location.area.clear();
        self.location.map.clear();
        self.location.text.clear();
    }
    PublishText(host, "loc.area", self.location.area.c_str());
    PublishText(host, "loc.map", self.location.map.c_str());
    PublishText(host, "loc.text", self.location.text.c_str());
    PublishInt(host, "loc.valid", !self.location.text.empty() ? 1 : 0);

    // The owned characters, by their character id.
    uint64_t owned[kMaxOwned];
    const int owned_count = r.Elements(r.Ptr(udm + kUdmOwnedCharacterList), owned, kMaxOwned);
    PublishInt(host, "owned.count", owned_count);

    // The party: corpsList holds one Corps per member, each naming a character id and a row.
    uint64_t corps[kMaxCorps];
    const int corps_count = r.Elements(r.Ptr(udm + kUdmCorpsList), corps, kMaxCorps);
    int shown = 0;
    bool party_has_mp[kMaxParty] = {false, false, false, false};
    char key[48];
    for (int k = 0; k < corps_count && shown < kMaxParty; ++k) {
        const uint64_t csave = r.Ptr(corps[k] + kCorpsSaveData);
        int32_t row = 0, character_id = 0;
        if (!csave || !r.S32(csave + kCorpsRow, row) || !r.S32(csave + kCorpsCharacterId, character_id) ||
            character_id <= 0) {
            continue;
        }
        uint64_t character = 0;
        for (int j = 0; j < owned_count && !character; ++j) {
            const uint64_t osave = r.Ptr(owned[j] + kCharSaveData);
            int32_t id = 0;
            if (osave && r.S32(osave + kCharSaveId, id) && id == character_id) character = owned[j];
        }
        if (!character) continue;
        const uint64_t osave = r.Ptr(character + kCharSaveData);
        const uint64_t param = r.Ptr(character + kCharParameter);
        std::string name = CharacterName(r, self.messages, now, character, osave, master_list);
        if (name.empty()) name = kUnnamed;
        self.ref.party_chars[shown] = character;
        self.ref.party_names[shown] = name;

        int32_t level = 0, hp = 0, mp = 0, base_max_hp = 0, base_max_mp = 0;
        int32_t max_hp = 0, max_mp = 0, max_hp_calc = 0, max_mp_calc = 0;
        std::string status;
        int status_n = 0;
        if (param) {
            r.S32(param + kParamLevel, level);
            r.S32(param + kParamHp, hp);
            r.S32(param + kParamMp, mp);
            r.S32(param + kParamBaseMaxHp, base_max_hp);
            r.S32(param + kParamBaseMaxMp, base_max_mp);
            max_hp_calc = MaxValue(r, param, kParamBaseMaxHp, kParamSaveExtraHp, kParamTempMaxHp,
                                   kParameterBaseMaxHp, kCapHp);
            max_mp_calc = MaxValue(r, param, kParamBaseMaxMp, kParamSaveExtraMp, kParamTempMaxMp,
                                   kParameterBaseMaxMp, kCapMp);
            status = StatusLine(r, self.messages, now, param, status_n);
        }
        // The formula leaves out the passive-ability percentage, so it can fall below the current
        // value; the maximum is never shown lower than what the member has.
        max_hp = max_hp_calc < hp ? Clamp(hp, 0, kCapHp) : max_hp_calc;
        max_mp = max_mp_calc < mp ? Clamp(mp, 0, kCapMp) : max_mp_calc;
        int hp_state = 0;
        if (hp < 1) {
            hp_state = 3;
        } else if (static_cast<int64_t>(hp) * 4 <= max_hp) {
            hp_state = 2;
        } else if (static_cast<int64_t>(hp) * 2 <= max_hp) {
            hp_state = 1;
        }

        snprintf(key, sizeof(key), "party%d.present", shown); PublishInt(host, key, 1);
        snprintf(key, sizeof(key), "party%d.id", shown);      PublishInt(host, key, character_id);
        snprintf(key, sizeof(key), "party%d.row", shown);     PublishInt(host, key, row);
        snprintf(key, sizeof(key), "party%d.level", shown);   PublishInt(host, key, level);
        snprintf(key, sizeof(key), "party%d.hp", shown);      PublishInt(host, key, hp);
        snprintf(key, sizeof(key), "party%d.mp", shown);      PublishInt(host, key, mp);
        snprintf(key, sizeof(key), "party%d.max_hp", shown);  PublishInt(host, key, max_hp);
        snprintf(key, sizeof(key), "party%d.max_mp", shown);  PublishInt(host, key, max_mp);
        snprintf(key, sizeof(key), "party%d.has_mp", shown);  PublishInt(host, key, max_mp > 0 ? 1 : 0);
        party_has_mp[shown] = max_mp > 0;
        snprintf(key, sizeof(key), "party%d.hp_state", shown); PublishInt(host, key, hp_state);
        // The formula's own result before the floor, for checking on a device.
        snprintf(key, sizeof(key), "party%d.max_hp_calc", shown); PublishInt(host, key, max_hp_calc);
        snprintf(key, sizeof(key), "party%d.max_mp_calc", shown); PublishInt(host, key, max_mp_calc);
        snprintf(key, sizeof(key), "party%d.status_n", shown); PublishInt(host, key, status_n);
        snprintf(key, sizeof(key), "party%d.status", shown);  PublishText(host, key, status.c_str());
        // Base maxima only (before equipment): published for checking, not shown.
        snprintf(key, sizeof(key), "party%d.base_max_hp", shown); PublishInt(host, key, base_max_hp);
        snprintf(key, sizeof(key), "party%d.base_max_mp", shown); PublishInt(host, key, base_max_mp);
        snprintf(key, sizeof(key), "party%d.name", shown);    PublishText(host, key, name.c_str());
        ++shown;
    }
    for (int k = shown; k < kMaxParty; ++k) {
        snprintf(key, sizeof(key), "party%d.present", k);
        PublishInt(host, key, 0);
        snprintf(key, sizeof(key), "party%d.status_n", k);
        PublishInt(host, key, 0);
        snprintf(key, sizeof(key), "party%d.has_mp", k);
        PublishInt(host, key, 0);
    }
    // Card layouts of the status page: four members share the page in four slots, up to three get taller cards.
    for (int k = 0; k < kMaxParty; ++k) {
        snprintf(key, sizeof(key), "party%d.l4", k);
        PublishInt(host, key, k < shown && shown >= 4 ? 1 : 0);
        snprintf(key, sizeof(key), "party%d.l3", k);
        PublishInt(host, key, k < shown && shown < 4 ? 1 : 0);
        snprintf(key, sizeof(key), "party%d.mp_l4", k);
        PublishInt(host, key, k < shown && shown >= 4 && party_has_mp[k] ? 1 : 0);
        snprintf(key, sizeof(key), "party%d.mp_l3", k);
        PublishInt(host, key, k < shown && shown < 4 && party_has_mp[k] ? 1 : 0);
    }
    PublishInt(host, "party.count", shown);
    self.ref.party_n = shown;
    PublishInt(host, "corps.count", corps_count);
    // UserDataManager exists from the title screen on, with an empty save; a game is loaded once
    // it has a party.
    PublishInt(host, "ff6.ready", shown > 0 ? 1 : 0);
    self.ready = shown > 0;

    SampleBattle(self, host, r, now, master_list);
}

// ---- Field minimap ----
void ConfigureTexture(void* p, const EdenDsmodHostTextureApi* api) {
    try {
        auto* in = static_cast<Instance*>(p);
        if (!in || !api || api->version != EDEN_DSMOD_TEXTURE_EXT_VERSION || api->struct_size < sizeof(*api) ||
            api->abi_hash != EDEN_DSMOD_TEXTURE_EXT_HASH || !api->request || !api->poll || !api->cancel)
            return;
        in->map.api = *api;
        in->map.configured = true;
    } catch (...) {
    }
}

void PublishMapState(Instance& self, const EdenDsmodHostApi*, int state) { self.map.state = state; }

void MapLog(Instance& self, const EdenDsmodHostApi* host, uint32_t bit, const char* what, int status,
            const EdenDsmodTextureInfo& info) {
    if (self.map.logged & bit) return;
    self.map.logged |= bit;
    char line[220];
    snprintf(line, sizeof(line), "FF6 companion: minimap readback %s (status %d, %ux%u, %u candidates, address %#llx)", what,
             status, info.width, info.height, info.candidates, static_cast<unsigned long long>(info.gpu_address));
    if (host && host->log) host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, line);
}

// The readback hands over the texture's rows in memory order, first row first, as the extension promises (the host
// does not turn the image). Unity renders a RenderTexture upside down on every API that is not OpenGL (its projection
// is flipped so that the texture's v = 0 is the picture's bottom), so row 0 of the minimap texture is the bottom of
// the picture: without this the Map page scrolled the wrong way vertically (walking north moved the map up).
// Horizontal order is already right. Verified on the phone against the game's own minimap.
void MapFlipRows(uint8_t* rgba) {
    const size_t row = size_t{kMapTexSide} * 4;
    std::vector<uint8_t> tmp(row);
    for (uint32_t y = 0; y < kMapTexSide / 2; ++y) {
        uint8_t* a = rgba + y * row;
        uint8_t* b = rgba + (kMapTexSide - 1 - y) * row;
        memcpy(tmp.data(), a, row);
        memcpy(a, b, row);
        memcpy(b, tmp.data(), row);
    }
}

// The first and last texel column / row of the rendered area (anything that is not the black clear), sampled
// every second texel. False when the texture shows nothing (an unused render target of the same size). Only a
// presence test: where the box lies says nothing about the camera (see MapCut).
bool MapContent(const uint8_t* rgba, uint32_t& x0, uint32_t& x1, uint32_t& y0, uint32_t& y1) {
    x0 = y0 = kMapTexSide;
    x1 = y1 = 0;
    for (uint32_t y = 0; y < kMapTexSide; y += 2) {
        const uint8_t* row = rgba + size_t{y} * kMapTexSide * 4;
        for (uint32_t x = 0; x < kMapTexSide; x += 2) {
            if (row[x * 4] | row[x * 4 + 1] | row[x * 4 + 2]) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
        }
    }
    return x1 >= x0 && y1 >= y0 && x1 - x0 > 64 && y1 - y0 > 64;
}

// The kMapView^2 square at the texture's centre, opaque, in `out`.
// The game's minimap camera sits at the texture's centre, so this square is the world around the camera and nothing else
// has to be measured: two copies taken a camera move apart differ by exactly that move (checked on the phone, runs/comp24:
// about 50 copies walking in Narshe, shift of the centre square minus the camera move within 1 texel). The box that the drawn
// area covers is not the camera's: the game draws whole tiles, so the box's edges snap to the tile grid of the world (its
// top edge walks over 16 rows) while the camera moves a texel at a time. Cutting the square around that box's centre, as
// the first 0.9.x builds did, made the picture jump a tile at a time against the camera: the window that pairs a picture
// with its camera was then wrong by 0 to 16 texels, and the map stepped back about 10 texels every third copy (see
// notes-minimap.md section 7). The rows the game left undrawn at one edge (up to 24) lie inside the margin the page hides.
void MapCut(const uint8_t* rgba, std::vector<uint8_t>& out) {
    const uint32_t o = (kMapTexSide - kMapView) / 2;
    out.resize(size_t{kMapView} * kMapView * 4);
    for (uint32_t y = 0; y < kMapView; ++y) {
        const uint8_t* src = rgba + (size_t{o + y} * kMapTexSide + o) * 4;
        uint8_t* dst = out.data() + size_t{y} * kMapView * 4;
        memcpy(dst, src, size_t{kMapView} * 4);
        for (uint32_t x = 0; x < kMapView; ++x) dst[x * 4 + 3] = 255;
    }
}

// The arrow's facing and the marker's place, read where the game's own minimap reads them (see kMapUiManagerClassSlot).
// Keeps the last values when the monitor is not there (between scenes).
void ReadMarker(Instance& self, const EdenDsmodHostApi* host) {
    MapView& m = self.map;
    const Reader r{host};
    const uint64_t ui = r.Singleton(kMapUiManagerClassSlot);
    const uint64_t monitor = ui ? r.Ptr(ui + kMapUiPlayerMonitor) : 0;
    m.cam_ok = false;
    if (!monitor) return;
    float pos[2] = {0, 0};
    const bool pos_ok = r.Read(monitor + kMonitorUiPos, pos, sizeof(pos)) && std::isfinite(pos[0]) && std::isfinite(pos[1]) &&
                        std::fabs(pos[0]) < 600 && std::fabs(pos[1]) < 600;
    if (pos_ok) {
        m.mark_x = pos[0];
        m.mark_y = pos[1];
    }
    // On the world map the same field holds the dot's place on the 800 x 800 picture.
    m.world_pos_ok = r.Read(monitor + kMonitorUiPos, pos, sizeof(pos)) && std::isfinite(pos[0]) && std::isfinite(pos[1]) &&
                     pos[0] > -100 && pos[0] < kWorldSide + 100 && pos[1] > -100 && pos[1] < kWorldSide + 100;
    if (m.world_pos_ok) {
        m.world_x = pos[0];
        m.world_y = pos[1];
    }
    const uint64_t entity = r.Ptr(monitor + kMonitorEntity);
    if (pos_ok && entity) {
        // The minimap camera's place: the main camera's managed target (see kMonitorHandle) gives the player's position,
        // used only while that camera follows the player itself.
        const uint64_t field = r.Ptr(monitor + kMonitorHandle);
        const uint64_t follow = field ? r.Ptr(field + kFieldCameraFollowing) : 0;
        float target[2] = {0, 0}, shake[2] = {0, 0}, scroll[2] = {0, 0};
        if (follow && r.Ptr(follow + kCamTargetEntity) == entity && r.Read(follow + kCamTargetPosition, target, sizeof(target)) &&
            r.Read(follow + kCamOffsetPosition, shake, sizeof(shake)) && r.Read(field + kFieldMapScroll, scroll, sizeof(scroll)) &&
            std::isfinite(target[0]) && std::isfinite(target[1]) && std::isfinite(shake[0]) && std::isfinite(shake[1]) &&
            std::isfinite(scroll[0]) && std::isfinite(scroll[1]) && std::fabs(target[0]) < 1e5f && std::fabs(target[1]) < 1e5f) {
            m.cam_x = double(target[0]) - shake[0] - scroll[0] - pos[0];  // player.x - uiPos.x
            m.cam_y = double(target[1]) - shake[1] - scroll[1] + pos[1];  // player.y + uiPos.y
            m.cam_ok = true;
        }
    }
    float v[2] = {0, 0};
    if (entity && r.Read(entity + kEntityDirection, v, sizeof(v)) && std::isfinite(v[0]) && std::isfinite(v[1])) {
        m.dir = v[0] < 0 ? 3 : v[1] < 0 ? 2 : v[0] > 0 ? 1 : 0;
    }
}

// Every sample's values are the page's only copy: publish the whole state each time.
void PublishMap(Instance& self, const EdenDsmodHostApi* host) {
    MapView& m = self.map;
    char key[48] = "";
    if (m.key_n) snprintf(key, sizeof(key), "module:ff6map:%llu", static_cast<unsigned long long>(m.key_n));
    PublishInt(host, "map.state", m.state < 0 ? kMapWaiting : m.state);
    PublishInt(host, "map.marker", m.state == kMapOk ? 1 : 0);
    PublishInt(host, "map.dir", m.dir);
    PublishInt(host, "map.mx", static_cast<int64_t>(std::lround(m.mark_x)));
    PublishInt(host, "map.my", static_cast<int64_t>(std::lround(m.mark_y)));
    // The window onto the picture the page shows: the picture is the game's frame at the last copy, the window
    // is where the camera is now, as fractions of the picture's side, so the map slides between copies. Published every
    // sample: the snapshot is cleared each tick.
    // The lock is the asset worker's while it hands the picture over (a copy of 1.4 MB): never wait for it on the tick thread,
    // publish the last window again instead.
    {
        std::unique_lock lock{m.mutex, std::try_to_lock};
        if (lock.owns_lock()) {
            m.view_x = m.view_y = 0.5;
            if (m.state == kMapOk && m.cam_ok && m.served_ok) {
                const double dx = m.cam_x - m.served_x, dy = m.cam_y - m.served_y;  // world units = texels; y up, the picture's y is down
                if (std::fabs(dx) < kMapView / 2.0 && std::fabs(dy) < kMapView / 2.0) {
                    m.view_x = 0.5 + dx / kMapView;
                    m.view_y = 0.5 - dy / kMapView;
                }
            }
        }
    }
    if (host->publish_f64) {
        host->publish_f64(host->userdata, "map.vx", m.view_x);
        host->publish_f64(host->userdata, "map.vy", m.view_y);
        host->publish_f64(host->userdata, "map.vz", double(kMapView) / kMapShown);
    }
    PublishText(host, "map.key", m.state == kMapOk ? key : "");
    // The world map: the picture's key and the dot's offset from its centre in the picture's own 800 units (the page scales them).
    PublishInt(host, "map.wmarker", m.state == kMapWorld ? 1 : 0);
    PublishText(host, "map.wkey", m.state == kMapWorld ? "module:ff6world:1" : "");
    PublishInt(host, "map.wx", static_cast<int64_t>(std::lround(m.world_x - kWorldSide / 2.0)));
    PublishInt(host, "map.wy", static_cast<int64_t>(std::lround(m.world_y - kWorldSide / 2.0)));
    const char* label = "";
    switch (m.state) {
    case kMapNone: label = "No map here"; break;
    case kMapNotFound: label = "The map is not available here"; break;
    case kMapUnsupported: label = "This host cannot show the game's minimap"; break;
    case kMapOk: case kMapWorld: break;
    default: label = "Loading the map"; break;
    }
    PublishText(host, "map.label", label);
}

uint64_t MapHash(const std::vector<uint8_t>& v) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < v.size(); i += 12) h = (h ^ v[i]) * 1099511628211ull;
    return h;
}

// The world map's picture, once per session (see kWorldSide). Reads the game's block-compressed texture through the host's decode flag, flips its rows (a Unity texture is
// stored bottom row first, like its render textures: MapFlipRows) and keeps it. The dot comes from ReadMarker each sample.
void StepWorld(Instance& self, const EdenDsmodHostApi* host) {
    MapView& m = self.map;
    m.cam_ok = false;
    if (m.ticket) {  // a field request left over
        m.api.cancel(m.api.userdata, m.ticket);
        m.ticket = 0;
    }
    if (m.world_ok) {
        PublishMapState(self, host, kMapWorld);
        PublishMap(self, host);
        return;
    }
    PublishMapState(self, host, m.world_denied || m.wfailures >= kWorldFailuresBeforeNone ? kMapNone : kMapWaiting);
    PublishMap(self, host);
    if (m.world_denied) return;
    const uint64_t now = NowMs();
    const auto fail = [&](int status, const EdenDsmodTextureInfo& info) {
        ++m.wfailures;
        if (status == EDEN_DSMOD_TEXTURE_INVALID) m.world_denied = true;  // this host does not know the flag: Eden's runtime
        if (!(m.logged & 16u)) {
            m.logged |= 16u;
            char line[200];
            snprintf(line, sizeof(line), "FF6 companion: world map readback failed (status %d, %u candidates%s)", status, info.candidates,
                     m.world_denied ? "; this host cannot decode the game's compressed texture" : "");
            if (host && host->log) host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, line);
        }
    };
    EdenDsmodTextureInfo info{};
    info.struct_size = sizeof(info);
    if (m.wticket) {
        if (m.wtmp.size() != kWorldBytes) m.wtmp.assign(kWorldBytes, 0);
        const int status = m.api.poll(m.api.userdata, m.wticket, m.wtmp.data(), m.wtmp.size(), &info);
        if (status == EDEN_DSMOD_TEXTURE_PENDING) return;
        m.wticket = 0;
        bool drawn = false;
        if (status == EDEN_DSMOD_TEXTURE_READY && info.width == kWorldSide && info.height == kWorldSide && info.size == kWorldBytes) {
            for (size_t i = 0; i < m.wtmp.size() && !drawn; i += 4 * 61) drawn = m.wtmp[i] || m.wtmp[i + 1] || m.wtmp[i + 2];  // not all black
        }
        if (drawn) {
            const size_t row = size_t{kWorldSide} * 4;
            for (uint32_t y = 0; y < kWorldSide / 2; ++y) std::swap_ranges(m.wtmp.begin() + y * row, m.wtmp.begin() + (y + 1) * row, m.wtmp.begin() + (kWorldSide - 1 - y) * row);
            for (size_t i = 3; i < m.wtmp.size(); i += 4) m.wtmp[i] = 255;
            {
                std::lock_guard lock{m.mutex};
                m.world.swap(m.wtmp);
                m.world_ok = true;
            }
            char line[160];
            snprintf(line, sizeof(line), "FF6 companion: world map read (%ux%u at %#llx, %u candidates)", info.width, info.height,
                     static_cast<unsigned long long>(info.gpu_address), info.candidates);
            if (host && host->log) host->log(host->userdata, EDEN_DSMOD_LOG_INFO, line);
            PublishMapState(self, host, kMapWorld);
            PublishMap(self, host);
            return;
        }
        fail(status, info);
        if (m.world_denied) return;
    }
    if (now < m.wnext_ms) return;
    m.wnext_ms = now + kWorldRetryMs;
    EdenDsmodTextureRequest request{sizeof(request), EDEN_DSMOD_TEXTURE_RGBA8, 0, kWorldSide, kWorldSide, kTexDecodeBlocks, 0};
    int32_t status = 0;
    m.wticket = m.api.request(m.api.userdata, &request, &status);
    if (!m.wticket && status != EDEN_DSMOD_TEXTURE_RATE_LIMITED && status != EDEN_DSMOD_TEXTURE_BUSY) fail(status, info);
}

// Called each sample after Sample(). One request at a time, every kMapIntervalMs, only with a game loaded and no fight.
void StepMap(Instance& self, const EdenDsmodHostApi* host) {
    MapView& m = self.map;
    if (!m.configured) {
        PublishMapState(self, host, kMapUnsupported);
        PublishMap(self, host);
        return;
    }
    if (m.state < 0) PublishMapState(self, host, kMapWaiting);
    // Not while the game is still loading (no map yet): the first request also starts the host's write tracking, and a request has nothing to find.
    const bool active = self.ready && !self.in_battle && self.map_id_now > 0;
    if (active) ReadMarker(self, host);
    else m.cam_ok = false;
    {
        const int64_t scene = (int64_t{self.area_type} << 32) ^ self.map_id_now;
        if (active && scene != m.scene) {
            m.pre_hash = MapHash(m.shown);
            m.settling = true;
            m.settle_until = NowMs() + kMapSettleMs;
            if (self.area_type != kAreaWorldMap) PublishMapState(self, host, kMapWaiting);
            m.scene = scene;
        }
    }
    if (active && self.area_type == kAreaWorldMap) {
        StepWorld(self, host);
        return;
    }
    if (m.state == kMapWorld) PublishMapState(self, host, kMapWaiting);  // left the world map: the page waits for the town's picture
    if (m.wticket) {
        m.api.cancel(m.api.userdata, m.wticket);
        m.wticket = 0;
    }
    PublishMap(self, host);
    if (!active) {
        if (m.ticket) {
            m.api.cancel(m.api.userdata, m.ticket);
            m.ticket = 0;
        }
        return;
    }
    const uint64_t now = NowMs();
    EdenDsmodTextureInfo info{};
    info.struct_size = sizeof(info);
    if (m.ticket) {
        if (m.buffer.size() != kMapTexBytes) m.buffer.assign(kMapTexBytes, 0);
        const int status = m.api.poll(m.api.userdata, m.ticket, m.buffer.data(), m.buffer.size(), &info);
        if (status == EDEN_DSMOD_TEXTURE_PENDING) return;
        m.ticket = 0;
        uint32_t x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        if (status == EDEN_DSMOD_TEXTURE_READY && info.size == kMapTexBytes) MapFlipRows(m.buffer.data());
        if (status == EDEN_DSMOD_TEXTURE_READY && info.width == kMapTexSide && info.height == kMapTexSide &&
            info.format == EDEN_DSMOD_TEXTURE_RGBA8 && info.size == kMapTexBytes &&
            MapContent(m.buffer.data(), x0, x1, y0, y1)) {
            m.failures = 0;
            std::vector<uint8_t> cut;
            MapCut(m.buffer.data(), cut);
            if (m.settling) {
                if (MapHash(cut) == m.pre_hash && now < m.settle_until) {
                    m.next_ms = now + kMapIntervalMs;
                    return;  // still the last scene's picture
                }
                m.settling = false;
            }
            // The copy shows the texture as of the present that took it, one to two frames after the request, and the camera sampled
            // when the request was issued is that frame's within a texel or two (measured on the phone, runs/comp23 and comp24).
            // So a picture is paired with its request's camera and nothing is measured from the pixels: correlating two pictures
            // finds the 16 texel period of a town's tiles (a shift of 16 looks like 0) and nothing at all on a flat dark map (Narshe
            // Mines). What made the first 0.9.x builds jump was the cut (MapCut), not the copy or the page.
            // m.shown is only written here, so reading it without the lock is fine.
            const bool changed = m.shown != cut;
            if (changed) {
                std::lock_guard lock{m.mutex};
                m.shown.swap(cut);
                ++m.key_n;
                m.shown_ok = m.req_ok;
                m.shown_x = m.req_x;
                m.shown_y = m.req_y;
            }
            if (m.state != kMapOk) {
                PublishMapState(self, host, kMapOk);
                char line[160];
                snprintf(line, sizeof(line), "FF6 companion: minimap readback ok (%ux%u at %#llx, %u candidates)", info.width,
                         info.height, static_cast<unsigned long long>(info.gpu_address), info.candidates);
                if (host && host->log) host->log(host->userdata, EDEN_DSMOD_LOG_INFO, line);
            }
        } else {
            // NOT_FOUND before the game first draws it, an empty or other texture of the size, UNSUPPORTED on a host without readback.
            ++m.failures;
            if (status == EDEN_DSMOD_TEXTURE_UNSUPPORTED) {
                PublishMapState(self, host, kMapUnsupported);
                MapLog(self, host, 2, "is unsupported", status, info);
            } else if (status == EDEN_DSMOD_TEXTURE_READY) {
                MapLog(self, host, 1, "found a texture with nothing drawn in it", status, info);
            } else if (status != EDEN_DSMOD_TEXTURE_RATE_LIMITED && status != EDEN_DSMOD_TEXTURE_BUSY) {
                MapLog(self, host, status == EDEN_DSMOD_TEXTURE_NOT_FOUND ? 4u : 8u, "failed", status, info);
            }
        }
        if (m.failures >= 25 && m.state == kMapWaiting) PublishMapState(self, host, kMapNotFound);
    }
    if (m.ticket || now < m.next_ms) return;
    m.next_ms = now + kMapIntervalMs;
    m.req_ok = m.cam_ok;  // the host copies the texture at the next present, a frame from now
    m.req_x = m.cam_x;
    m.req_y = m.cam_y;
    // By size and flags each time: the host answers with the newest resident render target of that size that the game keeps drawing into.
    EdenDsmodTextureRequest request{sizeof(request), EDEN_DSMOD_TEXTURE_RGBA8, 0, kMapTexSide, kMapTexSide, kMapSelector, 0};
    int32_t status = 0;
    m.ticket = m.api.request(m.api.userdata, &request, &status);
    if (!m.ticket) {
        if (status == EDEN_DSMOD_TEXTURE_UNSUPPORTED) PublishMapState(self, host, kMapUnsupported);
        else if (status != EDEN_DSMOD_TEXTURE_RATE_LIMITED && status != EDEN_DSMOD_TEXTURE_BUSY) ++m.failures;
    }
}

// The Map page's picture: the current key only (an older key's picture is gone).
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try {
        auto* in = static_cast<Instance*>(p);
        if (!in || !key || !sink) return EDEN_DSMOD_FALSE;
        if (strncmp(key, kArtKey, sizeof(kArtKey) - 1) == 0) {  // the waiting page's picture, decoded on each load (not kept)
            std::vector<uint8_t> art;
            uint32_t w = 0, h = 0;
            if (!LoadArt(host, art, w, h)) {
                in->art_failed.store(true);
                if (host && host->log) host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, "FF6 companion: no gallery picture in the romfs");
                return EDEN_DSMOD_FALSE;
            }
            sink(receiver, w, h, art.data(), art.size());
            return EDEN_DSMOD_TRUE;
        }
        static constexpr char kWorldKey[] = "module:ff6world:";
        if (strncmp(key, kWorldKey, sizeof(kWorldKey) - 1) == 0) {  // the world map's picture, read once (StepWorld)
            std::lock_guard lock{in->map.mutex};
            if (!in->map.world_ok || in->map.world.size() != kWorldBytes) return EDEN_DSMOD_FALSE;
            sink(receiver, kWorldSide, kWorldSide, in->map.world.data(), in->map.world.size());
            return EDEN_DSMOD_TRUE;
        }
        static constexpr char kPrefix[] = "module:ff6map:";
        if (strncmp(key, kPrefix, sizeof(kPrefix) - 1) != 0) return EDEN_DSMOD_FALSE;
        MapView& m = in->map;
        std::lock_guard lock{m.mutex};
        if (m.shown.size() != size_t{kMapView} * kMapView * 4) return EDEN_DSMOD_FALSE;
        m.served_ok = m.shown_ok;
        m.served_x = m.shown_x;
        m.served_y = m.shown_y;
        sink(receiver, kMapView, kMapView, m.shown.data(), m.shown.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

// The whole 64-digit ID (the host passes it upper case, padded with zeros); a prefix or any other build is refused.
EdenDsmodBool SupportsBuild(const char* build_id) {
    return build_id && strcmp(build_id, kBuildHex) == 0 ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != kTitleId ||
        memcmp(host->build_id, kBuildId, sizeof(kBuildId)) != 0)
        return nullptr;
    static Instance instance{};
    instance.art = false;  // a new session looks for the bundle again
    instance.art_probes = 0;
    instance.art_failed.store(false);
    try {
        if (host->log) host->log(host->userdata, EDEN_DSMOD_LOG_INFO, "FF6 companion module 1.0.1 ready");
    } catch (...) {
    }
    return &instance;
}

void Destroy(void* p) {
    try {
        if (p) DetachHelper(*static_cast<Instance*>(p));
    } catch (...) {
    }
}

// Callbacks never let an exception reach the C ABI.
void SampleEntry(void* instance, const EdenDsmodHostApi* host) {
    try {
        if (instance && host && host->read_memory && host->publish_i64 && host->publish_text) {
            Instance& self = *static_cast<Instance*>(instance);
            // The waiting page shows the gallery picture only when its bundle is there (a romfs mounts late: look
            // every 2 s for the first minute).
            if (!self.art && host->read_romfs && self.art_probes < 1800 && self.art_probes++ % 120 == 0)
                self.art = host->read_romfs(host->userdata, kArtBundle, 0, nullptr, 0) > 0;
            PublishInt(host, "ff6.art", self.art && !self.art_failed.load() ? 1 : 0);
            Sample(self, host);
            ServiceHelper(self, host);
            StepMap(self, host);
            StepDrive(self);
            PublishInput(self, host);
            StepReference(self, host);
        }
    } catch (const std::exception& e) {
        static int n = 0;
        if (n++ < 20 && host && host->log) {
            char line[200];
            snprintf(line, sizeof(line), "FF6 companion: sample threw: %s", e.what());
            host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, line);
        }
    } catch (...) {
    }
}

void Tick(void* instance, const EdenDsmodHostApi*) {
    try {
        if (instance) ++static_cast<Instance*>(instance)->frames;
    } catch (...) {
    }
}

// A tap of the battle page: the module action says what was tapped; the drive then walks the game's own cursor there.
EdenDsmodBool OnAction(void* p, const char* action, int64_t arg) {
    try {
        auto* in = static_cast<Instance*>(p);
        if (!in || !action) return EDEN_DSMOD_FALSE;
        const std::string a = action;
        const BattleInput& b = in->bi;
        if (a.compare(0, 4, "ref_") == 0) {
            RefState& rs = in->ref;
            if (a == "ref_tab") {
                if (arg < 0 || arg >= kRefTabs) return EDEN_DSMOD_FALSE;
                rs.tab = static_cast<int>(arg);
                rs.page = 0;
                rs.sel = -1;
            } else if (a == "ref_char") {
                if (arg < 0 || arg >= rs.party_n) return EDEN_DSMOD_FALSE;
                rs.chr = static_cast<int>(arg);
                rs.page = 0;
                rs.sel = -1;
            } else if (a == "ref_page") {
                const int pages = rs.total > 0 ? (rs.total + kRefRows - 1) / kRefRows : 1;
                const int next = rs.page + (arg < 0 ? -1 : 1);
                if (next < 0 || next >= pages) return EDEN_DSMOD_FALSE;
                rs.page = next;
                rs.sel = -1;
            } else if (a == "ref_sel") {
                if (arg < 0 || arg >= static_cast<int64_t>(rs.rows.size())) return EDEN_DSMOD_FALSE;
                rs.sel = rs.sel == static_cast<int>(arg) ? -1 : static_cast<int>(arg);
            } else {
                return EDEN_DSMOD_FALSE;
            }
            rs.dirty = true;
            return EDEN_DSMOD_TRUE;
        }
        Drive d;
        d.start = NowMs();
        d.mode = b.mode;
        d.count = b.count;
        d.active = b.active;
        if (a == "bc_page") {
            if (b.mode != 2 && b.mode != 3) return EDEN_DSMOD_FALSE;
            const int pages = b.count > 0 ? (b.count + b.slots - 1) / b.slots : 1;
            const int next = in->page + (arg < 0 ? -1 : 1);
            if (next < 0 || next >= pages) return EDEN_DSMOD_FALSE;
            in->page = next;
            return EDEN_DSMOD_TRUE;
        } else if (a == "bc_back") {
            if (b.mode < 2) return EDEN_DSMOD_FALSE;
            d.kind = 5;
        } else if (a == "bc_cmd") {
            if (b.mode != 1 || arg < 0 || arg >= static_cast<int64_t>(b.cmds.size()) || !b.cmds[arg].enabled) return EDEN_DSMOD_FALSE;
            d.kind = 1, d.want = static_cast<int>(arg);
        } else if (a == "bc_ent") {
            const int64_t at = arg + b.first;
            if ((b.mode != 2 && b.mode != 3) || arg < 0 || arg >= static_cast<int64_t>(b.ents.size()) || !b.ents[arg].enabled || at >= b.count) return EDEN_DSMOD_FALSE;
            d.kind = 1, d.want = static_cast<int>(at);
        } else if (a == "bc_en") {
            if (b.mode != 4 || !b.enemy_tap || arg < 0 || arg >= static_cast<int64_t>(b.enemies.size())) return EDEN_DSMOD_FALSE;
            if (b.enemy_tap == 2) d.kind = 4;
            else d.kind = 2, d.uid = b.enemies[arg].uid;
        } else if (a == "bc_pt") {
            if (b.mode != 4 || !b.party_tap || arg < 0 || arg >= b.party_n) return EDEN_DSMOD_FALSE;
            if (b.party_tap == 2) d.kind = 4;
            else d.kind = 3, d.want = static_cast<int>(arg);
        } else {
            return EDEN_DSMOD_FALSE;
        }
        in->drive = d;
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

// The host offers a mailbox only when the package's load plan matched this build and its helper code
// was installed. Otherwise the module runs without the hide option (ff6.hide_state stays 0).
void Configure(void* p, const EdenDsmodHostExtensions* ext) {
    try {
        if (!p) return;
        namespace hm = ff6_helper_mailbox;
        auto& self = *static_cast<Instance*>(p);
        self.helper = {};
        if (ext && ext->version == EDEN_DSMOD_EXT_VERSION && ext->struct_size == sizeof(*ext) &&
            ext->abi_hash == EDEN_DSMOD_EXT_HASH && ext->mailbox_address && ext->mailbox_size >= hm::MailboxSize &&
            ext->load_u32 && ext->store_u32) {
            self.helper.userdata = ext->userdata;
            self.helper.load_u32 = ext->load_u32;
            self.helper.store_u32 = ext->store_u32;
            uint32_t epoch = 0;
            ext->load_u32(ext->userdata, hm::EpochOffset, &epoch);
            bool ok = ext->store_u32(ext->userdata, hm::OffHideOn, 0) == EDEN_DSMOD_TRUE;
            ok = ext->store_u32(ext->userdata, hm::EpochOffset, epoch ? epoch : 1) == EDEN_DSMOD_TRUE && ok;
            ok = ext->store_u32(ext->userdata, hm::OffMagic, hm::MagicValue) == EDEN_DSMOD_TRUE && ok;  // last
            self.helper.ok = ok;
        }
        self.detached = false;
        self.hide_last = -1;
        self.hide_held_last = 0xFFFFFFFFu;
    } catch (...) {
    }
}

const EdenDsmodModuleApi kApi = {
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    kTitleId,
    "FINAL FANTASY VI (Pixel Remaster) companion",
    EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN,
    SupportsBuild,
    Create,
    Destroy,
    SampleEntry,
    Tick,
};

const EdenDsmodModuleExtensions kExt = {
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, Configure, OnAction, LoadImage,
};
const EdenDsmodModuleTextureExtensions kTexExt = {
    EDEN_DSMOD_TEXTURE_EXT_VERSION, sizeof(EdenDsmodModuleTextureExtensions), EDEN_DSMOD_TEXTURE_EXT_HASH, ConfigureTexture,
};

} // namespace

DSMOD_SDK_EXPORT_MODULE(kApi)
DSMOD_SDK_EXPORT_EXTENSIONS(kExt)
DSMOD_SDK_DEFINE_GETTER(eden_dsmod_get_texture_extensions, EdenDsmodModuleTextureExtensions,
                        EDEN_DSMOD_TEXTURE_EXT_VERSION, EDEN_DSMOD_TEXTURE_EXT_HASH, kTexExt)
