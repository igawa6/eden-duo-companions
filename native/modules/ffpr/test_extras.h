/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Simulated-memory checks for extras.h, shared by test_ffi_live.c and
 * test_live.c. Runs on the PC only: it proves the logic against a made-up
 * memory image laid out with the title's generated offsets. It cannot prove
 * that the running game really keeps its data there. */

enum { StoreSize = 2048, HeapStart = 0x10000, ClassMessage = 0x7000, ClassBattleUi = 0x7100 };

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
/* Whether the module has published this name at all (without adding it to the
 * list of names, as num and txt do). */
static int published(const char *name) {
    for (int i = 0; i < store_count; ++i)
        if (same_text(store[i].name, name)) return 1;
    return 0;
}
/* The same without adding the name to the list of published names: 0 or "" when
 * the module has not published it. */
static int64_t seen_num(const char *name) {
    for (int i = 0; i < store_count; ++i)
        if (same_text(store[i].name, name)) return store[i].number;
    return 0;
}
static const char *seen_txt(const char *name) {
    for (int i = 0; i < store_count; ++i)
        if (same_text(store[i].name, name)) return store[i].text;
    return "";
}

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

#if FEATURE_MAPINFO
/* A Map master row whose title column holds the given message key. */
static uint64_t make_map_row(const char *title_key) {
    uint64_t at = take(0x20), strings[MapTitleIndex + 1];
    for (int i = 0; i < MapTitleIndex; ++i) strings[i] = make_string("map_asset");
    strings[MapTitleIndex] = make_string(title_key);
    u64(at + MasterStrings, make_array(strings, MapTitleIndex + 1));
    return guest + at;
}
#endif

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
static int foe_boss, foe_columns = 38;   /* its boss column, and how many integer columns its row has */
static int foe_art_asset;

static FakeFoe make_enemy(const char *message_id, int hp, int maximum) {
    FakeFoe foe;
    uint64_t parameter = take(0x200), unit = take(0x60), enemy = take(0x80);
    u32(parameter + CurrentHp, (uint32_t)hp);
    u32(parameter + BaseMaxHp, (uint32_t)maximum);
    u64(unit + UnitParameter, guest + parameter);
    u64(enemy + UnitInfo, guest + unit);
    int carried[ART_MONSTER_ASSET_COLUMN + 1] = {0};
    int columns = foe_art_asset ? ART_MONSTER_ASSET_COLUMN + 1 : foe_columns;
    assert(columns <= (int)(sizeof(carried) / sizeof(*carried)));
    carried[ART_MONSTER_ASSET_COLUMN] = foe_art_asset;
#if FEATURE_FOESTATS
    carried[MonsterBossIndex] = foe_boss;
#endif
    carried[MonsterAttackIndex] = foe_attack;
    carried[MonsterDefenseIndex] = foe_defense;
    carried[MonsterExpIndex] = foe_exp;
    carried[MonsterGilIndex] = foe_gil;
    carried[MonsterLevelIndex] = foe_level;
    u64(enemy + EnemyMaster, make_master(message_id, carried, columns));
    foe.object = guest + enemy;
    foe.parameter = parameter;
    return foe;
}

/* What the dashboard check (build_all.py EMPTY_WHEN_OFF, IMPLIES, EXCLUSIVE_KEYS)
 * relies on, after every sample: a footer or chip text is empty while its switch
 * is off, LAST EXP never shows without a number, and the session line and the
 * recap never show together. */
static void check_chrome_rules(void) {
    static const char *const pairs[][2] = {
        {"foot.gil", "foot.gil_show"}, {"foot.time", "foot.time_show"}, {"foot.exp", "foot.exp_show"},
        {"hud.area", "hud.area_show"}, {"chip.opening", "chip.opening_show"},
    };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(*pairs); ++i)
        assert(num(pairs[i][1]) || !txt(pairs[i][0])[0]);
    assert(!num("foot.exp_last") || num("foot.exp_show"));
    assert(!(num("session.show") && num("recap.show")));
    /* the HUD page (build_all.py EXCLUSIVE, EXCLUSIVE_KEYS): a shown hint or log
     * line has exactly one colour switch and a text, a hidden one none of either */
    static const char *const kinds[] = {".info", ".warn", ".bad", ".good", ".muted"};
    for (int n = 0; n < ClogSlots; ++n) {
        char key[40];
        int lit = 0;
        for (int line = 0; line < 2; ++line) {
            if (line && n >= HintSlots) break;
            const char *prefix = line ? "hint." : "clog.";
            lit = 0;
            for (int k = 0; k < 5; ++k) {
                slot_key(key, prefix, n, kinds[k]);
                lit += (int)num(key);
            }
            slot_key(key, prefix, n, ".show");
            int shown = (int)num(key);
            slot_key(key, prefix, n, ".text");
            assert(lit == shown && (shown ? txt(key)[0] != 0 : !txt(key)[0]));
        }
    }
    assert(!(num("focus.details") && num("focus.nodetails")));
    assert(!(num("minimap.ready") && num("battle.active")));   /* no map is read in a fight */
    assert(!(num("party.0.status_ok") && num("party.0.ailing")));
    if (SpellCharges) {                   /* a row says "no spells" only where no level has charges */
        int cells = 0;
        for (int level = 0; level < ChargeLevels; ++level) {
            char key[40];
            snprintf(key, sizeof(key), "party.0.ch.%d.left", level);
            cells += (int)num(key);
            snprintf(key, sizeof(key), "party.0.ch.%d.out", level);
            cells += (int)num(key);
        }
        assert(!(num("party.0.nocast") && cells) && num("party.0.nocast") == (num("party.0.present") && !num("party.0.casts")));
    }
    /* the item list (build_all.py check_gate_pairs): the HUD's magic panel
     * follows the fight and the list's switch; a hidden item row has no text.
     * Looked at without listing names, so a build without the list stays
     * without item.* and inv.* names. */
    assert(num("hud.magic") == (num("battle.active") ? 1 + num("items.on") : 0));
    assert(num("hud.quick") == (num("hud.magic") == 2));
    assert(seen_num("inv.none") == (num("items.on") && published("inv.total") && !seen_num("inv.total")));
    for (int k = 0; k < InvSlots; ++k) {
        char key[40];
        slot_key(key, "inv.", k, ".show");
        int shown = (int)seen_num(key);
        slot_key(key, "inv.", k, ".name");
        assert(shown ? seen_txt(key)[0] != 0 : !seen_txt(key)[0]);
        if (k >= QuickSlots) continue;
        slot_key(key, "item.", k, ".show");
        shown = (int)seen_num(key);
        slot_key(key, "item.", k, ".name");
        assert(shown ? seen_txt(key)[0] != 0 : !seen_txt(key)[0]);
    }
    assert(!num("focus.weak_none") || num("focus.details"));
    assert(!num("focus.res_none") || num("focus.details"));
    assert(num("focus.present") == num("focus.boss_alive") + num("focus.plain_alive"));
    assert(num("focus.present") == num("focus.high") + num("focus.mid") + num("focus.low"));
    assert(!(num("hint.none") && num("hint.0.show")) && !(num("clog.none") && num("clog.0.show")));
    for (int m = 0; m < FoeRows; ++m) {
        char key[40];
        slot_key(key, "foe.", m, ".present");
        int present = (int)num(key), alive = 0, health = 0;
        slot_key(key, "foe.", m, ".plain_alive");
        alive += (int)num(key);
        slot_key(key, "foe.", m, ".boss_alive");
        alive += (int)num(key);
        slot_key(key, "foe.", m, ".down");
        health += (int)num(key) + alive;
        assert(health == present && alive <= 1);
    }
}


/* The hint line that reads exactly this, or -1. */
static int hint_line(const char *text) {
    for (int n = 0; n < HintSlots; ++n) {
        char key[40];
        slot_key(key, "hint.", n, ".text");
        if (same_text(txt(key), text)) return n;
    }
    return -1;
}

/* The kind switch that is on for hint or log line n: 0 info .. 4 muted, -1 none. */
static int line_kind(const char *prefix, int n) {
    static const char *const kinds[] = {".info", ".warn", ".bad", ".good", ".muted"};
    for (int k = 0; k < 5; ++k) {
        char key[40];
        slot_key(key, prefix, n, kinds[k]);
        if (num(key)) return k;
    }
    return -1;
}

static const char *clog_line(int n) {
    static char key[40];
    slot_key(key, "clog.", n, ".text");
    return txt(key);
}

