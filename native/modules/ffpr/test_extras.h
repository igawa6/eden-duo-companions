/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Simulated-memory checks for extras.h, shared by test_ffi_live.c and
 * test_live.c. Runs on the PC only: it proves the logic against a made-up
 * memory image laid out with the title's generated offsets. It cannot prove
 * that the running game really keeps its data there. */

enum { StoreSize = 512, HeapStart = 0x10000, ClassMessage = 0x7000, ClassBattleUi = 0x7100 };

static struct { char name[40]; int64_t number; char text[128]; } store[StoreSize];
static int store_count;
static int64_t details_flag, theme_flag;
static uint64_t heap = HeapStart;

static int store_slot(const char *name) {
    for (int i = 0; i < store_count; ++i)
        if (same_text(store[i].name, name)) return i;
    assert(store_count < StoreSize);
    snprintf(store[store_count].name, sizeof(store[0].name), "%s", name);
    return store_count++;
}

static void record_number(const char *name, int64_t value) { store[store_slot(name)].number = value; }
static void record_text(const char *name, const char *value) {
    snprintf(store[store_slot(name)].text, sizeof(store[0].text), "%s", value);
}
static int64_t num(const char *name) { return store[store_slot(name)].number; }
static const char *txt(const char *name) { return store[store_slot(name)].text; }

static int zoom_flag;
static double map_zoom, map_cx, map_cy;
enum { LifeBattles = 100, LifeDefeated = 200, LifeDealt = 3000, LifeMinutes = 125 };

static void fake_float(void *unused, const char *name, double value) {
    (void)unused;
    record_number(name, 0);               /* listed among the published names */
    if (same_text(name, "map.zoom")) map_zoom = value;
    if (same_text(name, "map.cx")) map_cx = value;
    if (same_text(name, "map.cy")) map_cy = value;
}

/* What Peanuts Native 0.2.0 draws for a bound view (DefaultView and ClampPanAxis
 * in mod_view_default.h, DrawImage in mod_ui.cpp), in the same float steps:
 * the first picture pixel shown on each axis and how many are shown across. */
static void runtime_window(int picture, int *first_x, int *first_y, int *across) {
    float z = (float)map_zoom < 1.0f ? 1.0f : (float)map_zoom > 64.0f ? 64.0f : (float)map_zoom;
    float s = 704.0f, window = s / z, most = s - window;
    float px = ((float)map_cx - 0.5f / z) * s, py = ((float)map_cy - 0.5f / z) * s;
    px = px < 0 ? 0 : px > most ? most : px;
    py = py < 0 ? 0 : py > most ? most : py;
    float span = 1.0f / z, u0 = px / s, v0 = py / s;
    float u1 = u0 + span;
    *first_x = (int)(u0 * (float)picture);
    *first_y = (int)(v0 * (float)picture);
    *across = (int)((u1 - u0) * (float)picture);
}
#define PX(value, side) floor_int((value) * MarkerSpan / (side) + 0.5f)

static int64_t fake_get(void *unused, const char *name, int64_t fallback) {
    (void)unused;
    if (same_text(name, "@flag:zoom")) return zoom_flag;
    if (same_text(name, "@flag:life_battles")) return LifeBattles;
    if (same_text(name, "@flag:life_defeated")) return LifeDefeated;
    if (same_text(name, "@flag:life_dealt")) return LifeDealt;
    if (same_text(name, "@flag:life_minutes")) return LifeMinutes;
    if (same_text(name, "@flag:theme")) return theme_flag;
    return same_text(name, "@flag:details") ? details_flag : fallback;
}

static uint64_t take(size_t bytes) {
    uint64_t at = heap;
    heap += (bytes + 15) & ~(size_t)15;
    assert(heap <= sizeof(memory));
    return at;
}

static uint64_t make_string(const char *text) {
    int length = (int)strlen(text);
    uint64_t at = take(StringData + (size_t)length * 2 + 2);
    u32(at + StringLength, (uint32_t)length);
    for (int i = 0; i < length; ++i) {
        uint16_t unit = (uint8_t)text[i];
        put(at + StringData + (size_t)i * 2, &unit, 2);
    }
    return guest + at;
}

static uint64_t make_array(const uint64_t *items, int count) {
    uint64_t at = take(ArrayData + (size_t)(count ? count : 1) * 8);
    u32(at + ArrayCount, (uint32_t)count);
    for (int i = 0; i < count; ++i) u64(at + ArrayData + (size_t)i * 8, items[i]);
    return guest + at;
}

static uint64_t make_list(const uint64_t *items, int count) {
    uint64_t at = take(0x20);
    u64(at + ListArray, make_array(items, count));
    u32(at + ListCount, (uint32_t)count);
    return guest + at;
}

/* A master row: optional string column 0 and integer columns. */
static uint64_t make_master(const char *text, const int *values, int count) {
    uint64_t at = take(0x20);
    if (text) {
        uint64_t name = make_string(text);
        u64(at + MasterStrings, make_array(&name, 1));
    }
    uint64_t ints = take(ArrayData + (size_t)count * 4);
    u32(ints + ArrayCount, (uint32_t)count);
    for (int i = 0; i < count; ++i) u32(ints + ArrayData + (size_t)i * 4, (uint32_t)values[i]);
    u64(at + MasterInts, guest + ints);
    return guest + at;
}

static uint64_t make_condition(int type, int target) {
    int values[8] = {0};
    values[ConditionTypeIndex] = type;
    values[ConditionTargetIndex] = target;
    return make_master(NULL, values, 8);
}

static int id_of(const IdLabel *table, size_t count, const char *label) {
    for (size_t i = 0; i < count; ++i)
        if (same_text(table[i].label, label)) return table[i].id;
    assert(!"label missing from the generated profile");
    return -1;
}
#define ID(table, label) id_of(table, sizeof(table) / sizeof(*table), label)

/* Dictionary<string, string> with the hash the module computes. bias 1 is
 * the "bucket holds index + 1" layout, bias 0 the older "index" layout. */
static uint64_t make_messages(const char *const *pairs, int count, int bias) {
    enum { Buckets = 7 };
    uint64_t at = take(0x40);
    uint64_t buckets = take(ArrayData + Buckets * 4);
    uint64_t entries = take(ArrayData + (size_t)count * 24);
    u32(buckets + ArrayCount, Buckets);
    u32(entries + ArrayCount, (uint32_t)count);
    for (int i = 0; i < Buckets; ++i) u32(buckets + ArrayData + (size_t)i * 4, (uint32_t)(bias - 1));
    for (int i = 0; i < count; ++i) {
        uint16_t units[KeyUnits];
        int length = (int)strlen(pairs[i * 2]);
        for (int j = 0; j < length; ++j) units[j] = (uint8_t)pairs[i * 2][j];
        int32_t hash = (int32_t)(managed_hash(units, length) & 0x7fffffff);
        uint64_t slot = buckets + ArrayData + (size_t)(hash % Buckets) * 4;
        int32_t previous;
        memcpy(&previous, memory + slot, 4);
        uint64_t entry = entries + ArrayData + (size_t)i * 24;
        u32(entry, (uint32_t)hash);
        u32(entry + 4, (uint32_t)(previous - bias));
        u64(entry + 8, make_string(pairs[i * 2]));
        u64(entry + 16, make_string(pairs[i * 2 + 1]));
        u32(slot, (uint32_t)(i + bias));
    }
    u64(at + DictionaryBuckets, guest + buckets);
    u64(at + DictionaryEntries, guest + entries);
    u32(at + DictionaryCount, (uint32_t)count);
    return guest + at;
}

/* Dictionary<int, int>, used for resistances and spell charges. */
static uint64_t make_resistances(const int *pairs, int count) {
    uint64_t at = take(0x40);
    uint64_t entries = take(ArrayData + (size_t)count * 16);
    u32(entries + ArrayCount, (uint32_t)count);
    for (int i = 0; i < count; ++i) {
        u32(entries + ArrayData + (size_t)i * 16, (uint32_t)pairs[i * 2]);
        u32(entries + ArrayData + (size_t)i * 16 + 4, (uint32_t)-1);
        u32(entries + ArrayData + (size_t)i * 16 + 8, (uint32_t)pairs[i * 2]);
        u32(entries + ArrayData + (size_t)i * 16 + 12, (uint32_t)pairs[i * 2 + 1]);
    }
    u64(at + DictionaryEntries, guest + entries);
    u32(at + DictionaryCount, (uint32_t)count);
    return guest + at;
}

typedef struct FakeFoe { uint64_t object, parameter; } FakeFoe;
static int foe_exp, foe_gil, foe_level, foe_attack, foe_defense;   /* what the next made-up enemy carries, and its level */

static FakeFoe make_enemy(const char *message_id, int hp, int maximum) {
    FakeFoe foe;
    uint64_t parameter = take(0x200), unit = take(0x60), enemy = take(0x80);
    u32(parameter + CurrentHp, (uint32_t)hp);
    u32(parameter + BaseMaxHp, (uint32_t)maximum);
    u64(unit + UnitParameter, guest + parameter);
    u64(enemy + UnitInfo, guest + unit);
    int carried[28] = {0};
    carried[MonsterAttackIndex] = foe_attack;
    carried[MonsterDefenseIndex] = foe_defense;
    carried[MonsterExpIndex] = foe_exp;
    carried[MonsterGilIndex] = foe_gil;
    carried[MonsterLevelIndex] = foe_level;
    u64(enemy + EnemyMaster, make_master(message_id, carried, 28));
    foe.object = guest + enemy;
    foe.parameter = parameter;
    return foe;
}

