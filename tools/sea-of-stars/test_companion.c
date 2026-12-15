// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "companion.c"

static unsigned char heap[128 * 1024];
static uint64_t clock_tick, arena = 0x1000;
static int team_low, team_down, team_hp, team_focus, team_percent;
static int battle, party_hp, enemy_hp, route_show, selected_chart, ui_tab;
static int follow, pin_set, follow_show, distance_to_pin;
static char bearing[16];
static int64_t map_tap_sequence;
static double map_tap_x, map_tap_y, follow_x0, follow_x1;
static int chart_show, trail_show, edit_ready;
static double chart_x, chart_z;
static char area_string[120], party_name[96], party_portrait[64], chart_area[112];
static int enemy_max, enemy_turns, lock_match[2], move_show;
static int enemy_art_show, inspect_art_show, strip_show, strip_art_show;
static int affinity_weak, affinity_resist, affinity_immune, affinity_neutral, affinity_unavailable;
static char enemy_art[96], inspect_art[96], strip_art[96];
static char shown_move_factor[16];
static int combo_points, combo_amount, combo_cap, primary, affected, inspected, hp_delta, hp_after;
static int ult_show, ult_full, ult_percent, foe_shield, shield_hits, shield_remaining;
static int log_show, log_empty, log_delta[2], log_hp[2];
static int visible_matches, selected_move_art_show;
static int book_ready, book_id, book_first, book_live, book_next, book_pages, book_favorite, book_range;
static int book_hp_low, book_hp_high, book_affinity_weak;
static int book_live_hp[2], book_live_empty, book_profile;
static int64_t book_live_id[2], strip_tap_id;
static int threat_show, threat_ready, threat_empty, threat_matches, party_low, party_down;
static int64_t threat_id[4];
static char book_name[96];
static char row_factor[16];
static char lock_label[2][16], move_label[120];
static TouchMailbox mailbox;

static EdenDsmodBool mailbox_load(void *user, uint32_t offset, uint32_t *value) {
    memcpy(value, (const unsigned char *)user + offset, sizeof(*value));
    return 1;
}

static EdenDsmodBool mailbox_store32(void *user, uint32_t offset, uint32_t value) {
    memcpy((unsigned char *)user + offset, &value, sizeof(value));
    return 1;
}

static EdenDsmodBool mailbox_store64(void *user, uint32_t offset, uint64_t value) {
    memcpy((unsigned char *)user + offset, &value, sizeof(value));
    return 1;
}

static EdenDsmodBool mailbox_load64(void *user, uint32_t offset, uint64_t *value) {
    memcpy(value, (const unsigned char *)user + offset, sizeof(*value));
    return 1;
}

static uint64_t alloc(void) { arena += 512; assert(arena < sizeof(heap)); return arena; }
static void link_at(uint64_t at, uint64_t value) { memcpy(heap + at, &value, 8); }
static void int_at(uint64_t at, int value) { memcpy(heap + at, &value, 4); }
static void affinity_at(uint64_t entries, int index, int hash, int type, float factor) {
    uint64_t entry = entries + 0x20 + (unsigned)index * 16;
    int_at(entry, hash);
    int_at(entry + 4, -1);
    int_at(entry + 8, type);
    memcpy(heap + entry + 12, &factor, sizeof(factor));
}
static uint64_t managed_string(const char *text) {
    uint64_t object = alloc();
    int len = (int)strlen(text);
    int_at(object + 0x10, len);
    for (int i = 0; i < len; ++i) heap[object + 0x14 + i * 2] = (unsigned char)text[i];
    return object;
}

static uint64_t typed_object(const char *name) {
    uint64_t object = alloc(), klass = alloc(), names = alloc();
    memcpy(heap + names, name, strlen(name) + 1);
    link_at(klass + 0x10, names);
    link_at(object, klass);
    return object;
}

static uint64_t fake_list(uint64_t first) {
    uint64_t list = alloc(), array = alloc();
    link_at(list + 0x10, array);
    int_at(list + 0x18, 1);
    int_at(array + 0x18, 1);
    link_at(array + 0x20, first);
    return list;
}

static uint64_t fake_dictionary(uint64_t key, uint64_t value) {
    uint64_t dict = alloc(), entries = alloc();
    Entry entry = {1, -1, key, value};
    link_at(dict + 0x18, entries);
    int_at(dict + 0x20, 1);
    int_at(entries + 0x18, 1);
    memcpy(heap + entries + 0x20, &entry, sizeof(entry));
    return dict;
}

static uint64_t slot_offsets[] = {
    PartyManager, StatsManager, CombatManager, LevelManager, LocalizationManager, UIManager, ActivityManager,
    InventoryManager, RelicManager, ProgressionManager,
};
static uint64_t methods[sizeof(slot_offsets) / sizeof(slot_offsets[0])];

static uint64_t set_manager(int slot) {
    uint64_t method = alloc(), klass = alloc(), context = alloc(), generic = alloc();
    uint64_t fields = alloc(), instance = alloc();
    methods[slot] = method;
    link_at(method + 0x20, klass);
    link_at(klass + 0xc0, context);
    link_at(context, generic);
    link_at(generic + 0xb8, fields);
    link_at(fields + 0x10, instance);
    return instance;
}

static EdenDsmodBool read_heap(void *opaque, uint64_t address, void *output, size_t count) {
    (void)opaque;
    if (address < sizeof(heap) && count <= sizeof(heap) - address) {
        memcpy(output, heap + address, count);
        return 1;
    }
    for (size_t i = 0; i < sizeof(methods) / sizeof(methods[0]); ++i) {
        if (address == UINT64_C(0x10000000) + slot_offsets[i] && count == 8) {
            memcpy(output, &methods[i], count);
            return 1;
        }
    }
    return 0;
}

static uint64_t now(void *ignored) { (void)ignored; return clock_tick; }
static int64_t get(void *ignored, const char *key, int64_t fallback) {
    (void)ignored;
    if (!strcmp(key, "@flag:chart")) return selected_chart;
    if (!strcmp(key, "@flag:chart_follow")) return follow;
    if (!strcmp(key, "@map_tap_seq")) return map_tap_sequence;
    return fallback;
}

static double get_float(void *unused, const char *key, double fallback) {
    (void)unused;
    if (!strcmp(key, "@map_tap_x")) return map_tap_x;
    if (!strcmp(key, "@map_tap_y")) return map_tap_y;
    return fallback;
}