static void run(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host, int samples) {
    for (int i = 0; i < samples; ++i) {
        ++tick;
        api->sample(instance, host);
        check_chrome_rules();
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

/* ---- a plain field map whose picture changes while the party stands ----
 * The fake app does what the runtime does. Every sample it draws the picture
 * the map names and, through the unseen helper widget, asks for the one named
 * ahead. A key is loaded once (the asset worker, between two samples) and
 * kept: the runtime never asks again for a key it holds, so a key keeps the
 * pixels it had when it was loaded. A loaded picture can be drawn from the
 * second sample after its load (the worker hands it over, the next Tick
 * drains it). A blank frame is a sample where the map is ready but names a
 * key the app cannot draw yet, after the map's first picture. */
enum { PlainKeys = 256 };
static char plain_key[PlainKeys][40];
static char plain_last[40];             /* the key shown on the sample before */
static int plain_owner[PlainKeys], plain_loaded[PlainKeys], plain_count;
static uint64_t plain_visible[PlainKeys], plain_hash[PlainKeys];   /* when it can be drawn, and its pixels */
static int plain_version, plain_auto;   /* the picture the game shows; plain_auto: a new one every capture */
static int plain_ahead = 1;             /* the helper widget loads (0: another page, or its loads fail) */
static uint64_t plain_sunk;             /* the hash of the pixels last handed over */

static uint64_t plain_bytes_hash(const uint8_t *bytes, size_t size) {
    uint64_t hash = UINT64_C(1469598103934665603);
    for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}

/* A flat picture with one 16 px block in the shade of the current version. */
static void plain_fill(uint8_t *out, uint32_t width) {
    int offset = ((int)width - FieldSide) / 2 + 100;
    memset(out, 40, (size_t)width * width * 4);
    if (plain_auto) ++plain_version;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            out[((size_t)(offset + y) * width + offset + x) * 4] = (uint8_t)(60 + (plain_version % 8) * 20);
}

static void plain_sink(void *unused, uint32_t width, uint32_t height, const uint8_t *pixels, size_t size) {
    (void)unused;
    assert(width == FieldSide && height == FieldSide && size == (size_t)width * height * 4 && pixels[3] == 255);
    plain_sunk = plain_bytes_hash(pixels, size);
}

/* The module's newest picture, the one a key minted now would carry. */
static uint64_t plain_newest(void *instance) {
    const Map *state = instance;
    return plain_bytes_hash(state->image, (size_t)state->image_side * state->image_side * 4);
}

/* The key's entry; a key not seen before belongs to the map the party is on. */
static int plain_find(const char *key, int map_id) {
    for (int i = 0; i < plain_count; ++i)
        if (same_text(plain_key[i], key)) return i;
    assert(plain_count < PlainKeys);
    snprintf(plain_key[plain_count], sizeof(plain_key[0]), "%s", key);
    plain_owner[plain_count] = map_id;
    plain_loaded[plain_count] = 0;
    return plain_count++;
}

/* The asset worker loads a key the app does not hold yet. */
static void plain_load(void *instance, const EdenDsmodHostApi *host, int at) {
    if (plain_loaded[at]) return;
    assert(load_image(instance, host, plain_key[at], NULL, plain_sink));
    plain_loaded[at] = 1;
    plain_hash[at] = plain_sunk;
    plain_visible[at] = tick + 2;
}

/* One sample: counts a blank frame (after the map's first picture), checks
 * that every key named belongs to this map, then loads what the app lacks. */
static void plain_step(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                       int map_id, int first_key, int *blank, int *shown) {
    run(api, instance, host, 1);
    char source[40], next[40];
    snprintf(source, sizeof(source), "%s", txt("minimap.source"));
    snprintf(next, sizeof(next), "%s", txt("minimap.next"));
    if (!image_ready) return;
    int at = plain_find(source, map_id);
    assert(source[0] && plain_owner[at] == map_id);
    if ((!plain_loaded[at] || tick < plain_visible[at]) && at != first_key && blank) ++*blank;
    if (shown && !same_text(source, plain_last)) ++*shown;
    snprintf(plain_last, sizeof(plain_last), "%s", source);
    plain_load(instance, host, at);
    if (next[0]) {
        int ahead = plain_find(next, map_id);
        assert(plain_owner[ahead] == map_id && ahead != at);
        if (plain_ahead) plain_load(instance, host, ahead);
    }
}

/* After a still spell: the key shown holds the newest picture. */
static void plain_settled(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                          int map_id, int first_key) {
    int blank = 0;
    for (int i = 0; i < 150; ++i) plain_step(api, instance, host, map_id, first_key, &blank, NULL);
    int at = plain_find(txt("minimap.source"), map_id);
    assert(!blank && !txt("minimap.next")[0] && plain_loaded[at] && plain_hash[at] == plain_newest(instance));
}

static void test_plain_map(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                           uint64_t user, uint64_t monitor) {
    float still[2] = {24.0f, -40.0f};
    put(monitor + MonitorPosition, still, sizeof(still));
    plain_count = 0;
    plain_auto = 1;
    plain_ahead = 1;
    capture_fill = plain_fill;
    capture_delay = 0;
    u32(user + AreaType, 1);
    u32(user + MapId, 70);
    run(api, instance, host, 1);
    assert(!image_ready);
    int blank = 0, shown = 0, waited = 0;
    while (!image_ready && waited++ < 60) run(api, instance, host, 1);
    assert(image_ready && txt("minimap.source")[0] && !txt("minimap.next")[0]);
    int first = plain_find(txt("minimap.source"), 70);
    snprintf(plain_last, sizeof(plain_last), "%s", plain_key[first]);
    /* standing for 1200 samples: 36 new pictures, none of them a blank frame
     * (2.1.0 showed the same 36 with a blank frame before each one) */
    for (int i = 0; i < 1200; ++i) plain_step(api, instance, host, 70, first, &blank, &shown);
    assert(!blank && shown >= 35);
    /* every picture named ahead was loaded and then shown, save one still on its way */
    assert(plain_count - 1 - shown >= 0 && plain_count - 1 - shown <= 1);
    for (int i = 0; i < plain_count; ++i) assert(plain_owner[i] == 70 && plain_loaded[i]);
    /* the game's picture stops changing: the map ends on it */
    plain_auto = 0;
    plain_settled(api, instance, host, 70, first);

    /* The picture changes again while the key named ahead is already loaded
     * but not shown yet. That key holds the older pixels, so once the map has
     * switched to it the newer picture must follow under a key of its own. */
    capture_delay = 2;
    plain_ahead = 0;
    ++plain_version;
    waited = 0;
    while (!txt("minimap.next")[0] && waited++ < 100) plain_step(api, instance, host, 70, first, NULL, NULL);
    char held[40];
    snprintf(held, sizeof(held), "%s", txt("minimap.next"));
    assert(held[0]);
    int asked = requests;
    waited = 0;
    while (requests == asked && waited++ < 60) plain_step(api, instance, host, 70, first, NULL, NULL);
    /* a capture was asked for and arrives in two samples; the key named ahead
     * is still the same one and is loaded now, just before that */
    assert(requests == asked + 1 && same_text(txt("minimap.next"), held));
    plain_load(instance, host, plain_find(held, 70));
    ++plain_version;
    plain_ahead = 1;
    for (int i = 0; i < 4; ++i) plain_step(api, instance, host, 70, first, &blank, NULL);
    assert(!blank && same_text(txt("minimap.source"), held));
    assert(plain_hash[plain_find(held, 70)] != plain_newest(instance));
    plain_settled(api, instance, host, 70, first);
    capture_delay = 0;

    /* The helper widget never loads (another page is shown, or its loads
     * fail): the map still moves on to the newer key after 45 samples. */
    plain_ahead = 0;
    ++plain_version;
    waited = 0;
    while (!txt("minimap.next")[0] && waited++ < 100) plain_step(api, instance, host, 70, first, NULL, NULL);
    snprintf(held, sizeof(held), "%s", txt("minimap.next"));
    assert(held[0]);
    int spent = 0;
    while (!same_text(txt("minimap.source"), held) && spent++ < 100)
        plain_step(api, instance, host, 70, first, NULL, NULL);
    assert(spent >= 43 && spent <= 46);
    /* that key was never loaded: the map draws nothing until it is (the
     * reason for loading ahead) */
    plain_ahead = 1;
    for (int i = 0; i < 2; ++i) plain_step(api, instance, host, 70, first, NULL, NULL);
    plain_settled(api, instance, host, 70, first);

    /* A map change while the app's worker holds the image lock: no key of the
     * old map is answered any more once the lock is free, and the new map's
     * first picture is shown at once, not named ahead. */
    int old_keys = plain_count;
    plain_auto = 1;
    u32(user + MapId, 71);
    assert(lock_image(instance));
    run(api, instance, host, 1);
    unlock_image(instance);
    assert(!image_ready && !txt("minimap.next")[0]);
    for (int i = 0; i < old_keys; ++i) assert(!load_image(instance, host, plain_key[i], NULL, plain_sink));
    waited = 0;
    while (!image_ready && waited++ < 60) run(api, instance, host, 1);
    assert(image_ready && !txt("minimap.next")[0]);
    first = plain_find(txt("minimap.source"), 71);
    assert(first >= old_keys && !plain_loaded[first]);
    blank = 0;
    for (int i = 0; i < 200; ++i) plain_step(api, instance, host, 71, first, &blank, NULL);
    assert(!blank && plain_count > old_keys + 3);
    plain_auto = 0;
    capture_fill = NULL;
}

/* ---- the companion's own picture atlas (ui_art.h) ---- */
static uint8_t atlas_copy[UiAtlasSide * UiAtlasSide * 4], atlas_again[UiAtlasSide * UiAtlasSide * 4];
static int atlas_calls;
static uint32_t atlas_w, atlas_h;
static size_t atlas_size;

static void atlas_sink(void *unused, uint32_t w, uint32_t h, const uint8_t *pixels, size_t size) {
    (void)unused;
    ++atlas_calls;
    atlas_w = w;
    atlas_h = h;
    atlas_size = size;
    memcpy(atlas_copy, pixels, size < sizeof(atlas_copy) ? size : sizeof(atlas_copy));
}

static uint32_t fnv1a(const uint8_t *data, size_t size) {
    uint32_t h = UINT32_C(0x811C9DC5);
    for (size_t i = 0; i < size; ++i) h = (h ^ data[i]) * UINT32_C(0x01000193);
    return h;
}

static void test_ui_atlas(void *instance, const EdenDsmodHostApi *host) {
    /* only the one key, exactly: near misses and other ui keys are refused untouched */
    static const char *const wrong[] = {"module:ffpr:ui:atlasX", "module:ffpr:ui:atla", "module:ffpr:ui:",
                                        "module:ffpr:ui:icons", "MODULE:FFPR:UI:ATLAS", "module:ffi:ui:atlas", ""};
    atlas_calls = 0;
    for (size_t i = 0; i < sizeof(wrong) / sizeof(*wrong); ++i)
        assert(!load_image(instance, host, wrong[i], NULL, atlas_sink));
    assert(atlas_calls == 0);
    assert(load_image(instance, host, "module:ffpr:ui:atlas", NULL, atlas_sink));
    assert(atlas_calls == 1 && atlas_w == 256 && atlas_h == 256 && atlas_size == sizeof(atlas_copy));
    /* the pinned hash (written by make_ui_art.py from its own rendering of the art):
     * the module's build lays every picture down exactly as the generator did */
    assert(fnv1a(atlas_copy, atlas_size) == UI_ATLAS_FNV1A);
    /* deterministic: a second request and a fresh build give the same bytes */
    ui_art_build(atlas_again);
    assert(memcmp(atlas_again, atlas_copy, sizeof(atlas_copy)) == 0);
    assert(load_image(instance, host, UI_ATLAS_KEY, NULL, atlas_sink) && atlas_calls == 2);
    assert(memcmp(atlas_again, atlas_copy, sizeof(atlas_copy)) == 0);
    /* crisp under nearest sampling: alpha is 0 or 255, and a clear pixel is all zero */
    for (size_t i = 0; i < sizeof(atlas_copy); i += 4) {
        assert(atlas_copy[i + 3] == 0 || atlas_copy[i + 3] == 255);
        if (!atlas_copy[i + 3]) assert(!atlas_copy[i] && !atlas_copy[i + 1] && !atlas_copy[i + 2]);
    }
    /* every cell inside the atlas, apart from every other, with rows of its own width
     * and at least one drawn pixel; nothing is drawn outside the cells */
    static uint8_t owner[UiAtlasSide * UiAtlasSide];
    memset(owner, 0, sizeof(owner));
    for (int c = 0; c < UiCellCount; ++c) {
        const UiCell *cell = &ui_cells[c];
        assert(cell->x >= 0 && cell->y >= 0 && cell->w > 0 && cell->h > 0 &&
               cell->x + cell->w <= UiAtlasSide && cell->y + cell->h <= UiAtlasSide);
        for (int d = 0; d < c; ++d) assert(!same_text(ui_cells[d].name, cell->name));
        int drawn = 0;
        for (int y = 0; y < cell->h; ++y) {
            assert((int)strlen(cell->rows[y]) == cell->w);
            for (int x = 0; x < cell->w; ++x) {
                size_t at = (size_t)(cell->y + y) * UiAtlasSide + (size_t)(cell->x + x);
                assert(!owner[at]);
                owner[at] = 1;
                drawn += atlas_copy[at * 4 + 3] != 0;
                assert((atlas_copy[at * 4 + 3] != 0) == (cell->rows[y][x] != '.'));
            }
        }
        assert(drawn > 0);
    }
    for (size_t at = 0; at < sizeof(owner); ++at)
        if (!owner[at]) assert(atlas_copy[at * 4 + 3] == 0);
}

#if FEATURE_TARGET && FEATURE_FOESTATS && FEATURE_DETAILS && FEATURE_OPENING && FEATURE_STATUS
static void set_member_name(const char *name) {
    uint16_t units[16];
    int length = (int)strlen(name);
    for (int i = 0; i < length; ++i) units[i] = (uint8_t)name[i];
    u32(0x1400 + StringLength, (uint32_t)length);
    put(0x1400 + StringData, units, (size_t)length * 2);
}

/* ---- the HUD page's keys: focus card, enemy rows, combat log, hints ----
 * Runs with the battle structures test_extras has set up (the enemy list in
 * `info`, the opening record `pop`, the target cursor state `target` and
 * `cursor`) and the one party member at `member` (40 maximum HP). */
static void test_hud(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                     uint64_t battle, uint64_t info, uint64_t member, uint64_t pop, uint64_t target,
                     uint64_t cursor) {
    set_member_name("Mira");
    u32(member + CurrentHp, 40);
    u64(member + ConditionList, 0);
    u32(battle + BattleActive, 0);
    u32(target + StateTag, 0);
    u32(pop + PopFixedState, 0);
    u32(battle + BattleEscapeType, 4);
    details_flag = 0;
    run(api, instance, host, 2);
    /* outside a fight: no focus card, no enemy rows; a healthy party has nothing to point out */
    assert(!num("focus.present") && same_text(txt("focus.name"), "") && !num("foe.0.present"));
    assert(num("hint.count") == 0 && num("hint.none") == 1 && !num("hint.0.show"));
    assert(same_text(txt("party.0.initial"), "M") && num("party.0.status_ok") == 1);

    /* element numbers: every attribute name the profile has maps to its icon,
     * the aliases too (two attribute ids are both Ice, two both Earth) */
    {
        static const char *const order[] = {"Fire", "Ice", "Lightning", "Earth", "Poison", "Holy", "Water",
                                            "Wind", "Dark"};
        size_t rows = sizeof(attribute_labels) / sizeof(*attribute_labels);
        assert(rows >= 9);
        for (size_t i = 0; i < rows; ++i) {
            int number = element_number(attribute_labels[i].label);
            assert(number >= 1 && number <= 9 && same_text(order[number - 1], attribute_labels[i].label));
        }
        assert(!element_number("Gravity") && !element_number(NULL) && element_number("Dark") == 9);
    }

    /* three Raiders: weak to Fire (given by the profile's second Ice id as well, to
     * show an alias lands on its icon), Lightning halved, Earth nulled, Holy absorbed */
    foe_exp = 54;
    foe_gil = 40;
    foe_level = 9;
    foe_attack = 22;
    foe_defense = 8;
    foe_art_asset = enemy_art[0].asset;
    FakeFoe raider[3];
    for (int i = 0; i < 3; ++i) raider[i] = make_enemy("MSG_MON_NAME_10", 96, 96);
    foe_art_asset = 0;
    foe_exp = foe_gil = foe_level = foe_attack = foe_defense = 0;
    int ice_alias = -1;
    for (size_t i = 0; i < sizeof(attribute_labels) / sizeof(*attribute_labels); ++i)
        if (same_text(attribute_labels[i].label, "Ice") && attribute_labels[i].id != ID(attribute_labels, "Ice"))
            ice_alias = attribute_labels[i].id;
    assert(ice_alias > 0);
    int resists[] = {
        ID(attribute_labels, "Fire"), ResistWeak, ice_alias, ResistWeak, ID(attribute_labels, "Lightning"), ResistHalf, ID(attribute_labels, "Earth"), ResistInvalid,
        ID(attribute_labels, "Holy"), ResistAbsorb, 9999, ResistWeak,
    };
    for (int i = 0; i < 3; ++i) u64(raider[i].parameter + ResistAttributes, make_resistances(resists, 6));
    uint64_t trio[3] = {raider[0].object, raider[1].object, raider[2].object};
    u64(info + BattleEnemies, make_list(trio, 3));
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    /* a new fight starts an empty combat log */
    assert(num("clog.count") == 0 && num("clog.none") == 1 && !num("clog.0.show"));
    /* the THIS FIGHT column, number by number */
    assert(num("battle.left") == 3 && num("battle.total") == 3 && !num("battle.dealt") && !num("battle.taken") &&
           same_text(txt("battle.clock"), "0:00"));
    /* no cursor: the focus is the first enemy standing; the rows are the others, in order */
    assert(num("focus.present") == 1 && same_text(txt("focus.name"), "Raider A") && !num("focus.targeted"));
    char sprite_key[32];
    art_key(sprite_key, enemy_art[0].texture);
    assert(num("focus.art_show") && same_text(txt("focus.art"), sprite_key));
    assert(num("focus.plain_alive") == 1 && !num("focus.boss_alive") && num("focus.high") == 1);
    assert(num("focus.roll") == 96 && num("focus.max_hp") == 96 && num("focus.bar") == 96 * 64);
    assert(same_text(txt("foe.0.name"), "Raider B") && same_text(txt("foe.1.name"), "Raider C"));
    assert(num("foe.0.present") == 1 && num("foe.1.present") == 1 && !num("foe.2.present"));
    assert(num("foe.0.fine") == 1 && num("foe.0.plain_alive") == 1 && num("foe.0.roll") == 96);
    /* details off: nothing of the details is published, and the card says so */
    assert(!num("focus.details") && num("focus.nodetails") == 1 && same_text(txt("focus.stats"), ""));
    assert(!num("focus.weak.0") && !num("focus.res.0") && !num("focus.res_kind.0") && !num("focus.level") &&
           !num("focus.atk") && !num("focus.def") && !num("focus.gil") && !num("focus.exp"));
    assert(!num("focus.weak_none") && !num("focus.res_none"));
    /* the hints: nothing to point out but that the details are off */
    assert(num("hint.count") == 1 && same_text(txt("hint.0.text"), "Enemy details off") && line_kind("hint.", 0) == 4);
    details_flag = 1;
    run(api, instance, host, 1);
    assert(num("focus.details") == 1 && !num("focus.nodetails") &&
           same_text(txt("focus.stats"), "Lv 9   Atk 22   Def 8") && num("focus.level") == 9);
    assert(num("focus.atk") == 22 && num("focus.def") == 8 && num("focus.gil") == 40 &&
           num("focus.exp") == (HasLevels ? 54 : 0) && num("focus.exp_show") == HasLevels);
    /* weak: Fire, then Ice by its alias; the unknown id adds nothing */
    assert(num("focus.weak.0") == 1 && num("focus.weak.1") == 2 && !num("focus.weak.2") && !num("focus.weak.3"));
    assert(num("focus.res.0") == 3 && num("focus.res_kind.0") == 1 && num("focus.res.1") == 4 &&
           num("focus.res_kind.1") == 2 && num("focus.res.2") == 6 && num("focus.res_kind.2") == 3 &&
           !num("focus.res.3") && !num("focus.res_kind.3"));
    assert(!num("focus.weak_none") && !num("focus.res_none"));
    /* the three Raiders' weakness is one line, by their name without the letter */
    assert(num("hint.count") == 1 && same_text(txt("hint.0.text"), "Raider: weak to Fire, Ice") &&
           line_kind("hint.", 0) == 0);

    /* the game's cursor on the second enemy: it becomes the focus, the rows keep their order */
    u32(target + StateTag, TargetStateEnemy);
    u32(cursor + CursorIndex, 1);
    run(api, instance, host, 1);
    assert(same_text(txt("focus.name"), "Raider B") && num("focus.targeted") == 1);
    assert(same_text(txt("foe.0.name"), "Raider A") && same_text(txt("foe.1.name"), "Raider C") &&
           !num("foe.0.target") && !num("foe.1.target"));
    /* both remaining rows targeted when the cursor takes all: the focus is the first of them */
    u32(target + StateTag, TargetStateEnemyAll);
    run(api, instance, host, 1);
    assert(same_text(txt("focus.name"), "Raider A") && num("focus.targeted") == 1 &&
           num("foe.0.target") == 1 && num("foe.1.target") == 1);
    u32(target + StateTag, TargetStateEnemy);
    run(api, instance, host, 1);

    /* ---- combat log ---- */
    u32(raider[1].parameter + CurrentHp, 72);   /* the focus loses 24 */
    run(api, instance, host, 1);
    assert(num("clog.count") == 1 && same_text(clog_line(0), "Raider B -24 HP") && line_kind("clog.", 0) == 2);
    assert(num("focus.hurt") == 1 && same_text(txt("focus.hit"), "-24") && num("focus.high") == 1);
    u32(member + CurrentHp, 37);                 /* the member loses 3 */
    run(api, instance, host, 1);
    assert(num("clog.count") == 2 && same_text(clog_line(0), "Mira -3 HP") && line_kind("clog.", 0) == 2 &&
           same_text(clog_line(1), "Raider B -24 HP"));
    u32(member + CurrentHp, 39);                 /* healed */
    run(api, instance, host, 1);
    assert(same_text(clog_line(0), "Mira +2 HP") && line_kind("clog.", 0) == 3);
    /* two blows within one sample make one line */
    u32(raider[1].parameter + CurrentHp, 60);
    u32(raider[1].parameter + CurrentHp, 40);
    run(api, instance, host, 1);
    assert(num("clog.count") == 4 && same_text(clog_line(0), "Raider B -32 HP"));
    assert(num("focus.mid") == 1 && !num("focus.high") && !num("focus.low"));   /* 40 of 96 */
    assert(hint_line("Raider B low 40 / 96") < 0);   /* 41%: not low yet */
    u32(raider[1].parameter + CurrentHp, 24);    /* a quarter or less */
    run(api, instance, host, 1);
    assert(num("focus.low") == 1 && !num("focus.mid"));
    /* below 30%: a hint, after the weakness */
    assert(hint_line("Raider B low 24 / 96") == 1 && line_kind("hint.", 1) == 3);
    /* the blow that defeats it is logged as the defeat; the cursor's enemy is gone,
     * so the cursor (still on index 1 of the ones standing) moves to Raider C */
    u32(raider[1].parameter + CurrentHp, 0);
    run(api, instance, host, 1);
    assert(same_text(clog_line(0), "Raider B defeated") && line_kind("clog.", 0) == 4 &&
           same_text(clog_line(1), "Raider B -16 HP"));
    assert(same_text(txt("focus.name"), "Raider C") && same_text(txt("foe.0.name"), "Raider A") &&
           same_text(txt("foe.1.name"), "Raider B") && num("foe.1.down") == 1 && !num("foe.1.plain_alive"));
    assert(num("battle.left") == 2 && num("battle.total") == 3 && num("battle.dealt") == 96 &&
           num("battle.taken") == 3 && same_text(txt("battle.clock"), "0:00"));
    /* no cursor: the first standing enemy */
    u32(target + StateTag, 0);
    run(api, instance, host, 1);
    assert(same_text(txt("focus.name"), "Raider A") && !num("focus.targeted"));
    /* the member is knocked out: one line, the KO */
    u32(member + CurrentHp, 0);
    run(api, instance, host, 1);
    assert(same_text(clog_line(0), "Mira KO") && line_kind("clog.", 0) == 2 && same_text(clog_line(1), "Raider B defeated"));
    assert(hint_line("Mira KO") == 0 && line_kind("hint.", 0) == 2);
    u32(member + CurrentHp, 40);
    run(api, instance, host, 1);
    assert(same_text(clog_line(0), "Mira +40 HP"));
    /* the ring holds the newest sixteen */
    for (int i = 1; i <= 20; ++i) {
        u32(raider[0].parameter + CurrentHp, (uint32_t)(96 - i));
        run(api, instance, host, 1);
    }
    assert(num("clog.count") == ClogSlots && same_text(clog_line(0), "Raider A -1 HP") && num("clog.15.show") == 1);
    assert(same_text(txt("clog.15.text"), "Raider A -1 HP"));
    u32(raider[0].parameter + CurrentHp, 96);
    run(api, instance, host, 1);
    assert(same_text(clog_line(0), "Raider A +20 HP") && line_kind("clog.", 0) == 3);

    /* ---- hints: each rule, in order, at most four ---- */
    /* a member low on HP, an ailment, the game barring escape, a boss */
    u32(member + CurrentHp, 10);
    uint64_t poison = make_condition(ID(condition_labels, "Poison"), 0);
    u64(member + ConditionList, make_list(&poison, 1));
    run(api, instance, host, 1);
    assert(hint_line("Mira low HP 10 / 40") == 0 && line_kind("hint.", 0) == 2);
    assert(hint_line("Mira: Poison") == 1 && line_kind("hint.", 1) == 1);
    assert(hint_line("Raider: weak to Fire, Ice") == 2 && num("hint.count") == 3);
    assert(!num("party.0.status_ok"));
    u32(battle + BattleEscapeType, EscapeAll);
    run(api, instance, host, 1);
    assert(hint_line("No escape") == 0 && hint_line("Mira low HP 10 / 40") == 1 && num("hint.count") == 4);
    assert(hint_line("Raider: weak to Fire, Ice") == 3);
    /* details off: the weakness goes, and the last line is kept for saying so, also
     * when a fourth rule (an enemy low) would have taken it */
    details_flag = 0;
    u32(raider[2].parameter + CurrentHp, 20);
    run(api, instance, host, 1);
    assert(num("hint.count") == 4 && hint_line("No escape") == 0 && hint_line("Mira low HP 10 / 40") == 1 &&
           hint_line("Mira: Poison") == 2 && hint_line("Enemy details off") == 3 && hint_line("Raider C low 20 / 96") < 0);
    u32(raider[2].parameter + CurrentHp, 96);
    run(api, instance, host, 1);
    assert(!num("focus.details") && !num("focus.weak.0"));
    details_flag = 1;
    u32(battle + BattleEscapeType, 4);
    u64(member + ConditionList, 0);
    u32(member + CurrentHp, 40);
    /* out of magic: the first spell level's charges (I, III) or under 15% MP (II, IV, V) */
    {
        int most[] = {1, 3}, none[] = {1, 0};
        u64(member + MpCountBase, make_resistances(most, 1));
        u64(member + MpCounts, make_resistances(none, 1));
        u32(member + CurrentMp, 5);
        u32(member + BaseMaxMp, 40);
        run(api, instance, host, InfoPeriod);
        if (SpellCharges) {
            assert(hint_line("Mira: no L1 charges") == 1 && line_kind("hint.", 1) == 1);
            assert(num("party.0.ch.0.n") == 0 && num("party.0.ch.0.max") == 3 && num("party.0.ch.0.out") == 1 &&
                   !num("party.0.ch.0.left") && num("party.0.casts") == 1 && !num("party.0.mp_bar"));
        } else {
            assert(hint_line("Mira low MP 5 / 40") == 1 && line_kind("hint.", 1) == 1);
            assert(num("party.0.mp_bar") == 1 && num("party.0.mp_now") == 5 && num("party.0.mp_most") == 40);
        }
        u32(member + CurrentMp, 6);              /* 15% exactly is not low */
        u64(member + MpCounts, make_resistances(most, 1));
        run(api, instance, host, InfoPeriod);
        assert(hint_line("Mira low MP 6 / 40") < 0 && hint_line("Mira: no L1 charges") < 0);
        u64(member + MpCountBase, 0);
        u64(member + MpCounts, 0);
        u32(member + CurrentMp, 0);
        u32(member + BaseMaxMp, 0);
        run(api, instance, host, InfoPeriod);
    }
    /* a boss: named second, after the bar on running */
    foe_boss = 1;
    FakeFoe warden = make_enemy("MSG_MON_NAME_9", 900, 900);
    foe_boss = 0;
    /* weak to Ice under both of the game's Ice ids: one icon */
    int twice[] = {ID(attribute_labels, "Ice"), ResistWeak, ice_alias, ResistWeak};
    u64(warden.parameter + ResistAttributes, make_resistances(twice, 2));
    uint64_t with_boss[4] = {raider[0].object, raider[1].object, raider[2].object, warden.object};
    u64(info + BattleEnemies, make_list(with_boss, 4));
    u32(battle + BattleEscapeType, EscapeAll);
    run(api, instance, host, 1);
    assert(hint_line("No escape") == 0 && hint_line("Boss: Iron Warden") == 1 && line_kind("hint.", 1) == 1);
    assert(same_text(txt("foe.2.name"), "Iron Warden") && num("foe.2.boss_alive") == 1 && !num("foe.2.plain_alive"));
    u32(battle + BattleEscapeType, 4);
    u32(target + StateTag, TargetStateEnemy);    /* the cursor on the boss: index 2 of the ones standing */
    u32(cursor + CursorIndex, 2);
    run(api, instance, host, 1);
    assert(same_text(txt("focus.name"), "Iron Warden") && num("focus.boss_alive") == 1 && !num("focus.plain_alive"));
    assert(!num("focus.weak_none") && num("focus.res_none") == 1 && num("focus.weak.0") == 2 && !num("focus.weak.1"));
    u32(target + StateTag, 0);

    /* every enemy down: no focus, the rows all down; the fight ends won */
    for (int i = 0; i < 3; ++i) u32(raider[i].parameter + CurrentHp, 0);
    u32(warden.parameter + CurrentHp, 0);
    run(api, instance, host, 1);
    assert(!num("focus.present") && same_text(txt("focus.name"), "") && !num("focus.high") && !num("focus.low"));
    assert(num("foe.0.down") == 1 && num("foe.3.down") == 1 && !num("foe.4.present"));
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);
    assert(same_text(clog_line(0), "Battle won") && line_kind("clog.", 0) == 3);
    int kept = (int)num("clog.count");
    assert(!num("foe.0.present") && !num("focus.present"));
    /* outside a fight nothing joins the log */
    u32(member + CurrentHp, 30);
    run(api, instance, host, 2);
    assert(num("clog.count") == kept && same_text(clog_line(0), "Battle won"));
    assert(!num("battle.left") && !num("battle.total") && !num("battle.dealt") && same_text(txt("battle.clock"), ""));
    /* a fifth party slot where the game has one (IV): its card has its own keys */
    assert(PartySize < 5 || (published("party.4.status_ok") && published("party.4.initial") &&
                             published("party.4.mp_bar")));

    /* nine enemies: the focus and eight rows */
    {
        FakeFoe nine[9];
        uint64_t objects[9];
        for (int i = 0; i < 9; ++i) {
            nine[i] = make_enemy("MSG_MON_NAME_12", 10 + i, 20);
            objects[i] = nine[i].object;
        }
        u64(info + BattleEnemies, make_list(objects, 9));
        u32(battle + BattleActive, 1);
        run(api, instance, host, 1);
        assert(same_text(txt("focus.name"), "Shade A") && num("clog.count") == 0);
        for (int m = 0; m < FoeRows; ++m) {
            char key[40], expected[16];
            slot_key(key, "foe.", m, ".name");
            snprintf(expected, sizeof(expected), "Shade %c", 'B' + m);
            assert(same_text(txt(key), expected));
        }
        assert(!published("foe.8.present"));
        /* a fight that ends with an enemy standing is not called won */
        u32(nine[0].parameter + CurrentHp, 0);
        run(api, instance, host, 1);
        u32(battle + BattleActive, 0);
        run(api, instance, host, 1);
        assert(same_text(clog_line(0), "Battle over") && line_kind("clog.", 0) == 4 &&
               same_text(clog_line(1), "Shade A defeated"));
    }
    /* the level line: "Lv N" where the game has levels; FF II publishes none */
    assert(HasLevels ? txt("party.0.lvline")[0] == 'L' : !published("party.0.lvline"));
    assert(SpellCharges ? published("party.0.ch.7.max") : !published("party.0.ch.0.n"));
    details_flag = 0;
    u32(member + CurrentHp, 25);
    set_member_name("Ada");
    run(api, instance, host, 1);
}
#endif

/* ---- the item list (ITEMS) ---- */
#if FEATURE_ITEMS && FEATURE_ENEMIES
enum { ItemBuckets = 7 };

/* An owned item: its count in the save record, its name key in the content
 * row's name column, and an Item row unless it is a weapon or armor. Content
 * rows are shared by name and one Item row by all, to spare the fake memory;
 * test_items forgets them when it starts (the memory image is new each run). */
static const char *item_row_keys[16];
static uint64_t item_rows[16], item_row;
static int item_row_count;

static uint64_t make_item(const char *name_key, int count, int usable) {
    uint64_t item = take(0x90), save = take(0x20), content = 0;
    for (int i = 0; i < item_row_count && !content; ++i)
        if (same_text(item_row_keys[i], name_key)) content = item_rows[i];
    if (!content) {
        uint64_t strings[ContentNameIndex + 1];
        content = take(0x20);
        for (int i = 0; i < ContentNameIndex; ++i) strings[i] = make_string("unused");
        strings[ContentNameIndex] = make_string(name_key);
        u64(content + MasterStrings, make_array(strings, ContentNameIndex + 1));
        if (item_row_count < 16) {
            item_row_keys[item_row_count] = name_key;
            item_rows[item_row_count++] = content;
        }
    }
    if (!item_row) item_row = take(0x20);
    u32(save + ItemCount, (uint32_t)count);
    u64(item + ItemSave, guest + save);
    u64(item + ItemContent, guest + content);
    if (usable) u64(item + ItemRow, guest + item_row);
    return guest + item;
}

/* Dictionary<int, OwnedItemData> filled the way the runtime adds: entry i goes
 * to the front of its bucket's chain, the bucket holding the index (-1 empty).
 * A value of 0 makes a freed entry (hash -1). */
static uint64_t make_item_dictionary(const int *keys, const uint64_t *values, int count) {
    uint64_t at = take(0x40), buckets = take(ArrayData + ItemBuckets * 4);
    uint64_t entries = take(ArrayData + (size_t)count * ItemEntrySize);
    u32(buckets + ArrayCount, ItemBuckets);
    u32(entries + ArrayCount, (uint32_t)count);
    for (int b = 0; b < ItemBuckets; ++b) u32(buckets + ArrayData + (size_t)b * 4, (uint32_t)-1);
    for (int i = 0; i < count; ++i) {
        uint64_t entry = entries + ArrayData + (size_t)i * ItemEntrySize;
        uint64_t slot = buckets + ArrayData + (size_t)(keys[i] % ItemBuckets) * 4;
        int32_t first;
        memcpy(&first, memory + slot, 4);
        u32(entry + ItemEntryKey, (uint32_t)keys[i]);
        if (!values[i]) {
            u32(entry + ItemEntryHash, (uint32_t)-1);
            u32(entry + ItemEntryNext, (uint32_t)-1);
            continue;
        }
        u32(entry + ItemEntryHash, (uint32_t)keys[i]);
        u32(entry + ItemEntryNext, (uint32_t)first);
        u64(entry + ItemEntryValue, values[i]);
        u32(slot, (uint32_t)i);
    }
    u64(at + ItemDictBuckets, guest + buckets);
    u64(at + ItemDictEntries, guest + entries);
    u32(at + ItemDictCount, (uint32_t)count);
    return guest + at;
}

static uint64_t make_int_list(const int *values, int count) {
    uint64_t at = take(0x20), array = take(ArrayData + (size_t)(count ? count : 1) * 4);
    u32(array + ArrayCount, (uint32_t)count);
    for (int i = 0; i < count; ++i) u32(array + ArrayData + (size_t)i * 4, (uint32_t)values[i]);
    u64(at + ListArray, guest + array);
    u32(at + ListCount, (uint32_t)count);
    return guest + at;
}

/* The Items page and the quick items as published: names and counts in order,
 * and nothing after them. */
static void expect_items(const char *prefix, const char *const *names, const int *counts, int count, int slots) {
    char key[40];
    for (int k = 0; k < slots; ++k) {
        int shown = k < count;
        slot_key(key, prefix, k, ".show");
        assert(num(key) == shown);
        slot_key(key, prefix, k, ".name");
        assert(same_text(txt(key), shown ? names[k] : ""));
        slot_key(key, prefix, k, ".count");
        assert(num(key) == (shown ? counts[k] : 0));
    }
}

static void test_items(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                       uint64_t user, uint64_t battle) {
    item_row_count = 0;
    item_row = 0;
    assert(ItemContent + 8 <= 0x90 && ItemSave + 8 <= 0x90 && ItemRow + 8 <= 0x90);
    /* no item list yet: nothing shown, the page says so */
    u64(user + OwnedItems, 0);
    u64(user + ItemSortIds, 0);
    run(api, instance, host, ItemPeriod);
    assert(num("items.on") == 1 && num("inv.total") == 0 && num("inv.none") == 1 && num("item.none") == 1);
    assert(!num("inv.0.show") && !num("item.0.show") && !num("hud.magic"));
    /* the owned items in the dictionary's order: a weapon (no Item row), one with
     * a count of 0, a freed entry, and 11 and 25 sharing a bucket (25 % 7 == 11 % 7) */
    const int keys[] = {11, 12, 13, 14, 15, 16, 18, 25};
    const uint64_t values[] = {
        make_item("MSG_ITM_1", 5, 1), make_item("MSG_ITM_5", 1, 0), make_item("MSG_ITM_2", 0, 1),
        make_item("MSG_ITM_3", 3, 1), make_item("MSG_ITM_4", 2, 1), make_item("MSG_ITM_6", 1, 1), 0,
        make_item("MSG_ITM_7", 7, 1),
    };
    uint64_t dictionary = make_item_dictionary(keys, values, 8);
    {   /* the freed entry still points at an item (a stale value): it is skipped all the same */
        uint64_t entries = pointer(host, dictionary + ItemDictEntries) - guest;
        u64(entries + ArrayData + 6 * ItemEntrySize + ItemEntryValue, make_item("MSG_ITM_2", 4, 1));
    }
    /* the game's order: 14 first, then the weapon, the empty one, an id not
     * owned, 11, 14 again, and 25 (11 comes after it in their shared bucket's chain) */
    const int order[] = {14, 12, 13, 99, 11, 14, 25};
    uint64_t list = make_int_list(order, 7);
    u64(user + OwnedItems, dictionary);
    u64(user + ItemSortIds, list);
    /* the list is read every ItemPeriod samples: the next reading comes within
     * that many, and from then on every ItemPeriod samples exactly */
    for (int waited = 0; !num("inv.total"); ++waited) {
        assert(waited < ItemPeriod);
        run(api, instance, host, 1);
    }
    {
        static const char *const names[] = {"Ember Vial", "Arden Blade", "Mint Salve", "Corr Tea", "Lantern Oil",
                                            "Tobin Charm"};
        static const int counts[] = {3, 1, 5, 7, 2, 1};
        expect_items("inv.", names, counts, 6, InvSlots);
        assert(num("inv.total") == 6 && !num("inv.none") && !num("inv.more") && !num("inv.extra"));
        /* quick items: the first four that are items, the weapon left out */
        static const char *const quick[] = {"Ember Vial", "Mint Salve", "Corr Tea", "Lantern Oil"};
        static const int quick_counts[] = {3, 5, 7, 2};
        expect_items("item.", quick, quick_counts, 4, QuickSlots);
        assert(!num("item.none") && !published("inv.40.show") && !published("item.4.show"));
    }
    /* a count goes down (an item used): seen at the next reading, ItemPeriod
     * samples after the last one, not before */
    uint64_t vial_save = pointer(host, values[3] + ItemSave) - guest;
    u32(vial_save + ItemCount, 1);
    for (int sample = 0; sample < ItemPeriod - 1; ++sample) {
        /* The real runtime starts each tick without the previous inventory values. */
        record_number("inv.0.count", 0);
        record_number("inv.0.show", 0);
        record_text("item.0.name", "");
        run(api, instance, host, 1);
        assert(num("inv.0.show") && num("inv.0.count") == 3 &&
               same_text(txt("item.0.name"), "Ember Vial"));
    }
    run(api, instance, host, 1);
    assert(num("inv.0.count") == 1 && num("item.0.count") == 1);
    /* used up: gone from both lists, the rest move up */
    u32(vial_save + ItemCount, 0);
    run(api, instance, host, ItemPeriod);
    assert(same_text(txt("inv.0.name"), "Arden Blade") && same_text(txt("item.0.name"), "Mint Salve") &&
           num("inv.total") == 5 && same_text(txt("item.3.name"), "Tobin Charm"));
    u32(vial_save + ItemCount, 3);
    /* a broken item (no save record) and one whose name is not in the message
     * table: both left out, the rest still shown */
    {
        uint64_t nameless = make_item("MSG_NOT_THERE", 4, 1), broken = make_item("MSG_ITM_2", 4, 1);
        uint64_t garbage = make_item("MSG_ITM_4", 70000, 1);   /* no count the game would keep */
        u64(broken - guest + ItemSave, 0);
        const int odd_keys[] = {11, 12, 13, 14, 15}, odd_order[] = {13, 12, 15, 14, 11};
        const uint64_t odd_values[] = {values[0], broken, nameless, values[3], garbage};
        u64(user + OwnedItems, make_item_dictionary(odd_keys, odd_values, 5));
        u64(user + ItemSortIds, make_int_list(odd_order, 5));
        run(api, instance, host, ItemPeriod);
        static const char *const names[] = {"Ember Vial", "Mint Salve"};
        static const int counts[] = {3, 5};
        expect_items("inv.", names, counts, 2, InvSlots);
        expect_items("item.", names, counts, 2, QuickSlots);
    }
    /* a bucket chain that loops back on itself: the look-up gives up after
     * ItemProbes steps, the reading ends, and what was found stays */
    {
        const int loop_keys[] = {11, 18}, loop_order[] = {4, 18};   /* 4, 11 and 18 share a bucket */
        const uint64_t loop_values[] = {values[0], values[3]};
        uint64_t loop = make_item_dictionary(loop_keys, loop_values, 2);
        uint64_t entries = pointer(host, loop + ItemDictEntries) - guest;
        u32(entries + ArrayData + 1 * ItemEntrySize + ItemEntryNext, 1);
        u64(user + OwnedItems, loop);
        u64(user + ItemSortIds, make_int_list(loop_order, 2));
        run(api, instance, host, ItemPeriod);
        static const char *const names[] = {"Ember Vial", "Mint Salve"};
        static const int counts[] = {3, 5};
        expect_items("inv.", names, counts, 2, InvSlots);
    }
    /* a dictionary that counts more entries than its array holds: the items
     * found through the order list stay, the rest of it is not walked */
    {
        const int short_keys[] = {11, 14, 40}, short_order[] = {14};
        const uint64_t short_values[] = {values[0], values[3], values[4]};
        uint64_t odd = make_item_dictionary(short_keys, short_values, 3);
        u32(pointer(host, odd + ItemDictEntries) - guest + ArrayCount, 2);   /* the third entry is past the array */
        u64(user + OwnedItems, odd);
        u64(user + ItemSortIds, make_int_list(short_order, 1));
        run(api, instance, host, ItemPeriod);
        assert(num("inv.total") == 1 && same_text(txt("inv.0.name"), "Ember Vial") && !num("inv.1.show"));
    }
    /* broken pointers: an unreadable entries array and an odd dictionary
     * address publish nothing */
    {
        uint64_t bad = take(0x40);
        memcpy(memory + bad, memory + (dictionary - guest), 0x40);
        u64(bad + ItemDictEntries, UINT64_C(0x7ff000000000));
        u64(user + OwnedItems, guest + bad);
        u64(user + ItemSortIds, list);
        run(api, instance, host, ItemPeriod);
        assert(num("inv.total") == 0 && num("inv.none") == 1 && !num("inv.0.show") && num("item.none") == 1);
        u64(user + OwnedItems, dictionary + 4);
        run(api, instance, host, ItemPeriod);
        assert(num("inv.total") == 0 && !num("item.0.show"));
    }
    /* caps: 45 items show the first InvSlots and count the rest; a sort list
     * longer than ItemOrderCap is read that far, the rest come in the
     * dictionary's order */
    {
        enum { Many = 45, Ids = 276 };    /* the plan's cap: the first 256 ids are read */
        static int many_keys[Many], long_order[Ids];
        static uint64_t many_values[Many];
        for (int i = 0; i < Many; ++i) {
            many_keys[i] = 100 + i;
            many_values[i] = make_item(i == 0 ? "MSG_ITM_1" : i == 1 ? "MSG_ITM_4" : "MSG_ITM_6", i + 1, 1);
        }
        for (int i = 0; i < Ids; ++i) long_order[i] = 1000 + i;   /* none of these is owned */
        long_order[3] = 101;                                      /* read: Lantern Oil first */
        long_order[261] = 144;                                    /* past the cap: not first */
        uint64_t many = make_item_dictionary(many_keys, many_values, Many);
        u64(user + OwnedItems, many);
        u64(user + ItemSortIds, make_int_list(long_order, Ids));
        run(api, instance, host, ItemPeriod);
        assert(num("inv.total") == Many && num("inv.more") == 1 && num("inv.extra") == Many - InvSlots);
        assert(same_text(txt("inv.0.name"), "Lantern Oil") && num("inv.0.count") == 2);
        assert(same_text(txt("inv.1.name"), "Mint Salve") && num("inv.1.count") == 1);   /* then 100, 102, ... */
        assert(num("inv.2.count") == 3 && num("inv.39.show") == 1 && num("inv.39.count") == 40);
        assert(!published("inv.40.show") && num("item.3.count") == 4 && same_text(txt("item.0.name"), "Lantern Oil"));
        /* exactly InvSlots items: all on the page, none "more" */
        u32(many - guest + ItemDictCount, InvSlots);
        run(api, instance, host, ItemPeriod);
        assert(num("inv.total") == InvSlots && !num("inv.more") && !num("inv.extra") && num("inv.39.show") == 1);
    }
    /* only a weapon: on the page, but no quick item */
    {
        const int blade_key[] = {12};
        const uint64_t blade[] = {values[1]};
        u64(user + OwnedItems, make_item_dictionary(blade_key, blade, 1));
        u64(user + ItemSortIds, 0);
        run(api, instance, host, ItemPeriod);
        assert(num("inv.total") == 1 && same_text(txt("inv.0.name"), "Arden Blade") && num("item.none") == 1 &&
               !num("item.0.show") && !num("inv.none"));
    }
    /* in a fight the HUD's magic panel makes room for the quick items */
    u64(user + OwnedItems, dictionary);
    u64(user + ItemSortIds, list);
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(num("hud.magic") == 2 && num("battle.active") == 1);
    u32(battle + BattleActive, 0);
    run(api, instance, host, ItemPeriod);
    assert(!num("hud.magic") && same_text(txt("inv.0.name"), "Ember Vial"));
    u64(user + OwnedItems, 0);
    u64(user + ItemSortIds, 0);
    run(api, instance, host, ItemPeriod);
    assert(num("inv.none") == 1);
}
#else
/* Built without the item list: no item.* or inv.* value, and the HUD keeps its
 * magic panel in a fight. */
static void test_items(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                       uint64_t user, uint64_t battle) {
    (void)user;
    run(api, instance, host, ItemPeriod);
    assert(!num("items.on") && !num("hud.magic"));
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(num("hud.magic") == (FEATURE_ENEMIES ? 1 : 0));
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);
    for (int i = 0; i < store_count; ++i)
        assert(strncmp(store[i].name, "inv.", 4) && strncmp(store[i].name, "item.", 5));
}
#endif

