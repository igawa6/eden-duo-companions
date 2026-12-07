// SPDX-FileCopyrightText: Copyright 2026 jadesigns.
// SPDX-License-Identifier: GPL-3.0-or-later
// SO2R HK build-dependent addresses (title 0100C5601A2E2000, update 1.1.0 build E133BB0DDC051598).
//
// Core/party values are checked by tools/so2r/verify_hk_offsets.py --group core,party.
// Values marked US-PLACEHOLDER are still the US build values and must be replaced by their group.
#pragma once
#include <stdint.h>

[[maybe_unused]] constexpr const char* kVersion = "1.0.0";
constexpr uint64_t kTitle = 0x0100C5601A2E2000ull;
constexpr const char* kBuild = "E133BB0DDC051598";

// SingletonBasicMonoBehaviour<ParameterManager>
constexpr uint64_t kParamMgrTypeInfo = 0x417C8F8;
[[maybe_unused]] constexpr uint64_t kParamMgrRef = 0x4924790;

// GameSceneManager / currentScene
constexpr uint64_t kSceneRef = 0x4927258;

// FieldManager / GameUIManager singleton TypeInfo slots
constexpr uint64_t kFieldMgrTypeInfo = 0x417C8E0;   // US-PLACEHOLDER (map group)
constexpr uint64_t kGameUiTypeInfo = 0x417C8E8;

// GameDefine GOT slot, UICommon GOT slot, IC list slot
constexpr uint64_t kGameDefineRef = 0x4942D00;     // US-PLACEHOLDER (map group)
constexpr uint64_t kUiCommonRef = 0x4947080;       // US-PLACEHOLDER (map group)
constexpr uint64_t kIcListRef = 0x49497C0;         // US-PLACEHOLDER (missions group)

// String-literal / table references
constexpr uint64_t kQuestionKeyRef = 0x4957F80;    // US-PLACEHOLDER (missions group)
constexpr uint64_t kMissionUtilityRef = 0x494BDA8; // US-PLACEHOLDER (missions group)
constexpr uint64_t kMisTokenRef = 0x4958190;       // US-PLACEHOLDER (missions group)
constexpr uint64_t kMisTabKeys = 0x420ED10;        // US-PLACEHOLDER (missions group)
constexpr uint64_t kElWordKeys = 0x420DD38;        // US-PLACEHOLDER (missions group)

// Mission helper getters and achievement tables
constexpr uint64_t kFnPaGroupList = 0x1C7B540;     // US-PLACEHOLDER (missions group)
constexpr uint64_t kFnBoxList = 0x1C7A3B0;         // US-PLACEHOLDER (missions group)
constexpr uint64_t kFnBoxFlag = 0x2161D00;         // US-PLACEHOLDER (missions group)
constexpr uint64_t kAchTable = 0x35D55CE;          // US-PLACEHOLDER (missions group)
constexpr uint64_t kAchBase = 0x22D3CAC;           // US-PLACEHOLDER (missions group)
constexpr uint64_t kAchVarTail = 0x22D43AC;        // US-PLACEHOLDER (missions group)
constexpr uint64_t kFnMaxSpecLv = 0x2162890;       // US-PLACEHOLDER (missions group)
constexpr uint64_t kFnSpecExec = 0x21626C0;        // US-PLACEHOLDER (missions group)
constexpr uint64_t kFnMaxCharLv = 0x2162D10;       // US-PLACEHOLDER (missions group)

// GameUIManager / battle manager slots
constexpr uint64_t kGameUiRef = 0x4924898;
constexpr uint64_t kBmSlot = 0x4947868;            // US-PLACEHOLDER (battle group)
