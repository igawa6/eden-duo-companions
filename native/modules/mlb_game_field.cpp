// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The overworld's guide map for the bottom screen: the current area's map picture, the brothers on it, the icons the
// game's own map draws (the icon components' IsVisibleIcon rules), the objective (RemindPurposeData) and the menu
// entries the story has opened.
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

#include "mlb_game.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;

// the area, its icons, the objective and the menu entries are read twice a second, the brothers every tick
constexpr u32 SlowTicks = 30;
constexpr s32 MaxIcons = 512, MaxVariants = 32;
// GuideMapIcons elements are script interfaces {object, interface}; TerrainChangeMapDataList elements (GuideMapData)
// are {FName enabling flag, UTexture2D* picture}
constexpr u64 IconRefSize = 16, VariantSize = 16, VariantPicture = 8;
// USceneComponent::bVisible's bit in its bitfield byte (UE 4.27)
constexpr u8 SceneVisibleBit = 0x20;
// the drift system's maps: DriftLines elements {FName, DriftLineObject*, hash links}; DriftSeaAreas elements
// {FName, DriftSeaAreaDataTable (SeaAreaNumber at +0x30), hash links}; DriftLineDataTable.BelongSeaAreaLabel
constexpr u64 LineEntrySize = 0x18, SeaAreaEntrySize = 0x68, SeaAreaNumber = 8 + 0x30, BelongSeaAreaLabel = 0xC8;
constexpr s32 MaxMapEntries = 4096;
// UDataTable: RowStruct and RowMap (TMap<FName, uint8*>, elements {FName, row, hash links})
constexpr u64 TableRowStruct = 0x28, TableRowMap = 0x30, RowEntrySize = 0x18;
// the island pictures (UiTX_Icon_Island_Large: 280 px cells, 4 by 11); Shipshape keeps the design's picture,
// its bush with the plug (cell 5), where the table has its three-quarter view (cell 0)
constexpr int IslandIcons = 44, SketchShipshapeIcon = 5;
constexpr std::string_view ShipshapeLevel = "Island_001";

std::string PackagePath(const std::string& package) {
    return package.starts_with("/Game/") ? "Vermillion/Content/" + package.substr(6) + ".uasset" : std::string{};
}

// an island's own sea: its map data sits under Island_<sea>00 (Shipshape and the first islands under Island_000)
int IslandSea(const std::string& data) {
    const auto at = data.find("/Island_");
    const char d = at != std::string::npos && at + 8 < data.size() ? data[at + 8] : '0';
    return d >= '1' && d <= '5' ? d - '0' : 1;
}

} // namespace

bool Game::GameFlag(u64 instance, std::string_view name) {
    std::shared_ptr<const Tables> t;
    {
        std::scoped_lock lock{tables_mutex};
        t = tables;
    }
    if (!t)
        return false;
    const auto it = t->flags.find(std::string{name});
    return it != t->flags.end() && GameFlag(instance, it->second);
}

u64 Game::Variable(u64 instance, std::string_view key) {
    const u64 map = Field(instance, "m_GameVariables");
    u64 data{};
    s32 num{};
    if (!map || !ue.Get(map, data) || !ue.Get(map + 8, num) || num < 0 || num > MaxVariables)
        return 0;
    for (s32 i = 0; i < num; ++i) {
        const u64 at = data + VariableSize * static_cast<u64>(i);
        u32 name{};
        if (ue.Get(at, name) && ue.Name(name) == key)
            return Ptr(at + 8);
    }
    return 0;
}