static void test_extras(const EdenDsmodModuleApi *api, void *instance, const EdenDsmodHostApi *host,
                        int bias) {
    const uint64_t user = 0x500, battle = 0x600, ui = 0x700, monitor = 0x800, member = 0x1000;
    heap = HeapStart;
    store_count = 0;
    wrong_dimensions = 0;
    details_flag = theme_flag = zoom_flag = 0;
    memset(memory + HeapStart, 0, sizeof(memory) - HeapStart);
    test_ui_atlas(instance, host);

    /* message table */
    static const char *const messages[] = {
        "MSG_MON_NAME_1", "Goblin", "MSG_MON_NAME_22", "Wolf", "MSG_MAP_NAME_3", "Brightwater",
        "MSG_MON_NAME_300", "Ogre", "A", "Single", "MSG_UNUSED_X", "Unused",
        "MSG_MON_NAME_9", "Iron Warden", "MSG_MON_NAME_10", "Raider", "MSG_MON_NAME_11", "Imp",
        "MSG_MON_NAME_12", "Shade", "MSG_MAP_TITLE_1", "Glass Spire 1F", "MSG_MAP_TITLE_2", "Glass Spire 2F",
        "None", "Never shown", "MSG_MAP_EMPTY", "", "MSG_SHIP", "Ship", "MSG_CANOE", "Canoe",
        /* made-up item names for the item list */
        "MSG_ITM_1", "Mint Salve", "MSG_ITM_2", "Clear Drop", "MSG_ITM_3", "Ember Vial", "MSG_ITM_4", "Lantern Oil",
        "MSG_ITM_5", "Arden Blade", "MSG_ITM_6", "Tobin Charm", "MSG_ITM_7", "Corr Tea",
    };
    uint64_t manager = take(0x60);
    u64(ClassMessage + StaticFields, guest + ClassMessage + 0x40);
    u64(ClassMessage + 0x40, guest + manager);
    u64(manager + MessageDictionary, make_messages(messages, (int)(sizeof(messages) / sizeof(*messages) / 2), bias));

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
    /* the field's hints: low HP first, then the first ailment */
    assert(num("hint.count") == 2 && hint_line("Ada low HP 10 / 40") == 0 && line_kind("hint.", 0) == 2 &&
           hint_line("Ada: Poison") == 1 && line_kind("hint.", 1) == 1 && !num("party.0.status_ok"));
    u32(member + CurrentHp, 11);          /* 11 of 40 is above a quarter */
    run(api, instance, host, 1);
    assert(num("party.0.ok") == 1 && !num("party.0.low"));
    assert(num("hint.count") == 1 && hint_line("Ada: Poison") == 0);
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
    /* KO is said once: not as low HP, not as an ailment; outside a fight it adds no log line */
    assert(num("hint.count") == 1 && hint_line("Ada KO") == 0 && line_kind("hint.", 0) == 2 && !num("clog.count"));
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
    /* the same charges per level for the HUD's cells: level 1 has 3 of 4 left, level 2
     * none of 2, level 3 none of 1 (the spare table's), level 4 none to cast */
    if (SpellCharges) {
        assert(num("party.0.ch.0.n") == 3 && num("party.0.ch.0.max") == 4 && num("party.0.ch.0.left") == 1 &&
               !num("party.0.ch.0.out"));
        assert(num("party.0.ch.1.n") == 0 && num("party.0.ch.1.max") == 2 && num("party.0.ch.1.out") == 1 &&
               !num("party.0.ch.1.left") && num("party.0.ch.2.max") == 1 && num("party.0.ch.2.out") == 1);
        assert(!num("party.0.ch.3.max") && !num("party.0.ch.3.left") && !num("party.0.ch.3.out") &&
               num("party.0.casts") == 1 && !num("party.0.mp_bar") && !num("party.1.casts") && !num("party.0.nocast"));
    } else {
        assert(!published("party.0.ch.0.n") && !published("party.0.casts"));
        assert(num("party.0.mp_bar") == 1 && num("party.0.mp_now") == 50 && num("party.0.mp_most") == 50);
    }
    u64(member + MpCountBase, 0);
    u64(member + MpCountAdd, 0);
    u64(member + MpCounts, 0);
    u32(member + CurrentMp, 0);
    u32(member + BaseMaxMp, 0);
    u32(stats + AddMaxMp, 0);
    run(api, instance, host, InfoPeriod);
    assert(!num("party.0.mp_show"));      /* no MP at all: no line */
    assert(!num("party.0.mp_bar") && num("party.0.mp_most") == 1 && (!SpellCharges || !num("party.0.casts")));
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
    assert(HasLevels ? hint_line("Ada level up") == 0 && line_kind("hint.", 0) == 3 : !num("hint.count"));
    assert(HasLevels ? same_text(txt("party.0.lvline"), "Lv 14") : !published("party.0.lvline"));
    run(api, instance, host, LevelUpTicks);
    assert(!num("party.0.levelup") && !num("hint.count"));   /* the flash ends on its own */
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
    /* the footer's cells: gil with separators, the clock with seconds */
    assert(num("foot.gil_show") == 1 && same_text(txt("foot.gil"), "1,234"));
    assert(num("foot.time_show") == 1 && same_text(txt("foot.time"), "1:02:05"));
    u32(record + SaveGil, 1200);
    run(api, instance, host, 1);
    assert(same_text(txt("info.text"), "Gil 1200 (-34)   Time 1:02"));   /* the change shows for a moment */
    assert(same_text(txt("foot.gil"), "1,200"));   /* the footer shows the amount only */
    u32(record + SaveGil, 1250);
    run(api, instance, host, 1);
    assert(same_text(txt("info.text"), "Gil 1250 (+50)   Time 1:02"));
    u32(record + SaveGil, 1200);
    run(api, instance, host, GilTicks + 1);
    assert(same_text(txt("info.text"), "Gil 1200   Time 1:02"));
    u32(record + SaveGil, (uint32_t)-5);  /* nonsense values are left out, not shown */
    run(api, instance, host, 1);
    assert(same_text(txt("info.text"), "Time 1:02"));
    assert(!num("foot.gil_show") && same_text(txt("foot.gil"), "") && num("foot.time_show") == 1);
    u32(record + SaveGil, 1200);
    run(api, instance, host, 1);          /* a value after none is not a change */
    assert(same_text(txt("info.text"), "Gil 1200   Time 1:02"));
    {   /* separators at every third digit; the clock past ten hours and at a minute's edge */
        static const struct { int gil; const char *text; } grouped[] = {
            {0, "0"}, {999, "999"}, {1000, "1,000"}, {12345, "12,345"}, {999999, "999,999"},
            {1000000, "1,000,000"}, {99999999, "99,999,999"},
        };
        for (size_t i = 0; i < sizeof(grouped) / sizeof(*grouped); ++i) {
            u32(record + SaveGil, (uint32_t)grouped[i].gil);
            run(api, instance, host, 1);
            assert(same_text(txt("foot.gil"), grouped[i].text));
        }
        double later = 36.0 * 3600 + 9 * 60 + 59.9;   /* 36 h 9 min 59.9 s: seconds are cut, not rounded */
        put(record + SavePlayTime, &later, sizeof(later));
        run(api, instance, host, 1);
        assert(same_text(txt("foot.time"), "36:09:59"));
        double none = -1.0;                 /* a nonsense time is left out */
        put(record + SavePlayTime, &none, sizeof(none));
        run(api, instance, host, 1);
        assert(!num("foot.time_show") && same_text(txt("foot.time"), ""));
        put(record + SavePlayTime, &played, sizeof(played));
        u32(record + SaveGil, 1200);
        run(api, instance, host, GilTicks + 1);
        assert(same_text(txt("info.text"), "Gil 1200   Time 1:02") && same_text(txt("foot.time"), "1:02:05"));
    }

    /* ---- theme: the saved switch, kept inside the known themes ---- */
    assert(num("theme") == 0);
    theme_flag = 2;
    run(api, instance, host, 1);
    assert(num("theme") == 2);
    theme_flag = 9;                       /* Battle HUD, the tenth theme */
    run(api, instance, host, 1);
    assert(ThemeCount == 10 && num("theme") == 9);
    theme_flag = ThemeCount;
    run(api, instance, host, 1);
    assert(num("theme") == 0);
    theme_flag = -1;
    run(api, instance, host, 1);
    assert(num("theme") == 0);
    theme_flag = 0;

    /* ---- field to battle ---- */
    int battles_before = (int)num("session.battles"), defeated_before = (int)num("session.defeated");
    int64_t dealt_before = num("stats.dealt"), taken_before = num("stats.taken"), gil_before = num("stats.gil");
    assert(!num("battle.summary_show") && !num("battle.reward_show"));
    assert(!num("foot.exp_show") && !num("foot.exp_last") && same_text(txt("foot.exp"), ""));
    foe_exp = foe_gil = 6;
    foe_art_asset = enemy_art[0].asset;
    FakeFoe goblin_a = make_enemy("MSG_MON_NAME_1", 8, 8);
    FakeFoe goblin_b = make_enemy("MSG_MON_NAME_1", 8, 8);
    foe_art_asset = 0;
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
    /* EXP in the footer is a detail: hidden in a fight while details are off */
    assert(!num("foot.exp_show") && !num("foot.exp_last") && same_text(txt("foot.exp"), ""));
    /* an ordinary opening: no chip text, and no claim either way about running */
    assert(!num("chip.opening_show") && same_text(txt("chip.opening"), "") && !num("chip.no_escape"));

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
    /* with details on: only the defeated goblin's 6 EXP counts, also after the game
     * dropped it from its list; a game without levels has no EXP cell */
    assert(num("foot.exp_show") == HasLevels && !num("foot.exp_last") &&
           same_text(txt("foot.exp"), HasLevels ? "+6" : ""));
    assert(same_text(txt("enemy.2.note"), "Poison   Lv 5   Atk 12   Def 4   Weak: Fire   Resists: Lightning, Earth (absorbs)"));
    assert(!num("enemy.1.note_show") && !num("enemy.0.note_show"));
    u64(wolf.parameter + ConditionList, 0);
    run(api, instance, host, 1);
    assert(same_text(txt("enemy.2.note"), "Lv 5   Atk 12   Def 4   Weak: Fire   Resists: Lightning, Earth (absorbs)"));
    details_flag = 0;
    run(api, instance, host, 1);
    assert(!num("enemy.2.note_show") && !num("battle.details"));
    assert(same_text(txt("info.text"), "Gil 1200   Time 1:02"));   /* gil line stays live in battle */
    assert(!num("foot.exp_show"));

    /* ---- battle exit, then a new encounter ---- */
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);
    assert(!num("battle.active") && !num("battle.enemies"));
    assert(!num("battle.summary_show") && !num("battle.reward_show") && !num("enemy.1.fine"));
    assert(num("hist.0.show") == 1 && same_text(txt("hist.0.text"), "0:02   Dealt 14   Taken 6"));
    /* after the fight the footer shows its EXP as LAST EXP, details on or off */
    assert(num("foot.exp_show") == HasLevels && num("foot.exp_last") == HasLevels &&
           same_text(txt("foot.exp"), HasLevels ? "+6" : ""));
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
    /* a new fight starts its EXP from nothing: none defeated yet */
    assert(!num("foot.exp_show") && !num("foot.exp_last"));
    details_flag = 1;
    run(api, instance, host, 1);
    assert(num("foot.exp_show") == HasLevels && same_text(txt("foot.exp"), HasLevels ? "+0" : ""));
    details_flag = 0;
    run(api, instance, host, 1);
    /* enemy log: one row per kind, in the order met; the nameless one is listed as "Enemy" */
    assert(!num("log.none") && same_text(txt("log.0.name"), "Goblin") && same_text(txt("log.1.name"), "Wolf"));
    char goblin_art[32];
    art_key(goblin_art, enemy_art[0].texture);
    assert(num("log.0.art_show") && same_text(txt("log.0.art"), goblin_art));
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