static void run(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host, int samples) {
    for (int i = 0; i < samples; ++i) {
        ++tick;
        api->sample(instance, host);
    }
}

#if FEATURE_STITCH
#define STITCH_TEST_NAME "stitched scrolling town map, "
#else
#define STITCH_TEST_NAME ""
#endif

/* ---- a town wider than the game's minimap window ----
 * The fake game below draws its 544 px minimap window around a camera, as the
 * real one does, and hands the picture over five samples after it was asked
 * for, showing the camera of three samples after the request. */
static float town_cam_x[1024], town_cam_y[1024];
static int town_w, town_h, town_garbage, town_side, town_painted, town_wrong, town_shot = 3;
static char town_next[40];             /* the key the helper widget was last asked to load ... */
static uint64_t town_loaded;           /* ... and when the app had it */
static char town_source[40];
static uint64_t town_renderer, town_monitor;
static int town_column = -1, town_gaps;    /* a picture column to check for unpainted map pixels */
static int town_deaf;                      /* the helper widget does not load (another page is shown) */

static void town_colour(int wx, int wy, uint8_t *out) {
    unsigned h = (unsigned)floor_int(wx / 8.0f) * 73856093u ^ (unsigned)floor_int(wy / 8.0f) * 19349663u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    out[0] = (uint8_t)(60 + (h & 127));
    out[1] = (uint8_t)(60 + ((h >> 8) & 127));
    out[2] = (uint8_t)(60 + ((h >> 16) & 127));
}

static int town_inside(int wx, int wy) {
    return wx >= -town_w * 8 && wx < town_w * 8 && wy > -town_h * 8 && wy <= town_h * 8;
}

static void town_fill(uint8_t *out, uint32_t width) {
    uint64_t at = request_at + (uint64_t)town_shot;
    int cx = floor_int(town_cam_x[at % 1024] + 0.5f), cy = floor_int(town_cam_y[at % 1024] + 0.5f);
    int offset = ((int)width - 544) / 2;
    memset(out, 0, (size_t)width * width * 4);
    for (int py = 0; py < 544; ++py) {
        uint8_t *row = out + ((size_t)((int)width - 1 - offset - py) * width + offset) * 4;   /* bottom row first */
        for (int px = 0; px < 544; ++px) {
            int wx = cx + px - 272, wy = cy - (py - 272);
            if (town_inside(wx, wy)) town_colour(wx + (town_garbage ? 1000 : 0), wy, row + px * 4);
            row[px * 4 + 3] = 255;
        }
    }
}

/* Checks a stitched picture: every pixel that has been painted must be the
 * town's pixel for that place. */
static void town_sink(void *unused, uint32_t width, uint32_t height, const uint8_t *pixels, size_t size) {
    (void)unused;
    assert(width == height && size == (size_t)width * height * 4);
    town_side = (int)width;
    town_painted = town_wrong = town_gaps = 0;
    for (int y = 0; y < (int)height; ++y) {
        for (int x = 0; x < (int)width; ++x) {
            const uint8_t *p = pixels + ((size_t)y * width + x) * 4;
            uint8_t want[3] = {0, 0, 0};
            assert(p[3] == 255);
            if (p[0] == 14 && p[1] == 16 && p[2] == 22) {              /* not seen yet */
                town_gaps += x == town_column && town_inside(x - (int)width / 2, (int)height / 2 - y);
                continue;
            }
            if (town_inside(x - (int)width / 2, (int)height / 2 - y)) town_colour(x - (int)width / 2, (int)height / 2 - y, want);
            ++town_painted;
            town_wrong += p[0] != want[0] || p[1] != want[1] || p[2] != want[2];
        }
    }
}

/* One sample with the party at a world position (pixels from the middle of
 * the map, y up): the camera follows it as far as the map allows. */
static void town_step(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                      float pos_x, float pos_y) {
    float reach_x = town_w * 16 > 544 ? (town_w * 16 - 544) / 2.0f : 0, reach_y = town_h * 16 > 544 ? (town_h * 16 - 544) / 2.0f : 0;
    float cam[2] = {pos_x < -reach_x ? -reach_x : pos_x > reach_x ? reach_x : pos_x,
                    pos_y < -reach_y ? -reach_y : pos_y > reach_y ? reach_y : pos_y};
    float offset[2] = {pos_x - cam[0], cam[1] - pos_y};
    put(town_renderer + StitchCamera, cam, sizeof(cam));
    put(town_monitor + MonitorPosition, offset, sizeof(offset));
    town_cam_x[(tick + 1) % 1024] = cam[0];
    town_cam_y[(tick + 1) % 1024] = cam[1];
    run(api, instance, host, 1);
    /* The map only ever switches to a picture the app already has: the key
     * the helper widget loaded, and not before two samples after it was loaded. */
    const char *source = txt("minimap.source"), *next = txt("minimap.next");
    if (source[0] && town_source[0] && !same_text(source, town_source) && strlen(source) > 9 &&
        source[strlen(source) - 8] == 's' && strlen(town_source) > 9 && town_source[strlen(town_source) - 8] == 's')
        assert(town_deaf || (same_text(source, town_next) && tick >= town_loaded + 2));
    assert(!next[0] || !same_text(next, source));
    snprintf(town_source, sizeof(town_source), "%s", source);
    /* the app's unseen helper widget fetches the next picture as soon as it is named */
    if (next[0] && !same_text(next, town_next) && !town_deaf) {
        assert(load_image(instance, host, next, NULL, town_sink));
        snprintf(town_next, sizeof(town_next), "%s", next);
        town_loaded = tick;
    }
}

static int town_stitched(void) {
    const char *source = txt("minimap.source");
    size_t length = strlen(source);
    return length > 9 && source[length - 8] == 's';
}

