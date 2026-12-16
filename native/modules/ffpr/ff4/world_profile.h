/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
static const WorldBlock world_blocks_0[] = {
    {95972, 31447, 131072, 30672, 100400, 3},
    {127419, 26120, 131072, 0, 131072, 3},
    {153539, 32283, 131072, 0, 131072, 3},
    {185822, 29516, 131072, 0, 47056, 3},
};
static const WorldBlock world_blocks_1[] = {
    {208, 35000, 131072, 12256, 118816, 3},
    {35208, 40666, 131072, 0, 131072, 3},
    {75874, 39434, 131072, 0, 131072, 3},
    {115308, 5532, 131072, 0, 28640, 3},
};
static const WorldBlock world_blocks_2[] = {
    {224, 61834, 131072, 12252, 118820, 3},
    {62058, 64462, 131072, 0, 131072, 3},
    {126520, 63479, 131072, 0, 131072, 3},
    {189999, 43088, 131072, 0, 131072, 3},
    {233087, 37049, 131072, 0, 131072, 3},
    {270136, 36274, 131072, 0, 131072, 3},
    {306410, 13651, 131072, 0, 45020, 3},
};
static const WorldBlock world_blocks_3[] = {
    {240, 34330, 131072, 14288, 116784, 3},
    {34570, 29816, 131072, 0, 131072, 3},
    {64386, 31586, 131072, 0, 131072, 3},
    {95972, 31447, 131072, 0, 30672, 3},
};
static const WorldBlock world_blocks_4[] = {
    {185822, 29516, 131072, 47056, 84016, 3},
    {215338, 30339, 131072, 0, 131072, 3},
    {245677, 32424, 131072, 0, 131072, 3},
    {278101, 13429, 131072, 0, 63440, 3},
};
static const WorldTexture worlds[] = {
    {"romfs:/Data/StreamingAssets/aa/Switch/world1_assets_all.bundle", "module:ffpr:world:0", 310442, 409600, 0x69031712u, 10, 16, world_blocks_0, 4},
    {"romfs:/Data/StreamingAssets/aa/Switch/world2_assets_all.bundle", "module:ffpr:world:1", 134629, 409600, 0x9fbe09a7u, 10, 16, world_blocks_1, 4},
    {"romfs:/Data/StreamingAssets/aa/Switch/world3_assets_all.bundle", "module:ffpr:world:2", 330865, 819200, 0x2727411fu, 12, 16, world_blocks_2, 7},
    {"romfs:/Data/StreamingAssets/aa/Switch/world1_assets_all.bundle", "module:ffpr:world:3", 310442, 409600, 0xbb8d1f85u, 10, 16, world_blocks_3, 4},
    {"romfs:/Data/StreamingAssets/aa/Switch/world1_assets_all.bundle", "module:ffpr:world:4", 310442, 409600, 0x4773fd70u, 10, 16, world_blocks_4, 4},
};
static const WorldRoute routes[] = {
    {1, 1, 0},
    {2, 2, 1},
    {3, 3, 2},
    {1, 4, 3},
    {1, 5, 4},
    {800, 6, 0},
    {801, 7, 3},
    {802, 8, 3},
    {803, 9, 4},
    {804, 10, 4},
};