#if FEATURE_STATUS
    /* ---- helpful conditions in battle: apart from the ailments ---- */
    assert(!num("party.0.buffs_show") && same_text(txt("party.0.buffs"), ""));
    uint64_t helped[4] = {make_condition(ID(condition_labels, "Poison"), 0), make_condition(ID(buff_labels, "Haste"), 0),
                          make_condition(ID(buff_labels, "Protect"), 0), make_condition(ID(buff_labels, "Shell"), 0)};
    u64(member + ConditionList, make_list(helped, 4));
    run(api, instance, host, 1);
    assert(same_text(txt("party.0.status"), "Poison") && same_text(txt("party.0.buffs"), "Haste, Protect, Shell"));
    assert(same_text(txt("party.0.buffs_short"), "Haste +2") && num("party.0.buffs_show") == 1);
    assert(!num("party.1.buffs_show") && same_text(txt("party.1.buffs"), ""));   /* an empty slot */
    u64(member + ConditionList, make_list(helped + 1, 1));
    run(api, instance, host, 1);
    assert(same_text(txt("party.0.buffs_short"), "Haste") && same_text(txt("party.0.status"), ""));
    uint64_t foe_haste = make_condition(ID(buff_labels, "Haste"), 0);
    u64(ogre.parameter + ConditionList, make_list(&foe_haste, 1));
    run(api, instance, host, 1);
    assert(num("enemy.0.note_show") == 1 && strstr(txt("enemy.0.note"), "Haste"));
    u64(ogre.parameter + ConditionList, make_list(helped, 2));   /* ailments first, then the buffs */
    run(api, instance, host, 1);
    assert(same_text(txt("enemy.0.note"), "Poison   Haste"));
    u64(ogre.parameter + ConditionList, 0);
    /* many buffs never push an ailment out: 28 buffs and then one ailment (more than the old limit of 24) */
    {
        uint64_t crowd[29];
        for (int i = 0; i < 28; ++i)
            crowd[i] = make_condition(buff_labels[i % (int)(sizeof(buff_labels) / sizeof(*buff_labels))].id, 0);
        crowd[28] = make_condition(ID(condition_labels, "Sleep"), 0);
        u64(member + ConditionList, make_list(crowd, 29));
        run(api, instance, host, 1);
        assert(same_text(txt("party.0.status"), "Sleep") && num("party.0.buffs_show") == 1);
        assert(strncmp(txt("party.0.buffs"), "Haste, Protect, Shell", 21) == 0);
        /* each buff is named once, however often the list holds it */
        const int kinds = (int)(sizeof(buff_labels) / sizeof(*buff_labels));
        char every[TextBytes], first_more[TextBytes];
        int used = 0;
        for (int i = 0; i < kinds; ++i)
            used += snprintf(every + used, sizeof(every) - (size_t)used, "%s%s", i ? ", " : "", buff_labels[i].label);
        assert(used < TextBytes);
        snprintf(first_more, sizeof(first_more), "%s +%d", buff_labels[0].label, kinds - 1);
        assert(same_text(txt("party.0.buffs"), every) && same_text(txt("party.0.buffs_short"), first_more));
        assert(same_text(first_more, "Haste +7"));
    }
    u64(member + ConditionList, make_list(helped, 4));
    /* LEVEL UP takes the place of the buffs for as long as it shows */
    u32(member + TempLevel, 13);
    run(api, instance, host, InfoPeriod);
    assert(num("party.0.levelup") == HasLevels && num("party.0.buffs_show") == !HasLevels);
    run(api, instance, host, LevelUpTicks);
    assert(!num("party.0.levelup") && num("party.0.buffs_show") == 1);
    u32(member + TempLevel, 12);
    run(api, instance, host, InfoPeriod);
    u32(battle + BattleActive, 0);        /* out of battle: no buff line */
    run(api, instance, host, 1);
    assert(!num("party.0.buffs_show") && same_text(txt("party.0.buffs"), "") &&
           same_text(txt("party.0.buffs_short"), "") && same_text(txt("party.0.status"), "Poison"));
    u64(member + ConditionList, 0);
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
#endif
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
    /* the header's area line on the world map: the map and the place stood by */
    assert(num("hud.area_show") == 1 && same_text(txt("hud.area"), "World map - Brightwater"));
    /* the game names no battle area: a fight keeps the line it started with, though
     * the world map's places are cleared for it */
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(!num("landmark.near") && same_text(txt("hud.area"), "World map - Brightwater"));
    u32(battle + BattleActive, 0);
    for (int waited = 0; !num("landmark.near") && waited < 400; ++waited) run(api, instance, host, 1);
    assert(num("landmark.near") == 1 && same_text(txt("hud.area"), "World map - Brightwater"));
    assert(num("landmark.chests_known") == 1 && same_text(txt("landmark.chests"), "Chests 2 / 5"));
    assert(hint_line("3 chests not opened here") >= 0);
    u32((points[0] - guest) + PointTreasure + TreasureValue, 3);   /* a chest is opened */
    run(api, instance, host, LandmarkPeriod + 1);
    assert(same_text(txt("landmark.chests"), "Chests 3 / 5") && hint_line("2 chests not opened here") >= 0);
    u32((points[0] - guest) + PointTreasure + TreasureValue, 4);
    run(api, instance, host, LandmarkPeriod + 1);
    assert(hint_line("1 chest not opened here") >= 0);
    u32((points[0] - guest) + PointTreasure + TreasureValue, 5);   /* all opened: no line */
    run(api, instance, host, LandmarkPeriod + 1);
    assert(!num("hint.count") && num("hint.none") == 1);
    u32((points[0] - guest) + PointTreasure + TreasureValue, 3);
    run(api, instance, host, LandmarkPeriod + 1);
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
#if FEATURE_VEHICLES
    /* ---- parked vehicles: watched, alive, not the one ridden, on the map ----
     * The ship (id 1) is parked to the east; the canoe (2) at Brightwater,
     * ridden; the airship (3) is not watched by the game; the fourth's object
     * is gone (another world), so its position is stale. */
    static const float parked[4][2] = {{520.0f, 300.0f}, {410.0f, 420.0f}, {380.0f, 400.0f}, {390.0f, 400.0f}};
    uint64_t vehicle_monitors[4];
    for (int i = 0; i < 4; ++i) {
        uint64_t watcher = take(0x80), entity = take(0x20);
        /* where a place keeps its chest counter and shop list, a vehicle's
         * monitor holds other things: they must never be read as such */
        u32(watcher + PointTreasure + TreasureMax, 5);
        u32(watcher + PointTreasure + TreasureValue, 1);
        u64(watcher + PointShops, make_list(signs, 3));
        put(watcher + MonitorPosition, parked[i], 8);
        u32(watcher + VehicleTransportId, (uint32_t)i + 1);
        memory[watcher + VehicleMonitoring] = i != 2;
        u64(watcher + EntityMonitorEntity, guest + entity);
        u64(entity + UnityCachedPtr, i == 3 ? 0 : UINT64_C(0x7100002340));
        u64(watcher + VehicleMessageId, make_string(i ? "MSG_CANOE" : "MSG_SHIP"));
        vehicle_monitors[i] = guest + watcher;
    }
    uint64_t vehicle_list = make_list(vehicle_monitors, 4);
    uint64_t transport = take(0x40), riding = take(0x80);
    u64(ui + VehicleList, vehicle_list);
    u64(monitor + PlayerTransportHandle, guest + transport);
    u64(transport + TransportCurrent, guest + riding);
    u32(riding + TransportInfoId, 2);
    u32(riding + TransportInfoType, 3);
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("vehicle.any") == 1 && num("veh.0.show") == 1 && !num("veh.1.show"));
    assert(num("veh.0.x") == (int)(120.0f * MarkerSpan / WorldSide) && num("veh.0.y") == (int)(-100.0f * MarkerSpan / WorldSide));
    assert(same_text(txt("landmark.name"), "Brightwater"));   /* the party stands at Brightwater */
    u32(riding + TransportInfoType, 1);   /* on foot: the canoe is parked too */
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("veh.0.show") == 1 && num("veh.1.show") == 1 && !num("veh.2.show"));
    assert(num("veh.1.x") == num("lm.0.x") && num("veh.1.y") == num("lm.0.y"));
    /* a place at the same distance as a vehicle keeps its name; near only a vehicle, it is named */
    assert(num("landmark.near") == 1 && same_text(txt("landmark.name"), "Brightwater"));
    float by_ship[2] = {518.0f, 302.0f};
    put(monitor + MonitorPosition, by_ship, sizeof(by_ship));
    run(api, instance, host, 2);
    assert(num("landmark.near") == 1 && same_text(txt("landmark.name"), "Ship"));
    assert(!num("landmark.shops_known") && !num("landmark.chests_known"));
    assert(same_text(txt("hud.area"), "World map"));   /* a vehicle is not an area */
    put(monitor + MonitorPosition, world_spot, sizeof(world_spot));
    run(api, instance, host, 2);
    assert(same_text(txt("landmark.name"), "Brightwater") && num("landmark.chests_known") == 1);
    /* zoomed: placed exactly like the landmarks, and hidden outside the window */
    for (zoom_flag = 1; zoom_flag <= 2; ++zoom_flag) {
        run(api, instance, host, 2);
        assert(num("map.zoomed") == 1 && num("veh.1.show") == 1 &&
               num("veh.1.x") == num("lm.0.x") && num("veh.1.y") == num("lm.0.y"));
        assert(num("veh.0.show") == (zoom_flag == 1));   /* 120 picture pixels away: in the half-size window only */
    }
    zoom_flag = 0;
    run(api, instance, host, 1);
    /* a list the game could not have: nothing is drawn from it */
    u32((vehicle_list - guest) + ListCount, 1000);
    run(api, instance, host, LandmarkPeriod + 1);
    assert(!num("vehicle.any") && !num("veh.0.show"));
    u32((vehicle_list - guest) + ListCount, 4);
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("vehicle.any") == 1);
    /* a battle hides them, and they come back after it */
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(!num("vehicle.any") && !num("veh.0.show") && !num("veh.1.show"));
    u32(battle + BattleActive, 0);
    run(api, instance, host, 60);
    assert(num("vehicle.any") == 1 && num("veh.0.show") == 1);
    /* FF V's list: one monitor for every vehicle the game can show (17 there),
     * most of them not on this map. Here 20, the first 12 not watched and 8
     * parked ones from index 12 on, past the first 16: the first six are drawn,
     * each in its place, and the slots past six stay untouched. */
    {
        uint64_t many[20];
        for (int i = 0; i < 20; ++i) {
            uint64_t watcher = take(0x80), entity = take(0x20);
            float spot_at[2] = {100.0f + 60.0f * (float)(i - 12), 600.0f - 10.0f * (float)(i - 12)};
            put(watcher + MonitorPosition, spot_at, 8);
            u32(watcher + VehicleTransportId, 10 + (uint32_t)i);
            memory[watcher + VehicleMonitoring] = i >= 12;
            u64(watcher + EntityMonitorEntity, guest + entity);
            u64(entity + UnityCachedPtr, UINT64_C(0x7100002340));
            u64(watcher + VehicleMessageId, make_string("MSG_SHIP"));
            many[i] = guest + watcher;
        }
        u64(ui + VehicleList, make_list(many, 20));
        run(api, instance, host, LandmarkPeriod + 1);
        assert(num("vehicle.any") == 1);
        for (int i = 0; i < VehicleSlots; ++i) {
            char show[40], at_x[40], at_y[40];
            slot_key(show, "veh.", i, ".show");
            slot_key(at_x, "veh.", i, ".x");
            slot_key(at_y, "veh.", i, ".y");
            assert(num(show) == 1 && num(at_x) == (int)((60.0f * (float)i - 300.0f) * MarkerSpan / WorldSide) &&
                   num(at_y) == (int)((200.0f - 10.0f * (float)i) * MarkerSpan / WorldSide));
        }
        for (int i = 0; i < store_count; ++i) assert(strncmp(store[i].name, "veh.6.", 6) != 0);
        /* the party, still at Brightwater, keeps its name, shops and chests */
        assert(same_text(txt("landmark.name"), "Brightwater") && num("landmark.chests_known") == 1);
        u64(ui + VehicleList, vehicle_list);
        run(api, instance, host, LandmarkPeriod + 1);
        assert(num("veh.0.show") == 1 && num("veh.1.show") == 1 && !num("veh.2.show"));
    }
