/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

typedef struct WorldBlock {
    uint32_t offset, packed, expanded, start, count, codec;
} WorldBlock;

typedef struct WorldTexture {
    const char *path, *source;
    uint32_t bundle_size, texture_size, checksum, format, block_height;
    const WorldBlock *blocks;
    size_t block_count;
} WorldTexture;

typedef struct WorldRoute {
    int map, gps;
    size_t texture;
} WorldRoute;

#include "world_profile.h"

enum { WorldTextureLimit = 3413260, WorldBlockLimit = 131072, WorldCount = sizeof(worlds) / sizeof(*worlds) };
static uint8_t world_pixels[WorldSide * WorldSide * 4];
static uint8_t world_texture[WorldTextureLimit];
static uint8_t world_block[WorldBlockLimit];
static uint8_t world_compressed[WorldBlockLimit];

static const WorldTexture *select_world(int map_id, int gps_id) {
    const WorldTexture *first = NULL;
    for (size_t i = 0; i < sizeof(routes) / sizeof(*routes); ++i) {
        if (routes[i].map != map_id) continue;
        const WorldTexture *texture = &worlds[routes[i].texture];
        if (routes[i].gps == gps_id) return texture;
        if (!first) first = texture;
    }
    return first;
}

static size_t lz4_length(const uint8_t **input, const uint8_t *end, size_t initial) {
    if (initial < 15) return initial;
    unsigned byte = 255;
    while (byte == 255 && *input < end) {
        byte = *(*input)++;
        initial += byte;
    }
    return byte == 255 ? SIZE_MAX : initial;
}

static int unpack_world(const uint8_t *input, size_t size, size_t expanded) {
    const uint8_t *end = input + size;
    size_t written = 0;
    while (input < end) {
        uint8_t token = *input++;
        size_t literal = lz4_length(&input, end, token >> 4);
        if (literal > (size_t)(end - input) || literal > expanded - written) return 0;
        memcpy(world_block + written, input, literal);
        input += literal;
        written += literal;
        if (input == end) return written == expanded;
        if (end - input < 2) return 0;
        size_t distance = (size_t)input[0] | ((size_t)input[1] << 8);
        input += 2;
        size_t match = lz4_length(&input, end, token & 15);
        if (!distance || distance > written || match > expanded - written ||
            expanded - written - match < 4) return 0;
        match += 4;
        for (size_t i = 0; i < match; ++i, ++written)
            world_block[written] = world_block[written - distance];
    }
    return written == expanded;
}

static uint16_t bc_color(const uint8_t *p, uint8_t rgb[3]) {
    uint16_t v = (uint16_t)(p[0] | (p[1] << 8));
    uint8_t r = (uint8_t)(v >> 11), g = (uint8_t)((v >> 5) & 63), b = (uint8_t)(v & 31);
    rgb[0] = (uint8_t)((r << 3) | (r >> 2));
    rgb[1] = (uint8_t)((g << 2) | (g >> 4));
    rgb[2] = (uint8_t)((b << 3) | (b >> 2));
    return v;
}

static void decode_world(const WorldTexture *recipe) {
    if (recipe->format == 4) {
        /* Raw RGBA32, stored bottom to top. The remaining data is mip levels. */
        for (unsigned y = 0; y < WorldSide; ++y)
            memcpy(world_pixels + y * WorldSide * 4,
                   world_texture + (WorldSide - 1 - y) * WorldSide * 4, WorldSide * 4);
        return;
    }
    /* Tegra block-linear BC1 or BC3. Only the color plane is needed for the map. */
    unsigned bytes_per_block = recipe->format == 10 ? 8 : 16;
    unsigned block_height = recipe->block_height;
    unsigned gobs_per_row = (WorldSide / 4 * bytes_per_block + 63) / 64;
    for (unsigned y = 0; y < WorldSide / 4; ++y) {
        for (unsigned x = 0; x < WorldSide / 4; ++x) {
            unsigned xb = x * bytes_per_block;
            size_t gob = (y / (8 * block_height)) * gobs_per_row * block_height +
                (xb / 64) * block_height + (y % (8 * block_height)) / 8;
            size_t offset = gob * 512 + ((xb % 64) / 32) * 256 +
                ((y % 8) / 2) * 64 + ((xb % 32) / 16) * 32 + (y % 2) * 16 + xb % 16;
            const uint8_t *encoded = world_texture + offset + (bytes_per_block == 16 ? 8 : 0);
            uint8_t palette[4][3] = {0};
            uint16_t a = bc_color(encoded, palette[0]);
            uint16_t b = bc_color(encoded + 2, palette[1]);
            for (int c = 0; c < 3; ++c) {
                if (a > b || bytes_per_block == 16) {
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

static int load_world_pixels(const EdenDsmodHostApi *host, const WorldTexture *recipe) {
    if (!host->read_romfs ||
        host->read_romfs(host->userdata, recipe->path, 0, NULL, 0) != recipe->bundle_size)
        return 0;
    size_t written = 0;
    for (size_t i = 0; i < recipe->block_count; ++i) {
        const WorldBlock *block = &recipe->blocks[i];
        if (host->read_romfs(host->userdata, recipe->path, block->offset,
                             world_compressed, block->packed) != block->packed) return 0;
        const uint8_t *bytes = world_compressed;
        if (block->codec) {
            if (!unpack_world(world_compressed, block->packed, block->expanded)) return 0;
            bytes = world_block;
        }
        memcpy(world_texture + written, bytes + block->start, block->count);
        written += block->count;
    }
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < written; ++i) hash = (hash ^ world_texture[i]) * 16777619u;
    if (written != recipe->texture_size || hash != recipe->checksum) return 0;
    decode_world(recipe);
    return 1;
}
