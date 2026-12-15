/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Read-only live map and party reader for the Pixel Remaster builds. */
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

#include "game_profile.h"

enum {
    PartySize = PARTY_SIZE, TextureSide = 1024, FieldSide = 544, WorldSide = 800,
    TextureBytes = TextureSide * TextureSide * 4,
};

static const uint64_t title_id = GAME_TITLE_ID;

/* Common IL2CPP object layout. Game-specific fields are in game_profile.h. */
enum {
    StaticFields = 0xb8,
    ListArray = 0x10, ListCount = 0x18, ArrayCount = 0x18, ArrayData = 0x20,
    StringLength = 0x10, StringData = 0x14,
    EquipmentType = 4, EquipmentMaxHp = 0x14,
};

/* These functions also satisfy aggregate copies and zeroing emitted by the
 * freestanding Android compiler. The resulting module has no library imports. */
void *memcpy(void *destination, const void *source, size_t size) {
    uint8_t *out = destination;
    const uint8_t *in = source;
    while (size-- != 0) *out++ = *in++;
    return destination;
}

void *memset(void *destination, int value, size_t size) {
    uint8_t *out = destination;
    while (size-- != 0) *out++ = (uint8_t)value;
    return destination;
}

#include "world_map.h"

static int same_text(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static int read_value(const EdenDsmodHostApi *host, uint64_t address,
                      void *output, size_t size) {
    return address >= 0x1000 && address < (UINT64_C(1) << 48) &&
        host->read_memory(host->userdata, address, output, size) == EDEN_DSMOD_TRUE;
}

static uint64_t pointer(const EdenDsmodHostApi *host, uint64_t address) {
    uint64_t value = 0;
    if (!read_value(host, address, &value, sizeof(value)) ||
        value < 0x1000 || value >= (UINT64_C(1) << 48) || value % 8) return 0;
    return value;
}

static int32_t integer(const EdenDsmodHostApi *host, uint64_t address) {
    int32_t value = 0;
    return read_value(host, address, &value, sizeof(value)) ? value : 0;
}

static uint64_t singleton(const EdenDsmodHostApi *host, uint32_t offset) {
    uint64_t type = pointer(host, host->main_base + offset);
    return pointer(host, pointer(host, type + StaticFields));
}

static int list_read(const EdenDsmodHostApi *host, uint64_t list,
                     uint64_t *entries, int limit) {
    int length = integer(host, list + ListCount);
    uint64_t array = pointer(host, list + ListArray);
    if (length < 1 || length > 128 || integer(host, array + ArrayCount) < length)
        return 0;
    if (length > limit) length = limit;
    for (int i = 0; i < length; ++i)
        entries[i] = pointer(host, array + ArrayData + (size_t)i * 8);
    return length;
}

static void read_name(const EdenDsmodHostApi *host, uint64_t save, char out[64]) {
    const uint64_t name = pointer(host, save + CharacterName);
    int length = integer(host, name + StringLength);
    uint16_t units[20];
    if (length > 20) length = 20;
    int written = 0;
    if (length > 0 && read_value(host, name + StringData, units, (size_t)length * 2)) {
        for (int i = 0; i < length; ++i) {
            uint16_t ch = units[i];
            if (ch < 32 || (ch >= 0xD800 && ch <= 0xDFFF)) continue;
            if (ch < 128) {
                out[written++] = (char)ch;
            } else if (ch < 2048) {
                out[written++] = (char)(0xC0 | (ch >> 6));
                out[written++] = (char)(0x80 | (ch & 63));
            } else {
                out[written++] = (char)(0xE0 | (ch >> 12));
                out[written++] = (char)(0x80 | ((ch >> 6) & 63));
                out[written++] = (char)(0x80 | (ch & 63));
            }
        }
    }
    out[written] = 0;
}

#include "art.h"
#include "extras.h"
#define STITCH_KEY "module:ffpr:minimap:s0000000"
#include "stitch.h"

typedef struct Member {
    uint64_t parameter;
    uint64_t save;        /* the character's save record */
    uint64_t owned;
    int hp;
    int maximum;
    char name[64];
} Member;

static int equipment_hp(const EdenDsmodHostApi *host, uint64_t parameter) {
    uint64_t dictionary = pointer(host, parameter + ParameterTypes);
    uint64_t entries = pointer(host, dictionary + 0x18);
    int count = integer(host, dictionary + 0x20);
    if (count < 1 || count > 32 || integer(host, entries + ArrayCount) < count) return 0;
    for (int i = 0; i < count; ++i) {
        uint64_t entry = entries + ArrayData + (size_t)i * 0x18;
        if (integer(host, entry + 8) == EquipmentType) {
            uint64_t value = pointer(host, entry + 0x10);
            return integer(host, value + EquipmentMaxHp);
        }
    }
    return 0;
}

static int member_read(const EdenDsmodHostApi *host, uint64_t owned,
                       uint64_t live_parameter, Member *member) {
    uint64_t parameter = pointer(host, owned + CharacterParameter);
    uint64_t save = pointer(host, owned + CharacterSave);
    int hp = -1;
    uint64_t current = live_parameter ? live_parameter : parameter;
    if (!parameter || !save || !read_value(host, current + CurrentHp, &hp, sizeof(hp)) ||
        hp < 0 || hp > 9999) return 0;
    int base = integer(host, current + BaseMaxHp);
    uint64_t stats = pointer(host, parameter + ParameterSave);
    int extra = integer(host, stats + ExtraMaxHp);
    /* FF V can store the entire HP maximum in the additional field. */
    if (base < 0 || base > 9999) return 0;
    if (!base && (GAME_TITLE_ID != UINT64_C(0x0100AA201415C000) ||
                  extra < 1 || extra > 9999)) return 0;
    int64_t max = (int64_t)base + extra +
        integer(host, current + TempMaxHp) + equipment_hp(host, parameter);
    member->parameter = current;
    member->save = save;
    member->owned = owned;
    member->hp = hp;
    member->maximum = max < hp ? hp : max > 9999 ? 9999 : (int)max;
    if (member->maximum < 1) member->maximum = base;
    read_name(host, save, member->name);
    return 1;
}

static int field_party(const EdenDsmodHostApi *host, uint64_t user, Member members[PartySize]) {
    uint64_t owned[32], formation[16];
    int owned_count = list_read(host, pointer(host, user + OwnedCharacters), owned, 32);
    int corps_count = list_read(host, pointer(host, user + CorpsList), formation, 16);
    int count = 0;
    for (int i = 0; i < corps_count && count < PartySize; ++i) {
        int id = integer(host, pointer(host, formation[i] + CorpsSave) + CorpsId);
        if (id < 1) continue;
        for (int j = 0; j < owned_count; ++j) {
            if (integer(host, pointer(host, owned[j] + CharacterSave) + CharacterId) != id)
                continue;
            count += member_read(host, owned[j], 0, &members[count]);
            break;
        }
    }
    return count;
}

static int battle_party(const EdenDsmodHostApi *host, uint64_t battle, Member members[PartySize]) {
    uint64_t status = pointer(host, battle + BattleStatus);
    uint64_t info = pointer(host, status + StatusInfo);
    uint64_t players[PartySize];
    int size = list_read(host, pointer(host, info + BattlePlayers), players, PartySize);
    int count = 0;
    for (int i = 0; i < size; ++i) {
        uint64_t owned = pointer(host, players[i] + BattleOwned);
        uint64_t unit = pointer(host, players[i] + UnitInfo);
        /* The battle player's owned CharacterParameter carries the live HP.
         * UnitInfo is a fallback for a battle that has a temporary parameter. */
        uint64_t current = pointer(host, owned + CharacterParameter);
        if (!current) current = pointer(host, unit + UnitParameter);
        count += member_read(host, owned, current, &members[count]);
    }
    return count;
}

typedef struct Map {
    EdenDsmodHostTextureApi texture;
    uint64_t ticket;
    uint64_t next_tick;
    int area;
    int area_id;
    int map_id;
    unsigned failures;
    unsigned serial;
    unsigned locked;
    uint64_t unavailable_worlds;
    const WorldTexture *cached_world;
    uint32_t image_side;
    int ready;
    int pictures;         /* good pictures of the current map so far */
    char source[40];      /* the picture the map shows ... */
    char next[40];        /* ... and a newer one, named for the app to load first */
    unsigned next_loaded; /* set by load_image once the app has fetched next */
    uint64_t next_since, loaded_tick;
    int next_dirty;       /* the pixels changed after next was fetched */
    int keys_stale;       /* the map changed while the app held the lock */
    uint8_t readback[TextureBytes];
    uint8_t image[WorldSide * WorldSide * 4];
} Map;

static Map map;
static Stitch stitch;

static void publish_map_status(const EdenDsmodHostApi *host, const char *status) {
    host->publish_text(host->userdata, "minimap.status", status);
}

static void cancel_readback(Map *state) {
    if (!state->ticket) return;
    state->texture.cancel(state->texture.userdata, state->ticket);
    state->ticket = 0;
}

static int lock_image(Map *state) {
    return !__atomic_exchange_n(&state->locked, 1u, __ATOMIC_ACQUIRE);
}

static void unlock_image(Map *state) {
    __atomic_store_n(&state->locked, 0u, __ATOMIC_RELEASE);
}

static int map_has_detail(const uint8_t *pixels, int width, int crop) {
    int offset = (width - crop) / 2;
    for (int y = offset; y < width - offset; y += 13) {
        for (int x = offset; x < width - offset; x += 13) {
            const uint8_t *p = pixels + ((size_t)y * width + x) * 4;
            if ((p[0] | p[1] | p[2]) > 12) return 1;
        }
    }
    return 0;
}

#define PLAIN_KEY "module:ffpr:minimap:00000000"
#include "plain_keys.h"

static int make_image(Map *state, int width, int crop) {
    if (!map_has_detail(state->readback, width, crop) || !lock_image(state)) return 0;
    int offset = (width - crop) / 2;
    int changed = !state->ready || state->image_side != (unsigned)crop;
    for (int y = 0; y < crop; ++y) {
        /* Both Unity texture sources are stored bottom row first. */
        int row = width - 1 - offset - y;
        const uint8_t *source = state->readback + ((size_t)row * width + offset) * 4;
        uint8_t *destination = state->image + (size_t)y * crop * 4;
        for (int x = 0; x < crop; ++x) {
            for (int c = 0; c < 3; ++c) {
                uint8_t next = source[x * 4 + c];
                changed |= destination[x * 4 + c] != next;
                destination[x * 4 + c] = next;
            }
            destination[x * 4 + 3] = 255;
        }
    }
    state->image_side = (uint32_t)crop;
    /* the map's first picture is shown at once, a newer one once the app has it */
    if (changed) plain_picture(state, !state->ready);
    unlock_image(state);
    return 1;
}

static void map_tick(Map *state, const EdenDsmodHostApi *host, uint64_t user,
                     int have_party, int in_battle) {
    int area = integer(host, user + AreaType);
    int area_id = integer(host, user + AreaId);
    int map_id = integer(host, user + MapId);
    uint64_t now = host->get_tick(host->userdata);
    int changed = 0;
    uint64_t ui = singleton(host, MapUiSlot);
    uint64_t monitor = pointer(host, ui + PlayerMonitor);
    uint64_t gps = pointer(host, ui + GpsCommon);
#ifdef MinimapRenderTexture
    /* In the opening ride the map UI is initialized ahead of the save fields. */
    int local_minimap = pointer(host, ui + MinimapRenderTexture) != 0;
    if (!have_party && local_minimap && gps) {
        int displayed_map = integer(host, gps + GpsMapId);
        if (displayed_map > 0) {
            map_id = displayed_map;
            area_id = integer(host, gps + GpsAreaId);
        }
    }
#else
    int local_minimap = 0;
#endif
    int world = area == 0 && (have_party || !local_minimap);
    int width = world ? WorldSide : TextureSide;
    int crop = world ? WorldSide : FieldSide;
    int gps_for_map = gps && map_id > 0 && integer(host, gps + GpsMapId) == map_id;
    /* A field scene can draw its minimap before the playable roster exists. */
    int active = user && !in_battle &&
        ((have_party && map_id > 0) || (monitor && (world || gps_for_map)) || local_minimap);
    if (!active || state->area != area || state->area_id != area_id || state->map_id != map_id) {
        cancel_readback(state);
        changed = 1;
        state->ready = 0;
        state->pictures = 0;
        state->failures = 0;
        state->area = area;
        state->area_id = area_id;
        state->map_id = map_id;
        state->next_tick = now + 20;
        plain_forget(state);
    }
    publish_map_title(host, &extras, monitor, map_id, have_party || active, in_battle, now);
    /* Towns and dungeons: is this map drawn from a stitched picture? */
    float camera_offset[2] = {0};
    int offset_read = active && !world && monitor &&
        read_value(host, monitor + MonitorPosition, camera_offset, sizeof(camera_offset));
    stitch_sample(&stitch, host, monitor, map_id, active && !world, now, camera_offset, offset_read);
    if (stitch.began) cancel_readback(state);
    /* the plain picture of this map, if one was made, is out of date by the
     * time it would be needed again: start it afresh then */
    if (stitch.live) state->ready = state->pictures = 0;
    int gps_id = gps_for_map ? integer(host, gps + GpsId) : 0;
    const WorldTexture *recipe = active && world ? select_world(map_id, gps_id) : NULL;
    int direct_world = recipe && host->read_romfs &&
        !(__atomic_load_n(&state->unavailable_worlds, __ATOMIC_ACQUIRE) &
            (UINT64_C(1) << (recipe - worlds)));
    if (direct_world) cancel_readback(state);

    if (active && !direct_world && state->texture.request && state->ticket) {
        EdenDsmodTextureInfo info = {.struct_size = sizeof(info)};
        int status = state->texture.poll(state->texture.userdata, state->ticket,
                                         state->readback, sizeof(state->readback), &info);
        if (status != EDEN_DSMOD_TEXTURE_PENDING) {
            state->ticket = 0;
            int valid = status == EDEN_DSMOD_TEXTURE_READY && info.width == (unsigned)width &&
                info.height == (unsigned)width && info.format == EDEN_DSMOD_TEXTURE_RGBA8 &&
                info.size == (uint64_t)width * width * 4 && info.candidates <= 1;
            if (valid && stitch.live && !world) {
                /* a stitched map: the picture goes onto the whole-map picture */
                int pasted = !stitch.hold && stitch_has_detail(state->readback, width) ?
                    stitch_paste(&stitch, state->readback, width, now) : 0;
                if (pasted) state->failures = 0;
                else if (!stitch.pasted && state->failures < 6) ++state->failures;
            } else if (valid && make_image(state, width, crop)) {
                state->ready = 1;
                if (state->pictures < 2) ++state->pictures;
                state->failures = 0;
            } else if (++state->failures >= 6) {
                state->ready = 0;
            }
        }
    }
    /* A new picture costs a full redraw of the lower screen, so while the
     * party is walking the next capture waits until it stops (three seconds at
     * most). The first two pictures of a map are asked for at once: the
     * first may catch the game still drawing the map. */
    /* a picture that could not be pasted because the app was reading the
     * canvas is still in the buffer: try again before asking for another */
    if (stitch.live && stitch.waiting && !state->ticket) stitch_paste(&stitch, state->readback, width, now);
    int settled = stitch.live ? stitch_wants(&stitch, now) : state->pictures < 2 || extras.still_ticks >= 20 || now >= state->next_tick + 150;
    if (active && !direct_world && state->texture.request && !state->ticket && now >= state->next_tick &&
        settled && (!world || !state->ready)) {
        /* Peanuts Native adds bit 4 for BC texture decoding (used by the FFVI
         * world map). The ordinary field map uses a repeatedly drawn target. */
        unsigned selector = world ? (1u << 4) : EDEN_DSMOD_TEXTURE_REQUIRE_REDRAWN;
        EdenDsmodTextureRequest request = {
            sizeof(request), EDEN_DSMOD_TEXTURE_RGBA8, 0,
            (uint32_t)width, (uint32_t)width, selector, 0,
        };
        int32_t status = 0;
        state->ticket = state->texture.request(state->texture.userdata, &request, &status);
        state->next_tick = now + (stitch.live ? 30 : 33);
        if (state->ticket && stitch.live) stitch_requested(&stitch, now);
        if (!state->ticket && status != EDEN_DSMOD_TEXTURE_RATE_LIMITED &&
            status != EDEN_DSMOD_TEXTURE_BUSY && ++state->failures >= 6)
            state->ready = 0;
    }

    stitch_keys(&stitch, now);
    if (!stitch.live && !direct_world) plain_keys(state, now);
    int stitched = stitch.live && stitch.pasted > 0;
    /* for the Stats page: tells from a photo which way the map is drawn */
    host->publish_i64(host->userdata, "map.stitched", stitched);
    host->publish_i64(host->userdata, "map.pictures", stitch.total_pasted);
    host->publish_i64(host->userdata, "map.dropped", stitch.total_rejected);
    if (!state->ready && !direct_world && !stitched) {
        publish_map_status(host, in_battle ? BATTLE_MAP_STATUS : !active ? "Waiting for the field" :
            !state->texture.request ? "Texture readback unavailable" :
            state->failures >= 6 ? "Minimap texture unavailable" : "Reading minimap");
    }
    int ready = stitch.live ? stitched : state->ready || direct_world;
    host->publish_i64(host->userdata, "minimap.ready", ready);
    host->publish_text(host->userdata, "minimap.source",
                       stitched ? stitch.shown : direct_world ? recipe->source : state->ready ? state->source : "");
    /* the next picture, for the unseen widget that loads it ahead */
    host->publish_text(host->userdata, "minimap.next",
                       stitched ? stitch.next : !direct_world && state->ready ? state->next : "");

    float position[2] = {0};
    int position_read = ready && monitor &&
        read_value(host, monitor + MonitorPosition, position, sizeof(position));
    if (stitched) {
        /* the offset read together with the camera, kept while the camera is held */
        position[0] = stitch.ui_x;
        position[1] = stitch.ui_y;
        /* Picture pixels: the camera looks at the middle of the game's window,
         * the party stands where the game's own marker offset says. */
        float cam_x = stitch.side / 2 + stitch.cam_x, cam_y = stitch.side / 2 - stitch.cam_y;
        scroll_marker(host, &extras, changed, stitch.side, cam_x, cam_y,
                      cam_x + position[0], cam_y + position[1]);
        publish_encounter(host, &extras, monitor, !in_battle, changed);
        publish_landmarks(host, &extras, ui, monitor, 0, changed, now, crop, position[0], position[1], 1,
                          have_party && !in_battle ? area_id : 0);
        return;
    }
    if (position_read && world) {
        position[0] -= WorldSide / 2;
        position[1] -= WorldSide / 2;
    }
    int marker = position_read &&
        position[0] >= -crop / 2 && position[0] <= crop / 2 &&
        position[1] >= -crop / 2 && position[1] <= crop / 2;
    /* The marker is eased here on every 60 Hz sample; the map picture keeps
     * its own, slower capture schedule above. */
    ease_marker(host, &extras, marker, changed,
                position[0] * MarkerSpan / crop, position[1] * MarkerSpan / crop, crop);
    publish_encounter(host, &extras, monitor, ready && marker && !in_battle, changed);
    publish_landmarks(host, &extras, ui, monitor, ready && world && !in_battle, changed, now, crop,
                      position[0], position[1], marker, have_party && !world && !in_battle ? area_id : 0);
}

static EdenDsmodBool supports(const char *id) {
    return id && same_text(id, build_hex) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

static void *create(const EdenDsmodHostApi *host, const char *config) {
    (void)config;
    if (!host || host->title_id != title_id ||
        host->abi_version != EDEN_DSMOD_MODULE_ABI_VERSION ||
        host->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH ||
        host->struct_size < sizeof(*host) || !host->get_tick ||
        !host->read_memory || !host->publish_text || !host->publish_i64) return NULL;
    for (size_t i = 0; i < sizeof(build_id); ++i)
        if (host->build_id[i] != build_id[i]) return NULL;
    memset(&map, 0, sizeof(map));
    memset(&extras, 0, sizeof(extras));
    map.area = -1;
    if (host->log) host->log(host->userdata, EDEN_DSMOD_LOG_INFO, GAME_NAME " live companion loaded");
    return &map;
}

static void destroy(void *instance) {
    cancel_readback(instance);
}

static void sample(void *instance, const EdenDsmodHostApi *host) {
    const uint64_t user = singleton(host, UserDataSlot);
    const uint64_t battle = singleton(host, BattleSlot);
    uint8_t flag = 0;
    int in_battle = read_value(host, battle + BattleActive, &flag, 1) && flag == 1;
    Member members[PartySize] = {0};
    int count = in_battle ? battle_party(host, battle, members) : 0;
    if (!count && user) count = field_party(host, user, members);
    host->publish_i64(host->userdata, "party.ready", count > 0);
    if (!count) {
        const char *status = "Waiting for party data";
        if (!host->main_base) status = "Game memory not mapped yet";
        else if (!user) status = "Waiting for game data";
        else if (!pointer(host, user + CorpsList)) status = "Waiting for party formation";
        host->publish_text(host->userdata, "party.status", status);
    }
    for (int i = 0; i < PartySize; ++i) {
        char present[] = "party.0.present", name[] = "party.0.name";
        char hp[] = "party.0.hp", max_hp[] = "party.0.max_hp";
        present[6] = name[6] = hp[6] = max_hp[6] = (char)('0' + i);
        host->publish_i64(host->userdata, present, i < count);
        publish_party_art(host, i, i < count ? members[i].save : 0);
        /* level first: LEVEL UP takes the place of the buff line */
        publish_member_info(host, &extras, i, i < count, members[i].parameter);
        publish_member_state(host, &extras, i, i < count, in_battle, members[i].parameter, members[i].hp,
                             members[i].maximum);
        publish_member_hit(host, &extras, i, i < count, members[i].parameter, members[i].hp,
                           members[i].maximum);
        publish_member_more(host, &extras, i, i < count, members[i].owned, members[i].save, members[i].hp,
                            members[i].maximum);
        note_member(host, &extras, i, i < count, members[i].name[0] ? members[i].name : "Party member");
        if (i >= count) continue;
        host->publish_text(host->userdata, name, members[i].name[0] ? members[i].name : "Party member");
        host->publish_i64(host->userdata, hp, members[i].hp);
        host->publish_i64(host->userdata, max_hp, members[i].maximum);
    }
    extras.details = host->get_i64 &&
        host->get_i64(host->userdata, "@flag:details", 0) != 0;
    publish_game_info(host, &extras, user);
    publish_battle(host, &extras, battle, in_battle);
    publish_theme(host);
    map_tick(instance, host, user, count > 0, in_battle);
    publish_area(host, &extras, in_battle);
    publish_hud(host, &extras, in_battle);
    publish_items(host, &extras, user, in_battle);
}

static void module_tick(void *instance, const EdenDsmodHostApi *host) {
    (void)instance;
    (void)host;
}

/* The base extension requires configure even when it has no setup work. */
static void configure(void *instance, const EdenDsmodHostExtensions *host) {
    (void)instance;
    (void)host;
}

static EdenDsmodBool load_image(void *instance, const EdenDsmodHostApi *host,
                              const char *key, void *receiver, EdenDsmodImageSink sink) {
    Map *state = instance;
    if (!key || !sink) return EDEN_DSMOD_FALSE;
    if (ui_atlas_load(key, receiver, sink)) return EDEN_DSMOD_TRUE;
    if (art_load(host, key, receiver, sink)) return EDEN_DSMOD_TRUE;
    for (size_t i = 0; i < WorldCount; ++i) {
        const WorldTexture *recipe = &worlds[i];
        if (!same_text(key, recipe->source)) continue;
        /* This cache is used only by the serialized asset worker. */
        if (recipe != state->cached_world) {
            if (!host || !load_world_pixels(host, recipe)) {
                __atomic_fetch_or(&state->unavailable_worlds, UINT64_C(1) << i, __ATOMIC_RELEASE);
                return EDEN_DSMOD_FALSE;
            }
            state->cached_world = recipe;
        }
        sink(receiver, WorldSide, WorldSide, world_pixels, sizeof(world_pixels));
        return EDEN_DSMOD_TRUE;
    }
    if (stitch_load(&stitch, key, receiver, sink)) return EDEN_DSMOD_TRUE;
    /* Asset-worker reads may overlap the timing thread. The timing thread
     * skips one copy if this worker is handing a frame to the host. */
    while (!lock_image(state)) { }
    int matching = plain_answers(state, key);
    if (matching) {
        uint32_t side = state->image_side;
        sink(receiver, side, side, state->image, (size_t)side * side * 4);
    }
    unlock_image(state);
    return matching ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

static void configure_texture(void *instance, const EdenDsmodHostTextureApi *host) {
    Map *state = instance;
    if (host && host->version == EDEN_DSMOD_TEXTURE_EXT_VERSION &&
        host->struct_size == sizeof(*host) && host->abi_hash == EDEN_DSMOD_TEXTURE_EXT_HASH &&
        host->request && host->poll && host->cancel) state->texture = *host;
}

#define EXPORT __attribute__((visibility("default")))

EXPORT const EdenDsmodModuleApi *eden_dsmod_get_module(uint32_t version, uint64_t hash) {
    static const EdenDsmodModuleApi api = {
        .abi_version = EDEN_DSMOD_MODULE_ABI_VERSION, .struct_size = sizeof(api),
        .abi_hash = EDEN_DSMOD_MODULE_ABI_HASH, .title_id = GAME_TITLE_ID,
        .name = GAME_NAME " Pixel Remaster live companion",
        .capabilities = EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ |
            EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN,
        .supports_build = supports, .create = create, .destroy = destroy,
        .sample = sample, .tick = module_tick,
    };
    return version == api.abi_version && hash == api.abi_hash ? &api : NULL;
}

EXPORT const EdenDsmodModuleExtensions *eden_dsmod_get_extensions(uint32_t version, uint64_t hash) {
    static const EdenDsmodModuleExtensions extensions = {
        .version = EDEN_DSMOD_EXT_VERSION, .struct_size = sizeof(extensions),
        .abi_hash = EDEN_DSMOD_EXT_HASH, .configure = configure, .load_image = load_image,
    };
    return version == extensions.version && hash == extensions.abi_hash ? &extensions : NULL;
}

EXPORT const EdenDsmodModuleTextureExtensions *eden_dsmod_get_texture_extensions(uint32_t version,
                                                                                 uint64_t hash) {
    static const EdenDsmodModuleTextureExtensions extensions = {
        .version = EDEN_DSMOD_TEXTURE_EXT_VERSION, .struct_size = sizeof(extensions),
        .abi_hash = EDEN_DSMOD_TEXTURE_EXT_HASH, .configure = configure_texture,
    };
    return version == extensions.version && hash == extensions.abi_hash ? &extensions : NULL;
}