#else
    /* switched off: none of the vehicle values exist */
    for (int i = 0; i < store_count; ++i)
        assert(strncmp(store[i].name, "veh.", 4) != 0 && strncmp(store[i].name, "vehicle.", 8) != 0);
#endif
    /* leaving the world map clears the landmarks */
    u32(user + AreaType, 1);
    u32(user + MapId, 12);
    run(api, instance, host, 1);
#if FEATURE_VEHICLES
    assert(!num("vehicle.any") && !num("veh.0.show") && !num("veh.1.show"));
    u64(ui + VehicleList, 0);
#endif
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
    assert(hint_line("Danger high") < 0);
    u32(lot + LotCounter, 30);                    /* three quarters exactly is not high */
    run(api, instance, host, 1);
    assert(hint_line("Danger high") < 0);
    u32(lot + LotCounter, 31);
    run(api, instance, host, 1);
    assert(hint_line("Danger high") >= 0 && line_kind("hint.", hint_line("Danger high")) == 1);
    details_flag = 0;                             /* a detail: gone with the switch */
    run(api, instance, host, 1);
    assert(hint_line("Danger high") < 0);
    details_flag = 1;
    u32(lot + LotCounter, 55);
    run(api, instance, host, 1);
    assert(num("encounter.value") == 40 && hint_line("Danger high") >= 0);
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

