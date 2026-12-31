// SPDX-License-Identifier: GPL-3.0-or-later
// Generated table: names and numbers only
struct Corner { int rig; const char* part; int x, y, w, h, at_x, at_y; };      // of a part as it is stored; where it goes in our own picture
constexpr Corner Corners[] = {
    {0, "Zombie_boss_upperbody", 0, 0, 1460, 2395, 0, 0},
    {0, "Zombie_boss_head", 0, 0, 1130, 1370, 1462, 0},
    {0, "Zombie_boss_neck", 0, 20, 1445, 1320, 0, 2397},
    {2, "Zombie_boss_fireball_superglow", 0, 0, 1275, 1275, 1447, 2397},
    {0, "Zombie_boss_jaw", 0, 0, 1015, 1045, 0, 3719},
    {0, "Zombie_boss_outerarm_upper", 0, 0, 488, 1000, 1017, 3719},
    {0, "Zombie_boss_eyeglow", 0, 0, 445, 985, 1507, 3719},
    {0, "Zombie_boss_eyeglow_red", 0, 0, 445, 985, 1954, 3719},
    {0, "Zombie_boss_head2", 0, 0, 380, 925, 2401, 3719},
    {3, "Zombie_boss_iceball", 0, 0, 869, 868, 0, 4766},
    {3, "Zombie_boss_iceball_multiply", 0, 0, 851, 848, 871, 4766},
    {2, "Zombie_boss_fireball", 0, 0, 845, 845, 1724, 4766},
    {3, "Zombie_boss_iceball_overlay", 0, 0, 844, 837, 0, 5636},
    {2, "Zombie_boss_fireball_multiply", 0, 0, 698, 796, 846, 5636},
    {2, "Zombie_boss_fireball_chunks", 0, 0, 785, 732, 1546, 5636},
    {0, "Zombie_boss_innerjaw", 0, 0, 710, 675, 0, 6475},
    {0, "Zombie_boss_mouthglow", 0, 0, 675, 675, 712, 6475},
    {0, "Zombie_boss_mouthglow_red", 0, 0, 675, 675, 1389, 6475},
    {0, "Zombie_boss_mouthglow_blue", 0, 0, 675, 675, 2066, 6475},
    {3, "Zombie_boss_iceball_highlight", 0, 0, 580, 510, 0, 7152},
    {0, "Zombie_boss_eyeglow_blue", 0, 0, 985, 445, 582, 7152},
    {1, "Zombie_bossdriver_body", 0, 0, 215, 365, 2594, 0},
    {2, "Zombie_boss_fireball_additive", 0, 0, 413, 350, 2333, 5636},
    {2, "Zombie_boss_icefire_shadow", 0, 0, 775, 319, 1569, 7152},
    {3, "Zombie_boss_icefire_shadow", 0, 0, 775, 316, 0, 7664},
    {3, "Zombie_boss_iceball_crystal2", 0, 0, 250, 288, 2346, 7152},
    {3, "Zombie_boss_iceball_crystal3", 0, 0, 252, 269, 777, 7664},
    {1, "Zombie_bossdriver_brain", 0, 0, 305, 260, 1031, 7664},
    {0, "Zombie_boss_antenna", 0, 0, 235, 235, 2571, 4766},
    {0, "newlitantenna", 0, 0, 235, 235, 1338, 7664},
    {1, "Zombie_bossdriver_innerhand", 0, 0, 165, 215, 2598, 7152},
    {1, "Zombie_bossdriver_face", 0, 0, 245, 205, 1575, 7664},
    {1, "Zombie_bossdriver_lowerarm", 0, 0, 195, 180, 1822, 7664},
    {1, "Zombie_bossdriver_outerhand", 0, 0, 170, 150, 2019, 7664},
    {1, "Zombie_bossdriver_jaw", 0, 0, 150, 140, 2191, 7664},
    {3, "Zombie_boss_iceball_crystal1", 0, 0, 110, 140, 2343, 7664},
    {1, "Zombie_bossdriver_upperarm", 0, 0, 165, 125, 2455, 7664},
    {1, "Zombie_bossdriver_lowerarm2", 0, 0, 125, 105, 2622, 7664},
};
constexpr int CornerCount = 38, KeptW = 2816, KeptH = 7982, JawSlot = 53;
constexpr const char* Wear0[] = {"Head_Default", "Inner_Foot_Default", "Jaw_Default", "Outer_Foot_Default", "Outer_Hand_Default", "Outer_Thumb_Default", nullptr};
constexpr const char* Wear1[] = {"Head_Default", "Inner_Foot_Default", "Jaw_Default", "Outer_Foot_Default", "Outer_Hand_Default", "Outer_Thumb_Default", nullptr};
constexpr const char* Wear2[] = {"Head_Default", "Inner_Foot_Default", "Jaw_Default", "Outer_Foot_Default", "Outer_Hand_Default", "Outer_Thumb_Default", "Glow_Red", nullptr};
constexpr const char* Wear3[] = {"Head_Default", "Inner_Foot_Default", "Jaw_Default", "Outer_Foot_Default", "Outer_Hand_Default", "Outer_Thumb_Default", "Glow_Blue", nullptr};
constexpr const char* Wear4[] = {"Head_Default", "Inner_Foot_Default", "Jaw_Default", "Outer_Foot_Default", "Outer_Hand_Default", "Outer_Thumb_Default", nullptr};
constexpr const char* Wear5[] = {nullptr};
constexpr const char* Wear6[] = {nullptr};
constexpr const char* Wear7[] = {nullptr};
struct Actor { int rig; const char *name, *anim; const char* const* skins; };
constexpr Actor Actors[] = {
    {0, "Zombie_boss", "head_enter", Wear0},
    {0, "Zombie_boss", "head_idle", Wear1},
    {0, "Zombie_boss", "head_attack_3", Wear2},
    {0, "Zombie_boss", "head_attack_3", Wear3},
    {0, "Zombie_boss", "head_leave", Wear4},
    {1, "Zombie_Boss_driver", "idle", Wear5},
    {2, "Zombie_boss_fireball", "role", Wear6},
    {3, "Zombie_boss_iceball", "role", Wear7},
};
