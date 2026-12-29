/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "live.c"
#include "test_art.h"

static const uint64_t guest = UINT64_C(0x20000000);
static const uint64_t main_base = UINT64_C(0x40000000);
static uint8_t memory[0x40000];
static uint64_t tick;
static int hp, maximum, ready, image_ready, marker_x, marker_y;
static int requests, cancels, wrong_dimensions;
static int sink_called;
static const char *image_path;
static const char *world_root;
static char key[40], displayed_name[64];
static EdenDsmodTextureRequest last_request;

static void put(uint64_t offset, const void *data, size_t bytes) {
    assert(offset + bytes <= sizeof(memory));
    memcpy(memory + offset, data, bytes);
}

static void u64(uint64_t offset, uint64_t value) { put(offset, &value, 8); }
static void u32(uint64_t offset, uint32_t value) { put(offset, &value, 4); }

static EdenDsmodBool fake_read(void *unused, uint64_t address, void *out, size_t size) {
    (void)unused;
    if (size == 8 && address >= main_base) {
        uint64_t class_offset = 0;
        if (address == main_base + UserDataSlot) class_offset = 0x100;
        if (address == main_base + BattleSlot) class_offset = 0x200;
        if (address == main_base + MapUiSlot) class_offset = 0x300;
        if (address == main_base + MessageSlot) class_offset = 0x7000;
        if (address == main_base + BattleUiSlot) class_offset = 0x7100;
        if (!class_offset) return EDEN_DSMOD_FALSE;
        uint64_t value = guest + class_offset;
        memcpy(out, &value, 8);
        return EDEN_DSMOD_TRUE;
    }
    if (address < guest || address >= guest + sizeof(memory) ||
        size > guest + sizeof(memory) - address) return EDEN_DSMOD_FALSE;
    memcpy(out, memory + address - guest, size);
    return EDEN_DSMOD_TRUE;
}

static uint64_t fake_tick(void *unused) { (void)unused; return tick; }

static void record_number(const char *name, int64_t value);
static void record_text(const char *name, const char *value);
static int64_t fake_get(void *unused, const char *name, int64_t fallback);

static void fake_integer(void *unused, const char *name, int64_t value) {
    (void)unused;
    record_number(name, value);
    if (same_text(name, "party.0.hp")) hp = (int)value;
    if (same_text(name, "party.0.max_hp")) maximum = (int)value;
    if (same_text(name, "party.ready")) ready = (int)value;
    if (same_text(name, "minimap.ready")) image_ready = (int)value;
    if (same_text(name, "minimap.x")) marker_x = (int)value;
    if (same_text(name, "minimap.y")) marker_y = (int)value;
}

static void fake_text(void *unused, const char *name, const char *value) {
    (void)unused;
    record_text(name, value);
    if (same_text(name, "minimap.source")) snprintf(key, sizeof(key), "%s", value);
    if (same_text(name, "party.0.name")) snprintf(displayed_name, sizeof(displayed_name), "%s", value);
}

/* set by the stitched-map test: draws the picture, which arrives late */
static void (*capture_fill)(uint8_t *out, uint32_t width);
static int capture_delay;
static uint64_t request_at;

static uint64_t fake_request(void *unused, const EdenDsmodTextureRequest *request, int32_t *status) {
    (void)unused;
    last_request = *request;
    request_at = tick;
    ++requests;
    *status = EDEN_DSMOD_TEXTURE_PENDING;
    return 1;
}

static int32_t fake_poll(void *unused, uint64_t ticket, void *out, size_t size,
                         EdenDsmodTextureInfo *info) {
    (void)unused;
    assert(ticket == 1 && size == TextureBytes);
    const uint32_t width = last_request.width;
    if (capture_fill && tick < request_at + (uint64_t)capture_delay) return EDEN_DSMOD_TEXTURE_PENDING;
    if (capture_fill) capture_fill(out, width);
    else memset(out, 40, (size_t)width * width * 4);
    info->width = wrong_dimensions ? 64 : width;
    info->height = width;
    info->format = EDEN_DSMOD_TEXTURE_RGBA8;
    info->candidates = 1;
    info->size = (uint64_t)width * width * 4;
    return EDEN_DSMOD_TEXTURE_READY;
}