#if FEATURE_MAPINFO
    /* ---- the map's own title in the header ---- */
    assert(!num("map.title_show") && !num("map.title_or_battle"));   /* no way to the map row yet */
    uint64_t map_manager = take(0x200), model = take(0x40);
    uint64_t first_floor = make_map_row("MSG_MAP_TITLE_1"), second_floor = make_map_row("MSG_MAP_TITLE_2");
    u64(controller + MapFieldManager, guest + map_manager);
    u64(map_manager + MapCurrentModel, guest + model);
    u64(model + MapModelMaster, first_floor);
    run(api, instance, host, LandmarkPeriod + 1);  /* a pointer that appears later is found at the next try */
    assert(num("map.title_show") == 1 && num("map.title_or_battle") == 1 &&
           same_text(txt("map.title"), "Glass Spire 1F"));
    assert(num("hud.area_show") == 1 && same_text(txt("hud.area"), "Glass Spire 1F"));
    /* the same map is not read again: a changed row shows nothing new */
    u64((first_floor - guest) + MasterStrings, make_array((uint64_t[]){make_string("a"), make_string("b"),
        make_string("MSG_MAP_TITLE_2")}, 3));
    run(api, instance, host, LandmarkPeriod * 3);
    assert(same_text(txt("map.title"), "Glass Spire 1F"));
    /* the map number moves first: the old row is not taken as the new map's title */
    u32(user + MapId, 50);
    run(api, instance, host, LandmarkPeriod * 2);
    assert(!num("map.title_show") && same_text(txt("map.title"), ""));
    assert(!num("hud.area_show") && same_text(txt("hud.area"), ""));   /* never the old map's name */
    u64(model + MapModelMaster, second_floor);     /* now the game has set the new map up */
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("map.title_show") == 1 && same_text(txt("map.title"), "Glass Spire 2F"));
    /* in battle the header says "Enemies": the title steps aside and comes back unread */
    u64((second_floor - guest) + MasterStrings, 0);
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(!num("map.title_show") && num("map.title_or_battle") == 1);
    assert(num("hud.area_show") == 1 && same_text(txt("hud.area"), "Glass Spire 2F"));   /* kept in the fight */
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);
    assert(num("map.title_show") == 1 && same_text(txt("map.title"), "Glass Spire 2F"));
    /* no title: the key "None" (even when the table has it), a key not in the
     * table, an empty text, the world map, and a row with no title column */
    static const char *const untitled[] = {"None", "MSG_NOT_A_TITLE", "MSG_MAP_EMPTY", "MSG_MAP_TITLE_1"};
    for (int i = 0; i < 5; ++i) {
        u64(model + MapModelMaster, i < 4 ? make_map_row(untitled[i]) : make_master(NULL, (int[]){0}, 1));
        memory[model + MapModelWorld] = i == 3;
        u32(user + MapId, 51 + (uint32_t)i);
        run(api, instance, host, 2);
        assert(!num("map.title_show") && !num("map.title_or_battle") && same_text(txt("map.title"), ""));
    }
    memory[model + MapModelWorld] = 0;
    /* a broken way to the row: nothing shown, nothing read wrong, found once it is there */
    u64(map_manager + MapCurrentModel, 0);
    u64(model + MapModelMaster, first_floor);
    u32(user + MapId, 60);
    run(api, instance, host, LandmarkPeriod * 2);
    assert(!num("map.title_show"));
    u64(map_manager + MapCurrentModel, guest + model);
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("map.title_show") == 1 && same_text(txt("map.title"), "Glass Spire 2F"));
    /* back into the same map quickly: its row is taken after a short wait */
    u32(user + MapId, 61);
    run(api, instance, host, LandmarkPeriod * 2);
    assert(!num("map.title_show"));
    run(api, instance, host, LandmarkPeriod * (TitleStaleWait + 1));
    assert(num("map.title_show") == 1 && same_text(txt("map.title"), "Glass Spire 2F"));
    /* through a map whose own row was never read: its row is still the one
     * in place when the next map begins, and is not taken for that map */
    uint64_t passed_row = make_map_row("MSG_MAP_TITLE_1"), last_row = make_map_row("MSG_MAP_TITLE_2");
    u32(user + MapId, 63);
    run(api, instance, host, 1);              /* the read at the change sees the old row */
    assert(!num("map.title_show"));
    u64(model + MapModelMaster, passed_row);  /* the game sets map 63 up ... */
    run(api, instance, host, 5);
    u32(user + MapId, 64);                    /* ... and the party leaves it before it is read */
    run(api, instance, host, 1);
    assert(!num("map.title_show") && same_text(txt("map.title"), ""));
    run(api, instance, host, LandmarkPeriod * 2);
    assert(!num("map.title_show"));
    u64(model + MapModelMaster, last_row);    /* map 64's own row */
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("map.title_show") == 1 && same_text(txt("map.title"), "Glass Spire 2F"));
    /* the party goes (a save is loaded) and comes back on another map while
     * the old map's row is still in place: that row is not the new title */
    u32(0xa00 + ListCount, 0);
    run(api, instance, host, 2);
    assert(!num("party.ready") && !num("map.title_show") && !num("hud.area_show"));
    u32(user + MapId, 65);
    run(api, instance, host, 2);
    u32(0xa00 + ListCount, 1);
    run(api, instance, host, 1);
    assert(num("party.ready") == 1 && !num("map.title_show"));
    run(api, instance, host, LandmarkPeriod * 2);
    assert(!num("map.title_show"));
    u64(model + MapModelMaster, passed_row);  /* map 65's own row */
    run(api, instance, host, LandmarkPeriod + 1);
    assert(num("map.title_show") == 1 && same_text(txt("map.title"), "Glass Spire 1F"));
    u64(controller + MapFieldManager, 0);
    u32(user + MapId, 66);
    run(api, instance, host, 1);
    assert(!num("map.title_show"));