static void test_town(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                      uint64_t user, uint64_t battle, uint64_t monitor, uint64_t controller) {
#if FEATURE_STITCH
    char before[40];
    int first_x = 0, first_y = 0, across = 0;
    town_monitor = monitor;
    town_renderer = take(0x200);
    town_w = 64;                                  /* 1024 px wide: scrolls sideways */
    town_h = 30;                                  /* 480 px tall: does not scroll up and down */
    u64(controller + StitchRenderer, guest + town_renderer);
    u32(town_renderer + StitchMapWidth, (uint32_t)town_w);
    u32(town_renderer + StitchMapHeight, (uint32_t)town_h);
    capture_fill = town_fill;
    capture_delay = 5;
    zoom_flag = 0;
    u32(user + AreaType, 1);
    static uint32_t visit;                        /* a new map on every run of this test */
    visit += 10;
    u32(user + MapId, 20 + visit);
    const int dropped = (int)num("map.dropped");   /* a total over the session */
    const int middle = (64 * 16 + 32) / 2;        /* the picture is 1056 px a side */

    /* standing near the west edge: the camera is held at the edge, the marker is off centre */
    for (int i = 0; i < 60; ++i) town_step(api, instance, host, -301.0f, 40.0f);
    assert(image_ready && town_stitched() && num("map.stitched") == 1 && num("map.pictures") >= 1);
    /* the window is 448 px; at the map's edge it goes with the party up to 48 px, here to the very edge */
    assert(num("map.sx") == middle - 240 - 224 - 48 && num("map.sy") == middle - 224 - 40 && num("map.level") == 0);
    runtime_window(middle * 2, &first_x, &first_y, &across);
    assert(first_x == num("map.sx") && first_y == num("map.sy") && across == 448);
    assert(num("minimap.marker") == 1 && marker_x == -20 && marker_y == 0);
    assert(load_image(instance, host, txt("minimap.source"), NULL, town_sink));
    assert(town_side == middle * 2 && !town_wrong && town_painted == 544 * 544);

    /* walking east, one pixel a sample: the view moves on every sample, the
     * marker stays in the middle, and pictures are fetched only for new ground */
    int keys = 0, asked = requests;
    float x = -301.0f;
    snprintf(before, sizeof(before), "%s", txt("minimap.source"));
    for (int i = 0; i < 500; ++i) {
        int last = (int)num("map.sx");
        x += 1.0f;
        town_step(api, instance, host, x, 40.0f);
        float cam = x < -240.0f ? -240.0f : x;
        int lead = x - cam < -48.0f ? -48 : (int)(x - cam);
        assert(image_ready && town_stitched());
        assert(num("map.sx") == middle + (int)cam - 224 + lead && num("map.sx") - last <= 1 && num("map.sy") == middle - 224 - 40);
        runtime_window(middle * 2, &first_x, &first_y, &across);
        assert(first_x == num("map.sx") && across == 448);
        if (x > -240.0f) assert(marker_x == 0 && marker_y == 0);
        /* the edge ahead is never empty: the window stays inside ground already pictured */
        if (i > 60 && i % 7 == 0) {
            town_column = (int)num("map.sx") + 447;
            assert(load_image(instance, host, txt("minimap.source"), NULL, town_sink) && !town_wrong && !town_gaps);
            town_column = -1;
        }
        if (!same_text(before, txt("minimap.source"))) {
            ++keys;
            snprintf(before, sizeof(before), "%s", txt("minimap.source"));
        }
    }
    assert(keys >= 5 && keys <= requests - asked && requests - asked <= 17);
    for (int i = 0; i < 120; ++i) town_step(api, instance, host, x, 40.0f);
    assert(load_image(instance, host, txt("minimap.source"), NULL, town_sink));
    /* every picture landed exactly where it belongs, although each was late */
    assert(!town_wrong && town_painted >= (199 + 272 + 240 + 272) * 544 && num("map.dropped") == dropped);
    assert(num("trail.1.show") == 1);

    /* walking back over ground already seen: no picture is fetched, nothing reloads */
    asked = requests;
    snprintf(before, sizeof(before), "%s", txt("minimap.source"));
    for (int i = 0; i < 300; ++i) {
        int last = (int)num("map.sx");
        x -= 1.0f;
        town_step(api, instance, host, x, 40.0f);
        assert(num("map.sx") == last - 1 && same_text(before, txt("minimap.source")) && !txt("minimap.next")[0]);
    }
    assert(requests == asked);
    /* standing: a fresh look now and then, and an unchanged picture keeps its key */
    for (int i = 0; i < 200; ++i) town_step(api, instance, host, x, 40.0f);
    assert(requests - asked >= 1 && requests - asked <= 3 && same_text(before, txt("minimap.source")));

    /* a fight and back: the picture is still there, at once */
    asked = requests;
    u32(battle + BattleActive, 1);
    for (int i = 0; i < 5; ++i) town_step(api, instance, host, x, 40.0f);
    assert(!image_ready);
    u32(battle + BattleActive, 0);
    for (int i = 0; i < 2; ++i) town_step(api, instance, host, x, 40.0f);
    assert(image_ready && town_stitched() && same_text(before, txt("minimap.source")) && requests == asked);

    /* zoomed: the window follows the party, at exactly 2 and 4 px per picture pixel */
    zoom_flag = 1;
    town_step(api, instance, host, x, 40.0f);
    runtime_window(middle * 2, &first_x, &first_y, &across);
    assert(across == 352 && first_x == num("map.sx") && first_y == num("map.sy") && num("map.level") == 1);
    assert(num("map.sx") == middle + (int)x - 176 && num("map.sy") == middle - 40 - 176 && marker_x == 1 && marker_y == 1);
    zoom_flag = 2;
    town_step(api, instance, host, x, 40.0f);
    runtime_window(middle * 2, &first_x, &first_y, &across);
    assert(across == 176 && first_x == num("map.sx") && first_y == num("map.sy") && marker_x == 2 && marker_y == 2);
    zoom_flag = 0;

    /* a picture that fits nowhere (taken while moving) is dropped, not smeared in */
    for (int i = 0; i < 40; ++i) town_step(api, instance, host, x, 40.0f);
    x = 199.0f;
    for (int i = 0; i < 30; ++i) town_step(api, instance, host, x, 40.0f);
    town_garbage = 1;
    snprintf(before, sizeof(before), "%s", txt("minimap.source"));
    for (int i = 0; i < 38; ++i) {                /* the camera keeps moving throughout */
        x += 1.0f;
        town_step(api, instance, host, x, 40.0f);
    }
    assert(num("map.dropped") >= dropped + 1 && same_text(before, txt("minimap.source")));
    town_garbage = 0;
    for (int i = 0; i < 40; ++i) {
        x += 1.0f;
        town_step(api, instance, host, x, 40.0f);
    }
    for (int i = 0; i < 200; ++i) town_step(api, instance, host, x, 40.0f);
    assert(load_image(instance, host, txt("minimap.source"), NULL, town_sink) && !town_wrong);
    assert(num("map.sx") == middle + 240 - 224 + 37 && marker_x == 0);   /* east edge: the camera stops, the window goes on with the party */
    zoom_flag = 1;                                /* zoomed, the window is centred on the party, not on the camera */
    town_step(api, instance, host, x, 40.0f);
    assert(num("map.sx") == middle + (int)x - 176 && marker_x == 1);
    zoom_flag = 0;
    town_step(api, instance, host, x, 40.0f);

    /* the helper widget is not loading (another page is shown): the map still
     * gets its new picture, after three quarters of a second */
    town_deaf = 1;
    snprintf(before, sizeof(before), "%s", txt("minimap.source"));
    town_garbage = 1;                             /* the town changes while the party stands */
    for (int i = 0; i < 200 && !txt("minimap.next")[0]; ++i) town_step(api, instance, host, x, 40.0f);
    assert(txt("minimap.next")[0]);
    char coming[40];
    snprintf(coming, sizeof(coming), "%s", txt("minimap.next"));
    int waited = 0;
    while (!same_text(txt("minimap.source"), coming) && waited < 100) {
        town_step(api, instance, host, x, 40.0f);
        ++waited;
    }
    assert(waited >= 44 && waited <= 46);
    town_deaf = 0;
    town_garbage = 0;
    for (int i = 0; i < 300; ++i) town_step(api, instance, host, x, 40.0f);
    assert(town_stitched() && load_image(instance, host, txt("minimap.source"), NULL, town_sink) && !town_wrong);

    /* walking in through a door without stopping, with pictures two, four and
     * six samples old: shown by guess while walking, exact after the first
     * stop, and the guessed ground is replaced when walked over again */
    for (town_shot = 2; town_shot <= 6; town_shot += 2) {
        capture_delay = town_shot + 2;
        u32(user + MapId, 30 + (uint32_t)town_shot + visit);
        float wx = -100.0f;
        for (int i = 0; i < 150; ++i) town_step(api, instance, host, wx += 1.3f, 40.0f);
        assert(image_ready && town_stitched());
        for (int i = 0; i < 120; ++i) town_step(api, instance, host, wx, 40.0f);
        for (int i = 0; i < 150; ++i) town_step(api, instance, host, wx -= 1.3f, 40.0f);
        for (int i = 0; i < 120; ++i) town_step(api, instance, host, wx, 40.0f);
        assert(load_image(instance, host, txt("minimap.source"), NULL, town_sink) && !town_wrong);
    }
    town_shot = 3;
    capture_delay = 5;
    x = 100.0f;

    /* the map number changes a moment before the game sets the new map up:
     * the picture starts again when the new size arrives */
    u32(user + MapId, 24 + visit);
    for (int i = 0; i < 3; ++i) town_step(api, instance, host, x, 40.0f);
    town_w = 40;
    town_h = 60;
    u32(town_renderer + StitchMapWidth, (uint32_t)town_w);
    u32(town_renderer + StitchMapHeight, (uint32_t)town_h);
    for (int i = 0; i < 120; ++i) town_step(api, instance, host, 10.0f, -100.0f);
    assert(image_ready && town_stitched() && load_image(instance, host, txt("minimap.source"), NULL, town_sink));
    assert(town_side == 60 * 16 + 32 && !town_wrong && town_painted == 544 * 544);
    /* this one scrolls up and down: the camera follows the party there */
    assert(num("map.sy") == town_side / 2 + 100 - 224 && num("map.sx") == town_side / 2 + 10 - 224 && marker_y == 0);
    /* walking down it at an uneven pace: the view follows on every sample, every picture lands right */
    float y = -100.0f;
    for (int i = 0; i < 60; ++i) {                /* stays clear of the map's edge */
        int last = (int)num("map.sy");
        town_step(api, instance, host, 10.0f, y -= 1.7f);
        assert(num("map.sy") - last >= 1 && num("map.sy") - last <= 2 && marker_y == 0);
    }
    for (int i = 0; i < 120; ++i) town_step(api, instance, host, 10.0f, y);
    assert(load_image(instance, host, txt("minimap.source"), NULL, town_sink) && !town_wrong && town_painted > 544 * 600);
    /* a map no larger than the game's window does not scroll and is drawn the old way */
    town_w = town_h = 30;
    u32(town_renderer + StitchMapWidth, 30);
    u32(town_renderer + StitchMapHeight, 30);
    u32(user + MapId, 25 + visit);
    for (int i = 0; i < 60; ++i) town_step(api, instance, host, 0.0f, 0.0f);
    assert(image_ready && !town_stitched() && !num("map.stitched"));
    town_w = 64;
    u32(town_renderer + StitchMapWidth, 64);
    /* a map that wraps round, or one too large for a picture, is drawn the old way */
    uint8_t wraps = 1;
    put(town_renderer + StitchLoop, &wraps, 1);
    u32(user + MapId, 21 + visit);
    for (int i = 0; i < 60; ++i) town_step(api, instance, host, 0.0f, 0.0f);
    assert(image_ready && !town_stitched() && !num("map.stitched") && !txt("minimap.next")[0]);
    wraps = 0;
    put(town_renderer + StitchLoop, &wraps, 1);
    u32(town_renderer + StitchMapWidth, 200);
    u32(user + MapId, 22 + visit);
    for (int i = 0; i < 60; ++i) town_step(api, instance, host, 0.0f, 0.0f);
    assert(image_ready && !town_stitched());
    u64(controller + StitchRenderer, 0);
    capture_fill = NULL;
    capture_delay = 0;
    float rest[2] = {0, 0};
    put(monitor + MonitorPosition, rest, sizeof(rest));
    u32(user + MapId, 23 + visit);
    run(api, instance, host, 80);
    assert(image_ready && !town_stitched());
#else
    (void)api; (void)instance; (void)host; (void)user; (void)battle; (void)monitor; (void)controller;
#endif
}