u8 Game::IconShown(u64 component, u64 instance) {
    const std::string cls = ClassName(component);
    u8 type{}, visibility{};
    ue.Get(Field(component, "GuideMapIconType"), type);
    ue.Get(Field(component, "Visibility"), visibility);
    if (cls == "SubquestGuideMapIconComponent_C") {
        // a side quest NPC: the cloud its head icon shows, which the game draws from the same quest state as the map's
        // (SubQuestComponent::GetSubQuestState and CheckHasNeedItem): its mesh for a quest to take (7), one under way
        // (6) or one to report (5)
        constexpr std::pair<std::string_view, u8> Clouds[]{
            {"UiMD_80x80_SubEp_Start", 7}, {"UiMD_80x80_SubEp_Mid", 6}, {"UiMD_80x80_SubEp_End", 5}};
        const u64 quest = Ptr(Field(component, "SubQuestComponent"));
        u8 shown{}, on_map{};
        if (!ue.Get(Field(quest, "IsShowIcon"), shown) || !shown || !ue.Get(Field(instance, "IsVisibleSubQuestGuideMapIcon"), on_map) ||
            !on_map)
            return 0;
        const u64 head = Ptr(Field(quest, "m_IconUI"));
        for (const auto& [mesh, cloud] : Clouds) {
            u8 bits{};
            if (ue.Get(Field(Ptr(Field(head, mesh)), "bVisible"), bits) && bits & SceneVisibleBit)
                return cloud;
        }
        return 0;
    }
    if (cls == "ConneryNestGuideMapIconComponent_C") {
        // Connie's nest, while its capture area is open (AutonomyCaptureAreaBP.IsCaptureAreaActive)
        const u64 area = ue.Outer(component);
        u8 success{}, released{};
        return ue.Get(Field(area, "IsSuccess"), success) && ue.Get(Field(area, "IsConnectorfairyRelease"), released) && !success &&
                       released
                   ? type
                   : 0;
    }
    // an NPC's icons go with the NPC, which keeps its own CheckValidFlag result
    const u64 owner = ue.Outer(component);
    u8 npc_valid = 1;
    if (const u64 valid = Field(owner, "IsValidFlag"))
        ue.Get(valid, npc_valid);
    const auto name = [&](std::string_view property) { return NameAt(Field(component, property)); };
    const auto holds = [&](const std::string& condition) {
        return MlbTables::Holds(condition, [&](std::string_view flag) { return GameFlag(instance, flag); });
    };
    bool shown = false;
    if (cls == "VisibleFlagGuideMapIconComponent_C") {
        u8 inverse{};
        ue.Get(Field(component, "IsInverseVisibleFlag"), inverse);
        const std::string flag = name("VisibleFlag");
        shown = npc_valid && (flag.empty() ? (visibility != 0) != (inverse != 0) : visibility && holds(flag) != (inverse != 0));
    } else if (cls == "ValidInvalidGuideMapIconComponent_C") {
        const std::string invalid = name("InvalidFlag");
        shown = npc_valid && visibility && holds(name("VisibleFlag")) && (invalid.empty() || !holds(invalid));
    } else if (cls == "GuideMapIconComponentBase_C")
        shown = visibility != 0;
    // gates follow their warp objects' own checks: not drawn yet
    return shown ? type : 0;
}

u64 Game::MapEntry(u64 map, u64 key, u64 stride) {
    u64 data{};
    s32 num{};
    if (!map || !key || !ue.Get(map, data) || !ue.Get(map + 8, num) || num <= 0 || num > MaxMapEntries)
        return 0;
    std::vector<u8> bytes(stride * static_cast<u64>(num));
    if (!ue.Read(data, bytes.data(), bytes.size()))
        return 0;
    for (s32 i = 0; i < num; ++i) {
        u64 k{};
        std::memcpy(&k, &bytes[stride * static_cast<u64>(i)], sizeof k);
        if (k == key)
            return data + stride * static_cast<u64>(i);
    }
    return 0;
}

u64 Game::IslandRow() {
    if (!island_table || ClassName(island_table) != "DataTable")
        return 0;
    if (island_world == world_name)
        return island_row;
    island_world = world_name, island_row = 0, island_level.clear();
    const u64 row_struct = Ptr(island_table + TableRowStruct);
    u64 data{};
    s32 num{};
    if (!ue.Get(island_table + TableRowMap, data) || !ue.Get(island_table + TableRowMap + 8, num) || num <= 0 || num > MaxMapEntries)
        return 0;
    std::vector<u8> bytes(RowEntrySize * static_cast<u64>(num));
    if (!ue.Read(data, bytes.data(), bytes.size()))
        return 0;
    for (s32 i = 0; i < num; ++i) {
        u64 row{};
        std::memcpy(&row, &bytes[RowEntrySize * static_cast<u64>(i) + 8], sizeof row);
        if (const std::string level = NameAt(StructField(row, row_struct, "IslandLevelName")); !level.empty() && world_name.starts_with(level)) {
            island_row = row, island_level = level;
            break;
        }
    }
    return island_row;
}

