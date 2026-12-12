/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

/* FF1 v1.2.0's gps_screen_0 is a BC1 texture in a local UnityFS bundle.
 * Only the block ranges and content checksum are recorded here. */
static const char world_path[] =
    "romfs:/Data/StreamingAssets/aa/Switch/world1_assets_all.bundle";
static const char world_source[] = "module:ffi:world:1";
enum { WorldBundleSize = 1600699, WorldTextureSize = 409600, WorldBlockSize = 131072 };

static uint8_t world_pixels[WorldSide * WorldSide * 4];
static uint8_t world_texture[WorldTextureSize];
static uint8_t world_block[WorldBlockSize];
static uint8_t world_compressed[54360];

static size_t lz4_length(const uint8_t **input, const uint8_t *end, size_t initial) {
    if (initial < 15) return initial;
    unsigned byte = 255;
    while (byte == 255 && *input < end) {
        byte = *(*input)++;
        initial += byte;
    }
    return byte == 255 ? SIZE_MAX : initial;
}

static int unfold_world_block(const uint8_t *input, size_t size) {
    const uint8_t *end = input + size;
    size_t written = 0;
    while (input < end) {
        uint8_t token = *input++;
        size_t literal = lz4_length(&input, end, token >> 4);
        if (literal > (size_t)(end - input) || literal > WorldBlockSize - written) return 0;
        memcpy(world_block + written, input, literal);
        input += literal;
        written += literal;
        if (input == end) return written == WorldBlockSize;
        if (end - input < 2) return 0;
        size_t distance = (size_t)input[0] | ((size_t)input[1] << 8);
        input += 2;
        size_t match = lz4_length(&input, end, token & 15);
        if (!distance || distance > written || match > WorldBlockSize - written ||
            WorldBlockSize - written - match < 4) return 0;
        match += 4;
        for (size_t i = 0; i < match; ++i, ++written)
            world_block[written] = world_block[written - distance];
    }
    return written == WorldBlockSize;
}

static uint16_t bc_color(const uint8_t *p, uint8_t rgb[3]) {
    uint16_t v = (uint16_t)(p[0] | (p[1] << 8));
    uint8_t r = (uint8_t)(v >> 11), g = (uint8_t)((v >> 5) & 63), b = (uint8_t)(v & 31);
    rgb[0] = (uint8_t)((r << 3) | (r >> 2));
    rgb[1] = (uint8_t)((g << 2) | (g >> 4));
    rgb[2] = (uint8_t)((b << 3) | (b >> 2));
    return v;
}

static void world_decode_bc1(void) {
    /* Switch block-linear texture, 64-byte by 8-row GOBs, stacked 16 high
     * as declared by this texture's platform metadata. */
    const unsigned block_height = 16;
    for (unsigned y = 0; y < WorldSide / 4; ++y) {
        for (unsigned x = 0; x < WorldSide / 4; ++x) {
            unsigned xb = x * 8;
            size_t gob = (y / (8 * block_height)) * (WorldSide / 32) * block_height +
                (xb / 64) * block_height + (y % (8 * block_height)) / 8;
            size_t offset = gob * 512 + ((xb % 64) / 32) * 256 +
                ((y % 8) / 2) * 64 + ((xb % 32) / 16) * 32 + (y % 2) * 16 + xb % 16;
            const uint8_t *encoded = world_texture + offset;
            uint8_t palette[4][3] = {0};
            uint16_t a = bc_color(encoded, palette[0]);
            uint16_t b = bc_color(encoded + 2, palette[1]);
            for (int c = 0; c < 3; ++c) {
                if (a > b) {
                    palette[2][c] = (uint8_t)((2 * palette[0][c] + palette[1][c]) / 3);
                    palette[3][c] = (uint8_t)((palette[0][c] + 2 * palette[1][c]) / 3);
                } else {
                    palette[2][c] = (uint8_t)((palette[0][c] + palette[1][c]) / 2);
                }
            }
            for (unsigned dy = 0; dy < 4; ++dy) {
                uint8_t row = encoded[4 + dy];
                size_t pixel = ((WorldSide - 1 - (y * 4 + dy)) * WorldSide + x * 4) * 4;
                for (unsigned dx = 0; dx < 4; ++dx, pixel += 4) {
                    unsigned index = (row >> (dx * 2)) & 3;
                    memcpy(world_pixels + pixel, palette[index], 3);
                    world_pixels[pixel + 3] = 255;
                }
            }
        }
    }
}

static int load_world_pixels(const EdenDsmodHostApi *host) {
    static const struct { uint32_t offset, compressed, start, count; } blocks[] = {
        {52610, 8220, 81604, 49468}, {60830, 54360, 0, 131072},
        {115190, 27478, 0, 131072}, {142668, 25643, 0, 97988},
    };
    size_t written = 0;
    for (size_t i = 0; i < sizeof(blocks) / sizeof(blocks[0]); ++i) {
        if (host->read_romfs(host->userdata, world_path, blocks[i].offset,
                             world_compressed, blocks[i].compressed) != blocks[i].compressed ||
            !unfold_world_block(world_compressed, blocks[i].compressed)) return 0;
        memcpy(world_texture + written, world_block + blocks[i].start, blocks[i].count);
        written += blocks[i].count;
    }
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < sizeof(world_texture); ++i)
        hash = (hash ^ world_texture[i]) * 16777619u;
    if (written != sizeof(world_texture) || hash != 0xf0628075u) return 0;
    world_decode_bc1();
    return 1;
}