#endif

    /* ---- how a fight opens; experience; totals over every session ---- */
    uint64_t pop = take(0x40);
    u64(battle + BattlePop, guest + pop);
    u32(pop + PopFixedState, OpeningBack);
    u32(battle + BattleEscapeType, EscapeAll);
    u32(battle + BattleActive, 1);
    run(api, instance, host, 2);
    assert(num("battle.opening_show") == 1 && same_text(txt("battle.opening"), "Back attack   No escape"));
    assert(num("chip.opening_show") == 1 && same_text(txt("chip.opening"), "Back attack") && num("chip.no_escape") == 1);
    assert(!num("encounter.show"));
    {   /* every opening the game names has a short chip name */
        static const struct { int kind; const char *chip; } openings[] = {
            {OpeningFirst, "Preemptive"}, {OpeningBack, "Back attack"}, {OpeningEnemyFirst, "Enemy first"},
            {OpeningEnemySide, "Pincer"}, {OpeningSide, "Side attack"},
        };
        for (size_t i = 0; i < sizeof(openings) / sizeof(*openings); ++i) {
            u32(pop + PopFixedState, (uint32_t)openings[i].kind);
            run(api, instance, host, 1);
            assert(num("chip.opening_show") == 1 && same_text(txt("chip.opening"), openings[i].chip));
        }
    }
    u32(pop + PopFixedState, 0);
    run(api, instance, host, 1);
    assert(same_text(txt("battle.opening"), "No escape"));
    assert(!num("chip.opening_show") && same_text(txt("chip.opening"), "") && num("chip.no_escape") == 1);
    u32(battle + BattleEscapeType, 4);            /* only the enemies cannot run */
    run(api, instance, host, 1);
    assert(!num("battle.opening_show") && !num("chip.no_escape"));
    u32(battle + BattleEscapeType, EscapeAll);
    u32(pop + PopFixedState, OpeningBack);
    run(api, instance, host, 1);
    assert(num("chip.no_escape") == 1);
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);
    assert(!num("battle.opening_show"));
    assert(!num("chip.opening_show") && !num("chip.no_escape"));   /* the chips are for a fight only */
    u32(battle + BattleEscapeType, 4);
    u32(pop + PopFixedState, 0);
    assert(num("life.battles") == LifeBattles + num("session.battles") &&
           num("life.defeated") == LifeDefeated + num("session.defeated") &&
           num("life.dealt") == LifeDealt + num("stats.dealt") && num("life.minutes") >= LifeMinutes);
    assert(txt("life.time")[0] == '2' && txt("life.time")[1] == ':');

