// SPDX-License-Identifier: GPL-3.0-or-later
// Disney Dreamlight Valley companion: the quests in progress, the tracked quest's objectives as the
// game's own quest tracker shows them, and the villagers out in the valley. Read-only. Quest and
// villager names and step text are not here: they come from the player's own files (ddv_text.h).
#pragma once
#include "ddv_reader.h"
#include <string>
#include <string_view>
#include <vector>

namespace ddv {
// Build 9A239D3DB569756D (1.25.3) only: offsets from the game's own IL2CPP type tables.
namespace off {
constexpr u64 ListItems = 0x10, ArrayData = 0x20;        // List<T>: items (count at ListSize); T[]: data
constexpr u64 StringLength = 0x10, StringChars = 0x14;    // System.String: int length, UTF-16
// SystemRoot -> Mdl.Online.Client -> Meta.Online.Client -> Meta.Profile -> Meta.ProfileWorld
constexpr u64 RootClient = 0x20, ClientMeta = 0x28, MetaProfile = 0xb8, ProfileWorld = 0x30;
constexpr u64 WorldMissionSlots = 0x98;                   // MapField<int, MissionQueue>
constexpr u64 MapFieldList = 0x18;                         // its LinkedList<KeyValuePair<int, MissionQueue>>
constexpr u64 LinkedHead = 0x10, LinkedCount = 0x18;      // LinkedList<T>: circular
constexpr u64 NodeNext = 0x18, NodeValue = 0x30;          // LinkedListNode<KeyValuePair<int, ref>>: value at 0x30
constexpr u64 QueueSlots = 0x18;                           // MissionQueue.slots_ (RepeatedField<MissionSlot>)
constexpr u64 RepeatedList = 0x10;                         // RepeatedField<T>: the List<T> holding its items
constexpr u64 SlotMissionId = 0x1c, SlotStepIndex = 0x20, SlotSteps = 0x28, SlotClass = 0x4c, SlotState = 0x50;
constexpr std::int32_t SlotOnGoing = 2;
constexpr u64 StepSubSteps = 0x18, StepIndex = 0x20;      // MissionStep
constexpr u64 SubStepObjectives = 0x18, SubStepData = 0x38; // MissionSubStep
constexpr u64 SubStepDataDescription = 0x28;               // MissionSubStepData.stepDescription_ (a text key)
constexpr u64 ObjectiveStatus = 0x28, ObjectiveTargetCharacter = 0x48; // MissionObjective
constexpr u64 ObjectiveData = 0x70, ObjectiveDataDescription = 0x18;   // -> MissionObjectiveData.stepDescription_
constexpr std::int32_t StatusCompleted = 3, StatusConfirmed = 4;
// BaseUiRoot.Instance (UiRoot) -> _menuStack -> _stack -> HudMenu -> _questTracker
constexpr u64 BaseUiRootTypeIndex = 18065;
constexpr u64 UiMenuStack = 0x2e8, MenuStackList = 0x48, HudQuestTracker = 0x120;
constexpr u64 TrackerSlot = 0x28, TrackerObjectives = 0x30; // HudQuestTracker: MissionSlot, List<DescriptionInfo>
constexpr u64 InfoDescription = 0x10, InfoCompleted = 0x18, InfoObjective = 0x20, InfoCurrent = 0x28, InfoTarget = 0x30;
// SystemRoot._systems (Dictionary<Type, System>) -> CharacterManager -> charactersInScene (HashSet)
constexpr u64 RootSystems = 0xc0, DictEntries = 0x18, DictCount = 0x20, DictEntrySize = 24, DictEntryValue = 16;
constexpr u64 CharsInScene = 0x98, SetSlots = 0x18, SetLastIndex = 0x24, SetSlotSize = 16, SetSlotValue = 8;
constexpr u64 InstanceData = 0x18, InstanceCharacter = 0x40, ItemId = 0x18, CharacterTransform = 0x130;
} // namespace off

// The game's own on-screen text (UTF-16, from its quest tracker) as the bottom screen's font can
// draw it: UTF-8, Latin-1 only, rich-text tags removed, curly quotes and dashes made plain, line
// breaks and runs of spaces made one space.
std::string GameText(std::u16string_view s);

struct Quest {
    int mission = 0, slot_class = 0;
    std::string step_key; // the text key of what to do now ("<table>.<key>"), empty when none
    int villager = 0;     // the villager that step sends you to (0 = none)
};
struct Objective {
    std::string text;
    bool done = false, has_amount = false;
    double cur = 0, target = 0;
    int villager = 0; // the villager it sends you to (0 = none)
};
struct Tracked {
    int mission = 0;
    std::vector<Objective> objectives;
};
struct Villager {
    int id = 0;
    double x = 0, y = 0, z = 0;
};

// The SystemRoot instance (0 before the game has one).
u64 SystemRootInstance(const EdenDsmodHostApi& h);
// The quests in progress, in the save's order (at most 64). False when a link is missing.
bool ReadQuests(const EdenDsmodHostApi& h, u64 root, std::vector<Quest>& out);
// The quest the HUD's tracker shows, with its objectives. False when there is no HUD (title, loading).
bool ReadTracked(const EdenDsmodHostApi& h, Tracked& out);
// The villagers loaded in the player's scene, at their world positions (at most 64).
bool ReadVillagers(const EdenDsmodHostApi& h, u64 root, std::vector<Villager>& out);
} // namespace ddv