static void integer_published(void *opaque, const char *key, int64_t value) {
    (void)opaque;
    if (!strcmp(key, "battle.active")) battle = (int)value;
    if (!strcmp(key, "team.hp")) team_hp = (int)value;
    if (!strcmp(key, "team.low")) team_low = (int)value;
    if (!strcmp(key, "team.down")) team_down = (int)value;
    if (!strcmp(key, "team.focus")) team_focus = (int)value;
    if (!strcmp(key, "team.percent")) team_percent = (int)value;
    if (!strcmp(key, "party.0.hp")) party_hp = (int)value;
    if (!strcmp(key, "foe.0.hp")) enemy_hp = (int)value;
    if (!strcmp(key, "route.ready")) route_show = (int)value;
    if (!strcmp(key, "chart.active")) chart_show = (int)value;
    if (!strcmp(key, "chart.trail")) trail_show = (int)value;
    if (!strcmp(key, "edit.ready")) edit_ready = (int)value;
    if (!strcmp(key, "foe.0.maximum")) enemy_max = (int)value;
    if (!strcmp(key, "foe.0.turns")) enemy_turns = (int)value;
    if (!strcmp(key, "foe.0.art_show")) enemy_art_show = (int)value;
    if (!strcmp(key, "foe.0.shield_show")) foe_shield = (int)value;
    if (!strcmp(key, "shield.0.hits")) shield_hits = (int)value;
    if (!strcmp(key, "shield.0.remaining")) shield_remaining = (int)value;
    if (!strcmp(key, "battle.ultimate_show")) ult_show = (int)value;
    if (!strcmp(key, "battle.ultimate_full")) ult_full = (int)value;
    if (!strcmp(key, "battle.ultimate_percent")) ult_percent = (int)value;
    if (!strcmp(key, "inspect.matches")) visible_matches = (int)value;
    if (!strcmp(key, "battle.move_art_show")) selected_move_art_show = (int)value;
    if (!strcmp(key, "book.ready")) book_ready = (int)value;
    if (!strcmp(key, "book.id")) book_id = (int)value;
    if (!strcmp(key, "bookrow.0.id")) book_first = (int)value;
    if (!strcmp(key, "book.live")) book_live = (int)value;
    if (!strcmp(key, "book.next")) book_next = (int)value;
    if (!strcmp(key, "book.pages")) book_pages = (int)value;
    if (!strcmp(key, "book.favorite")) book_favorite = (int)value;
    if (!strcmp(key, "book.hp_range")) book_range = (int)value;
    if (!strcmp(key, "book.hp_low")) book_hp_low = (int)value;
    if (!strcmp(key, "book.hp_high")) book_hp_high = (int)value;
    if (!strcmp(key, "booktype.0.weak")) book_affinity_weak = (int)value;
    if (!strcmp(key, "ui.tab")) ui_tab = (int)value;
    if (!strcmp(key, "booklive.0.hp")) book_live_hp[0] = (int)value;
    if (!strcmp(key, "booklive.1.hp")) book_live_hp[1] = (int)value;
    if (!strcmp(key, "booklive.0.id")) book_live_id[0] = value;
    if (!strcmp(key, "booklive.1.id")) book_live_id[1] = value;
    if (!strcmp(key, "enemy_strip.0.id")) strip_tap_id = value;
    if (!strcmp(key, "book.live_empty")) book_live_empty = (int)value;
    if (!strcmp(key, "book.profile")) book_profile = (int)value;
    if (!strcmp(key, "battle.threats")) threat_show = (int)value;
    if (!strcmp(key, "threat.ready_count")) threat_ready = (int)value;
    if (!strcmp(key, "threat.empty")) threat_empty = (int)value;
    if (!strcmp(key, "threat.0.matches")) threat_matches = (int)value;
    if (!strcmp(key, "threat.0.id")) threat_id[0] = value;
    if (!strcmp(key, "threat.1.id")) threat_id[1] = value;
    if (!strcmp(key, "threat.2.id")) threat_id[2] = value;
    if (!strcmp(key, "threat.3.id")) threat_id[3] = value;
    if (!strcmp(key, "party.0.low")) party_low = (int)value;
    if (!strcmp(key, "party.0.down")) party_down = (int)value;
    if (!strcmp(key, "battle.log")) log_show = (int)value;
    if (!strcmp(key, "battle.log_empty")) log_empty = (int)value;
    if (!strcmp(key, "blog.0.delta")) log_delta[0] = (int)value;
    if (!strcmp(key, "blog.1.delta")) log_delta[1] = (int)value;
    if (!strcmp(key, "blog.0.hp")) log_hp[0] = (int)value;
    if (!strcmp(key, "blog.1.hp")) log_hp[1] = (int)value;
    if (!strcmp(key, "inspect.art_show")) inspect_art_show = (int)value;
    if (!strcmp(key, "battle.strip")) strip_show = (int)value;
    if (!strcmp(key, "enemy_strip.0.art_show")) strip_art_show = (int)value;
    if (!strcmp(key, "affinity.0.weak")) affinity_weak = (int)value;
    if (!strcmp(key, "affinity.1.resist")) affinity_resist = (int)value;
    if (!strcmp(key, "affinity.2.immune")) affinity_immune = (int)value;
    if (!strcmp(key, "affinity.neutral")) affinity_neutral = (int)value;
    if (!strcmp(key, "affinity.unavailable")) affinity_unavailable = (int)value;
    if (!strcmp(key, "lock.0.match")) lock_match[0] = (int)value;
    if (!strcmp(key, "lock.1.match")) lock_match[1] = (int)value;
    if (!strcmp(key, "battle.move_show")) move_show = (int)value;
    if (!strcmp(key, "battle.combo")) combo_points = (int)value;
    if (!strcmp(key, "battle.combo_amount")) combo_amount = (int)value;
    if (!strcmp(key, "battle.combo_cap")) combo_cap = (int)value;
    if (!strcmp(key, "foe.0.target")) primary = (int)value;
    if (!strcmp(key, "foe.1.affected")) affected = (int)value;
    if (!strcmp(key, "battle.inspect")) inspected = (int)value;
    if (!strcmp(key, "hpchange.0.delta")) hp_delta = (int)value;
    if (!strcmp(key, "hpchange.0.after")) hp_after = (int)value;
    if (!strcmp(key, "chart.distance")) distance_to_pin = (int)value;
    if (!strcmp(key, "chart.pin_set")) pin_set = (int)value;
    if (!strcmp(key, "chart.follow")) follow_show = (int)value;
}

static void float_published(void *opaque, const char *key, double value) {
    (void)opaque;
    if (!strcmp(key, "chart.x")) chart_x = value;
    if (!strcmp(key, "chart.z")) chart_z = value;
    if (!strcmp(key, "follow.x0")) follow_x0 = value;
    if (!strcmp(key, "follow.x1")) follow_x1 = value;
}

static void text_published(void *opaque, const char *key, const char *value) {
    (void)opaque;
    if (!strcmp(key, "area.name")) copy_text(area_string, sizeof(area_string), value);
    if (!strcmp(key, "chart.bearing")) copy_text(bearing, sizeof(bearing), value);
    if (!strcmp(key, "party.0.name")) copy_text(party_name, sizeof(party_name), value);
    if (!strcmp(key, "party.0.portrait")) copy_text(party_portrait, sizeof(party_portrait), value);
    if (!strcmp(key, "chart.area")) copy_text(chart_area, sizeof(chart_area), value);
    if (!strcmp(key, "lock.0.name")) copy_text(lock_label[0], sizeof(lock_label[0]), value);
    if (!strcmp(key, "lock.1.name")) copy_text(lock_label[1], sizeof(lock_label[1]), value);
    if (!strcmp(key, "battle.move")) copy_text(move_label, sizeof(move_label), value);
    if (!strcmp(key, "foe.0.art")) copy_text(enemy_art, sizeof(enemy_art), value);
    if (!strcmp(key, "inspect.art")) copy_text(inspect_art, sizeof(inspect_art), value);
    if (!strcmp(key, "enemy_strip.0.art")) copy_text(strip_art, sizeof(strip_art), value);
    if (!strcmp(key, "affinity.move_factor")) copy_text(shown_move_factor, sizeof(shown_move_factor), value);
    if (!strcmp(key, "foe.0.factor")) copy_text(row_factor, sizeof(row_factor), value);
    if (!strcmp(key, "book.name")) copy_text(book_name, sizeof(book_name), value);
}