static void fake_cancel(void *unused, uint64_t ticket) {
    (void)unused;
    assert(ticket == 1);
    ++cancels;
}

static void sink(void *unused, uint32_t width, uint32_t height,
                 const uint8_t *pixels, size_t size) {
    (void)unused;
    assert(width == height && (width == FieldSide || width == WorldSide));
    assert(size == (size_t)width * height * 4);
    assert(pixels[0] == 40 && pixels[3] == 255);
    ++sink_called;
}

static size_t read_world(void *unused, const char *path, uint64_t offset, void *out, size_t size) {
    (void)unused;
    const char *basename = path;
    for (const char *p = path; *p; ++p) if (*p == '/') basename = p + 1;
    char filepath[1024];
    int length = snprintf(filepath, sizeof(filepath), "%s/%s", world_root, basename);
    if (length < 1 || length >= (int)sizeof(filepath)) return 0;
    FILE *file = fopen(filepath, "rb");
    if (!file) return 0;
    size_t result = 0;
    if (!out) {
        if (!fseek(file, 0, SEEK_END)) result = (size_t)ftell(file);
    } else {
        assert(offset < 0x7fffffff);
        if (!fseek(file, (long)offset, SEEK_SET)) result = fread(out, 1, size, file);
    }
    assert(fclose(file) == 0);
    return result;
}

static void world_sink(void *unused, uint32_t width, uint32_t height,
                       const uint8_t *pixels, size_t size) {
    (void)unused;
    assert(width == 800 && height == 800 && size == 800 * 800 * 4);
    FILE *output = fopen(image_path, "wb");
    assert(output && fwrite(pixels, 1, size, output) == size);
    assert(fclose(output) == 0);
}

#include "test_extras.h"