int Game::ShipSea() {
    // DriftUtil::GetLineLabelOnIslandShip: the label RestoreData starts with; FindSeaAreaDataOfLine: that line's
    // BelongSeaAreaLabel, then the sea area's SeaAreaNumber
    u64 line_label{}, area_label{};
    s32 number{};
    const u64 line_entry = ue.Get(Field(Ptr(Field(drift, "DriftIslandShip")), "RestoreData"), line_label)
                               ? MapEntry(Field(drift, "DriftLines"), line_label, LineEntrySize)
                               : 0;
    const u64 line_data = Field(Ptr(line_entry + 8), "Data");
    const u64 sea_entry = line_data && ue.Get(line_data + BelongSeaAreaLabel, area_label)
                              ? MapEntry(Field(drift, "DriftSeaAreas"), area_label, SeaAreaEntrySize)
                              : 0;
    return sea_entry && ue.Get(sea_entry + SeaAreaNumber, number) && number >= 1 && number <= 5 ? number : 0;
}

void Game::SampleField(u64 instance, FieldMap& out) {
    const bool slow = field_ticks++ % SlowTicks == 0;
    if (slow) {
        FieldMap f;
        area = world_name.starts_with("Island_") ? Ptr(Field(instance, "CurrentGuideMapArea")) : 0;
        const u64 data = Ptr(Field(area, "MapData"));
        float pivot[3]{}, range[2]{};
        // GetGuideMapAreaPipotPosition is the data's pivot, the map picture's top left corner; GetGuideMapAreaSize the
        // capture actor's range
        if (data && ue.Read(Field(data, "GuideMapAreaPipotPoint"), pivot, sizeof pivot) &&
            (ue.Read(Field(area, "CaptureRange"), range, sizeof range) || ue.Read(Field(data, "GuideMapAreaSize"), range, sizeof range)) &&
            range[0] > 0 && range[1] > 0) {
            map_pivot[0] = pivot[0], map_pivot[1] = pivot[1], map_range[0] = range[0], map_range[1] = range[1];
            u64 picture = Ptr(Field(data, "BaseMapImage"));
            // the story's later shapes of the island: the last one whose flag is on
            const u64 list = Field(data, "TerrainChangeMapDataList");
            u64 items{};
            s32 count{};
            if (list && ue.Get(list, items) && ue.Get(list + 8, count) && count > 0 && count <= MaxVariants)
                for (s32 i = 0; i < count; ++i) {
                    const u64 at = items + VariantSize * static_cast<u64>(i);
                    if (const std::string flag = NameAt(at); !flag.empty() && GameFlag(instance, flag))
                        if (const u64 p = Ptr(at + VariantPicture))
                            picture = p;
                }
            f.map = picture ? PackagePath(ue.ObjectName(ue.Outer(picture))) : std::string{};
            f.data = PackagePath(ue.ObjectName(ue.Outer(data)));
            const u64 icons = Field(area, "GuideMapIcons");
            if (icons && ue.Get(icons, items) && ue.Get(icons + 8, count) && count > 0 && count <= MaxIcons)
                for (s32 i = 0; i < count; ++i) {
                    const u64 component = Ptr(items + IconRefSize * static_cast<u64>(i));
                    float xyz[3]{};
                    const u8 type = component ? IconShown(component, instance) : 0;
                    if (!type || !Location(ue.Outer(component), xyz))
                        continue;
                    f.icons.push_back({type, (xyz[1] - map_pivot[1]) / map_range[0], (map_pivot[0] - xyz[0]) / map_range[1]});
                }
        }
        std::shared_ptr<const Tables> t;
        {
            std::scoped_lock lock{tables_mutex};
            t = tables;
        }
        if (t)
            f.objective = MlbTables::Objective(t->reminders, world_name, [&](std::string_view flag) { return GameFlag(instance, flag); });
        // the menu entries: the Ocean Map also needs the ship or an island linked to it
        if (!drift || ue.Class(drift) != drift_class)
            drift = Variable(instance, "DriftVariable"), drift_class = drift ? ue.Class(drift) : 0;
        u8 linked{};
        ue.Get(Field(drift, "IsOnConnectedIsland"), linked);
        // the island's picture as the game's maps give it (IconIndex, or ChangedIconIndex once its flag is on: the
        // Great Lighthouses lit) and its own sea
        int own_sea = 0;
        if (const u64 row = data ? IslandRow() : 0) {
            const u64 row_struct = Ptr(island_table + TableRowStruct);
            const auto at = [&](std::string_view property) { return StructField(row, row_struct, property); };
            s32 icon = -1;
            const std::string flag = NameAt(at("IconChangeFlagLabel"));
            ue.Get(at(!flag.empty() && GameFlag(instance, flag) ? "ChangedIconIndex" : "IconIndex"), icon);
            f.island_icon = island_level == ShipshapeLevel ? SketchShipshapeIcon : icon >= 0 && icon < IslandIcons ? icon : -1;
            ue.Get(at("SeaArea"), own_sea);
        }
        // the header's sea as the pause menu has it (MainMenuTop): none while the story hides it (UserInterfaceSettings
        // SeaAreaHideFlag), the ship's current one on the ship and the islands linked to it, else the island's own
        f.sea = !data || GameFlag(instance, "OPE_GUIDEMAP_HIDE_SEA_AREA") ? 0
                : linked                                                ? ShipSea()
                : own_sea >= 1 && own_sea <= 5                          ? own_sea
                                                                        : IslandSea(f.data);
        f.plugs = GameFlag(instance, "OPE_MENU_PLUG");
        f.pipe = GameFlag(instance, "OPE_FUNC_RETURN");
        f.chart = GameFlag(instance, "OPE_MENU_CHART") && linked;
        f.missions = GameFlag(instance, "OPE_MENU_RING");
        f.hammers = GameFlag(instance, "ACT_SOLO_HAMMER");
        // the brothers' actors and the side quest manager (it holds the island table), looked for in the levels while
        // missing: the manager every few seconds at most, as some levels have none
        const bool brothers = !mario || ClassName(mario) != "Mario_C" || !luigi || ClassName(luigi) != "Luigi_C";
        if (island_table && ClassName(island_table) != "DataTable")
            island_table = 0;
        const bool table = !island_table && field_ticks % (SlowTicks * 10) == 1;
        if (brothers)
            mario = luigi = 0;
        if (brothers || table)
            for (const u64 lvl : levels) {
                u64 actors{};
                s32 num{};
                if (!lvl || !ue.Get(lvl + LevelActors, actors) || !ue.Get(lvl + LevelActors + 8, num) || num < 0 || num > MaxActors)
                    continue;
                std::vector<u64> list(static_cast<std::size_t>(num));
                if (num && !ue.Read(actors, list.data(), list.size() * 8))
                    continue;
                for (const u64 a : list) {
                    const std::string cls = a ? ClassName(a) : std::string{};
                    if (brothers && cls == "Mario_C")
                        mario = a;
                    else if (brothers && cls == "Luigi_C")
                        luigi = a;
                    else if (table && cls == "SubQuestManagerBP_C")
                        island_table = Ptr(Field(a, "m_IslandData")), island_world.clear();
                }
            }
        field_cache = std::move(f);
    }
    out = field_cache;
    const auto place = [&](u64 actor, Brother& b) {
        float xyz[3]{}, rot[3]{};
        const u64 root = Ptr(Field(actor, "RootComponent"));
        if (out.map.empty() || !actor || !Location(actor, xyz) || !ue.Read(Field(root, "RelativeRotation"), rot, sizeof rot))
            return;
        b.on = true;
        b.u = (xyz[1] - map_pivot[1]) / map_range[0], b.v = (map_pivot[0] - xyz[0]) / map_range[1];
        b.yaw = std::fmod(std::fmod(rot[1], 360.0f) + 360.0f, 360.0f);
    };
    place(mario, out.mario);
    place(luigi, out.luigi);
}

} // namespace MlbGame