static void test_bestiary(const EdenDsmodHostApi *host) {
    static State book;
    book.tab = BestiaryTab;
    book.combat = 1;
    book.battle_encounter = 1;
    book.battle_serial = 1;
    book.foes = 3;
    book.enemies[0] = (Enemy){.name = "Watcher", .named = 1, .species = 44, .hp = 71, .maximum = 80, .target = 0x1230};
    book.enemies[1] = (Enemy){.name = "Watcher", .named = 1, .species = 44, .hp = 36, .maximum = 90, .target = 0x4560};
    book.enemies[2] = (Enemy){.name = "archer", .named = 1, .species = 23, .hp = 51, .maximum = 56, .target = 0x7890};
    record_bestiary(&book, host);
    record_bestiary(&book, host);
    assert(book.bestiary_count == 2 && book.bestiary[0].battles == 1 && book.bestiary[1].battles == 1);
    publish_bestiary(&book, host);
    assert(book_ready && book_first == 1 && book_id == 1 && book_live == 2 && book_range &&
           book_hp_low == 80 && book_hp_high == 90 && !strcmp(book_name, "Watcher"));
    assert(book_profile && on_touch(&book, "book_mode", 1));
    publish_bestiary(&book, host);
    assert(!book_profile && !book_live_empty && book_live_hp[0] == 71 && book_live_hp[1] == 36);
    assert(book_live_id[0] != book_live_id[1] && on_touch(&book, "book_inspect", book_live_id[1]));
    assert(book.requested_tab == 0 && book.inspect_enemy == 0x4560);
    assert(!on_touch(&book, "book_inspect", (int64_t)enemy_tap_id(&book, &book.enemies[2])));
    ++book.battle_serial;
    assert(!on_touch(&book, "book_inspect", book_live_id[1]));
    --book.battle_serial;
    assert(on_touch(&book, "book_mode", 0));
    assert(on_touch(&book, "book_favorite", 1));
    assert(on_touch(&book, "book_sort", 0));
    publish_bestiary(&book, host);
    assert(book_first == 2 && !strcmp(book_name, "archer"));
    assert(on_touch(&book, "book_select", 1));
    assert(!on_touch(&book, "book_favorite", 2));
    publish_bestiary(&book, host);
    assert(book_id == 1 && book_favorite);
    assert(on_touch(&book, "book_filter", BookFavorites));
    publish_bestiary(&book, host);
    assert(book_first == 1 && book_id == 1 && !on_touch(&book, "book_select", 2));
    assert(on_touch(&book, "book_favorite", 1));
    publish_bestiary(&book, host);
    assert(!book_ready && !book.book_selection);

    book.battle_serial = 2;
    book.foes = EnemyMax;
    for (int i = 0; i < EnemyMax; ++i) {
        book.enemies[i] = (Enemy){.name = "New monster", .named = 1, .species = (uint64_t)i + 100, .hp = 1};
    }
    record_bestiary(&book, host);
    assert(on_touch(&book, "book_filter", BookAll));
    publish_bestiary(&book, host);
    assert(book.bestiary_count == EnemyMax + 2 && book_next && book_pages == 2);
    assert(on_touch(&book, "book_page", 1));
    publish_bestiary(&book, host);
    assert(!book_next && !on_touch(&book, "book_page", 1));
    assert(on_touch(&book, "book_filter", BookBattle));
    publish_bestiary(&book, host);
    assert(book_ready && book_pages == 1 && !on_touch(&book, "book_select", 1));
    book.combat = 0;
    publish_bestiary(&book, host);
    assert(!book_ready);
    assert(on_touch(&book, "book_filter", BookAll));
    publish_bestiary(&book, host);
    assert(book_ready && book.bestiary_count == EnemyMax + 2);
}

static void test_threats(const EdenDsmodHostApi *host) {
    static State fight;
    fight.combat = 1;
    fight.foes = 5;
    fight.battle_serial = 4;
    fight.move_type_count = 1;
    fight.move_types[0] = 4;
    fight.enemies[0] = (Enemy){.target = 0x1000, .turns = -1, .hp = 20};
    fight.enemies[1] = (Enemy){.target = 0x2000, .turns = 2, .hp = 30};
    fight.enemies[2] = (Enemy){.target = 0x3000, .turns = 0, .hp = 40, .locks = 3, .lock_type = {4, 0, 4}};
    fight.enemies[3] = (Enemy){.target = 0x4000, .turns = 0};
    fight.enemies[4] = (Enemy){.target = 0x5000, .turns = 2, .hp = 50};
    assert(on_touch(&fight, "battle_threats", 0));
    publish_enemies(&fight, host);
    assert(threat_show && !threat_empty && threat_ready == 1 && threat_matches == 2);
    assert((uint64_t)threat_id[0] == enemy_tap_id(&fight, &fight.enemies[2]));
    assert((uint64_t)threat_id[1] == enemy_tap_id(&fight, &fight.enemies[1]));
    assert((uint64_t)threat_id[2] == enemy_tap_id(&fight, &fight.enemies[4]));
    assert((uint64_t)threat_id[3] == enemy_tap_id(&fight, &fight.enemies[0]));
    fight.enemies[0].hp = 1;
    assert(on_touch(&fight, "threat_sort", 1));
    publish_enemies(&fight, host);
    assert((uint64_t)threat_id[0] == enemy_tap_id(&fight, &fight.enemies[0]));
    assert(on_touch(&fight, "threat_inspect", threat_id[0]));
    assert(fight.inspect_enemy == 0x1000 && !on_touch(&fight, "threat_sort", 0));
    assert(on_touch(&fight, "battle_back", 0));
    assert(on_touch(&fight, "threat_sort", 0));
    publish_enemies(&fight, host);
    assert((uint64_t)threat_id[3] == enemy_tap_id(&fight, &fight.enemies[0]));
    assert(!on_touch(&fight, "threat_inspect", (int64_t)enemy_tap_id(&fight, &fight.enemies[3])));
    assert(on_touch(&fight, "threat_inspect", threat_id[1]));
    publish_enemies(&fight, host);
    assert(inspected && !threat_show && fight.inspect_details == InspectCastHP && fight.inspect_enemy == 0x2000);
    assert(on_touch(&fight, "battle_back", 0));
    publish_enemies(&fight, host);
    assert(!inspected && threat_show);
    ++fight.battle_serial;
    assert(!on_touch(&fight, "threat_inspect", threat_id[1]));
    fight.foes = 0;
    publish_enemies(&fight, host);
    assert(threat_empty);
    assert(on_touch(&fight, "battle_log", 0));
    publish_enemies(&fight, host);
    assert(!threat_show && log_show);
}

static size_t read_test_user_map(void *userdata, const char *path, uint64_t offset,
                                 void *output, size_t size) {
    static const char map[] = "{\"test_area\":{}}";
    size_t length = *(size_t *)userdata;
    assert(!strcmp(path, "user:charts/map-areas.json") && offset == 0);
    if (!output) return length;
    assert(size == sizeof(map) - 1);
    memcpy(output, map, size);
    return size;
}

static void store_test_user_map(void *receiver, const uint8_t *bytes, size_t size) {
    assert(size == sizeof("{\"test_area\":{}}") - 1);
    assert(!memcmp(bytes, "{\"test_area\":{}}", size));
    *(int *)receiver += 1;
}

static void test_user_map(void) {
    size_t length = sizeof("{\"test_area\":{}}") - 1;
    EdenDsmodHostApi host = {.userdata = &length, .read_romfs = read_test_user_map};
    const EdenDsmodModuleDataExtensions *api =
        eden_dsmod_get_data_extensions(EDEN_DSMOD_DATA_EXT_VERSION, EDEN_DSMOD_DATA_EXT_HASH);
    int delivered = 0;
    assert(api);
    assert(api->load_data(NULL, &host, "module:sea-of-stars:areas", &delivered, store_test_user_map));
    assert(!api->load_data(NULL, &host, "module:unknown", &delivered, store_test_user_map));
    length = 0;
    assert(!api->load_data(NULL, &host, "module:sea-of-stars:areas", &delivered, store_test_user_map));
    length = 512 * 1024 + 1;
    assert(!api->load_data(NULL, &host, "module:sea-of-stars:areas", &delivered, store_test_user_map));
    assert(delivered == 1);
}