int main(int argc, char **argv) {
    test_sprite_orientation();
    test_sprite_untiling();
    if (argc == 4 && strcmp(argv[1], "--sprite-romfs") == 0) {
        verify_art_files(argv[2], argv[3]);
        return 0;
    }
    EdenDsmodHostApi host = {
        .abi_version = EDEN_DSMOD_MODULE_ABI_VERSION, .abi_hash = EDEN_DSMOD_MODULE_ABI_HASH,
        .struct_size = sizeof(host), .title_id = title_id, .main_base = main_base,
        .get_tick = fake_tick, .read_memory = fake_read,
        .publish_i64 = fake_integer, .publish_text = fake_text, .get_i64 = fake_get,
        .publish_f64 = fake_float,
    };
    const EdenDsmodHostTextureApi textures = {
        .version = EDEN_DSMOD_TEXTURE_EXT_VERSION, .abi_hash = EDEN_DSMOD_TEXTURE_EXT_HASH,
        .struct_size = sizeof(textures), .request = fake_request, .poll = fake_poll, .cancel = fake_cancel,
    };
    const EdenDsmodModuleApi *api = eden_dsmod_get_module(host.abi_version, host.abi_hash);
    assert(api && api->tick && !eden_dsmod_get_module(host.abi_version, 0));
    const EdenDsmodModuleExtensions *ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    assert(ext && ext->configure && ext->load_image);
    assert(!api->create(&host, NULL));
    assert(api->supports_build(build_hex) && !api->supports_build("DF502E6E6E5BFBAB"));
    memcpy(host.build_id, build_id, sizeof(build_id));
    void *instance = api->create(&host, NULL);
    assert(instance);
    ext->configure(instance, NULL);
    configure_texture(instance, &textures);
    api->sample(instance, &host);
    assert(!ready && !image_ready);

    u64(0x100 + StaticFields, guest + 0x400);
    u64(0x400, guest + 0x500);
    u64(0x200 + StaticFields, guest + 0x410);
    u64(0x410, guest + 0x600);
    u64(0x300 + StaticFields, guest + 0x420);
    u64(0x420, guest + 0x700);
    u64(0x700 + PlayerMonitor, guest + 0x800);
    float dot[] = {12.0f, -6.0f};
    put(0x800 + MonitorPosition, dot, sizeof(dot));

    /* FF V's opening ride has a minimap before the game populates the party. */
    u32(0x500 + AreaType, 1);
#ifdef MinimapRenderTexture
    u32(0x500 + AreaType, 0);
    u64(0x700 + MinimapRenderTexture, guest + 0x1a00);
#else
    u32(0x500 + MapId, 3);
#endif
    u64(0x700 + GpsCommon, guest + 0x1900);
    u32(0x1900 + GpsMapId, 3);
    api->sample(instance, &host);
    tick += 21;
    api->sample(instance, &host);
    api->sample(instance, &host);
    assert(!ready && image_ready && requests == 1);
    u64(0x700 + GpsCommon, 0);
#ifdef MinimapRenderTexture
    u64(0x700 + MinimapRenderTexture, 0);
#endif
    api->destroy(instance);
    instance = api->create(&host, NULL);
    assert(instance);
    configure_texture(instance, &textures);
    requests = 0;

    u64(0x500 + OwnedCharacters, guest + 0x900);
    u64(0x500 + CorpsList, guest + 0xa00);
    u64(0x900 + ListArray, guest + 0xb00);
    u64(0xa00 + ListArray, guest + 0xc00);
    u32(0x900 + ListCount, 1);
    u32(0xa00 + ListCount, 1);
    u32(0xb00 + ArrayCount, 1);
    u32(0xc00 + ArrayCount, 1);
    u64(0xb00 + ArrayData, guest + 0xd00);
    u64(0xc00 + ArrayData, guest + 0xe00);
    u64(0xe00 + CorpsSave, guest + 0xf00);
    u32(0xf00 + CorpsId, 1);
    u64(0xd00 + CharacterParameter, guest + 0x1000);
    u64(0xd00 + CharacterSave, guest + 0x1300);
    u32(0x1300 + CharacterId, 1);
    u32(0x1300 + ART_CHARACTER_STATUS, party_art[0].character);
    u32(0x1300 + ART_CHARACTER_JOB, party_art[0].job);
    u64(0x1300 + CharacterName, guest + 0x1400);
    u32(0x1400 + StringLength, 3);
    const uint16_t raw_name[] = {'A', 'd', 'a'};
    put(0x1400 + StringData, raw_name, sizeof(raw_name));
    u32(0x1000 + CurrentHp, 25);
#if GAME_TITLE_ID == UINT64_C(0x0100AA201415C000)
    /* FF V can have a zero base even with a damaged, active member. */
    u32(0x1000 + BaseMaxHp, 0);
#else
    u32(0x1000 + BaseMaxHp, 30);
#endif
    u32(0x1000 + TempMaxHp, 2);
    u64(0x1000 + ParameterSave, guest + 0x1500);
#if GAME_TITLE_ID == UINT64_C(0x0100AA201415C000)
    u32(0x1500 + ExtraMaxHp, 33);
#else
    u32(0x1500 + ExtraMaxHp, 3);
#endif
    u64(0x1000 + ParameterTypes, guest + 0x1600);
    u64(0x1600 + 0x18, guest + 0x1700);
    u32(0x1600 + 0x20, 1);
    u32(0x1700 + ArrayCount, 1);
    u32(0x1700 + ArrayData + 8, EquipmentType);
    u64(0x1700 + ArrayData + 0x10, guest + 0x1800);
    u32(0x1800 + EquipmentMaxHp, 5);
    u32(0x500 + AreaType, 1);
    u32(0x500 + AreaId, 2);
    u32(0x500 + MapId, 3);

    ++tick;
    api->sample(instance, &host);
    assert(ready && hp == 25 && maximum == 40 && same_text(displayed_name, "Ada"));
    assert(num("party.0.art_show") && !strncmp(txt("party.0.art"), ART_KEY, sizeof(ART_KEY) - 1));
    assert(!image_ready);
    tick += 21;
    api->sample(instance, &host);
    assert(requests == 1 && last_request.width == 1024);
    assert(last_request.flags == EDEN_DSMOD_TEXTURE_REQUIRE_REDRAWN);
    api->sample(instance, &host);
    /* -7.54 px: rounded to the nearest pixel since 2.0.0 (earlier versions cut the fraction off) */
    assert(image_ready && marker_x == 15 && marker_y == -8);
    assert(load_image(instance, &host, key, NULL, sink));
    assert(sink_called == 1);

    u32(0x1000 + CurrentHp, 0);
    u32(0x600 + BattleActive, 1);
    tick += 34;
    api->sample(instance, &host);
    assert(!image_ready && ready && hp == 0 && maximum == 40);

    u32(0x600 + BattleActive, 0);
    u32(0x500 + AreaType, 0);
    u32(0x500 + MapId, 4);
    float world_dot[] = {400.0f, 200.0f};
    put(0x800 + MonitorPosition, world_dot, sizeof(world_dot));
    api->sample(instance, &host);
    assert(!image_ready);
    tick += 21;
    api->sample(instance, &host);
    assert(last_request.width == 800 && last_request.flags == (1u << 4));
    api->sample(instance, &host);
    assert(image_ready && marker_x == 0 && marker_y == -171);
    assert(load_image(instance, &host, key, NULL, sink) && sink_called == 2);

    u32(0x500 + AreaType, 1);
    u32(0x500 + MapId, 5);
    api->sample(instance, &host);
    tick += 21;
    api->sample(instance, &host);
    wrong_dimensions = 1;
    api->sample(instance, &host);
    assert(!image_ready);
    tick += 34;
    api->sample(instance, &host);
    api->destroy(instance);
    assert(cancels == 1);
    for (int layout = 1; layout >= 0; --layout) {
        instance = api->create(&host, NULL);
        assert(instance);
        configure_texture(instance, &textures);
        test_extras(api, instance, &host, layout);
        api->destroy(instance);
    }
    puts("Passed build gate, HP/KO and max HP, field/world readback, marker, and scene transitions.");
    if (argc == 3) {
        world_root = argv[1];
        host.read_romfs = read_world;
        instance = api->create(&host, NULL);
        assert(instance);
        u64(0x700 + GpsCommon, guest + 0x1900);
        u32(0x1900 + GpsMapId, (uint32_t)routes[0].map);
        u32(0x1900 + GpsId, (uint32_t)routes[0].gps);
        u32(0x500 + AreaType, 0);
        u32(0x500 + MapId, (uint32_t)routes[0].map);
        api->sample(instance, &host);
        tick += 21;
        api->sample(instance, &host);
        assert(image_ready && same_text(key, worlds[routes[0].texture].source));
        for (size_t i = 0; i < WorldCount; ++i) {
            char output[1024];
            int length = snprintf(output, sizeof(output), "%s/%u.rgba", argv[2], (unsigned)i);
            assert(length > 0 && length < (int)sizeof(output));
            image_path = output;
            assert(load_image(instance, &host, worlds[i].source, NULL, world_sink));
        }
        for (size_t i = 0; i < sizeof(routes)/sizeof(*routes); ++i)
            assert(select_world(routes[i].map, routes[i].gps) == &worlds[routes[i].texture]);
        api->destroy(instance);
        printf("Decoded %u world-map textures from the player's own v1.2.0 game data.\n",
               (unsigned)WorldCount);
    }
    return 0;
}
