// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "rtdx_art.h"
extern int g_ui_cur_dng, g_ui_cur_floor;
#define TB_MAXBAG 96
typedef struct {
    int team_ok, team_n, preset;
    int team_id[6], team_ci[6];
    int bag_ok, bag_n, bag_cap, bag_slots;
    int bag_id[TB_MAXBAG], bag_num[TB_MAXBAG];
} LiveTB;
extern LiveTB g_tb;
void ui_sample(const EdenDsmodHostApi* host);
int ui_action(const char* action, s64 arg);
void ui_enter_dungeon(int guide_id);
