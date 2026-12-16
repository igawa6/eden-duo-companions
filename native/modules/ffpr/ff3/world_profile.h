/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
static const WorldBlock world_blocks_0[] = {
    {18930, 39216, 131072, 45020, 86052, 3},
    {58146, 51782, 131072, 0, 131072, 3},
    {109928, 52916, 131072, 0, 131072, 3},
    {162844, 42156, 131072, 0, 131072, 3},
    {205000, 29044, 131072, 0, 131072, 3},
    {234044, 32347, 131072, 0, 131072, 3},
    {266391, 18170, 77788, 0, 77788, 3},
};
static const WorldBlock world_blocks_1[] = {
    {8673, 10100, 131072, 45024, 86048, 3},
    {18773, 12799, 131072, 0, 131072, 3},
    {31572, 16948, 131072, 0, 131072, 3},
    {48520, 13118, 131072, 0, 131072, 3},
    {61638, 11006, 131072, 0, 131072, 3},
    {72644, 11423, 131072, 0, 131072, 3},
    {84067, 7911, 77792, 0, 77792, 3},
};
static const WorldBlock world_blocks_2[] = {
    {224, 18328, 131072, 12256, 118816, 3},
    {18552, 19598, 131072, 0, 131072, 3},
    {38150, 17336, 131072, 0, 131072, 3},
    {55486, 11130, 131072, 0, 131072, 3},
    {66616, 16161, 131072, 0, 131072, 3},
    {82777, 13260, 131072, 0, 131072, 3},
    {96037, 5790, 131072, 0, 45024, 3},
};
static const WorldBlock world_blocks_3[] = {
    {20681, 19524, 131072, 45020, 86052, 3},
    {40205, 28070, 131072, 0, 131072, 3},
    {68275, 34322, 131072, 0, 131072, 3},
    {102597, 22299, 131072, 0, 131072, 3},
    {124896, 23044, 131072, 0, 131072, 3},
    {147940, 27528, 131072, 0, 131072, 3},
    {175468, 10787, 77788, 0, 77788, 3},
};
static const WorldTexture worlds[] = {
    {"romfs:/Data/StreamingAssets/aa/Switch/world1_assets_all.bundle", "module:ffpr:world:0", 284561, 819200, 0x60bcbfa8u, 12, 16, world_blocks_0, 7},
    {"romfs:/Data/StreamingAssets/aa/Switch/world2_assets_all.bundle", "module:ffpr:world:1", 91978, 819200, 0xa054e12cu, 12, 16, world_blocks_1, 7},
    {"romfs:/Data/StreamingAssets/aa/Switch/world3_assets_all.bundle", "module:ffpr:world:2", 110698, 819200, 0xcc59d281u, 12, 16, world_blocks_2, 7},
    {"romfs:/Data/StreamingAssets/aa/Switch/world4_assets_all.bundle", "module:ffpr:world:3", 186255, 819200, 0x94d3a00cu, 12, 16, world_blocks_3, 7},
};
static const WorldRoute routes[] = {
    {1, 1, 0},
    {2, 2, 1},
    {3, 3, 2},
    {4, 4, 3},
    {800, 5, 0},
    {801, 6, 0},
    {802, 7, 3},
    {803, 8, 3},
    {804, 9, 3},
    {805, 10, 3},
    {806, 11, 3},
};
