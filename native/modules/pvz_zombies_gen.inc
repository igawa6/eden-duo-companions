// SPDX-License-Identifier: GPL-3.0-or-later
// Generated table
constexpr const char* List0[] = {"FrontArm", "BackArm", "Head", nullptr};
constexpr const char* List1[] = {"Zombie_duckytube", "Zombie_whitewater", "Zombie_whitewater2", "Zombie_mustache", "anim_screendoor", "Zombie_innerarm_screendoor", "Zombie_innerarm_screendoor_hand", "Zombie_innerarm_trashcan_hand", "Zombie_outerarm_screendoor", "Zombie_flagpole", "Zombie_flag1", "Zombie_flaghand", "Zombie_innerarm_flag", "anim_tongue", nullptr};
constexpr const char* List2[] = {"FrontArm", "BackArm", "Head", "flag_default", nullptr};
constexpr const char* List3[] = {"Zombie_duckytube", "Zombie_whitewater", "Zombie_whitewater2", "Zombie_mustache", "anim_screendoor", "Zombie_innerarm_screendoor", "Zombie_innerarm_screendoor_hand", "Zombie_innerarm_trashcan_hand", "Zombie_outerarm_screendoor", "anim_innerarm1", "anim_innerarm2", "anim_innerarm3", nullptr};
constexpr const char* List4[] = {"FrontArm", "BackArm", "Head", "cone", nullptr};
constexpr const char* List5[] = {"FrontArm", "BackArm", "Head", "bucket", nullptr};
constexpr const char* List6[] = {"FrontArm", "BackArm", "Head_Sunglasses1", nullptr};
constexpr const char* List7[] = {"FrontArm", "BackArm", "Head", "screenDoor", nullptr};
constexpr const char* List8[] = {"Zombie_duckytube", "Zombie_whitewater", "Zombie_whitewater2", "Zombie_flagpole", "Zombie_flag1", "Zombie_flaghand", "Zombie_innerarm_flag", "Zombie_mustache", "anim_tongue", "Zombie_innerarm_trashcan_hand", nullptr};
constexpr const char* List9[] = {"FrontArm", "Head", "InnerArm", nullptr};
constexpr const char* List10[] = {nullptr};
constexpr const char* List11[] = {"FrontArm", "Head_Calm", "Paper1", nullptr};
constexpr const char* List12[] = {"BackArm", "Head", "zombie_football_helmet", nullptr};
constexpr const char* List13[] = {"Zombie_Disco_Head", "Zombie_Disco_Uninjured", nullptr};
constexpr const char* List14[] = {"FrontArm", "Head", nullptr};
constexpr const char* List15[] = {"Zomboni_Undamaged", "Zomboni_Wheels", "Zomboni_Beanie", "Zomboni_Mullet", nullptr};
constexpr const char* List16[] = {"Zombie_Bobsled_Head", "Zombie_Bobsled_Uninjured", nullptr};
constexpr const char* List17[] = {"FrontArm", "Head", "Jackbox", nullptr};
constexpr const char* List18[] = {"Zombie_Digger_HardHat", "Zombie_Digger_Head", "Zombie_Digger_Pickaxe", "Zombie_Digger_Uninjured", nullptr};
constexpr const char* List19[] = {"Zombie_Pogo_Head", "Zombie_Pogo_Undamaged", "Zombie_Pogo_Uninjured_PogoHand", "Zombie_Pogo_Uninjured", nullptr};
constexpr const char* List20[] = {"Yeti_Head", "Yeti_Uninjured", nullptr};
constexpr const char* List21[] = {"FrontArm", "Head", "Ladder_Default", nullptr};
constexpr const char* List22[] = {"Zombie_Catapult_Pole_Undamaged", "Zombie_Siding_Undamaged", nullptr};
constexpr const char* List23[] = {"Zombie_Gargantuar_Body1", "Zombie_Gargantuar_Imp", "Zombie_Gargantuar_Outerarm_Uninjured", "Zombie_Gargantuar_Outerfoot_Uninjured", "Zombie_Gargantuar_Pole", "Zombie_Gargantuar_Head", nullptr};
constexpr const char* List24[] = {"Zombie_Gargantuar_Body1", "Zombie_Gargantuar_Imp", "Zombie_Gargantuar_Outerarm_Uninjured", "Zombie_Gargantuar_Outerfoot_Uninjured", "Zombie_Gargantuar_Pole", "Zombie_Gargantuar_Head_Redeye", nullptr};
constexpr const char* List25[] = {"Zombie_Imp_Head", "Zombie_Imp_Uninjured", nullptr};
struct Pic { const char *name, *rig, *anim; const char* const *skins, *const *hidden; float scale; int ox, oy, w, h, frames; bool flip; int top; };
constexpr Pic Pics[] = {
    {"plain", "Zombie", "walk", List0, List1, 1.9f, 435, 1174, 663, 680, 77, false, 418},
    {"flag", "Zombie", "walk", List2, List3, 1.9f, 693, 1428, 921, 934, 58, false, 164},
    {"cone", "Zombie", "walk", List4, List1, 1.9f, 435, 1323, 693, 829, 77, false, 269},
    {"bucket", "Zombie", "walk", List5, List1, 1.9f, 481, 1303, 709, 809, 77, false, 289},
    {"shades", "Zombie", "walk", List6, List1, 1.9f, 459, 1174, 687, 680, 77, false, 418},
    {"door", "Zombie", "walk", List7, List8, 1.9f, 599, 1174, 827, 680, 77, false, 418},
    {"pole", "Zombie_polevaulter", "run", List9, List10, 1.9f, 1499, 1424, 1977, 930, 60, false, 168},
    {"paper", "Zombie_paper", "walk", List11, List10, 1.9f, 585, 1225, 802, 731, 77, false, 367},
    {"football", "Zombie_football", "walk", List12, List10, 1.55f, 720, 1210, 1173, 756, 48, false, 342},
    {"disco", "Zombie_disco", "walk", List13, List10, 1.6f, 610, 1482, 1020, 865, 17, false, 215},
    {"backup", "Zombie_backup", "walk", List14, List10, 1.75f, 518, 1480, 957, 760, 15, false, 320},
    {"snorkel", "Zombie_snorkle", "walk", List14, List10, 1.8f, 596, 1262, 976, 720, 48, false, 360},
    {"zamboni", "Zombie_zamboni", "drive", List15, List10, 1.2f, 554, 1028, 1066, 840, 8, false, 240},
    {"bobsled", "Zombie_bobsled", "walk", List16, List10, 1.9f, 562, 1256, 944, 680, 50, false, 400},
    {"dolphin", "Zombie_dolphinrider", "walkdolphin", List14, List10, 1.4f, 450, 870, 816, 680, 51, false, 400},
    {"jack", "Zombie_jackbox", "walk", List17, List10, 1.5f, 482, 1037, 806, 700, 30, false, 380},
    {"balloon", "Zombie_balloon", "idle", List14, List10, 1.25f, 364, 783, 566, 891, 20, false, 100},
    {"digger", "Zombie_digger", "walk", List18, List10, 1.6f, 578, 1170, 892, 710, 45, true, 370},
    {"pogo", "Zombie_pogo", "pogo", List19, List10, 1.5f, 399, 947, 573, 820, 17, false, 260},
    {"yeti", "Zombie_yeti", "walk", List20, List10, 1.6f, 586, 1242, 1244, 780, 33, false, 300},
    {"bungee", "Zombie_bungi", "idle", List10, List10, 1.5f, 549, 527, 1113, 971, 32, false, 0},
    {"ladder", "Zombie_ladder", "ladderwalk", List21, List10, 1.6f, 690, 1090, 964, 710, 61, false, 370},
    {"catapult", "Zombie_catapult", "walk", List22, List10, 1.2f, 554, 872, 1114, 760, 40, false, 320},
    {"garg", "Zombie_gargantuar", "walk", List23, List10, 1.3f, 730, 1276, 1447, 980, 50, false, 100},
    {"redeye", "Zombie_gargantuar", "walk", List24, List10, 1.3f, 730, 1276, 1447, 980, 50, false, 100},
    {"imp", "Zombie_imp", "walk", List25, List10, 1.9f, 334, 781, 592, 520, 53, false, 560},
};
constexpr int PicCount = 26, AllFrames = 1248, MostPixels = 1838610;