#if FEATURE_FOESTATS
    /* ---- boss tag: the game's own boss column, and only the value 1 ---- */
    foe_boss = 1;
    FakeFoe warden = make_enemy("MSG_MON_NAME_9", 50, 50);
    foe_boss = 0;
    FakeFoe pirate = make_enemy("MSG_MON_NAME_10", 10, 10);
    foe_boss = 1;
    foe_columns = 30;                     /* a row too short to hold the column: not a boss */
    FakeFoe imp = make_enemy("MSG_MON_NAME_11", 6, 6);
    foe_columns = 38;
    foe_boss = 2;                         /* any other value is not a boss either */
    FakeFoe wraith = make_enemy("MSG_MON_NAME_12", 9, 9);
    foe_boss = 0;
    uint64_t boss_fight[4] = {warden.object, pirate.object, imp.object, wraith.object};
    u64(info + BattleEnemies, make_list(boss_fight, 4));
    u32(pop + PopFixedState, 0);
    u32(battle + BattleEscapeType, 4);
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(num("battle.enemies") == 4 && same_text(txt("enemy.0.name"), "Iron Warden"));
    assert(num("enemy.0.boss_alive") == 1 && !num("enemy.0.plain_alive") && num("enemy.0.alive") == 1);
    for (int i = 1; i < 4; ++i) {
        char boss_key[40], plain_key[40];
        slot_key(boss_key, "enemy.", i, ".boss_alive");
        slot_key(plain_key, "enemy.", i, ".plain_alive");
        assert(!num(boss_key) && num(plain_key) == 1);
    }
    assert(!num("enemy.4.boss_alive") && !num("enemy.4.plain_alive"));
    assert(num("battle.opening_show") == 1 && same_text(txt("battle.opening"), "Boss"));
    u32(pop + PopFixedState, OpeningBack);
    u32(battle + BattleEscapeType, EscapeAll);
    run(api, instance, host, 1);
    assert(same_text(txt("battle.opening"), "Back attack   Boss   No escape"));
    u32(warden.parameter + CurrentHp, 0);   /* the boss falls: its tag and colour go */
    run(api, instance, host, 1);
    assert(same_text(txt("battle.opening"), "Back attack   No escape"));
    assert(!num("enemy.0.boss_alive") && !num("enemy.0.plain_alive") && num("enemy.0.down") == 1);
    u32(pop + PopFixedState, 0);
    u32(battle + BattleEscapeType, 4);
    run(api, instance, host, 1);
    assert(!num("battle.opening_show") && same_text(txt("battle.opening"), ""));
    u32(warden.parameter + CurrentHp, 50);
    run(api, instance, host, 1);
    assert(num("enemy.0.boss_alive") == 1 && same_text(txt("battle.opening"), "Boss"));
    u32(battle + BattleActive, 0);           /* the fight ends: everything clears with the roster */
    run(api, instance, host, 1);
    assert(!num("battle.opening_show") && same_text(txt("battle.opening"), ""));
    for (int i = 0; i < EnemySlots; ++i) {
        char boss_key[40], plain_key[40];
        slot_key(boss_key, "enemy.", i, ".boss_alive");
        slot_key(plain_key, "enemy.", i, ".plain_alive");
        assert(!num(boss_key) && !num(plain_key));
    }
    /* a later fight meets an ordinary enemy of the same name: the log keeps the mark */
    FakeFoe double_of = make_enemy("MSG_MON_NAME_9", 40, 40);
    u64(info + BattleEnemies, make_list(&double_of.object, 1));
    u32(battle + BattleActive, 1);
    run(api, instance, host, 1);
    assert(same_text(txt("enemy.0.name"), "Iron Warden") && num("enemy.0.plain_alive") == 1 &&
           !num("enemy.0.boss_alive") && !num("battle.opening_show"));
    u32(battle + BattleActive, 0);
    run(api, instance, host, 1);
    /* the Enemies page marks the boss, also with details off */
    assert(same_text(txt("log.4.name"), "Iron Warden") && num("log.4.extra_show") == 1 &&
           same_text(txt("log.4.extra"), "Boss"));
    assert(same_text(txt("log.6.name"), "Imp") && !num("log.5.extra_show") && !num("log.6.extra_show") &&
           !num("log.7.extra_show"));
    details_flag = 1;
    run(api, instance, host, 1);
    assert(strncmp(txt("log.4.extra"), "Boss", 4) == 0 && same_text(txt("log.1.extra"),
           "Lv 5   Weak: Fire   Resists: Lightning, Earth (absorbs)"));
    details_flag = 0;
    run(api, instance, host, 1);
#endif
    int status_values[8] = {0};
    status_values[StatusExpIndex] = 100;          /* experience the character starts with */
    u64(0xd00 + OwnedStatus, make_master(NULL, status_values, 8));
    u32(0x1300 + SaveExp, 1234);
    run(api, instance, host, 1);
    assert(num("party.0.exp") == (HasLevels ? 1334 : 0) && num("party.0.exp_show") == HasLevels);
#if FEATURE_NEXTEXP
    /* experience to the next level: the game's cache, only while it belongs to the experience shown */
    assert(!num("party.0.next_show"));    /* nothing cached yet */
    u32(0xd00 + NextExpCache, 466);
    u32(0xd00 + NextExpCheck, 1334);
    run(api, instance, host, InfoPeriod);
    assert(num("party.0.next_show") == HasLevels && num("party.0.next") == (HasLevels ? 466 : 0));
    u32(0xd00 + NextExpCheck, 1300);      /* worked out for older experience: not shown */
    run(api, instance, host, InfoPeriod);
    assert(!num("party.0.next_show"));
    u32(0xd00 + NextExpCheck, 1334);
    u32(0xd00 + NextExpCache, 0);         /* nothing left to gain */
    run(api, instance, host, InfoPeriod);
    assert(!num("party.0.next_show"));
    u32(0xd00 + NextExpCache, 466);
    run(api, instance, host, InfoPeriod);
    assert(num("party.0.next_show") == HasLevels);
    u32(member + TempLevel, 13);          /* LEVEL UP has the place while it shows */
    run(api, instance, host, InfoPeriod);
    assert(num("party.0.levelup") == HasLevels && !num("party.0.next_show"));
    run(api, instance, host, LevelUpTicks);
    assert(!num("party.0.levelup") && num("party.0.next_show") == HasLevels);
    /* another member takes the slot: its own cache is read at once, and the
     * one before never shows for it; then back (two samples in a row, so at
     * most one of them is a slot's turn to be read again) */
    {
        uint64_t newcomer = take(0x100);
        memcpy(memory + newcomer, memory + 0xd00, 0x100);
        u32(newcomer + NextExpCache, 250);
        u64(0xb00 + ArrayData, guest + newcomer);
        run(api, instance, host, 1);
        assert(num("party.0.next_show") == HasLevels && num("party.0.next") == (HasLevels ? 250 : 0));
        u64(0xb00 + ArrayData, guest + 0xd00);
        run(api, instance, host, 1);
        assert(num("party.0.next_show") == HasLevels && num("party.0.next") == (HasLevels ? 466 : 0));
    }
    u32(member + TempLevel, 12);
    u32(0x1300 + SaveExp, 1300);          /* experience gained: the old cache no longer applies */
    run(api, instance, host, 1);
    assert(!num("party.0.next_show") && !num("party.1.next_show"));
    u32(0xd00 + NextExpCache, 0);
    u32(0xd00 + NextExpCheck, 0);
#endif
    u64(0xd00 + OwnedStatus, 0);
    assert(num("party.0.pct") >= 0 && num("party.0.pct") <= 100);
    u32(0x1300 + SaveExp, 0);

#if FEATURE_TARGET && FEATURE_FOESTATS && FEATURE_DETAILS && FEATURE_OPENING && FEATURE_STATUS
    test_hud(api, instance, host, battle, info, member, pop, state, cursor);
#endif

    test_town(api, instance, host, user, battle, monitor, controller);
    test_plain_map(api, instance, host, user, monitor);
    test_items(api, instance, host, user, battle);

    printf("Passed extras (table layout %d): " STITCH_TEST_NAME "blink-free plain map, even marker speed, zoomed view, place info inside towns, encounter meter, battle opening, experience, saved totals, ailments and low HP, enemy HP with duplicate names, "
           "boss tag, party buffs, experience to next level, map title, vehicle markers, damage, death, hit numbers, gliding bars, low enemy HP, fight summary, fight clock, last-fight recap, level-up, session count and records, fight history, enemy log, rolling numbers, marker trail, world progress, gil change, enemy level, targeting, enemy ailments, details switch, battle exit, marker easing, "
           "landmarks, unvisited places, chest counts, level and MP, spell charges, gil and play time, theme, picture atlas, footer cells, area line, opening chips, "
           "HUD focus card, enemy rows, element icons, combat log, hints, spell charge cells, fight numbers, "
           "item list%s.\n", bias, FEATURE_ITEMS && FEATURE_ENEMIES ? "" : " (switched off)");
    if (!bias) {                          /* every name published, for the dashboard check */
        printf("Keys");
        for (int i = 0; i < store_count; ++i) printf(" %s", store[i].name);
        printf("\n");
    }
}