int main(void) {
    test_user_map();
    EdenDsmodHostApi host = {
        .abi_version = EDEN_DSMOD_MODULE_ABI_VERSION, .struct_size = sizeof(host),
        .abi_hash = EDEN_DSMOD_MODULE_ABI_HASH, .title_id = TITLE,
        .build_id = {0xa9,0x8a,0xed,0x47,0xb3,0x17,0x10,0x6c,0xce,0x87,0xc4,0xa6,0x82,0x91,0x62,0x16},
        .main_base = UINT64_C(0x10000000), .get_tick = now, .get_i64 = get,
        .read_memory = read_heap, .publish_i64 = integer_published, .publish_text = text_published,
        .publish_f64 = float_published,
    };
    const EdenDsmodModuleApi *api = eden_dsmod_get_module(host.abi_version, host.abi_hash);
    host.get_f64 = get_float;
    assert(api && api->tick && api->supports_build(BUILD) && !api->supports_build("WRONG"));
    host.build_id[0] ^= 1;
    assert(!api->create(&host, NULL));
    host.build_id[0] ^= 1;
    State *data = api->create(&host, NULL);
    assert(data);
    api->sample(data, &host);
    assert(data->members == 0 && !route_show && !battle);

    uint64_t party = set_manager(0), stats = set_manager(1), combat = set_manager(2);
    uint64_t level = set_manager(3), locale = set_manager(4);
    uint64_t lineup = alloc(), member = alloc(), controller = alloc(), leader = alloc();
    uint64_t character = managed_string("VALERE");
    link_at(party + 0x98, lineup);
    link_at(party + 0xb0, leader);
    link_at(leader + 0x40, character);
    link_at(leader + 0x98, controller);
    link_at(lineup + 0x28, fake_list(character));
    link_at(lineup + 0x38, fake_list(character));
    link_at(stats + 0xc8, fake_dictionary(character, member));
    int_at(member + 0x68, 29);
    int_at(member + 0x6c, 6);
    uint64_t progress = alloc();
    link_at(stats + 0x98, progress);
    int_at(progress + 0x14, 5);
    int_at(stats + 0xb0, 2);

    uint64_t scene = alloc(), definition = alloc(), scene_id = managed_string("level");
    uint64_t category = managed_string("Level"), level_name = managed_string("Somewhere"),
             name_key = managed_string("TestArea");
    uint64_t category_info = alloc(), translations = alloc(), index_map = alloc();
    link_at(index_map + 0x20, fake_dictionary(name_key, 0));
    link_at(category_info + 0x28, index_map);
    link_at(translations + 0x28, fake_list(level_name));
    link_at(locale + 0x58, fake_dictionary(category, category_info));
    link_at(locale + 0x60, fake_dictionary(category, translations));
    link_at(level + 0xe0, scene);
    link_at(scene + 0x10, scene_id);
    link_at(level + 0xd0, fake_dictionary(scene_id, definition));
    link_at(definition + 0x18, managed_string("TormentPeak"));
    link_at(definition + 0x20, category);
    link_at(definition + 0x28, name_key);
    uint64_t activities = set_manager(6);
    link_at(activities, ptr(&host, typed_object("ActivityManager")));
    uint64_t activity_key = managed_string("current-activity"), activity = alloc();
    uint64_t subactivity = alloc(), objectives = fake_list(scene_id);
    link_at(activities + 0x20, fake_dictionary(activity_key, activity));
    link_at(activities + 0x28, activity_key);
    link_at(activity + 0x20, category);
    link_at(activity + 0x28, name_key);
    link_at(activity + 0x38, fake_list(subactivity));
    link_at(subactivity + 0x10, objectives);

    clock_tick = 10;
    api->sample(data, &host);
    assert(party_hp == 29 && !strcmp(party_name, "Valere"));
    assert(!strcmp(party_portrait, "file:portraits/valere.png"));
    assert(!strcmp(area_string, "Somewhere") && route_show && data->points == 1);
    assert(chart_show && !trail_show && !strcmp(chart_area, "TormentPeak") && edit_ready);
    assert(!strcmp(data->activity, "Somewhere") && !strcmp(data->destination, "Somewhere"));
    link_at(ptr(&host, objectives + 0x10) + 0x38, alloc());
    read_activity(data, &host, locale, level);
    assert(data->activity[0] && !data->destination[0]);
    assert(data->level == 5);
    float new_position = 3;
    memcpy(heap + controller + 0x84, &new_position, sizeof(new_position));
    clock_tick = 16;
    api->sample(data, &host);
    assert(data->points == 2 && chart_x == 3 && chart_z == 0);
    selected_chart = 2;
    api->sample(data, &host);
    assert(chart_show && !trail_show && !strcmp(chart_area, "WorldMap2"));
    assert(!on_touch(data, "waypoint_here", 0));
    assert(chart_x == -1000000 && chart_z == -1000000);
    copy_text(data->level_id, sizeof(data->level_id), "WorldMap2");
    data->position = (Point){59.47446f, 46.87399f};
    data->position_y = 0;
    publish_chart(data, &host);
    assert(chart_x > 304.49 && chart_x < 304.51 && chart_z > 161.41 && chart_z < 161.44);
    assert(on_touch(data, "waypoint_arm", 0));
    assert(on_touch(data, "waypoint_tap", 0));
    publish_chart(data, &host);
    assert(!pin_set);
    map_tap_x = 328.5;
    map_tap_y = 145.25;
    ++map_tap_sequence;
    publish_chart(data, &host);
    assert(pin_set && !data->armed_chart && !data->pin_pending);
    assert(distance_to_pin == 29 && !strcmp(bearing, "SE"));
    assert(!on_touch(data, "waypoint_here", 0));
    assert(!on_touch(data, "waypoint_slot", 3));
    assert(on_touch(data, "waypoint_slot", 1));
    publish_chart(data, &host);
    assert(!pin_set && on_touch(data, "waypoint_here", 0));
    publish_chart(data, &host);
    assert(pin_set && distance_to_pin == 0 && !strcmp(bearing, "Here"));
    assert(on_touch(data, "waypoint_slot", 2));
    assert(on_touch(data, "waypoint_arm", 0));
    assert(on_touch(data, "waypoint_tap", 0));
    assert(on_touch(data, "waypoint_slot", 0));
    assert(!data->armed_chart && !data->pin_pending);
    publish_chart(data, &host);
    assert(pin_set && distance_to_pin == 29);
    assert(data->waypoints[data->current_chart - charted_areas].pins[0].position.x == 328.5f);
    follow = 1;
    publish_chart(data, &host);
    assert(follow_show && follow_x0 > 153.49 && follow_x1 < 455.51);
    data->position_y = 10;
    publish_chart(data, &host);
    assert(chart_z > 182.25 && chart_z < 182.28);
    selected_chart = 1;
    publish_chart(data, &host);
    assert(!on_touch(data, "waypoint_here", 0));
    assert(chart_x == -1000000 && chart_z == -1000000 && !pin_set && !follow_show);
    selected_chart = 2;
    publish_chart(data, &host);
    assert(pin_set && on_touch(data, "waypoint_clear", 0));
    publish_chart(data, &host);
    assert(!pin_set && on_touch(data, "waypoint_arm", 0) && on_touch(data, "waypoint_tap", 0));
    map_tap_x = 1000;
    ++map_tap_sequence;
    publish_chart(data, &host);
    assert(!pin_set);
    follow = 0;

    uint64_t encounter = alloc(), target = alloc();
    link_at(combat + 0x140, encounter);
    link_at(encounter + 0x198, fake_list(target));
    link_at(target + 0x80, alloc());
    uint64_t target_data = typed_object("EnemyCombatTargetData"), affinity_wrapper = typed_object("FloatByEDamageType");
    uint64_t affinity_table = alloc(), affinity_entries = alloc();
    link_at(target + 0x40, target_data);
    link_at(target_data + 0x28, affinity_wrapper);
    link_at(target_data + 0x30, target);
    link_at(target_data + 0x48, category);
    link_at(target_data + 0x50, name_key);
    link_at(affinity_wrapper + 0x20, affinity_table);
    link_at(affinity_table + 0x18, affinity_entries);
    int_at(affinity_table + 0x20, 5);
    int_at(affinity_entries + 0x18, 5);
    affinity_at(affinity_entries, 0, 2, 2, 1.5f);
    affinity_at(affinity_entries, 1, 4, 4, 0.5f);
    affinity_at(affinity_entries, 2, 8, 8, 0.0f);
    affinity_at(affinity_entries, 3, 64, 64, 1.0f);
    affinity_at(affinity_entries, 4, -1, 256, 4.0f);
    int_at(target + 0x9c, 41);
    int_at(member + 0x68, 11);
    clock_tick = 22;
    api->sample(data, &host);
    assert(battle && party_hp == 11 && enemy_hp == 41 && !route_show && !chart_show && !edit_ready);
    assert(!party_low && !party_down);

    uint64_t enemy = ptr(&host, target + 0x80), casting = alloc(), sword = alloc(), sun = alloc();
    uint64_t locks = fake_list(sword), lock_array = ptr(&host, locks + 0x10);
    link_at(enemy + 0x120, casting);
    link_at(casting + 0x18, enemy);
    link_at(casting + 0x20, locks);
    link_at(casting + 0x38, alloc());
    int_at(casting + 0x2c, 3);
    int_at(sword + 0x30, 2);
    int_at(sun + 0x30, 4);
    int_at(locks + 0x18, 2);
    int_at(lock_array + 0x18, 2);
    int_at(lock_array + 0x28, 1);
    link_at(lock_array + 0x30, sun);

    uint64_t ui = set_manager(5), selector = typed_object("CombatActionSelector");
    uint64_t skills = alloc(), selected = alloc(), move = alloc(), current_actor = alloc();
    link_at(ui + 0x138, fake_dictionary(1, fake_list(selector)));
    link_at(selector + 0xf8, skills);
    link_at(selector + 0x108, skills);
    link_at(selector + 0x110, current_actor);
    link_at(selector + 0x120, encounter);
    link_at(encounter + 0x188, fake_list(current_actor));
    link_at(skills + 0x30, fake_list(selected));
    int_at(skills + 0x3c, 1);
    link_at(selected + 0x58, move);
    int_at(selected + 0x60, 1);
    link_at(selected + 0x68, current_actor);
    int_at(selected + 0x70, 1);
    link_at(move + 0x20, managed_string("Test strike"));
    link_at(move + 0x58, fake_list(sword));
    int_at(stats + 0x60, 3);
    int_at(stats + 0xb0, 1875);
    uint64_t settings = alloc(), fighter = alloc(), ultimate = alloc(), progression = set_manager(9);
    uint64_t ultimate_key = managed_string("test-ultimate");
    link_at(party + 0xc8, fake_list(leader));
    link_at(leader + 0xb0, current_actor);
    link_at(current_actor + 0x198, fighter);
    link_at(fighter + 0x48, fake_list(ultimate));
    link_at(ultimate + 0x20, ultimate_key);
    int_at(ultimate + 0x50, 2);
    heap[ultimate + 0xa0] = 1;
    link_at(combat + 0xe0, settings);
    int_at(settings + 0x8c, 800);
    int_at(stats + 0x84, 520);
    uint64_t shield_dependencies = alloc(), modifiers = alloc();
    uint64_t shield = typed_object("LockBasedHitShieldModifier");
    link_at(target + 0x48, shield_dependencies);
    link_at(shield_dependencies + 0x68, modifiers);
    link_at(modifiers + 0x18, fake_list(shield));
    link_at(shield + 0x18, modifiers);
    heap[shield + 0x30] = 1;
    int_at(shield + 0x4c, 3);

    EdenDsmodHostExtensions touch = {
        .mailbox_size = TouchMailboxSize, .userdata = &mailbox,
        .load_u32 = mailbox_load, .load_u64 = mailbox_load64,
        .store_u32 = mailbox_store32, .store_u64 = mailbox_store64,
    };
    configure_touch(data, &touch);
    mailbox.battle_generation = 2;
    mailbox.battle_encounter = encounter;
    mailbox.enemies[0].target = target;
    mailbox.enemies[0].maximum = 80;
    const uint64_t bile_atlas = UINT64_C(0xd4167e673f27937d);
    const uint64_t bile_palette = UINT64_C(0x822e968d4f808bd3);
    const char *default_bile = enemy_portrait(bile_atlas, 0), *tinted_bile = enemy_portrait(bile_atlas, bile_palette);
    assert(default_bile && tinted_bile && strcmp(default_bile, tinted_bile));
    assert(enemy_portrait(bile_atlas, 123) == default_bile && !enemy_portrait(123, bile_palette));
    mailbox.appearance[0].atlas = bile_atlas;
    mailbox.appearance[0].palette = bile_palette;
    mailbox.vitals_lineup = lineup;
    mailbox.vitals[0].actor = member;
    mailbox.vitals[0].hp = 44;
    mailbox.vitals[0].mp = 6;
    mailbox.vitals_generation = 2;
    clock_tick = 28;
    api->sample(data, &host);
    assert(party_low && !party_down);
    assert(team_hp >= 11 && team_low == 1 && !team_down && team_focus && team_percent == 25);
    int_at(member + 0x68, 0);
    data->next_read = clock_tick;
    api->sample(data, &host);
    assert(!party_low && party_down);
    assert(team_down == 1 && !team_low && !team_percent);
    int_at(member + 0x68, 12);
    data->next_read = clock_tick;
    api->sample(data, &host);
    assert(!party_low && !party_down);
    assert(enemy_max == 80 && enemy_turns == 3 && move_show && !strcmp(move_label, "Test strike"));
    assert(enemy_art_show && !strcmp(enemy_art, tinted_bile));
    assert(data->bestiary_count == 1 && data->bestiary[0].species == data->enemies[0].species &&
           data->bestiary[0].hp_low == 80 && data->bestiary[0].portrait == tinted_bile);
    assert(on_touch(data, "battle_inspect", 0));
    assert(on_touch(data, "battle_bestiary", 1));
    api->sample(data, &host);
    assert(ui_tab == BestiaryTab && book_ready && book_live == 1 && book_id == 1 && book_affinity_weak &&
           !strcmp(book_name, "Somewhere") && data->book_filter == BookBattle);
    assert(on_touch(data, "book_mode", 1));
    api->sample(data, &host);
    assert(book_live_hp[0] == 41 && !book_profile);
    assert(on_touch(data, "book_inspect", book_live_id[0]));
    api->sample(data, &host);
    assert(ui_tab == 0 && inspected && data->inspect_enemy == target);
    assert(on_touch(data, "battle_back", 0));
    assert(on_touch(data, "companion_tab", 2));
    api->sample(data, &host);
    assert(ui_tab == 2 && strip_show && strip_tap_id > 0);
    assert(on_touch(data, "strip_inspect", strip_tap_id));
    api->sample(data, &host);
    assert(ui_tab == 0 && inspected && data->inspect_enemy == target);
    assert(on_touch(data, "battle_back", 0));
    assert(combo_points == 1 && combo_amount == 1875 && combo_cap == 3000);
    assert(!ult_show && !ult_full);
    assert(foe_shield && data->enemies[0].shields_read && data->enemies[0].shield_count == 1);
    uint64_t unlocked_ultimates = alloc(), unlocked_slots = alloc();
    link_at(progression + 0x60, unlocked_ultimates);
    link_at(unlocked_ultimates + 0x18, unlocked_slots);
    int_at(unlocked_ultimates + 0x24, 1);
    int_at(unlocked_slots + 0x18, 1);
    link_at(unlocked_slots + 0x28, ultimate_key);
    clock_tick += 6;
    api->sample(data, &host);
    assert(ult_show && !ult_full && ult_percent == 65);
    int_at(stats + 0x84, 800);
    clock_tick += 6;
    api->sample(data, &host);
    assert(ult_show && ult_full && ult_percent == 100);
    clock_tick = 28;
    data->next_read = 34;
    assert(!strcmp(lock_label[0], "Sword") && lock_match[0]);
    assert(!strcmp(lock_label[1], "Hidden") && !lock_match[1]);
    assert(!strcmp(row_factor, "1.5x"));
    link_at(move + 0x20, managed_string("CrescentArc"));
    read_battle_selection(data, &host, locale, encounter);
    publish_enemies(data, &host);
    assert(selected_move_art_show && data->battle_move_art);
    assert(on_touch(data, "battle_lock_shortcut", 0));
    publish_enemies(data, &host);
    assert(inspected && data->inspect_details == InspectCastHP && visible_matches == 1);
    assert(on_touch(data, "battle_back", 0));
    assert(on_touch(data, "battle_log", 0));
    publish_enemies(data, &host);
    assert(log_show && log_empty && !on_touch(data, "battle_inspect", 0));
    assert(on_touch(data, "battle_back", 0));
    assert(on_touch(data, "battle_shield_shortcut", 0));
    publish_enemies(data, &host);
    assert(inspected && data->inspect_details == InspectShields && shield_hits);
    assert(on_touch(data, "battle_back", 0));
    assert(on_touch(data, "battle_inspect", 0));
    publish_enemies(data, &host);
    assert(inspected && affinity_weak && affinity_resist && affinity_immune &&
           !affinity_unavailable && !affinity_neutral && !strcmp(shown_move_factor, "1.5x"));
    assert(on_touch(data, "battle_details", 2));
    publish_enemies(data, &host);
    assert(shield_hits && shield_remaining == 3);
    int_at(shield + 0x4c, 1);
    read_enemies(data, &host, locale, encounter, 0);
    publish_enemies(data, &host);
    assert(shield_remaining == 1);
    int_at(shield + 0x4c, 0);
    read_enemies(data, &host, locale, encounter, 0);
    assert(data->enemies[0].shields_read && !data->enemies[0].shield_count);
    assert(on_touch(data, "battle_details", 0));
    assert(!(data->enemies[0].affinity_mask & (1u << affinity_index(256))));
    float factor = -1;
    data->move_type_count = 3;
    data->move_types[1] = 4;
    data->move_types[2] = 16; /* Missing entries are excluded from the average. */
    assert(listed_type_multiplier(data, &data->enemies[0], &factor) && factor == 1);
    data->move_type_count = 1;
    data->move_types[0] = 8;
    assert(listed_type_multiplier(data, &data->enemies[0], &factor) && factor == 0);
    affinity_at(affinity_entries, 1, 4, 4, 2.25f);
    int_at(affinity_table + 0x24, 1);
    read_enemies(data, &host, locale, encounter, 0);
    assert(data->enemies[0].multipliers[affinity_index(4)] == 2.25f);
    uint64_t owner_data = alloc(), shared = ptr(&host, target + 0x80);
    uint64_t neutral_wrapper = typed_object("FloatByEDamageType"), neutral_table = alloc();
    link_at(shared + 0x108, owner_data);
    link_at(owner_data + 0x20, affinity_wrapper);
    link_at(owner_data + 0x28, neutral_wrapper);
    link_at(neutral_wrapper + 0x20, neutral_table);
    link_at(target + 0x40, 0);
    read_enemies(data, &host, locale, encounter, 0);
    publish_enemies(data, &host);
    assert(data->foes == 1 && affinity_neutral && data->enemies[0].affinity_mask == 0);
    link_at(owner_data + 0x28, 0);
    read_enemies(data, &host, locale, encounter, 0);
    assert(data->enemies[0].multipliers[affinity_index(4)] == 2.25f);
    link_at(target + 0x40, target_data);
    assert(on_touch(data, "battle_back", 0));
    int_at(skills + 0x3c, 0);
    uint64_t dependencies = alloc(), direction = alloc(), visual = alloc(), atlas = typed_object("ImposterAtlas");
    link_at(shared + 0x78, dependencies);
    link_at(dependencies + 0x38, direction);
    link_at(direction + 0x18, visual);
    link_at(visual + 0x80, atlas);
    link_at(atlas + 0x20, managed_string("BilePile"));
    assert(visual_atlas(&host, visual) == bile_atlas);
    mailbox.battle_generation = 3;
    clock_tick = 34;
    api->sample(data, &host);
    assert(!enemy_max && !move_show && !lock_match[0]);
    assert(enemy_art_show && !strcmp(enemy_art, default_bile));
    assert(!strip_show);
    data->tab = 2;
    publish_enemies(data, &host);
    assert(strip_show && strip_art_show && !strcmp(strip_art, default_bile));
    data->tab = 3;
    publish_enemies(data, &host);
    assert(strip_show && strip_art_show && !strcmp(strip_art, default_bile));
    data->tab = 0;
    uint64_t target_dependencies = alloc();
    link_at(shared + 0x78, 0);
    link_at(target + 0x48, target_dependencies);
    link_at(target_dependencies + 0x48, direction);
    read_enemies(data, &host, locale, encounter, 0);
    assert(data->enemies[0].portrait == default_bile);
    link_at(target + 0x48, 0);
    link_at(target + 0x60, fake_list(visual));
    read_enemies(data, &host, locale, encounter, 0);
    assert(data->enemies[0].portrait == default_bile);
    link_at(target + 0x60, 0);
    link_at(shared + 0x78, dependencies);

    uint64_t target2 = alloc(), screen = typed_object("CombatRadiusTargetSelectionScreen");
    link_at(target2 + 0x80, alloc());
    link_at(target2 + 0x40, alloc());
    int_at(target2 + 0x9c, 56);
    uint64_t foe_list = ptr(&host, encounter + 0x198), foe_array = ptr(&host, foe_list + 0x10);
    int_at(foe_list + 0x18, 2);
    int_at(foe_array + 0x18, 2);
    link_at(foe_array + 0x28, target2);
    link_at(ui + 0x138, fake_dictionary(1, fake_list(screen)));
    link_at(screen + 0xb8, encounter);
    heap[screen + 0xc8] = heap[screen + 0xc9] = heap[screen + 0xe0] = 1;
    link_at(screen + 0x100, target);
    link_at(screen + 0x108, fake_list(target2));
    int_at(target + 0x9c, 29);
    mailbox.battle_generation = 4;
    read_enemies(data, &host, locale, encounter, 0);
    read_battle_selection(data, &host, locale, encounter);
    publish_enemies(data, &host);
    assert(data->foes == 2 && primary && affected && !inspected);
    assert(on_touch(data, "battle_inspect", 0));
    assert(!on_touch(data, "battle_inspect", 1));
    assert(on_touch(data, "battle_details", 1));
    publish_enemies(data, &host);
    assert(inspected && hp_delta == -12 && hp_after == 29 && inspect_art_show && !strcmp(inspect_art, tinted_bile));
    assert(!on_touch(data, "battle_page", -1));
    assert(on_touch(data, "battle_page", 1));
    publish_enemies(data, &host);
    assert(inspected && !inspect_art_show && data->inspect_enemy == target2);
    assert(!on_touch(data, "battle_page", 1));
    assert(on_touch(data, "battle_page", -1));
    assert(data->inspect_enemy == target);
    link_at(foe_array + 0x20, target2);
    link_at(foe_array + 0x28, target);
    int_at(target + 0x9c, 33);
    read_enemies(data, &host, locale, encounter, 0);
    publish_enemies(data, &host);
    assert(data->hp_lost == 12 && data->hp_restored == 4 && data->peak_loss == 12);
    assert(on_touch(data, "toggle_recap", 0) && data->show_recap);
    assert(on_touch(data, "toggle_recap", 0) && !data->show_recap);
    assert(inspected && hp_delta == 4 && hp_after == 33 && data->enemies[1].changes[1] == -12 &&
           inspect_art_show && !strcmp(inspect_art, tinted_bile));
    assert(on_touch(data, "battle_log", 0));
    publish_enemies(data, &host);
    assert(log_show && !log_empty && !inspected && log_delta[0] == 4 && log_hp[0] == 33 &&
           log_delta[1] == -12 && log_hp[1] == 29);
    assert(on_touch(data, "battle_back", 0));
    assert(!on_touch(data, "battle_shield_shortcut", 1));
    assert(!on_touch(data, "battle_lock_shortcut", 0));
    heap[screen + 0xe0] = 0;
    read_battle_selection(data, &host, locale, encounter);
    publish_enemies(data, &host);
    assert(!inspected && !primary && !affected && !data->main_target);

    selected_chart = 0;
    link_at(combat + 0x140, 0);
    link_at(scene + 0x10, managed_string("next level"));
    clock_tick = 40;
    api->sample(data, &host);
    assert(data->hp_lost >= 12 && data->hp_restored >= 4);
    static State next_fight;
    next_fight = *data;
    assert(on_touch(&next_fight, "toggle_recap", 0));
    read_enemies(&next_fight, &host, locale, encounter, 0);
    assert(!next_fight.hp_lost && !next_fight.hp_restored && !next_fight.peak_loss);
    assert(!next_fight.show_recap && next_fight.battle_serial == data->battle_serial + 1);
    assert(next_fight.prior_count && next_fight.earlier[0].peak == data->peak_loss);
    assert(data->peak_name[0] && !strcmp(next_fight.earlier[0].name, data->peak_name));
    assert(!next_fight.peak_art && !next_fight.peak_name[0]);
    assert(!on_touch(&next_fight, "recap_page", 1));
    for (int i = 1; i <= 6; ++i) {
        next_fight.hp_lost = i * 10;
        read_enemies(&next_fight, &host, locale, 0, 0);
        read_enemies(&next_fight, &host, locale, encounter, 0);
    }
    assert(next_fight.prior_count == 4 && next_fight.earlier[3].lost == 30);
    assert(on_touch(&next_fight, "toggle_recap", 0));
    for (int i = 1; i <= 4; ++i) assert(on_touch(&next_fight, "recap_page", 1));
    assert(!on_touch(&next_fight, "recap_page", 1));
    assert(on_touch(&next_fight, "recap_page", -1) && next_fight.recap_offset == 3);
    next_fight.gold = 50;
    next_fight.gold_initialized = 1;
    assert(on_touch(&next_fight, "toggle_gold", 0) && next_fight.show_net);
    next_fight.gold = -1;
    assert(!on_touch(&next_fight, "toggle_gold", 0));
    assert(!battle && data->foes == 0 && !log_show && !data->log_count &&
           route_show && data->points == 1 && trail_show && !chart_show);

    const EdenDsmodModuleExtensions *touch_api =
        eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    assert(touch_api && !touch_api->on_action(data, "lineup_select", 0));
    touch_api->configure(data, &touch);
    mailbox.ready = 1;
    mailbox.frame = 15;
    data->tab = 5;
    data->members = 2;
    data->roster[1].key = managed_string("zale");
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(touch_api->on_action(data, "lineup_select", 0) && !mailbox.request);
    assert(touch_api->on_action(data, "lineup_select", 0) && !data->swap_actor);
    assert(touch_api->on_action(data, "lineup_select", 0));
    assert(touch_api->on_action(data, "lineup_select", 1));
    assert(mailbox.request == 1 && mailbox.operation == TouchSwap && mailbox.character == character);
    assert(mailbox.item == data->roster[1].key && mailbox.lineup == lineup && mailbox.scene == scene);
    assert(data->touch_pending && !touch_api->on_action(data, "lineup_select", 0));
    mailbox.response = 1;
    mailbox.result = TouchApplied;
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(!data->touch_pending && data->touch_status == TouchApplied);

    data->tab = 1;
    data->gear_actor = character;
    data->choices.count = 1;
    data->options[0] = (GearOption){0x3456, 7, 0};
    copy_text(data->choices.rows[0].left, sizeof(data->choices.rows[0].left), "Test armor");
    assert(touch_api->on_action(data, "gear_slot", TouchArmor));
    assert(!touch_api->on_action(data, "gear_preview", 0));
    data->gear_dirty = 0;
    assert(!touch_api->on_action(data, "gear_preview", 1));
    assert(!touch_api->on_action(data, "gear_equip", 0));
    assert(touch_api->on_action(data, "gear_preview", 0));
    assert(mailbox.request == 2 && mailbox.operation == (TouchArmor | TouchPreview) &&
           mailbox.inventory_index == 7);
    assert(mailbox.item == 0x3456 && mailbox.visible_frame == 15);
    assert(!touch_api->on_action(data, "gear_equip", 0));
    mailbox.equipped_item = 0x4567;
    mailbox.response = 2;
    mailbox.result = TouchCompared;
    mailbox.gear_flags = GearCanEquip;
    mailbox.gear_current[3] = 20;
    mailbox.gear_old[3] = 3;
    mailbox.gear_new[3] = 8;
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(data->preview_complete && data->preview_values[0][3] == 20 &&
           data->preview_values[2][3] - data->preview_values[1][3] == 5);
    assert(mailbox.request == 2);
    assert(touch_api->on_action(data, "gear_equip", 0));
    assert(mailbox.request == 3 && mailbox.operation == TouchArmor && mailbox.equipped_item == 0x4567);

    mailbox.response = 3;
    mailbox.result = TouchApplied;
    update_touch(data, &host, clock_tick, party, locale, 0);
    uint64_t inventory = set_manager(7), relics = set_manager(8);
    uint64_t item_id = managed_string("test-item"), owned = alloc();
    uint64_t snack = typed_object("Snack"), relic = typed_object("RelicItem");
    link_at(inventory + 0x78, owned);
    link_at(owned + 0x20, fake_dictionary(item_id, 2));
    link_at(inventory + 0x60, fake_dictionary(item_id, snack));
    int_at(snack + 0xf0, 20);
    data->tab = 3;
    assert(touch_api->on_action(data, "inventory_filter", 1));
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(data->inventory.count == 1 && data->inventory_options[0].food);
    assert(touch_api->on_action(data, "inventory_select", 0) && mailbox.request == 3);
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(!strcmp(data->inventory_description, "Restores HP"));
    assert(!touch_api->on_action(data, "inventory_apply", 0));
    assert(touch_api->on_action(data, "inventory_target", 0) && mailbox.request == 3);
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(touch_api->on_action(data, "inventory_apply", 0));
    assert(mailbox.request == 4 && mailbox.operation == TouchSnack && mailbox.item == item_id &&
           mailbox.character == character);
    assert(!touch_api->on_action(data, "inventory_apply", 0));
    mailbox.response = 4;
    mailbox.result = TouchNoBenefit;
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(!data->selected_item.id && data->touch_status == TouchNoBenefit);

    heap[snack + 0x98] = 1;
    assert(touch_api->on_action(data, "inventory_select", 0));
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(data->selected_item.all && touch_api->on_action(data, "inventory_apply", 0));
    assert(mailbox.request == 5 && mailbox.operation == TouchSnack && mailbox.character == character);
    mailbox.response = 5;
    mailbox.result = TouchApplied;
    update_touch(data, &host, clock_tick, party, locale, 0);

    data->tab = 4;
    link_at(inventory + 0x60, fake_dictionary(item_id, relic));
    link_at(relics + 0x30, fake_dictionary(item_id, relic));
    data->inventory_dirty = 1;
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(data->inventory.count == 1 && !strcmp(data->inventory.rows[0].right, "On"));
    assert(touch_api->on_action(data, "inventory_select", 0));
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(touch_api->on_action(data, "inventory_apply", 0));
    assert(mailbox.request == 6 && mailbox.operation == TouchRelic && mailbox.equipped_item == 1);
    mailbox.response = 6;
    mailbox.result = TouchApplied;
    link_at(relics + 0x30, 0);
    update_touch(data, &host, clock_tick, party, locale, 0);
    assert(!strcmp(data->inventory.rows[0].right, "Off"));

    uint64_t class_a = alloc(), class_b = alloc(), member_b = alloc(), book_a = alloc(), book_b = alloc();
    uint64_t move_a = alloc(), move_b = alloc(), type = alloc(), key_b = managed_string("Sun Slash");
    link_at(member + 0x78, class_a);
    link_at(member_b + 0x78, class_b);
    link_at(class_a + 0xf0, book_a);
    link_at(class_b + 0xf0, book_b);
    link_at(book_a + 0x20, fake_list(move_a));
    link_at(book_b + 0x20, fake_list(move_b));
    int_at(move_a + 0xc0, 8);
    data->roster[0].mp = 3;
    link_at(move_a + 0x20, managed_string("Moon Skill"));
    link_at(move_b + 0x20, key_b);
    link_at(move_b + 0x58, fake_list(type));
    int_at(type + 0x30, 4);
    data->tab = 2;
    data->roster[1].object = member_b;
    copy_text(data->roster[1].name, sizeof(data->roster[1].name), "Zale");
    read_skills(data, &host, locale);
    assert(data->skills.count == 1 && !strcmp(data->skill_name, "Moon Skill"));
    assert(data->selected_shortfall == 5 && data->selected_cost == 8 && data->selected_mp == 3);
    data->roster[0].mp = 8;
    read_skills(data, &host, locale);
    assert(data->selected_shortfall == 0);
    int_at(move_a + 0x28, 1);
    data->roster[0].mp = 3;
    read_skills(data, &host, locale);
    assert(!data->selected_shortfall && !data->selected_cost);
    assert(touch_api->on_action(data, "skill_actor", 1));
    read_skills(data, &host, locale);
    assert(!strcmp(data->skill_actor_name, "Zale") && !strcmp(data->skill_name, "Sun Slash") &&
           data->skill_type_count == 1 && data->skill_type_indices[0] == affinity_index(4));
    uint64_t types = ptr(&host, move_b + 0x58), type_array = ptr(&host, types + 0x10);
    uint64_t magical = alloc();
    int_at(magical + 0x30, 7420);
    int_at(types + 0x18, 3);
    int_at(type_array + 0x18, 3);
    link_at(type_array + 0x28, type);
    link_at(type_array + 0x30, magical);
    read_skills(data, &host, locale);
    assert(data->skill_type_count == 2 && data->skill_type_indices[1] == affinity_index(7420));
    uint64_t crescent = managed_string("CrescentArc"), berry = managed_string("74a5e5d26b56b7e429c36d1acb84a120");
    assert(menu_art(&host, crescent, move_icons, sizeof(move_icons) / sizeof(*move_icons)));
    assert(menu_art(&host, berry, item_icons, sizeof(item_icons) / sizeof(*item_icons)));
    assert(!menu_art(&host, key_b, move_icons, sizeof(move_icons) / sizeof(*move_icons)));
    heap[move_b + 0xa0] = 1;
    read_skills(data, &host, locale);
    assert(data->skills.count == 0 && !data->skill_move && !data->skill_type_count);
    uint64_t unlocked = alloc(), slots = alloc();
    link_at(unlocked + 0x18, slots);
    int_at(unlocked + 0x24, 1);
    int_at(slots + 0x18, 1);
    link_at(slots + 0x28, key_b);
    assert(skill_unlocked(&host, move_b, unlocked));
    int_at(slots + 0x20, -1);
    assert(!skill_unlocked(&host, move_b, unlocked));
    char desc[] = "A <color=#fff>skill</color><br>with power";
    plain_description(desc);
    assert(!strcmp(desc, "A skill with power"));

    mailbox.vitals_lineup = lineup;
    mailbox.vitals[0].actor = member_b;
    mailbox.vitals[0].hp = 150;
    mailbox.vitals[0].mp = 25;
    mailbox.vitals_generation = 1;
    read_vitals(data, lineup);
    assert(data->roster[1].maximum == 0);
    mailbox.vitals_generation = 2;
    read_vitals(data, lineup + 8);
    assert(data->roster[1].maximum == 0);
    read_vitals(data, lineup);
    assert(data->roster[1].maximum == 150 && data->roster[1].maximum_mp == 25);
    char path[64];
    portrait_src(path, sizeof(path), portrait_for(party_identity("VALERE"), 1));
    assert(!strcmp(path, "file:portraits/valere-kid.png"));
    portrait_src(path, sizeof(path), portrait_for(party_identity("ZALE"), 4));
    assert(!strcmp(path, "file:portraits/zale-circus.png"));
    portrait_src(path, sizeof(path), portrait_for(party_identity("GARL"), 1));
    assert(!strcmp(path, "file:portraits/garl-kid.png"));
    assert(!strcmp(party_identity("MASTER_MORAINE")->portrait, "moraine"));
    assert(!strcmp(party_identity("SERAI")->portrait, "serai"));
    assert(!strcmp(party_identity("RESHAN")->portrait, "reshan"));
    assert(!strcmp(party_identity("BST")->portrait, "bst"));
    assert(!strcmp(party_identity("ARTIFICER")->portrait, "artificer"));
    assert(!strcmp(party_identity("PROTOTYPE_ZERO")->portrait, "serai"));
    test_bestiary(&host);
    test_threats(&host);
    api->destroy(data);
    puts("Uppercase character IDs, portrait variants, and companion regressions passed");
}