static void test_extras(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                        int bias) {
    const uint64_t user = 0x500, battle = 0x600, ui = 0x700, monitor = 0x800, member = 0x1000;
    heap = HeapStart;
    store_count = 0;
    wrong_dimensions = 0;
    details_flag = theme_flag = zoom_flag = 0;
    memset(memory + HeapStart, 0, sizeof(memory) - HeapStart);

    /* message table */
    static const char *const messages[] = {
        "MSG_MON_NAME_1", "Goblin", "MSG_MON_NAME_22", "Wolf", "MSG_MAP_NAME_3", "Brightwater",
        "MSG_MON_NAME_300", "Ogre", "A", "Single", "MSG_UNUSED_X", "Unused",
    };
    uint64_t manager = take(0x60);
    u64(ClassMessage + StaticFields, guest + ClassMessage + 0x40);
    u64(ClassMessage + 0x40, guest + manager);
    u64(manager + MessageDictionary, make_messages(messages, 6, bias));

    /* ---- field: party ailments and HP states ---- */
    u32(battle + BattleActive, 0);
    u32(user + AreaType, 1);
    u32(user + MapId, 9);
    u32(member + CurrentHp, 25);
    run(api, instance, host, 1);
    assert(num("party.0.ok") == 1 && !num("party.0.low") && !num("party.0.ko"));
    assert(!num("party.0.ailing") && same_text(txt("party.0.status"), ""));
    assert(!num("battle.active") && !num("enemy.0.present"));

    uint64_t ailments[3] = {
        make_condition(ID(condition_labels, "Poison"), 0),
        make_condition(ID(condition_labels, "Sleep"), 0),
        make_condition(ID(condition_labels, "Poison"), 0),
    };
    uint64_t ailment_list = make_list(ailments, 3);
    u64(member + ConditionList, ailment_list);
    u32(member + CurrentHp, 10);
    run(api, instance, host, 1);
    assert(same_text(txt("party.0.status"), "Poison, Sleep") && num("party.0.ailing") == 1);
    assert(num("party.0.low") == 1 && !num("party.0.ok") && !num("party.0.ko") && hp == 10);
    u32(member + CurrentHp, 11);          /* 11 of 40 is above a quarter */
    run(api, instance, host, 1);
    assert(num("party.0.ok") == 1 && !num("party.0.low"));
    /* one ailment cured, then all of them */
    u32((ailment_list - guest) + ListCount, 1);
    run(api, instance, host, 1);
    assert(same_text(txt("party.0.status"), "Poison"));
    u32((ailment_list - guest) + ListCount, 0);
    run(api, instance, host, 1);
    assert(same_text(txt("party.0.status"), "") && !num("party.0.ailing"));
    /* KO: by condition and by zero HP */
    uint64_t ko = make_condition(ID(condition_labels, "KO"), 1);
    u64(member + ConditionList, make_list(&ko, 1));
    u32(member + CurrentHp, 0);
    run(api, instance, host, 1);
    assert(num("party.0.ko") == 1 && !num("party.0.low") && !num("party.0.ok"));
    assert(same_text(txt("party.0.status"), "KO"));
    u64(member + ConditionList, 0);
    run(api, instance, host, 1);
    assert(num("party.0.ko") == 1 && same_text(txt("party.0.status"), "KO"));
    u32(member + CurrentHp, 25);
    run(api, instance, host, 1);
    assert(num("party.0.ok") == 1 && same_text(txt("party.0.status"), ""));
    /* party change: the member leaves, nothing stale stays behind */
    u32(0xa00 + ListCount, 0);
    run(api, instance, host, 1);
    assert(!num("party.0.present") && !num("party.0.ok") && !num("party.0.low") &&
           !num("party.0.ko") && !num("party.0.ailing"));
    u32(0xa00 + ListCount, 1);
    run(api, instance, host, 1);
    assert(num("party.0.present") == 1 && num("party.0.ok") == 1);

    /* ---- level, MP and spell charges ---- */
    const uint64_t stats = 0x1500;        /* the member's save record, set up by the caller */
    u32(member + TempLevel, 0);           /* start clean: this test runs once per table layout */
    u32(stats + AddLevel, 0);
    u32(member + CurrentMp, 0);
    u32(member + BaseMaxMp, 0);
    u64(user + UserSave, 0);
    run(api, instance, host, InfoPeriod);
    assert(!num("party.0.mp_show") && !num("party.0.level_show"));
    u32(member + TempLevel, 12);
    u32(stats + AddLevel, 1);
    u32(member + CurrentMp, 30);
    u32(member + BaseMaxMp, 40);
    u32(stats + AddMaxMp, 5);
    run(api, instance, host, InfoPeriod);
    /* II has no character levels: nothing is shown there */
    assert(num("party.0.level_show") == HasLevels && num("party.0.level") == (HasLevels ? 13 : 0));
    assert(num("party.0.mp_show") == 1 && same_text(txt("party.0.mp"), "MP 30 / 45"));
    u32(member + CurrentMp, 50);          /* a boosted current value never exceeds the maximum shown */
    run(api, instance, host, InfoPeriod);
    assert(same_text(txt("party.0.mp"), "MP 50 / 50"));
    int base_charges[] = {1, 4, 2, 2, 3, 0}, spare_charges[] = {3, 1}, left_charges[] = {1, 3, 2, 0};
    u64(member + MpCountBase, make_resistances(base_charges, 3));
    u64(member + MpCounts, make_resistances(left_charges, 2));
    run(api, instance, host, InfoPeriod);
    /* charges replace MP in the two games that count magic that way, and are ignored elsewhere */
    assert(same_text(txt("party.0.mp"), SpellCharges ? "Spells 3-0" : "MP 50 / 50"));
    u64(member + MpCountAdd, make_resistances(spare_charges, 1));
    run(api, instance, host, InfoPeriod);
    assert(same_text(txt("party.0.mp"), SpellCharges ? "Spells 3-0-0" : "MP 50 / 50"));
    u64(member + MpCountBase, 0);
    u64(member + MpCountAdd, 0);
    u64(member + MpCounts, 0);
    u32(member + CurrentMp, 0);
    u32(member + BaseMaxMp, 0);
    u32(stats + AddMaxMp, 0);
    run(api, instance, host, InfoPeriod);
    assert(!num("party.0.mp_show"));      /* no MP at all: no line */
    u32(0xa00 + ListCount, 0);            /* member gone: level and MP go with them */
    run(api, instance, host, InfoPeriod);
    assert(!num("party.0.level_show") && !num("party.0.mp_show"));
    u32(0xa00 + ListCount, 1);
    u32(member + CurrentMp, 7);
    u32(member + BaseMaxMp, 9);
    run(api, instance, host, InfoPeriod);
    assert(same_text(txt("party.0.mp"), "MP 7 / 9") && num("party.0.level") == (HasLevels ? 13 : 0));
    assert(!num("party.0.levelup"));      /* a member appearing with a level is not a level-up */
    u32(member + TempLevel, 13);          /* level 13 -> 14 while in the party */
    run(api, instance, host, InfoPeriod);
    assert(num("party.0.levelup") == HasLevels && num("party.0.level") == (HasLevels ? 14 : 0));
    run(api, instance, host, LevelUpTicks);
    assert(!num("party.0.levelup"));      /* the flash ends on its own */
    u32(member + TempLevel, 12);
    run(api, instance, host, InfoPeriod);
    assert(!num("party.0.levelup"));      /* a level going down is not announced */

    /* ---- gil, play time and steps ---- */
    assert(!num("info.show"));
    uint64_t record = take(0x100);
    double played = 3725.0;               /* 1 h 2 min 5 s */
    u32(record + SaveGil, 1234);
    put(record + SavePlayTime, &played, sizeof(played));
    u32(record + SaveSteps, 987);
    u64(user + UserSave, guest + record);
    run(api, instance, host, 1);
    assert(num("info.show") == 1 && same_text(txt("info.text"), "Gil 1234   Time 1:02"));
    u32(record + SaveGil, 1200);
    run(api, instance, host, 1);
    assert(same_text(txt("info.text"), "Gil 1200 (-34)   Time 1:02"));   /* the change shows for a moment */
    u32(record + SaveGil, 1250);
    run(api, instance, host, 1);
    assert(same_text(txt("info.text"), "Gil 1250 (+50)   Time 1:02"));
    u32(record + SaveGil, 1200);
    run(api, instance, host, GilTicks + 1);
    assert(same_text(txt("info.text"), "Gil 1200   Time 1:02"));
    u32(record + SaveGil, (uint32_t)-5);  /* nonsense values are left out, not shown */
    run(api, instance, host, 1);
    assert(same_text(txt("info.text"), "Time 1:02"));
    u32(record + SaveGil, 1200);
    run(api, instance, host, 1);          /* a value after none is not a change */
    assert(same_text(txt("info.text"), "Gil 1200   Time 1:02"));

    /* ---- theme: the saved switch, kept inside the known themes ---- */
    assert(num("theme") == 0);
    theme_flag = 2;
    run(api, instance, host, 1);
    assert(num("theme") == 2);
    theme_flag = ThemeCount;
    run(api, instance, host, 1);
    assert(num("theme") == 0);
    theme_flag = 0;

    /* ---- field to battle ---- */
    int battles_before = (int)num("session.battles"), defeated_before = (int)num("session.defeated");
    int64_t dealt_before = num("stats.dealt"), taken_before = num("stats.taken"), gil_before = num("stats.gil");
    assert(!num("battle.summary_show") && !num("battle.reward_show"));
    foe_exp = foe_gil = 6;
    FakeFoe goblin_a = make_enemy("MSG_MON_NAME_1", 8, 8);
    FakeFoe goblin_b = make_enemy("MSG_MON_NAME_1", 8, 8);
    foe_exp = 24;
    foe_gil = 30;
    foe_level = 5;
    foe_attack = 12;
    foe_defense = 4;
    FakeFoe wolf = make_enemy("MSG_MON_NAME_22", 20, 18);
    foe_exp = foe_gil = foe_level = foe_attack = foe_defense = 0;
    u32(wolf.parameter + TempMaxHp, 2);
    int resist[] = {
        ID(attribute_labels, "Fire"), ResistWeak, ID(attribute_labels, "Lightning"), ResistHalf,
        ID(attribute_labels, "Earth"), ResistAbsorb, 9999, ResistWeak,
    };
    u64(wolf.parameter + ResistAttributes, make_resistances(resist, 4));
    uint64_t foes[3] = {goblin_a.object, goblin_b.object, wolf.object};
    uint64_t enemy_list = make_list(foes, 3);
    uint64_t status = take(0x40), info = take(0x40);
    u64(battle + BattleStatus, guest + status);
    u64(status + StatusInfo, guest + info);
    u64(info + BattleEnemies, enemy_list);
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(num("battle.active") == 1 && num("battle.enemies") == 3 && !image_ready);
    assert(same_text(txt("enemy.0.name"), "Goblin A") && same_text(txt("enemy.1.name"), "Goblin B"));
    assert(same_text(txt("enemy.2.name"), "Wolf"));
    assert(num("enemy.0.hp") == 8 && num("enemy.0.max_hp") == 8 && num("enemy.2.hp") == 20 &&
           num("enemy.2.max_hp") == 20 && num("enemy.2.alive") == 1 && !num("enemy.3.present"));
    assert(ready && hp == 25);            /* party HP stays live beside the enemies */
    assert(!num("enemy.0.target") && !num("enemy.1.target") && !num("enemy.2.target"));
    assert(!num("enemy.2.note_show") && !num("battle.details"));   /* details are off by default */
    /* whole-fight summary, session count, and no hit number before anything changed */
    assert(num("battle.summary_show") == 1 && same_text(txt("battle.summary"), "Left 3 of 3   Total HP 36 / 36"));
    assert(!num("battle.reward_show"));   /* what the enemies carry belongs to the details switch */
    assert(num("session.battles") == battles_before + 1 && num("session.show") == 1);
    assert(num("enemy.0.fine") == 1 && !num("enemy.0.low") && !num("enemy.0.hurt") && !num("enemy.0.healed"));
    assert(!num("party.0.hurt") && !num("party.0.healed"));
    /* bars start exactly on the real value, no slide-in */
    assert(num("enemy.0.bar") == 8 * 64 && num("enemy.0.bar_max") == 8 * 64 && num("enemy.2.bar") == 20 * 64);
    assert(num("party.0.bar") == 25 * 64 && num("party.0.bar_max") == num("party.0.max_hp") * 64);
    assert(same_text(txt("battle.stats"), "Time 0:00   Dealt 0   Taken 0") && !num("recap.show"));

    /* damage, then death of one of two enemies with the same name */
    u32(goblin_b.parameter + CurrentHp, 3);
    u32(member + CurrentHp, 22);
    run(api, instance, host, 1);
    assert(num("enemy.1.hp") == 3 && num("enemy.0.hp") == 8 && hp == 22);
    /* the change shows as a number on that row only, damage on enemy and party alike */
    assert(num("enemy.1.hurt") == 1 && same_text(txt("enemy.1.hit"), "-5") && !num("enemy.0.hurt"));
    assert(num("party.0.hurt") == 1 && same_text(txt("party.0.hit"), "-3") && !num("party.0.healed"));
    assert(num("enemy.1.fine") == 1 && same_text(txt("battle.summary"), "Left 3 of 3   Total HP 31 / 36"));
    assert(same_text(txt("battle.stats"), "Time 0:00   Dealt 5   Taken 3"));
    /* the bars glide: after one sample they are between the old and the new value */
    assert(num("enemy.1.bar") < 8 * 64 && num("enemy.1.bar") > 3 * 64 && num("enemy.0.bar") == 8 * 64);
    assert(num("party.0.bar") < 25 * 64 && num("party.0.bar") > 22 * 64);
    /* the numbers roll with the bars and never leave the range between old and new */
    assert(num("enemy.1.roll") >= 3 && num("enemy.1.roll") <= 8 && num("party.0.roll") >= 22 &&
           num("party.0.roll") <= 25 && num("enemy.0.roll") == 8);
    {
        int64_t last_bar = num("enemy.1.bar");
        for (int i = 0; i < 40; ++i) {    /* never overshoots, never turns back, arrives */
            run(api, instance, host, 1);
            assert(num("enemy.1.bar") <= last_bar && num("enemy.1.bar") >= 3 * 64);
            last_bar = num("enemy.1.bar");
        }
        assert(last_bar == 3 * 64 && num("party.0.bar") == 22 * 64 && num("enemy.1.hp") == 3);
        assert(num("enemy.1.roll") == 3 && num("party.0.roll") == 22);   /* and end on the real value */
    }
    u32(goblin_b.parameter + CurrentHp, 2);           /* a quarter or less: amber */
    run(api, instance, host, 1);
    assert(num("enemy.1.low") == 1 && !num("enemy.1.fine") && same_text(txt("enemy.1.hit"), "-1"));
    u32(goblin_b.parameter + CurrentHp, 3);           /* healed by one */
    u32(member + CurrentHp, 25);
    run(api, instance, host, 1);
    assert(num("enemy.1.healed") == 1 && !num("enemy.1.hurt") && same_text(txt("enemy.1.hit"), "+1"));
    assert(num("party.0.healed") == 1 && same_text(txt("party.0.hit"), "+3") && num("enemy.1.fine") == 1);
    run(api, instance, host, HitTicks);               /* the numbers go away on their own */
    assert(!num("enemy.1.healed") && !num("enemy.1.hurt") && !num("party.0.healed") && !num("party.0.hurt"));
    u32(member + CurrentHp, 22);
    run(api, instance, host, 1);
    assert(num("session.defeated") == defeated_before);
    /* healing is not damage dealt or taken; the second loss of 3 HP is */
    assert(same_text(txt("battle.stats"), "Time 0:02   Dealt 6   Taken 6"));
    /* the session records add up across fights; the biggest single hit so far is 5 or more */
    assert(num("stats.dealt") == dealt_before + 6 && num("stats.taken") == taken_before + 6);
    assert(num("stats.best") >= 5 && num("stats.gil") == gil_before);
    u32(goblin_a.parameter + CurrentHp, 0);
    run(api, instance, host, 1);
    assert(num("enemy.0.down") == 1 && !num("enemy.0.alive") && num("enemy.0.hp") == 0);
    assert(num("session.defeated") == defeated_before + 1 && !num("enemy.0.fine") && !num("enemy.0.low"));
    assert(same_text(txt("battle.summary"), "Left 2 of 3   Total HP 23 / 36"));
    assert(num("enemy.1.alive") == 1 && same_text(txt("enemy.1.name"), "Goblin B"));
    /* the game drops the dead one from its list: rows and letters must not move */
    uint64_t remaining[2] = {goblin_b.object, wolf.object};
    u64(info + BattleEnemies, make_list(remaining, 2));
    run(api, instance, host, 1);
    assert(num("battle.enemies") == 3 && num("enemy.0.down") == 1 && num("enemy.0.present") == 1);
    assert(num("session.defeated") == defeated_before + 1);   /* a death is counted once */
    assert(same_text(txt("enemy.0.name"), "Goblin A") && same_text(txt("enemy.1.name"), "Goblin B"));
    assert(num("enemy.1.hp") == 3 && num("enemy.2.hp") == 20);

    /* ---- targeting ---- */
    uint64_t manager_ui = take(0x100), menu = take(0x80), information = take(0x80);
    uint64_t select = take(0x140), machine = take(0x40), state = take(0x20), cursor = take(0x60);
    u64(ClassBattleUi + StaticFields, guest + ClassBattleUi + 0x40);
    u64(ClassBattleUi + 0x40, guest + manager_ui);
    u64(manager_ui + BattleUiController, guest + menu);
    u64(menu + MenuInformation, guest + information);
    u64(information + InformationTarget, guest + select);
    u64(select + TargetMachine, guest + machine);
    u64(machine + MachineCurrent, guest + state);
    u64(select + TargetCursor, guest + cursor);
    u32(state + StateTag, 0);
    run(api, instance, host, 1);
    assert(!num("enemy.1.target") && !num("enemy.2.target"));
    u32(state + StateTag, TargetStateEnemy);
    u32(cursor + CursorIndex, 0);
    run(api, instance, host, 1);
    assert(num("enemy.1.target") == 1 && !num("enemy.2.target") && !num("enemy.0.target"));
    u32(cursor + CursorIndex, 1);
    run(api, instance, host, 1);
    assert(!num("enemy.1.target") && num("enemy.2.target") == 1);
    u32(cursor + CursorIndex, 5);         /* out of range: no highlight rather than a wrong one */
    run(api, instance, host, 1);
    assert(!num("enemy.1.target") && !num("enemy.2.target"));
    u32(state + StateTag, TargetStateEnemyAll);
    run(api, instance, host, 1);
    assert(num("enemy.1.target") == 1 && num("enemy.2.target") == 1 && !num("enemy.0.target"));
    u32(state + StateTag, TargetStateAll);
    run(api, instance, host, 1);
    assert(num("enemy.1.target") == 1 && num("enemy.2.target") == 1);
    /* the controller's own candidate list, in a different order, wins */
    uint64_t reversed[2] = {wolf.object, goblin_b.object};
    u64(select + TargetEnemies, make_list(reversed, 2));
    u32(state + StateTag, TargetStateEnemy);
    u32(cursor + CursorIndex, 0);
    run(api, instance, host, 1);
    assert(num("enemy.2.target") == 1 && !num("enemy.1.target"));
    /* an enemy the game marks untargetable is skipped, as in the game */
    uint64_t hidden = make_condition(0, 1);
    u64(wolf.parameter + ConditionList, make_list(&hidden, 1));
    run(api, instance, host, 1);
    assert(num("enemy.1.target") == 1 && !num("enemy.2.target"));
    u64(wolf.parameter + ConditionList, 0);
    u32(state + StateTag, 0);
    run(api, instance, host, 1);
    assert(!num("enemy.1.target") && !num("enemy.2.target"));

    /* ---- enemy ailments: shown without the details switch, gone when cured ---- */
    uint64_t foe_ailments[2] = {make_condition(ID(condition_labels, "Poison"), 0),
                                make_condition(ID(condition_labels, "Sleep"), 0)};
    uint64_t foe_ailment_list = make_list(foe_ailments, 2);
    u64(wolf.parameter + ConditionList, foe_ailment_list);
    run(api, instance, host, 1);
    assert(num("enemy.2.note_show") == 1 && same_text(txt("enemy.2.note"), "Poison, Sleep"));
    assert(!num("enemy.1.note_show") && !num("enemy.0.note_show"));
    u32((foe_ailment_list - guest) + ListCount, 1);

    /* ---- optional details ---- */
    details_flag = 1;
    run(api, instance, host, 1);
    assert(num("battle.details") == 1 && num("enemy.2.note_show") == 1);
    assert(num("battle.reward_show") == 1 && same_text(txt("battle.reward"),
           HasLevels ? "Enemies carry 36 EXP, 42 gil" : "Enemies carry 42 gil"));
    assert(same_text(txt("enemy.2.note"), "Poison   Lv 5   Atk 12   Def 4   Weak: Fire   Resists: Lightning, Earth (absorbs)"));
    assert(!num("enemy.1.note_show") && !num("enemy.0.note_show"));
    u64(wolf.parameter + ConditionList, 0);
    run(api, instance, host, 1);
    assert(same_text(txt("enemy.2.note"), "Lv 5   Atk 12   Def 4   Weak: Fire   Resists: Lightning, Earth (absorbs)"));
    details_flag = 0;
    run(api, instance, host, 1);
    assert(!num("enemy.2.note_show") && !num("battle.details"));
    assert(same_text(txt("info.text"), "Gil 1200   Time 1:02"));   /* gil line stays live in battle */

    /* ---- battle exit, then a new encounter ---- */
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);
    assert(!num("battle.active") && !num("battle.enemies"));
    assert(!num("battle.summary_show") && !num("battle.reward_show") && !num("enemy.1.fine"));
    assert(num("hist.0.show") == 1 && same_text(txt("hist.0.text"), "0:02   Dealt 14   Taken 6"));
    /* the recap takes the session line's place for a while, with the gil gained */
    assert(num("recap.show") == 1 && !num("session.show") && same_text(txt("recap.text"), "Last fight 0:02"));
    u32(record + SaveGil, 1218);
    run(api, instance, host, 1);
    assert(same_text(txt("recap.text"), "Last fight 0:02   +18 gil"));
    assert(num("stats.gil") == gil_before + 18 && num("stats.best") >= 8);   /* the goblin's last 8 HP */
    run(api, instance, host, RecapTicks);
    assert(!num("recap.show") && num("session.show") == 1);
    u32(record + SaveGil, 1300);          /* gil found outside a fight is not fight gil */
    run(api, instance, host, 1);
    assert(num("stats.gil") == gil_before + 18);
    u32(record + SaveGil, 1200);
    run(api, instance, host, GilTicks + 1);
    assert(same_text(txt("session.text"), "") == 0);          /* the session line stays after the fight */
    for (int i = 0; i < EnemySlots; ++i) {
        char key[40];
        slot_key(key, "enemy.", i, ".present");
        assert(!num(key));
    }
    FakeFoe ogre = make_enemy("MSG_MON_NAME_300", 100, 100);
    FakeFoe nameless = make_enemy("MSG_NOT_IN_TABLE", 5, 5);
    uint64_t second[2] = {ogre.object, nameless.object};
    u64(info + BattleEnemies, make_list(second, 2));
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(num("battle.enemies") == 2 && same_text(txt("enemy.0.name"), "Ogre"));
    assert(num("session.battles") == battles_before + 2 && !num("enemy.0.hurt") && !num("enemy.0.healed"));
    assert(same_text(txt("battle.summary"), "Left 2 of 2   Total HP 105 / 105"));
    assert(same_text(txt("battle.stats"), "Time 0:00   Dealt 0   Taken 0") && !num("recap.show"));
    /* enemy log: one row per kind, in the order met; the nameless one is listed as "Enemy" */
    assert(!num("log.none") && same_text(txt("log.0.name"), "Goblin") && same_text(txt("log.1.name"), "Wolf"));
    assert(same_text(txt("log.0.line"), "HP 8   Met 2   Defeated 1"));   /* two goblins met, one killed */
    assert(same_text(txt("log.1.line"), "HP 20   Met 1   Defeated 0") && !num("log.1.extra_show"));
    assert(same_text(txt("log.2.name"), "Ogre") && same_text(txt("log.2.line"), "HP 100   Met 1   Defeated 0"));
    assert(same_text(txt("log.3.name"), "Enemy") && num("log.3.show") == 1 && !num("log.4.show") && !num("log.full"));
    details_flag = 1;                     /* levels and weaknesses only with details on */
    run(api, instance, host, 1);
    assert(num("log.1.extra_show") == 1 &&
           same_text(txt("log.1.extra"), "Lv 5   Weak: Fire   Resists: Lightning, Earth (absorbs)"));
    assert(!num("log.0.extra_show"));
    details_flag = 0;
    run(api, instance, host, 1);
    /* fight history: the fight that just ended, with its gil */
    assert(!num("hist.none") && num("hist.0.show") == 1 && !num("hist.1.show"));
    assert(same_text(txt("hist.0.text"), "0:02   Dealt 14   Taken 6   +18 gil"));
    assert(num("enemy.0.bar") == 100 * 64);   /* a new fight's bars start full, not from the last fight */
    assert(same_text(txt("enemy.1.name"), "Enemy") && num("enemy.0.alive") == 1 && !num("enemy.2.present"));
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);

    /* ---- minimap restored after battle; marker easing ---- */
    float spot[2] = {40.0f, -80.0f};
    put(monitor + MonitorPosition, spot, sizeof(spot));
    run(api, instance, host, 30);
    assert(image_ready && num("minimap.marker") == 1);
    int home_x = PX(40.0f, FieldSide), home_y = PX(-80.0f, FieldSide);
    assert(marker_x == home_x && marker_y == home_y);
    int before_requests = requests;
    spot[0] = 56.0f;                      /* one 16 px step to the right */
    put(monitor + MonitorPosition, spot, sizeof(spot));
    run(api, instance, host, 1);
    int goal_x = PX(56.0f, FieldSide);
    assert(marker_x > home_x && marker_x < goal_x && marker_y == home_y);
    int last = marker_x;
    for (int i = 0; i < 40; ++i) {        /* never overshoots, never goes back */
        run(api, instance, host, 1);
        assert(marker_x >= last && marker_x <= goal_x);
        last = marker_x;
    }
    assert(marker_x == goal_x);
    /* one 16 px step leaves one dot behind, where the marker started */
    assert(num("trail.1.show") == 1 && num("trail.1.x") == home_x && num("trail.1.y") == home_y &&
           !num("trail.2.show"));
    assert(requests - before_requests <= 2);   /* 41 samples: never more than one capture per 33 */
    spot[0] = -200.0f;                    /* teleport: snap, no slide across the map */
    put(monitor + MonitorPosition, spot, sizeof(spot));
    run(api, instance, host, 1);
    assert(marker_x == PX(-200.0f, FieldSide));
    assert(!num("trail.1.show"));         /* no dots across a teleport */
    spot[0] = -190.0f;                    /* area change while a slide is under way */
    put(monitor + MonitorPosition, spot, sizeof(spot));
    run(api, instance, host, 1);
    u32(user + MapId, 10);
    spot[0] = -180.0f;
    put(monitor + MonitorPosition, spot, sizeof(spot));
    run(api, instance, host, 1);
    assert(!image_ready && !num("minimap.marker") && !num("trail.1.show"));
    run(api, instance, host, 30);
    assert(image_ready && marker_x == PX(-180.0f, FieldSide));

    /* ---- world map: wraparound and landmarks ---- */
    static const float places[5][2] = {
        {410.0f, 420.0f}, {100.0f, 700.0f}, {600.0f, 600.0f}, {300.0f, 300.0f}, {405.0f, 395.0f},
    };
    uint64_t points[5];
    int sign_values[2][4] = {{0}, {0}};
    sign_values[0][ShopSignTypeIndex] = ID(shop_labels, "Inn");
    sign_values[1][ShopSignTypeIndex] = ID(shop_labels, "Weapons");
    uint64_t signs[3] = {make_master(NULL, sign_values[0], 4), make_master(NULL, sign_values[1], 4),
                         make_master(NULL, sign_values[0], 4)};
    for (int i = 0; i < 5; ++i) {
        uint64_t point = take(0x80);
        put(point + PointPosition, places[i], 8);
        memory[point + PointEnabled] = i != 3;            /* point 3: not revealed by the game */
        memory[point + PointIconOff] = i == 2;            /* point 2: icon switched off */
        memory[point + PointVisited] = i != 4;            /* point 4: on the map but not visited */
        u32(point + PointIcon, i == 1 ? 7 : i == 4 ? 5 : 1);   /* gate, exit, places */
        if (!i) {
            u64(point + PointName, make_string("MSG_MAP_NAME_3"));
            u64(point + PointShops, make_list(signs, 3));
            u32(point + PointTreasure + TreasureMax, 5);
            u32(point + PointTreasure + TreasureValue, 2);
        }
        points[i] = guest + point;
    }
    uint64_t overlay = take(0x100);
    u64(overlay + OverlayPoints, make_array(points, 5));
    u64(ui + GpsOverlay, guest + overlay);
    float world_spot[2] = {790.0f, 400.0f};
    put(monitor + MonitorPosition, world_spot, sizeof(world_spot));
    u32(user + AreaType, 0);
    u32(user + MapId, 11);
    run(api, instance, host, 60);
    assert(image_ready && marker_x == PX(390.0f, WorldSide) && marker_y == 0);
    assert(num("landmark.any") == 1 && num("lm.0.place") == 1 && num("lm.0.x") == 10 * MarkerSpan / WorldSide &&
           num("lm.0.y") == 20 * MarkerSpan / WorldSide);
    assert(num("lm.1.gate") == 1 && num("lm.1.x") == -300 * MarkerSpan / WorldSide);
    /* third shown point is the unvisited exit: a plain grey square, not an exit square */
    assert(num("lm.2.dim") == 1 && !num("lm.2.exit") && !num("lm.2.place") && !num("lm.0.dim"));
    assert(!num("lm.3.place") && !num("lm.3.exit") && !num("lm.3.gate"));
    assert(!num("landmark.near"));
    /* four places are on the map (one has its icon off), three of them visited */
    assert(num("landmark.progress_show") == 1 && same_text(txt("landmark.progress"), "Visited 2 of 3"));
    world_spot[0] = 795.0f;               /* a normal step east */
    put(monitor + MonitorPosition, world_spot, sizeof(world_spot));
    run(api, instance, host, 1);
    assert(marker_x >= PX(390.0f, WorldSide) && marker_x <= PX(395.0f, WorldSide));
    world_spot[0] = 5.0f;                 /* wraps to the west edge: must snap */
    put(monitor + MonitorPosition, world_spot, sizeof(world_spot));
    run(api, instance, host, 1);
    assert(marker_x == PX(-395.0f, WorldSide));
    world_spot[0] = 400.0f;
    world_spot[1] = 410.0f;               /* standing next to Brightwater */
    put(monitor + MonitorPosition, world_spot, sizeof(world_spot));
    run(api, instance, host, 2);
    assert(num("landmark.near") == 1 && same_text(txt("landmark.name"), "Brightwater"));
    assert(num("landmark.shops_known") == 1 && same_text(txt("landmark.shops"), "Inn, Weapons"));
    assert(num("landmark.chests_known") == 1 && same_text(txt("landmark.chests"), "Chests 2 / 5"));
    u32((points[0] - guest) + PointTreasure + TreasureValue, 3);   /* a chest is opened */
    run(api, instance, host, LandmarkPeriod + 1);
    assert(same_text(txt("landmark.chests"), "Chests 3 / 5"));
    u32((points[0] - guest) + PointTreasure + TreasureMax, 0);     /* a place with no chests: no line */
    run(api, instance, host, LandmarkPeriod + 1);
    assert(!num("landmark.chests_known"));
    u32((points[0] - guest) + PointTreasure + TreasureMax, 5);
    /* the game reveals point 3 later: it appears at the next landmark pass */
    memory[(points[3] - guest) + PointEnabled] = 1;
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("lm.2.place") == 1 && num("lm.3.dim") == 1 && !num("lm.3.exit"));
    /* an unvisited place gives no name, shops or chest count, even when it is the nearest */
    memory[(points[0] - guest) + PointVisited] = 0;
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("lm.0.dim") == 1 && !num("lm.0.place") && !num("landmark.near") &&
           !num("landmark.shops_known") && !num("landmark.chests_known"));
    memory[(points[0] - guest) + PointVisited] = 1;   /* visited: the name comes back */
    memory[(points[4] - guest) + PointVisited] = 1;
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("lm.0.place") == 1 && num("landmark.near") == 1 && num("lm.3.exit") == 1 && !num("lm.3.dim"));
    assert(same_text(txt("landmark.name"), "Brightwater") && same_text(txt("landmark.chests"), "Chests 3 / 5"));
    /* battle on the world map hides map, marker and landmarks, then restores them */
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(!image_ready && !num("minimap.marker") && !num("lm.0.place") && !num("landmark.near"));
    assert(num("battle.active") == 1 && num("battle.enemies") == 2);
    u32(battle + BattleActive, 0);
    run(api, instance, host, 60);
    assert(image_ready && num("minimap.marker") == 1 && num("lm.0.place") == 1 && !num("battle.active"));
    /* zoomed world map: the window follows the party at 4 px per picture pixel.
     * Brightwater, a few pixels away, is drawn four times as far from the marker;
     * the far gate is outside the window and is not drawn. */
    zoom_flag = 2;
    run(api, instance, host, 2);
    int first_x, first_y, across;
    runtime_window(WorldSide, &first_x, &first_y, &across);
    assert(num("map.zoomed") == 1 && num("map.level") == 2 && across == 176);
    assert(first_x == num("map.sx") && first_y == num("map.sy") && first_x == 312 && first_y == 322);
    assert(marker_x == 2 && marker_y == 2);
    assert(num("lm.0.place") == 1 && num("lm.0.x") == 40 && num("lm.0.y") == 40 && !num("lm.1.gate"));
    zoom_flag = 0;
    run(api, instance, host, 1);
    assert(!num("map.zoomed") && map_zoom == 1.0 && num("lm.1.gate") == 1 &&
           num("lm.0.x") == 10 * MarkerSpan / WorldSide);
    /* leaving the world map clears the landmarks */
    u32(user + AreaType, 1);
    u32(user + MapId, 12);
    run(api, instance, host, 1);
    assert(!num("lm.0.place") && !num("lm.1.gate") && !num("landmark.near") && !num("landmark.any"));
    assert(!num("lm.3.dim") && !num("lm.3.exit") && !num("landmark.progress_show"));
    assert(!num("landmark.chests_known"));
    /* ---- inside a place: its world-map point names it ---- */
    u32((points[0] - guest) + PointAreaId, 77);
    u32(user + AreaId, 77);
    float walk[2] = {0.0f, 0.0f};
    put(monitor + MonitorPosition, walk, sizeof(walk));
    run(api, instance, host, 80);
    assert(image_ready && num("minimap.marker") == 1 && marker_x == 0 && marker_y == 0);
    assert(num("landmark.near") == 1 && same_text(txt("landmark.name"), "Brightwater"));
    assert(same_text(txt("landmark.shops"), "Inn, Weapons") && same_text(txt("landmark.chests"), "Chests 3 / 5"));
    assert(!num("landmark.any") && !num("lm.0.place") && !num("landmark.progress_show"));
    assert(!num("map.zoomed") && map_zoom == 1.0 && map_cx == 0.5 && map_cy == 0.5);
    u32(user + MapId, 13);                        /* a door inside the same place: the line stays */
    run(api, instance, host, 1);
    assert(!image_ready && num("landmark.near") == 1 && same_text(txt("landmark.name"), "Brightwater") &&
           same_text(txt("landmark.chests"), "Chests 3 / 5"));
    run(api, instance, host, 80);
    assert(image_ready && num("landmark.near") == 1 && marker_x == 0);

    /* ---- even marker speed ----
     * A position that moves one tile every 16 samples: from the second step on
     * the marker advances 1 or 2 pixels on every single sample. */
    for (int step = 0; step < 4; ++step) {
        walk[0] += 16.0f;
        put(monitor + MonitorPosition, walk, sizeof(walk));
        for (int i = 0; i < 16; ++i) {
            int before = marker_x;
            run(api, instance, host, 1);
            if (step >= 1) assert(marker_x - before >= 1 && marker_x - before <= 2);
        }
    }
    run(api, instance, host, 20);
    assert(marker_x == PX(64.0f, FieldSide) && marker_y == 0);
    /* a position that changes on every sample: the marker catches up without a
     * jump (never more than 4 px in a sample) and is then followed exactly */
    for (int i = 0; i < 70; ++i) {
        int before = marker_y;
        walk[1] += 1.0f;
        put(monitor + MonitorPosition, walk, sizeof(walk));
        run(api, instance, host, 1);
        assert(marker_y >= before && marker_y - before <= 4 && marker_y <= PX(walk[1], FieldSide));
        if (i >= 30) assert(marker_y == PX(walk[1], FieldSide) && marker_x == PX(64.0f, FieldSide));
    }
    /* a diagonal tile arriving as two changes on consecutive samples must not snap */
    run(api, instance, host, 60);
    for (int step = 0; step < 3; ++step) {
        for (int i = 0; i < 16; ++i) {
            int before_x = marker_x, before_y = marker_y;
            if (i == 0) walk[0] += 16.0f;
            if (i == 1) walk[1] += 16.0f;
            put(monitor + MonitorPosition, walk, sizeof(walk));
            run(api, instance, host, 1);
            assert(marker_x - before_x >= 0 && marker_x - before_x <= 4 &&
                   marker_y - before_y >= 0 && marker_y - before_y <= 4);
        }
    }
    run(api, instance, host, 30);
    assert(marker_x == PX(walk[0], FieldSide) && marker_y == PX(walk[1], FieldSide));
    /* walking on after a half-second stop takes no longer than a usual step */
    walk[0] += 16.0f;
    put(monitor + MonitorPosition, walk, sizeof(walk));
    run(api, instance, host, 16);
    assert(marker_x == PX(walk[0], FieldSide));
    /* walking holds the next map capture back; standing lets it through */
    int held = requests;
    for (int i = 0; i < 100; ++i) {
        walk[1] += i % 2 ? 0.5f : -0.5f;
        put(monitor + MonitorPosition, walk, sizeof(walk));
        run(api, instance, host, 1);
    }
    assert(requests - held <= 1);
    held = requests;
    run(api, instance, host, 70);
    assert(requests - held >= 1 && requests - held <= 3);

    /* ---- zoomed view ---- */
    walk[0] = 10.0f;
    walk[1] = -20.0f;
    put(monitor + MonitorPosition, walk, sizeof(walk));
    zoom_flag = 1;
    run(api, instance, host, 80);
    runtime_window(FieldSide, &first_x, &first_y, &across);
    /* the app shows exactly the window the module placed things in: 2 px per picture pixel */
    assert(num("map.zoomed") == 1 && num("map.level") == 1 && across == 352);
    assert(first_x == num("map.sx") && first_y == num("map.sy"));
    assert(marker_x == 1 && marker_y == 1);        /* the marker sits in the middle */
    int origin = (int)num("map.sx");
    walk[0] += 5.0f;                              /* five position units = five picture pixels here */
    put(monitor + MonitorPosition, walk, sizeof(walk));
    run(api, instance, host, 80);
    runtime_window(FieldSide, &first_x, &first_y, &across);
    assert(num("map.sx") == origin + 5 && first_x == origin + 5 && marker_x == 1);   /* the map moved, not the marker */
    walk[0] = -260.0f;                            /* west edge: the map stops, the marker walks on */
    put(monitor + MonitorPosition, walk, sizeof(walk));
    run(api, instance, host, 2);
    runtime_window(FieldSide, &first_x, &first_y, &across);
    assert(num("map.sx") == 0 && first_x == 0 && across == 352 && marker_x == -327);
    walk[0] = 260.0f;                             /* east edge */
    put(monitor + MonitorPosition, walk, sizeof(walk));
    run(api, instance, host, 2);
    runtime_window(FieldSide, &first_x, &first_y, &across);
    assert(num("map.sx") == 191 && first_x == 191 && across == 352 && marker_x == 331);
    zoom_flag = 2;                                /* 4 px per picture pixel */
    walk[0] = 10.0f;
    put(monitor + MonitorPosition, walk, sizeof(walk));
    run(api, instance, host, 2);
    runtime_window(FieldSide, &first_x, &first_y, &across);
    assert(across == 176 && first_x == num("map.sx") && first_y == num("map.sy") && marker_x == 2 && marker_y == 2);
    zoom_flag = 9;                                /* a value outside the three levels: whole map */
    run(api, instance, host, 1);
    assert(!num("map.zoomed") && !num("map.level") && marker_x == PX(10.0f, FieldSide));
    zoom_flag = 0;
    u32(user + AreaId, 78);                       /* another place, with no point of its own */
    run(api, instance, host, 80);
    assert(image_ready && !num("landmark.near") && !num("landmark.chests_known"));

    /* ---- encounter meter: only with details on, only with sane numbers ---- */
    uint64_t controller = take(0x200), lot = take(0x40);
    u64(monitor + MonitorHandle, guest + controller);
    u64(controller + FieldEncounter, guest + lot);
    memory[lot + LotEnable] = 1;
    u32(lot + LotRange, 20);
    u32(lot + LotRange + 4, 60);
    u32(lot + LotTarget, 40);
    u32(lot + LotCounter, 10);
    run(api, instance, host, 1);
    assert(!num("encounter.show"));
    details_flag = 1;
    run(api, instance, host, 1);
    assert(!num("encounter.show"));               /* a counter that has not moved on this map: no bar */
    u32(lot + LotCounter, 14);
    run(api, instance, host, 1);
    assert(num("encounter.show") == 1 && num("encounter.value") == 14 && num("encounter.max") == 40);
    u32(lot + LotCounter, 55);
    run(api, instance, host, 1);
    assert(num("encounter.value") == 40);
    u32(lot + LotTarget, 90);                     /* a target kept from another map is still the target */
    run(api, instance, host, 1);
    assert(num("encounter.show") == 1 && num("encounter.max") == 90 && num("encounter.value") == 55);
    u32(lot + LotTarget, 0);                      /* not a sane target: not shown */
    run(api, instance, host, 1);
    assert(!num("encounter.show"));
    u32(lot + LotTarget, 40);
    memory[lot + LotEnable] = 0;                  /* encounters off on this map */
    run(api, instance, host, 1);
    assert(!num("encounter.show"));
    details_flag = 0;

    /* ---- how a fight opens; experience; totals over every session ---- */
    uint64_t pop = take(0x40);
    u64(battle + BattlePop, guest + pop);
    u32(pop + PopFixedState, OpeningBack);
    u32(battle + BattleEscapeType, EscapeAll);
    u32(battle + BattleActive, 1);
    run(api, instance, host, 2);
    assert(num("battle.opening_show") == 1 && same_text(txt("battle.opening"), "Back attack   No escape"));
    assert(!num("encounter.show"));
    u32(pop + PopFixedState, 0);
    run(api, instance, host, 1);
    assert(same_text(txt("battle.opening"), "No escape"));
    u32(battle + BattleEscapeType, 4);            /* only the enemies cannot run */
    run(api, instance, host, 1);
    assert(!num("battle.opening_show"));
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);
    assert(!num("battle.opening_show"));
    assert(num("life.battles") == LifeBattles + num("session.battles") &&
           num("life.defeated") == LifeDefeated + num("session.defeated") &&
           num("life.dealt") == LifeDealt + num("stats.dealt") && num("life.minutes") >= LifeMinutes);
    assert(txt("life.time")[0] == '2' && txt("life.time")[1] == ':');
    int status_values[8] = {0};
    status_values[StatusExpIndex] = 100;          /* experience the character starts with */
    u64(0xd00 + OwnedStatus, make_master(NULL, status_values, 8));
    u32(0x1300 + SaveExp, 1234);
    run(api, instance, host, 1);
    assert(num("party.0.exp") == (HasLevels ? 1334 : 0) && num("party.0.exp_show") == HasLevels);
    u64(0xd00 + OwnedStatus, 0);
    assert(num("party.0.pct") >= 0 && num("party.0.pct") <= 100);
    u32(0x1300 + SaveExp, 0);

    test_town(api, instance, host, user, battle, monitor, controller);

    printf("Passed extras (table layout %d): " STITCH_TEST_NAME "even marker speed, zoomed view, place info inside towns, encounter meter, battle opening, experience, saved totals, ailments and low HP, enemy HP with duplicate names, "
           "damage, death, hit numbers, gliding bars, low enemy HP, fight summary, fight clock, last-fight recap, level-up, session count and records, fight history, enemy log, rolling numbers, marker trail, world progress, gil change, enemy level, targeting, enemy ailments, details switch, battle exit, marker easing, "
           "landmarks, unvisited places, chest counts, level and MP, spell charges, gil and play time, theme.\n", bias);
    if (!bias) {                          /* every name published, for the dashboard check */
        printf("Keys");
        for (int i = 0; i < store_count; ++i) printf(" %s", store[i].name);
        printf("\n");
    }
}
