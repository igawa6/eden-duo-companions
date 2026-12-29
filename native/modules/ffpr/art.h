/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

typedef struct ArtSlice {
    uint32_t offset, packed, expanded, start, count, codec;
} ArtSlice;

typedef struct ArtTexture {
    const char *path;
    uint32_t bundle_size, size, checksum;
    uint16_t width, height, channels, first_slice, slice_count, tile_gobs;
} ArtTexture;

typedef struct PartyArt { uint16_t character, job, texture; } PartyArt;
typedef struct EnemyArt { uint16_t asset, texture; } EnemyArt;

#include "art_profile.h"

#define ART_KEY "module:ffpr:art:"
enum { ArtCount = sizeof(art_textures) / sizeof(*art_textures), ArtSide = 512 };

static int party_art_index(const EdenDsmodHostApi *host, uint64_t save) {
    if (!save) return -1;
    int character = integer(host, save + ART_CHARACTER_STATUS);
    int job = integer(host, save + ART_CHARACTER_JOB);
    for (size_t i = 0; i < sizeof(party_art) / sizeof(*party_art); ++i)
        if (party_art[i].character == character && party_art[i].job == job) return party_art[i].texture;
    return -1;
}

static int enemy_art_index(int asset) {
    for (size_t i = 0; i < sizeof(enemy_art) / sizeof(*enemy_art); ++i)
        if (enemy_art[i].asset == asset) return enemy_art[i].texture;
    return -1;
}

static int read_art(const EdenDsmodHostApi *host, const ArtTexture *texture, uint8_t *source) {
    static uint8_t compressed[sizeof(world_block)];
    if (host->read_romfs(host->userdata, texture->path, 0, NULL, 0) != texture->bundle_size) return 0;
    size_t written = 0;
    for (size_t i = 0; i < texture->slice_count; ++i) {
        const ArtSlice *slice = &art_slices[texture->first_slice + i];
        if (slice->packed > sizeof(compressed) || slice->expanded > sizeof(world_block) ||
            slice->start > slice->expanded || slice->count > slice->expanded - slice->start ||
            slice->count > texture->size - written ||
            host->read_romfs(host->userdata, texture->path, slice->offset, compressed, slice->packed) != slice->packed)
            return 0;
        const uint8_t *pixels = compressed;
        if (slice->codec) {
            if (!unpack_world(compressed, slice->packed, slice->expanded)) return 0;
            pixels = world_block;
        } else if (slice->packed != slice->expanded) {
            return 0;
        }
        memcpy(source + written, pixels + slice->start, slice->count);
        written += slice->count;
    }
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < written; ++i) hash = (hash ^ source[i]) * 16777619u;
    return written == texture->size && hash == texture->checksum;
}

/* Some sprites use the Switch's block-linear layout: 64-byte by 8-row tiles
 * (GOBs), stacked tile_gobs high. Put them back into plain rows. */
static int untile_art(const ArtTexture *texture, const uint8_t *tiled, uint8_t *rows) {
    size_t row_bytes = (size_t)texture->width * texture->channels;
    size_t columns = (row_bytes + 63) / 64, tall = texture->tile_gobs;
    size_t bands = (texture->height + 8 * tall - 1) / (8 * tall);
    if (texture->channels != 4 || columns * bands * tall * 512 > texture->size) return 0;
    for (size_t y = 0; y < texture->height; ++y) {
        for (size_t x = 0; x < row_bytes; x += 16) {
            size_t gob = (y / (8 * tall) * columns + x / 64) * tall + y % (8 * tall) / 8;
            size_t offset = gob * 512 + x % 64 / 32 * 256 + y % 8 / 2 * 64 + x % 32 / 16 * 32 + y % 2 * 16;
            size_t count = row_bytes - x < 16 ? row_bytes - x : 16;
            memcpy(rows + y * row_bytes + x, tiled + offset, count);
        }
    }
    return 1;
}

/* Unity's raw textures start at the bottom row. Trim transparent pixels and
 * center on a square so every HUD thumbnail keeps the original proportions. */
static unsigned square_art(const ArtTexture *texture, const uint8_t *source, uint8_t *output) {
    unsigned width = texture->width, height = texture->height, channels = texture->channels;
    unsigned left = 0, bottom = 0, right = width, top = height;
    if (channels == 4) {
        left = width; bottom = height; right = top = 0;
        for (unsigned y = 0; y < height; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                if (!source[((size_t)y * width + x) * 4 + 3]) continue;
                if (x < left) left = x;
                if (y < bottom) bottom = y;
                if (x >= right) right = x + 1;
                if (y >= top) top = y + 1;
            }
        }
    }
    if (right <= left || top <= bottom) return 0;
    unsigned w = right - left, h = top - bottom, side = w > h ? w : h;
    unsigned x0 = (side - w) / 2, y0 = (side - h) / 2;
    memset(output, 0, (size_t)side * side * 4);
    for (unsigned y = 0; y < h; ++y) {
        const uint8_t *src = source + ((size_t)(top - 1 - y) * width + left) * channels;
        uint8_t *dst = output + ((size_t)(y0 + y) * side + x0) * 4;
        for (unsigned x = 0; x < w; ++x, src += channels, dst += 4) {
            memcpy(dst, src, 3);
            dst[3] = channels == 4 ? src[3] : 255;
        }
    }
    return side;
}

static int art_load(const EdenDsmodHostApi *host, const char *key, void *receiver, EdenDsmodImageSink sink) {
    static const char prefix[] = ART_KEY;
    static uint8_t source[ArtSide * ArtSide * 4], rows[ArtSide * ArtSide * 4], output[ArtSide * ArtSide * 4];
    for (size_t i = 0; i < sizeof(prefix) - 1; ++i)
        if (key[i] != prefix[i]) return 0;
    key += sizeof(prefix) - 1;
    unsigned index = 0;
    if (!*key) return 0;
    for (; *key; ++key) {
        if (*key < '0' || *key > '9') return 0;
        index = index * 10 + (unsigned)(*key - '0');
        if (index >= ArtCount) return 0;
    }
    const ArtTexture *texture = &art_textures[index];
    if (!host || !host->read_romfs || texture->size > sizeof(source) || !read_art(host, texture, source)) return 0;
    const uint8_t *pixels = source;
    if (texture->tile_gobs) {
        if (!untile_art(texture, source, rows)) return 0;
        pixels = rows;
    }
    unsigned side = square_art(texture, pixels, output);
    if (!side) return 0;
    sink(receiver, side, side, output, (size_t)side * side * 4);
    return 1;
}
