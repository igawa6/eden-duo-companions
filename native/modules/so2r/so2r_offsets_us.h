// SPDX-FileCopyrightText: Copyright 2026 jadesigns.
// SPDX-License-Identifier: GPL-3.0-or-later
// SO2R US build-dependent addresses (title 010065301A2E0000, update 1.1.0 build D214BA64D902AEDA).
#pragma once
#include <stdint.h>

[[maybe_unused]] constexpr const char* kVersion = "1.0.1";
constexpr uint64_t kTitle = 0x010065301A2E0000ull;
constexpr const char* kBuild = "D214BA64D902AEDA";

// SingletonBasicMonoBehaviour<ParameterManager>
constexpr uint64_t kParamMgrTypeInfo = 0x417DAE0;
[[maybe_unused]] constexpr uint64_t kParamMgrRef = 0x49496E8;

// GameSceneManager / currentScene
constexpr uint64_t kSceneRef = 0x4949418;

// FieldManager / GameUIManager singleton TypeInfo slots
constexpr uint64_t kFieldMgrTypeInfo = 0x417DAC8;
constexpr uint64_t kGameUiTypeInfo = 0x417DAD0;

// GameDefine GOT slot, UICommon GOT slot, IC list slot
constexpr uint64_t kGameDefineRef = 0x4942D00;
constexpr uint64_t kUiCommonRef = 0x4947080;
constexpr uint64_t kIcListRef = 0x49497C0;

// String-literal / table references
constexpr uint64_t kQuestionKeyRef = 0x4957F80;
constexpr uint64_t kMissionUtilityRef = 0x494BDA8;
constexpr uint64_t kMisTokenRef = 0x4958190;
constexpr uint64_t kMisTabKeys = 0x420ED10;
constexpr uint64_t kElWordKeys = 0x420DD38;

// Mission helper getters and achievement tables
constexpr uint64_t kFnPaGroupList = 0x1C7B540;
constexpr uint64_t kFnBoxList = 0x1C7A3B0;
constexpr uint64_t kFnBoxFlag = 0x2161D00;
constexpr uint64_t kAchTable = 0x35D55CE;
constexpr uint64_t kAchBase = 0x22D3CAC;
constexpr uint64_t kAchVarTail = 0x22D43AC;
constexpr uint64_t kFnMaxSpecLv = 0x2162890;
constexpr uint64_t kFnSpecExec = 0x21626C0;
constexpr uint64_t kFnMaxCharLv = 0x2162D10;

// GameUIManager / battle manager slots
constexpr uint64_t kGameUiRef = 0x4946C20;
constexpr uint64_t kBmSlot = 0x4947868;
constexpr uint64_t kClassInitRva = 0x1AC590;
