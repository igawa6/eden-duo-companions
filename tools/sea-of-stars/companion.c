// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "charted_areas.h"
#include "menu_icons.h"
#include "enemy_portraits.h"
#include "touch_abi.h"

#define TITLE UINT64_C(0x01008C0016544000)
#define BUILD "A98AED47B317106CCE87C4A68291621600000000000000000000000000000000"
#define EXPORT __attribute__((visibility("default")))

/* MethodInfo slots in v983040. Manager<T>.get_Instance uses klass's
 * RGCTX[0], then the instance at +0x10 in its static fields. */
enum {
    GoldType = 0x6585100, CurrencyManager = 0x65af890, ProgressionManager = 0x65afcc8,
    LocalizationManager = 0x65afad8,
    UIManager = 0x65aff60, ActivityManager = 0x65af608,
    PartyMax = 8, EnemyMax = BattleTargets, RowMax = 11, RouteMax = 96, TouchRows = 8,
    VisibleLocks = 8, MoveTypes = 16, InspectLocks = 24, HistoryRows = 4, ComboUnit = 1000,
    BattleLogRows = 8, SkillTypeBadges = 5,
    BestiaryTab = 6, BestiaryRows = 8, BestiaryCapacity = 384,
};

enum { InspectAffinities, InspectCastHP, InspectShields };
enum { BookAll, BookBattle, BookFavorites };
enum { BattleEnemies, BattleLog, BattleThreats };

typedef struct List { uint64_t items; int32_t size; } List;
typedef struct Entry { int32_t hash, next; uint64_t key, value; } Entry;
typedef struct Actor {
    char name[96];
    const char *portrait;
    uint64_t key, object;
    int hp, mp, maximum, maximum_mp;
} Actor;
static const struct {
    uint16_t id;
    const char *name;
} affinity_types[] = {
    {1, "Any"}, {2, "Sword"}, {4, "Sun"}, {8, "Moon"}, {16, "Eclipse"},
    {32, "Poison"}, {64, "Arcane"}, {128, "Stun"}, {256, "Blunt"}, {512, "Bonk"},
    {1024, "Flame"}, {2048, "Laser"}, {4096, "Magic"}, {7420, "Magical"}, {7680, "Circus"},
};
enum { AffinityTypes = sizeof(affinity_types) / sizeof(*affinity_types) };
enum { ShieldRows = 5 };
typedef struct Shield { const char *name; int remaining, uses_hp; } Shield;
typedef struct Enemy {
    char name[96];
    const char *portrait;
    uint64_t target, key, portrait_atlas, species;
    int index, hp, maximum, turns, locks, initial_locks;
    uint16_t lock_type[InspectLocks];
    int changes[HistoryRows], change_hp[HistoryRows];
    int affinity_ready;
    unsigned affinity_mask;
    float multipliers[AffinityTypes];
    Shield shields[ShieldRows];
    int shield_count, shields_read, named, book_entry;
} Enemy;
typedef struct BattleLogEntry { char name[96]; int index, delta, hp; } BattleLogEntry;
typedef struct BestiaryEntry {
    uint64_t species;
    uint32_t last_battle;
    char name[96], area[120];
    const char *portrait;
    int battles, hp_low, hp_high, favorite, affinity_ready;
    unsigned affinity_mask;
    float multipliers[AffinityTypes];
} BestiaryEntry;
typedef struct Row { char left[120], right[52]; } Row;
typedef struct Page { Row rows[RowMax]; int count; } Page;
typedef struct Point { float x, z; } Point;
typedef struct GearOption { uint64_t id; uint32_t entry; uint64_t definition; } GearOption;
typedef struct InventoryOption {
    uint64_t id;
    uint32_t entry;
    int enabled, food, all, quantity;
    const char *art;
} InventoryOption;
typedef struct Waypoint { Point position; int placed; } Waypoint;

typedef struct State {
    Actor roster[PartyMax];
    Enemy enemies[EnemyMax];
    int members, foes, combat, combo, level, tab, requested_tab, gold;
    char play_time[16];
    char area[120];
    char level_id[112];
    char activity[120], destination[120];
    Page skills, inventory;
    uint64_t skill_actor, skill_move, skills_ids[RowMax];
    const char *skills_art[RowMax], *selected_skill_art;
    char skill_actor_name[96], skill_name[120], skill_description[288];
    int skill_type_count, mp_shortfall[RowMax], selected_shortfall;
    uint8_t skill_type_indices[SkillTypeBadges];
    InventoryOption inventory_options[TouchRows], selected_item;
    uint64_t inventory_target, next_inventory;
    int inventory_page, inventory_more, food_only, inventory_dirty;
    char inventory_name[120], inventory_description[288];
    Point route[RouteMax];
    uint64_t scene, next_read, next_details, next_position, next_area_lookup;
    int points, route_ready;
    Point position;
    float position_y;
    const ChartArea *current_chart, *armed_chart;
    struct { Waypoint pins[3]; int selected; } waypoints[sizeof(charted_areas) / sizeof(*charted_areas)];
    Point chart_player;
    int can_bookmark;
    int pin_pending;
    int64_t last_map_tap;
    uint64_t next_activity;
    EdenDsmodHostExtensions touch;
    uint64_t touch_scene, touch_lineup, gear_actor, swap_actor, touch_last_frame, touch_deadline;
    uint32_t touch_frame, touch_request, touch_status;
    int touch_ready, touch_pending, gear_slot, gear_page, gear_more, gear_dirty;
    Page choices;
    GearOption options[TouchRows];
    char equipped[120];
    GearOption preview;
    char preview_name[120], preview_description[GearDescription + 1];
    uint64_t preview_equipped;
    uint32_t preview_flags, pending_operation;
    int preview_values[3][GearStats];
    int preview_complete;
    char battle_move[120];
    const char *battle_move_art;
    uint16_t move_types[MoveTypes];
    int move_type_count, battle_move_mp, battle_move_combo, combo_max, combo_amount;
    int ultimate_points, ultimate_max;
    uint64_t battle_encounter, inspect_enemy, main_target, splash_targets[EnemyMax];
    int splash_count, inspect_details;
    BattleLogEntry battle_log[BattleLogRows];
    int log_start, log_count, battle_view, sort_hp;
    int hp_lost, hp_restored, peak_loss, show_recap;
    // Offset zero always refers to the live or most recently finished fight.
    struct { int lost, restored, peak; char name[96]; const char *art; } earlier[4];
    char peak_name[96];
    const char *peak_art;
    int prior_count, recap_offset;
    int gold_initialized, starting_gold, show_net;
    int skill_cost[RowMax], selected_cost, selected_mp;
    BestiaryEntry bestiary[BestiaryCapacity];
    uint16_t bestiary_az[BestiaryCapacity];
    uint32_t battle_serial;
    int bestiary_count, book_page, book_selection, book_filter, book_az, book_view_live;
} State;
static State state;

static int read_at(const EdenDsmodHostApi *host, uint64_t address, void *out, size_t bytes) {
    return address >= 0x1000 && address < (UINT64_C(1) << 48) &&
        host->read_memory(host->userdata, address, out, bytes);
}

static uint64_t ptr(const EdenDsmodHostApi *host, uint64_t address) {
    uint64_t value = 0;
    return read_at(host, address, &value, sizeof(value)) && value >= 0x1000 &&
           value < (UINT64_C(1) << 48) && value % 8 == 0 ? value : 0;
}

static int number(const EdenDsmodHostApi *host, uint64_t address, int fallback) {
    int value;
    return read_at(host, address, &value, sizeof(value)) ? value : fallback;
}

static int byte_value(const EdenDsmodHostApi *host, uint64_t address) {
    unsigned char value = 0;
    read_at(host, address, &value, 1);
    return value;
}

static int between(int value, int low, int high) { return value >= low && value <= high; }

static uint64_t manager(const EdenDsmodHostApi *host, unsigned offset) {
    uint64_t method = ptr(host, host->main_base + offset);
    uint64_t klass = ptr(host, method + 0x20);
    uint64_t generic = ptr(host, ptr(host, klass + 0xc0));
    return ptr(host, ptr(host, generic + 0xb8) + 0x10);
}

static List list_at(const EdenDsmodHostApi *host, uint64_t list, int limit) {
    List result = {ptr(host, list + 0x10), number(host, list + 0x18, 0)};
    if (!between(result.size, 1, limit) || number(host, result.items + 0x18, 0) < result.size)
        result.size = 0;
    return result;
}

static uint64_t list_ptr(const EdenDsmodHostApi *host, List list, int index) {
    return between(index, 0, list.size - 1) ? ptr(host, list.items + 0x20 + (size_t)index * 8) : 0;
}

static List dictionary(const EdenDsmodHostApi *host, uint64_t dictionary, int limit) {
    List result = {ptr(host, dictionary + 0x18), number(host, dictionary + 0x20, 0)};
    if (!between(result.size, 1, limit) || number(host, result.items + 0x18, 0) < result.size)
        result.size = 0;
    return result;
}

static int text_equal(const char *first, const char *second) {
    while (*first && *first == *second) { ++first; ++second; }
    return *first == *second;
}

static int text_order(const char *first, const char *second) {
    while (*first && *first == *second) { ++first; ++second; }
    return (unsigned char)*first - (unsigned char)*second;
}

static int name_order(const char *first, const char *second) {
    for (; *first && *second; ++first, ++second) {
        unsigned char left = (unsigned char)*first, right = (unsigned char)*second;
        if (left >= 'A' && left <= 'Z') left += 'a' - 'A';
        if (right >= 'A' && right <= 'Z') right += 'a' - 'A';
        if (left != right) return left - right;
    }
    return (unsigned char)*first - (unsigned char)*second;
}
static int class_is(const EdenDsmodHostApi *host, uint64_t object, const char *expected) {
    uint64_t name;
    if (!read_at(host, ptr(host, object) + 0x10, &name, sizeof(name))) return 0;
    char actual[48];
    size_t length = 0;
    while (expected[length]) ++length;
    return length < sizeof(actual) && read_at(host, name, actual, length + 1) &&
        !actual[length] && text_equal(expected, actual);
}

static int text_starts(const char *text, const char *prefix) {
    while (*prefix) if (*text++ != *prefix++) return 0;
    return 1;
}

static void copy_text(char *dest, size_t size, const char *source) {
    size_t i = 0;
    while (i + 1 < size && source[i]) { dest[i] = source[i]; ++i; }
    dest[i] = 0;
}

static void plain_description(char *text) {
    char *out = text;
    for (const char *in = text; *in;) {
        if (*in == '<') {
            const char *end = in + 1;
            while (*end && *end != '>') ++end;
            if (*end) {
                if (in[1] == 'b' && in[2] == 'r' && out != text && out[-1] != ' ') *out++ = ' ';
                in = end + 1;
                continue;
            }
        }
        *out++ = *in++;
    }
    *out = '\0';
}

static int string(const EdenDsmodHostApi *host, uint64_t address, char *out, size_t capacity) {
    uint16_t units[96];
    int length = number(host, address + 0x10, 0);
    size_t written = 0;
    out[0] = 0;
    if (!between(length, 1, 4096)) return 0;
    if (length > 96) length = 96;
    if (!read_at(host, address + 0x14, units, (size_t)length * 2)) return 0;
    for (int i = 0; i < length && written + 3 < capacity; ++i) {
        unsigned ch = units[i];
        if (ch < 32 || between((int)ch, 0xd800, 0xdfff)) continue;
        if (ch < 128) out[written++] = (char)ch;
        else if (ch < 2048) {
            out[written++] = (char)(0xc0 | (ch >> 6));
            out[written++] = (char)(0x80 | (ch & 63));
        } else {
            out[written++] = (char)(0xe0 | (ch >> 12));
            out[written++] = (char)(0x80 | ((ch >> 6) & 63));
            out[written++] = (char)(0x80 | (ch & 63));
        }
    }
    out[written] = 0;
    return written > 0;
}

static uint64_t enemy_identity(const EdenDsmodHostApi *host, uint64_t localization_id) {
    uint16_t units[96];
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int field = 0; field < 2; ++field) {
        uint64_t text = ptr(host, localization_id + (size_t)field * 8);
        int count = number(host, text + 0x10, -1);
        if (!between(count, 1, (int)(sizeof(units) / sizeof(*units))) ||
            !read_at(host, text + 0x14, units, (size_t)count * sizeof(*units))) return 0;
        hash = (hash ^ (unsigned)count) * UINT64_C(1099511628211);
        for (int i = 0; i < count; ++i)
            hash = (hash ^ units[i]) * UINT64_C(1099511628211);
    }
    return hash;
}

static const char *menu_art(const EdenDsmodHostApi *host, uint64_t key,
                            const MenuIcon *icons, size_t count) {
    char id[128];
    if (!string(host, key, id, sizeof(id))) return 0;
    size_t low = 0, high = count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        int order = text_order(id, icons[mid].id);
        if (!order) return icons[mid].source;
        if (order < 0) high = mid;
        else low = mid + 1;
    }
    return 0;
}

static int same_key(const EdenDsmodHostApi *host, uint64_t first, uint64_t second) {
    if (!first || !second) return 0;
    if (first == second) return 1;
    uint16_t lhs[96], rhs[96];
    int count = number(host, first + 0x10, -1);
    if (!between(count, 1, 96) || number(host, second + 0x10, -1) != count ||
        !read_at(host, first + 0x14, lhs, (size_t)count * 2) ||
        !read_at(host, second + 0x14, rhs, (size_t)count * 2)) return 0;
    for (int i = 0; i < count; ++i) if (lhs[i] != rhs[i]) return 0;
    return 1;
}

static int lookup(const EdenDsmodHostApi *host, List map, uint64_t key, uint64_t *value) {
    if (!key) return 0;
    Entry records[16];
    for (int i = 0; i < map.size; i += 16) {
        int count = map.size - i < 16 ? map.size - i : 16;
        if (!read_at(host, map.items + 0x20 + (size_t)i * sizeof(Entry), records,
                     (size_t)count * sizeof(Entry))) return 0;
        for (int n = 0; n < count; ++n) {
            if (records[n].hash >= 0 && same_key(host, records[n].key, key)) {
                *value = records[n].value;
                return 1;
            }
        }
    }
    return 0;
}

static void localized(const EdenDsmodHostApi *host, uint64_t locale, uint64_t id,
                      char *out, size_t capacity, const char *fallback) {
    uint64_t category = ptr(host, id), name = ptr(host, id + 8);
    uint64_t definition, language, index;
    if (lookup(host, dictionary(host, ptr(host, locale + 0x58), 512), category, &definition) &&
        lookup(host, dictionary(host, ptr(host, locale + 0x60), 512), category, &language) &&
        lookup(host, dictionary(host, ptr(host, ptr(host, definition + 0x28) + 0x20), 8192), name, &index) &&
        string(host, list_ptr(host, list_at(host, ptr(host, language + 0x28), 8192), (int32_t)index),
               out, capacity)) return;
    copy_text(out, capacity, fallback);
}

static void read_activity(State *data, const EdenDsmodHostApi *host, uint64_t locale,
                          uint64_t level) {
    data->activity[0] = data->destination[0] = 0;
    uint64_t manager_object = manager(host, ActivityManager);
    if (!class_is(host, manager_object, "ActivityManager")) return;
    uint64_t key = ptr(host, manager_object + 0x28), activity;
    int index = number(host, manager_object + 0x30, -1);
    int context = number(host, manager_object + 0x34, -1);
    List contexts = dictionary(host, ptr(host, manager_object + 0x38), 16);
    for (int i = 0; i < contexts.size; ++i) {
        uint64_t entry = contexts.items + 0x20 + (size_t)i * 32;
        if (number(host, entry, -1) >= 0 && number(host, entry + 8, -1) == context) {
            key = ptr(host, entry + 0x10);
            index = number(host, entry + 0x18, -1);
            break;
        }
    }
    if (!lookup(host, dictionary(host, ptr(host, manager_object + 0x20), 512), key, &activity)) return;
    localized(host, locale, activity + 0x20, data->activity, sizeof(data->activity), "");
    List subs = list_at(host, ptr(host, activity + 0x38), 64);
    uint64_t sub = list_ptr(host, subs, index);
    List objectives = list_at(host, ptr(host, sub + 0x10), 32);
    for (int i = 0; i < objectives.size; ++i) {
        uint64_t entry = objectives.items + 0x20 + (size_t)i * 32;
        uint64_t destination = ptr(host, entry), definition, completion = 0;
        if (!read_at(host, entry + 0x18, &completion, sizeof(completion)) || completion) continue;
        if (lookup(host, dictionary(host, ptr(host, level + 0xd0), 4096), destination, &definition)) {
            localized(host, locale, definition + 0x20, data->destination, sizeof(data->destination), "");
            if (data->destination[0]) break;
        }
    }
}

static void debug_name(char *name) {
    for (int i = 0; name[i]; ++i) if (name[i] == '_' || name[i] == '-') name[i] = ' ';
    if (name[0] >= 'a' && name[0] <= 'z') name[0] = (char)(name[0] - 'a' + 'A');
}

typedef struct PartyPortrait {
    const char *id, *alias, *name, *portrait, *kid, *circus;
} PartyPortrait;

static const PartyPortrait *party_identity(const char *id) {
    static const PartyPortrait characters[] = {
        {"VALERE", "MOONGIRL", "Valere", "valere", "valere-kid", "valere-circus"},
        {"ZALE", "SUNBOY", "Zale", "zale", "zale-kid", "zale-circus"},
        {"GARL", "", "Garl", "garl", "garl-kid", 0},
        {"SERAI", "Seraï", "Seraï", "serai", 0, 0},
        {"RESHAN", "Réshan", "Réshan", "reshan", 0, 0},
        {"BST", "", "B’st", "bst", 0, 0},
        {"ARTIFICER", "", "Artificer", "artificer", 0, 0},
        {"MASTERMORAINE", "MORAINE", "Master Moraine", "moraine", 0, 0},
        {"PROTOTYPEZERO", "", "Prototype Zero", "serai", 0, 0},
    };
    char key[96];
    size_t written = 0;
    while (*id && written + 1 < sizeof(key)) {
        if (text_starts(id, "’")) {
            id += sizeof("’") - 1;
            continue;
        }
        char ch = *id++;
        if (ch == '_' || ch == '-' || ch == ' ' || ch == '\'') continue;
        key[written++] = ch;
    }
    key[written] = 0;
    if (!written || *id) return 0;
    for (size_t i = 0; i < sizeof(characters) / sizeof(*characters); ++i)
        if (!name_order(key, characters[i].id) || !name_order(key, characters[i].alias)) return &characters[i];
    return 0;
}

static const char *portrait_for(const PartyPortrait *character, int variant) {
    if (!character) return 0;
    if (variant == 1 && character->kid) return character->kid;
    if (variant == 4 && character->circus) return character->circus;
    return character->portrait;
}

static void portrait_src(char *output, size_t size, const char *portrait) {
    if (!portrait || !portrait[0] || size < 32) { output[0] = 0; return; }
    copy_text(output, size, "file:portraits/");
    copy_text(output + 15, size - 15, portrait);
    size_t length = 15;
    while (output[length]) ++length;
    copy_text(output + length, size - length, ".png");
}

static void decimal(char *out, int value) {
    char digits[11];
    int count = 0;
    unsigned number = (unsigned)(value >= 0 ? value : 0);
    do { digits[count++] = (char)('0' + number % 10); number /= 10; } while (number);
    for (int i = 0; i < count; ++i) out[i] = digits[count - i - 1];
    out[count] = 0;
}

static void read_progress(State *data, const EdenDsmodHostApi *host) {
    uint64_t gold_type = ptr(host, host->main_base + GoldType);
    uint64_t gold_id = ptr(host, ptr(host, gold_type + 0xb8) + 0x08), value;
    uint64_t currency = manager(host, CurrencyManager);
    data->gold = lookup(host, dictionary(host, ptr(host, currency + 0x28), 64), gold_id, &value)
        ? (int)value : -1;
    uint64_t progress = manager(host, ProgressionManager);
    double seconds;
    data->play_time[0] = 0;
    if (read_at(host, progress + 0x28, &seconds, sizeof(seconds)) &&
        seconds >= 0 && seconds < 36000000) {
        int minutes = (int)(seconds / 60);
        decimal(data->play_time, minutes / 60);
        int p = 0;
        while (data->play_time[p]) ++p;
        data->play_time[p++] = ':';
        data->play_time[p++] = (char)('0' + minutes % 60 / 10);
        data->play_time[p++] = (char)('0' + minutes % 10);
        data->play_time[p] = 0;
    }
}

static Row *row(Page *page) {
    if (page->count == RowMax) return NULL;
    Row *next = &page->rows[page->count++];
    next->left[0] = next->right[0] = 0;
    return next;
}

static int affinity_index(unsigned type);

static int skill_unlocked(const EdenDsmodHostApi *host, uint64_t move, uint64_t set) {
    if (!byte_value(host, move + 0xa0)) return 1;
    uint64_t id = ptr(host, move + 0x20), slots = ptr(host, set + 0x18);
    int used = number(host, set + 0x24, 0);
    if (!id || !between(used, 1, 1024) || number(host, slots + 0x18, 0) < used) return 0;
    for (int i = 0; i < used; ++i) {
        uint64_t slot = slots + 0x20 + (size_t)i * 16;
        if (number(host, slot, -1) >= 0 && same_key(host, ptr(host, slot + 8), id)) return 1;
    }
    return 0;
}

static void read_ultimate(State *data, const EdenDsmodHostApi *host, uint64_t party,
                          uint64_t stats, uint64_t combat_manager) {
    data->ultimate_points = data->ultimate_max = 0;
    if (!data->combat) return;
    int maximum = number(host, ptr(host, combat_manager + 0xe0) + 0x8c, 0);
    int points = number(host, stats + 0x84, -1);
    if (!between(maximum, 1, 1000000) || !between(points, 0, maximum)) return;

    // Match the game's ComboPointsPanel unlock check against loaded party moves.
    List characters = list_at(host, ptr(host, party + 0xc8), 32);
    uint64_t unlocked = ptr(host, manager(host, ProgressionManager) + 0x60);
    for (int i = 0; i < characters.size; ++i) {
        uint64_t actor = ptr(host, list_ptr(host, characters, i) + 0xb0);
        uint64_t fighter = ptr(host, actor + 0x198);
        List moves = list_at(host, ptr(host, fighter + 0x48), 128);
        for (int j = 0; j < moves.size; ++j) {
            uint64_t move = list_ptr(host, moves, j);
            if (number(host, move + 0x50, -1) != 2 || !skill_unlocked(host, move, unlocked)) continue;
            data->ultimate_points = points;
            data->ultimate_max = maximum;
            return;
        }
    }
}

static void read_skills(State *data, const EdenDsmodHostApi *host, uint64_t locale) {
    data->skills.count = 0;
    data->selected_shortfall = data->selected_cost = 0;
    data->selected_skill_art = 0;
    data->skill_actor_name[0] = data->skill_name[0] = data->skill_description[0] = 0;
    data->skill_type_count = 0;
    if (!data->members) {
        data->skill_actor = data->skill_move = 0;
        return;
    }
    int selected = 0;
    for (int i = 0; i < data->members; ++i)
        if (data->roster[i].key == data->skill_actor) selected = i;
    const Actor *actor = &data->roster[selected];
    if (data->skill_actor != actor->key) data->skill_move = 0;
    data->skill_actor = actor->key;
    copy_text(data->skill_actor_name, sizeof(data->skill_actor_name), actor->name);

    uint64_t active_class = ptr(host, actor->object + 0x78);
    uint64_t set = ptr(host, active_class + 0xf0);
    if (!set) set = ptr(host, active_class + 0xe8);
    List moves = list_at(host, ptr(host, set + 0x20), 128);
    uint64_t unlocked = ptr(host, manager(host, ProgressionManager) + 0x60);
    for (int i = 0; i < moves.size && data->skills.count < RowMax; ++i) {
        uint64_t move = list_ptr(host, moves, i);
        char name[120];
        if (!move || !skill_unlocked(host, move, unlocked)) continue;
        localized(host, locale, move + 0x70, name, sizeof(name), "");
        if (!name[0] && !string(host, ptr(host, move + 0x20), name, sizeof(name))) continue;
        if (text_equal(name, "SunBoyBasicAttack") || text_equal(name, "MoonGirlBasicAttack"))
            copy_text(name, sizeof(name), "Basic Attack");
        data->skills_ids[data->skills.count] = move;
        data->skills_art[data->skills.count] = menu_art(host, ptr(host, move + 0x20),
                                                   move_icons, sizeof(move_icons) / sizeof(*move_icons));
        Row *next = row(&data->skills);
        copy_text(next->left, sizeof(next->left), name);
        int combo = number(host, move + 0x28, 0), mp = number(host, move + 0xc0, 0);
        int cost = !between(combo, 1, 30) && between(mp, 1, 100) ? mp : 0;
        data->skill_cost[data->skills.count - 1] = cost;
        data->mp_shortfall[data->skills.count - 1] = cost > actor->mp ? cost - actor->mp : 0;
        if (between(combo, 1, 30)) { copy_text(next->right, 52, "Combo "); decimal(next->right + 6, combo); }
        else if (between(mp, 1, 100)) { copy_text(next->right, 52, "MP "); decimal(next->right + 3, mp); }
    }
    uint64_t move = 0;
    for (int i = 0; i < data->skills.count; ++i) {
        if (!move || data->skills_ids[i] == data->skill_move) {
            move = data->skills_ids[i];
            data->selected_shortfall = data->mp_shortfall[i];
            data->selected_cost = data->skill_cost[i];
            data->selected_mp = actor->mp;
            data->selected_skill_art = data->skills_art[i];
            copy_text(data->skill_name, sizeof(data->skill_name), data->skills.rows[i].left);
        }
    }
    data->skill_move = move;
    if (!move) return;
    localized(host, locale, move + 0x80, data->skill_description, sizeof(data->skill_description), "");
    plain_description(data->skill_description);
    List types = list_at(host, ptr(host, move + 0x58), 32);
    unsigned seen = 0;
    for (int i = 0; i < types.size; ++i) {
        unsigned type = (unsigned)number(host, list_ptr(host, types, i) + 0x30, 0);
        int index = affinity_index(type);
        if (index < 0 || (seen & (1u << index))) continue;
        seen |= 1u << index;
        if (data->skill_type_count < SkillTypeBadges)
            data->skill_type_indices[data->skill_type_count] = (uint8_t)index;
        ++data->skill_type_count;
    }
}

static void clear_inventory_selection(State *data) {
    data->selected_item.id = 0;
    data->inventory_target = 0;
}

static void read_inventory(State *data, const EdenDsmodHostApi *host, uint64_t locale) {
    data->inventory.count = data->inventory_more = 0;
    int is_relic = data->tab == 4;
    uint64_t inventory = manager(host, InventoryManager);
    List items = dictionary(host, ptr(host, inventory + 0x60), 4096);
    List owned = dictionary(host, ptr(host, ptr(host, inventory + 0x78) + 0x20), 4096);
    uint64_t relics = is_relic ? manager(host, RelicManager) : 0;
    List enabled = dictionary(host, ptr(host, relics + 0x30), 256);
    int skip = data->inventory_page * TouchRows, still_selected = 0;
    for (int i = 0; i < owned.size; ++i) {
        Entry item;
        uint64_t definition;
        if (!read_at(host, owned.items + 0x20 + (size_t)i * sizeof(Entry), &item, sizeof(item)) ||
            item.hash < 0 || !between((int)item.value, 1, 100000) ||
            !lookup(host, items, item.key, &definition)) continue;
        if (is_relic != class_is(host, definition, "RelicItem")) continue;
        int food = !is_relic && class_is(host, definition, "Snack");
        if (!is_relic && data->food_only && !food) continue;
        if (skip) { --skip; continue; }
        if (data->inventory.count == TouchRows) { data->inventory_more = 1; break; }
        uint64_t ignored;
        int on = is_relic && lookup(host, enabled, item.key, &ignored);
        InventoryOption option = {item.key, (uint32_t)i, on, food,
                                  food && byte_value(host, definition + 0x98), (int)item.value,
                                  menu_art(host, item.key, item_icons, sizeof(item_icons) / sizeof(*item_icons))};
        data->inventory_options[data->inventory.count] = option;
        Row *next = row(&data->inventory);
        localized(host, locale, definition + 0x20, next->left, sizeof(next->left),
                  is_relic ? "Relic" : food ? "Food" : "Inventory item");
        if (is_relic) copy_text(next->right, sizeof(next->right), on ? "On" : "Off");
        else decimal(next->right, (int)item.value);
        if (item.key == data->selected_item.id) {
            still_selected = 1;
            data->selected_item = option;
            copy_text(data->inventory_name, sizeof(data->inventory_name), next->left);
            if (food) {
                int hp = byte_value(host, definition + 0xe8) || number(host, definition + 0xf0, 0) > 0;
                int mp = byte_value(host, definition + 0xf4) || number(host, definition + 0xfc, 0) > 0;
                copy_text(data->inventory_description, sizeof(data->inventory_description),
                          hp && mp ? "Restores HP and MP" : hp ? "Restores HP" :
                          mp ? "Restores MP" : "Check recovery effects in the game menu");
            } else {
                localized(host, locale, definition + (is_relic ? 0x88 : 0x30),
                          data->inventory_description, sizeof(data->inventory_description), "");
                if (is_relic && !data->inventory_description[0])
                    localized(host, locale, definition + 0x30, data->inventory_description,
                              sizeof(data->inventory_description), "");
                plain_description(data->inventory_description);
            }
        }
    }
    if (!still_selected) clear_inventory_selection(data);
    if (!data->inventory.count && data->inventory_page) {
        --data->inventory_page;
        data->inventory_dirty = 1;
    }
}

static int world_region(const char *level_id) {
    if (text_equal(level_id, "WorldMap") || text_starts(level_id, "WorldMap_Section_")) return 1;
    if (text_equal(level_id, "WorldMap2")) return 2;
    if (text_equal(level_id, "SeaOfNightmare_WorldMap")) return 3;
    return 0;
}

static void read_world(State *data, const EdenDsmodHostApi *host, uint64_t party,
                       uint64_t locale, uint64_t tick) {
    uint64_t level = manager(host, LevelManager);
    uint64_t scene = ptr(host, ptr(host, level + 0xe0) + 0x10);
    unsigned char loading = 0;
    if (scene) read_at(host, level + 0x78, &loading, sizeof(loading));
    if (!scene || !data->members || data->combat || loading) {
        data->route_ready = 0;
        return;
    }
    if (scene != data->scene) {
        data->scene = scene;
        data->points = 0;
        data->next_area_lookup = tick;
        data->next_activity = tick;
        data->next_position = tick;
        copy_text(data->area, sizeof(data->area), "Exploration");
        data->level_id[0] = 0;
    }
    if (!data->level_id[0] && tick >= data->next_area_lookup) {
        uint64_t definition;
        data->next_area_lookup = tick + 30;
        if (lookup(host, dictionary(host, ptr(host, level + 0xd0), 4096), scene, &definition)) {
            string(host, ptr(host, definition + 0x18), data->level_id, sizeof(data->level_id));
            localized(host, locale, definition + 0x20, data->area, sizeof(data->area), "Exploration");
        }
    }
    if (tick >= data->next_activity) {
        data->next_activity = tick + 60;
        read_activity(data, host, locale, level);
    }
    if (tick < data->next_position) return;
    data->next_position = tick + (world_region(data->level_id) ? 1 : 4);
    uint64_t controller = ptr(host, ptr(host, party + 0xb0) + 0x98);
    float xyz[3];
    if (!read_at(host, controller + 0x84, xyz, sizeof(xyz)) ||
        !(xyz[0] >= -100000 && xyz[0] <= 100000 && xyz[1] >= -100000 && xyz[1] <= 100000 &&
          xyz[2] >= -100000 && xyz[2] <= 100000)) {
        data->route_ready = 0;
        return;
    }
    Point current = {xyz[0], xyz[2]};
    data->position = current;
    data->position_y = xyz[1];
    data->route_ready = 1;
    if (data->points) {
        Point previous = data->route[data->points - 1];
        float dx = current.x - previous.x, dz = current.z - previous.z;
        float distance = dx * dx + dz * dz;
        if (distance < 0.16f) return;
        if (distance > 4096) data->points = 0;
    }
    if (data->points == RouteMax) {
        for (int i = 1; i < RouteMax; ++i) data->route[i - 1] = data->route[i];
        --data->points;
    }
    data->route[data->points++] = current;
}

static void read_party(State *data, const EdenDsmodHostApi *host, uint64_t party,
                       uint64_t stats, uint64_t encounter) {
    uint64_t lineup = ptr(host, party + 0x98);
    List ids = list_at(host, ptr(host, lineup + (encounter ? 0x38 : 0x28)), 32);
    List members = dictionary(host, ptr(host, stats + 0xc8), 128);
    List targets = list_at(host, ptr(host, encounter + 0x1a0), 32);
    data->members = 0;
    if (!ids.size) ids = list_at(host, ptr(host, lineup + 0x28), 32);
    for (int i = 0; i < ids.size && data->members < PartyMax; ++i) {
        uint64_t id = list_ptr(host, ids, i), member;
        if (!lookup(host, members, id, &member) || !member) continue;
        int hp = number(host, member + 0x68, -1), mp = number(host, member + 0x6c, -1);
        if (!between(hp, 0, 9999) || !between(mp, 0, 9999)) continue;
        Actor *actor = &data->roster[data->members++];
        actor->key = id;
        actor->object = member;
        actor->hp = hp;
        actor->mp = mp;
        actor->maximum = 0;
        actor->maximum_mp = 0;
        if (!string(host, id, actor->name, sizeof(actor->name))) copy_text(actor->name, 96, "Party member");
        const PartyPortrait *character = party_identity(actor->name);
        if (character) copy_text(actor->name, sizeof(actor->name), character->name);
        else debug_name(actor->name);
        actor->portrait = portrait_for(character, number(host, member + 0x4c, 0));
        for (int j = 0; j < targets.size; ++j) {
            uint64_t owner = ptr(host, list_ptr(host, targets, j) + 0x80);
            if (!same_key(host, ptr(host, owner + 0xf8), id)) continue;
            uint64_t panel = ptr(host, owner + 0x188);
            uint64_t life_bar = ptr(host, panel + 0x60);
            int ui_hp = number(host, ptr(host, panel + 0x28) + 0x5c, -1);
            float ratio;
            if (hp > 0 && ui_hp == hp && read_at(host, life_bar + 0x60, &ratio, sizeof(ratio)) &&
                ratio >= 0.001f && ratio <= 1) {
                int maximum = (int)(hp / ratio + 0.5f);
                if (between(maximum, hp, 9999)) actor->maximum = maximum;
            }
            break;
        }
    }
}

static void read_enemy_snapshot(State *data, uint64_t encounter);
static const char *enemy_portrait(uint64_t atlas, uint64_t palette);

/* CharacterVisual has an ImposterAtlas whose serialized name is the texture
   name without the "_atlas-i" suffix. Read it without calling Unity or using
   the guest mailbox, which may have no sprite sample during an encounter intro. */
static uint64_t visual_atlas(const EdenDsmodHostApi *host, uint64_t visual) {
    uint64_t atlas = ptr(host, visual + 0x80);
    if (!class_is(host, atlas, "ImposterAtlas")) return 0;
    uint64_t name = ptr(host, atlas + 0x20);
    uint16_t chars[128];
    int length = number(host, name + 0x10, -1);
    if (!between(length, 1, (int)(sizeof(chars) / sizeof(*chars))) ||
        !read_at(host, name + 0x14, chars, (size_t)length * sizeof(*chars))) return 0;
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int i = 0; i < length; ++i)
        hash = (hash ^ chars[i]) * UINT64_C(1099511628211);
    for (const char *suffix = "_atlas-i"; *suffix; ++suffix)
        hash = (hash ^ (unsigned char)*suffix) * UINT64_C(1099511628211);
    return hash;
}

static void read_enemy_portrait(const EdenDsmodHostApi *host, Enemy *enemy, uint64_t owner) {
    uint64_t actor_dependencies = ptr(host, owner + 0x78);
    uint64_t direction = ptr(host, actor_dependencies + 0x38);
    enemy->portrait_atlas = visual_atlas(host, ptr(host, direction + 0x18));
    enemy->portrait = enemy_portrait(enemy->portrait_atlas, 0);
    if (enemy->portrait) return;
    uint64_t target_dependencies = ptr(host, enemy->target + 0x48);
    direction = ptr(host, target_dependencies + 0x48);
    enemy->portrait_atlas = visual_atlas(host, ptr(host, direction + 0x18));
    enemy->portrait = enemy_portrait(enemy->portrait_atlas, 0);
    if (enemy->portrait) return;
    List visuals = list_at(host, ptr(host, enemy->target + 0x60), 16);
    for (int i = 0; i < visuals.size; ++i) {
        enemy->portrait_atlas = visual_atlas(host, list_ptr(host, visuals, i));
        enemy->portrait = enemy_portrait(enemy->portrait_atlas, 0);
        if (enemy->portrait) return;
    }
}

static int affinity_index(unsigned type) {
    for (int i = 0; i < AffinityTypes; ++i)
        if (type == affinity_types[i].id) return i;
    return -1;
}

static uint64_t affinity_source(const EdenDsmodHostApi *host, uint64_t target_data, uint64_t enemy_data) {
    if (target_data) return ptr(host, target_data + 0x28);
    uint64_t override = ptr(host, enemy_data + 0x28);
    return override ? override : ptr(host, enemy_data + 0x20);
}

static void read_affinities(const EdenDsmodHostApi *host, uint64_t target_data,
                            uint64_t enemy_data, Enemy *enemy) {
    enemy->affinity_ready = 0;
    enemy->affinity_mask = 0;
    /* GetDamageTypeModifiers uses target data when assigned, or the character
       data's current override and then its default. The wrapper owns the dictionary. */
    uint64_t wrapper = affinity_source(host, target_data, enemy_data);
    if (!class_is(host, wrapper, "FloatByEDamageType")) return;
    uint64_t table = ptr(host, wrapper + 0x20), entries = ptr(host, table + 0x18);
    int version = number(host, table + 0x24, -1);
    int count = number(host, table + 0x20, -1);
    struct { int32_t hash, next; uint32_t type; float multiplier; } values[64];
    if (!table || version < 0 || !between(count, 0, 64)) return;
    if (count && (number(host, entries + 0x18, 0) < count ||
                  !read_at(host, entries + 0x20, values, (size_t)count * sizeof(values[0])))) return;
    if (number(host, table + 0x24, -1) != version || ptr(host, wrapper + 0x20) != table ||
        ptr(host, enemy->target + 0x40) != target_data ||
        affinity_source(host, target_data, enemy_data) != wrapper) return;
    for (int i = 0; i < count; ++i) {
        if (values[i].hash < 0) continue;
        int index = affinity_index(values[i].type);
        if (index < 0) continue;
        float multiplier = values[i].multiplier;
        if (!(multiplier >= 0 && multiplier <= 100)) return;
        enemy->multipliers[index] = multiplier;
        enemy->affinity_mask |= 1u << index;
    }
    enemy->affinity_ready = 1;
}

static void read_enemy_casting(const EdenDsmodHostApi *host, uint64_t owner, Enemy *enemy) {
    enemy->turns = -1;
    enemy->locks = enemy->initial_locks = 0;
    if (!enemy->hp) return;
    uint64_t casting = ptr(host, owner + 0x120);
    if (!casting || ptr(host, casting + 0x18) != owner || !ptr(host, casting + 0x38)) return;
    int turns = number(host, casting + 0x2c, -1);
    if (between(turns, 0, 99)) enemy->turns = turns;
    List locks = list_at(host, ptr(host, casting + 0x20), 128);
    struct { uint64_t type; uint32_t reveal, window; } entries[InspectLocks];
    int initial = number(host, casting + 0x30, 0);
    if (between(initial, locks.size, 128)) enemy->initial_locks = initial;
    unsigned count = (unsigned)(locks.size < InspectLocks ? locks.size : InspectLocks);
    if (!count || !read_at(host, locks.items + 0x20, entries, count * sizeof(*entries))) return;
    enemy->locks = locks.size;
    for (unsigned i = 0; i < count; ++i) {
        int type = (entries[i].reveal & 1) ? number(host, entries[i].type + 0x30, 0) : 0;
        enemy->lock_type[i] = between(type, 1, 8191) ? (uint16_t)type : 0;
    }
}

static void read_battle_selection(State *data, const EdenDsmodHostApi *host, uint64_t locale,
                                  uint64_t encounter) {
    data->battle_move[0] = 0;
    data->battle_move_art = 0;
    data->move_type_count = data->battle_move_mp = data->battle_move_combo = data->splash_count = 0;
    data->main_target = 0;
    if (!encounter) return;
    uint64_t ui = manager(host, UIManager);
    List screens = dictionary(host, ptr(host, ui + 0x138), 512);
    List party = list_at(host, ptr(host, encounter + 0x188), PartyMax);
    for (int i = 0; i < screens.size; ++i) {
        Entry entry;
        if (!read_at(host, screens.items + 0x20 + (size_t)i * sizeof(entry), &entry, sizeof(entry)) ||
            entry.hash < 0) continue;
        List views = list_at(host, entry.value, 12);
        for (int j = views.size - 1; j >= 0; --j) {
            uint64_t view = list_ptr(host, views, j);
            if (byte_value(host, view + 0x60)) continue;
            if (!data->main_target && ptr(host, view + 0xb8) == encounter && byte_value(host, view + 0xe0) &&
                (class_is(host, view, "CombatTargetSelectionScreen") ||
                 class_is(host, view, "CombatRadiusTargetSelectionScreen"))) {
                data->main_target = ptr(host, view + 0x100);
                if (data->main_target && byte_value(host, view + 0xc8) && byte_value(host, view + 0xc9)) {
                    List area_targets = list_at(host, ptr(host, view + 0x108), 64);
                    data->splash_count = area_targets.size < EnemyMax ? area_targets.size : EnemyMax;
                    for (int k = 0; k < data->splash_count; ++k)
                        data->splash_targets[k] = list_ptr(host, area_targets, k);
                }
            }
            if (data->battle_move[0] || ptr(host, view + 0x120) != encounter ||
                !class_is(host, view, "CombatActionSelector")) continue;
            uint64_t content = ptr(host, view + 0x108), owner = ptr(host, view + 0x110);
            if (!content || (content != ptr(host, view + 0xf0) && content != ptr(host, view + 0xf8)) ||
                !byte_value(host, content + 0x3c)) continue;
            int live = 0;
            for (int k = 0; k < party.size; ++k) live |= owner == list_ptr(host, party, k);
            if (!owner || !live) continue;
            List items = list_at(host, ptr(host, content + 0x30), 128);
            uint64_t selected = list_ptr(host, items, number(host, content + 0x40, -1));
            if (!selected || !byte_value(host, selected + 0x70) || !byte_value(host, selected + 0x60) ||
                ptr(host, selected + 0x68) != owner) continue;
            uint64_t move = ptr(host, selected + 0x58);
            if (!move) continue;
            localized(host, locale, move + 0x70, data->battle_move, sizeof(data->battle_move), "");
            if (!data->battle_move[0])
                string(host, ptr(host, move + 0x20), data->battle_move, sizeof(data->battle_move));
            data->battle_move_art = menu_art(host, ptr(host, move + 0x20),
                                            move_icons, sizeof(move_icons) / sizeof(*move_icons));
            data->battle_move_mp = number(host, move + 0xc0, 0);
            data->battle_move_combo = number(host, move + 0x28, 0);
            List types = list_at(host, ptr(host, move + 0x58), 32);
            for (int k = 0; k < types.size && data->move_type_count < MoveTypes; ++k) {
                int type = number(host, list_ptr(host, types, k) + 0x30, 0);
                if (between(type, 1, 8191)) data->move_types[data->move_type_count++] = (uint16_t)type;
            }
        }
    }
}

static void read_enemy_shields(const EdenDsmodHostApi *host, Enemy *enemy) {
    static const struct { const char *type, *label; int uses_hp; } types[] = {
        {"HexShieldModifier", "Hex Shield", 1},
        {"FleshHitShieldModifier", "Flesh Shield", 0},
        {"LockBasedHitShieldModifier", "Lock Shield", 0},
        {"LunarHitShieldModifier", "Lunar Shield", 0},
        {"LunarHPShieldModifier", "Lunar Shield", 1},
    };
    enemy->shield_count = enemy->shields_read = 0;
    if (!enemy->hp) return;
    uint64_t dependencies = ptr(host, enemy->target + 0x48);
    uint64_t handler = ptr(host, dependencies + 0x68);
    uint64_t active = ptr(host, handler + 0x18);
    int count = number(host, active + 0x18, -1);
    List modifiers = list_at(host, active, 128);
    if (count < 0 || modifiers.size != count) return;
    enemy->shields_read = 1;
    for (int i = 0; i < modifiers.size && enemy->shield_count < ShieldRows; ++i) {
        uint64_t modifier = list_ptr(host, modifiers, i);
        if (ptr(host, modifier + 0x18) != handler || !byte_value(host, modifier + 0x30)) continue;
        int remaining = number(host, modifier + 0x4c, 0);
        if (!between(remaining, 1, 999999)) continue;
        for (size_t j = 0; j < sizeof(types) / sizeof(*types); ++j) {
            if (!class_is(host, modifier, types[j].type)) continue;
            enemy->shields[enemy->shield_count++] = (Shield){types[j].label, remaining, types[j].uses_hp};
            break;
        }
    }
}

static void record_bestiary(State *data, const EdenDsmodHostApi *host) {
    if (!data->foes || !data->battle_encounter) return;
    uint64_t level = manager(host, LevelManager);
    uint64_t scene = ptr(host, ptr(host, level + 0xe0) + 0x10);
    for (int i = 0; i < data->foes; ++i) {
        Enemy *enemy = &data->enemies[i];
        if (!enemy->species || !enemy->named) continue;
        int index = 0;
        while (index < data->bestiary_count && data->bestiary[index].species != enemy->species) ++index;
        if (index == BestiaryCapacity) continue;
        BestiaryEntry *entry = &data->bestiary[index];
        if (index == data->bestiary_count) {
            entry->species = enemy->species;
            copy_text(entry->name, sizeof(entry->name), enemy->name);
            int position = data->bestiary_count++;
            while (position && name_order(data->bestiary[data->bestiary_az[position - 1]].name, entry->name) > 0) {
                data->bestiary_az[position] = data->bestiary_az[position - 1];
                --position;
            }
            data->bestiary_az[position] = (uint16_t)index;
        }
        enemy->book_entry = index + 1;
        if (entry->last_battle != data->battle_serial) {
            entry->last_battle = data->battle_serial;
            if (entry->battles < 999999) ++entry->battles;
        }
        if (scene && scene == data->scene && data->level_id[0])
            copy_text(entry->area, sizeof(entry->area), data->area);
        if (enemy->portrait) entry->portrait = enemy->portrait;
        if (enemy->maximum > 0) {
            if (!entry->hp_low || enemy->maximum < entry->hp_low) entry->hp_low = enemy->maximum;
            if (enemy->maximum > entry->hp_high) entry->hp_high = enemy->maximum;
        }
        if (enemy->affinity_ready) {
            entry->affinity_ready = 1;
            entry->affinity_mask = enemy->affinity_mask;
            for (int j = 0; j < AffinityTypes; ++j) entry->multipliers[j] = enemy->multipliers[j];
        }
    }
}

static void read_enemies(State *data, const EdenDsmodHostApi *host, uint64_t locale,
                         uint64_t encounter, int refresh_names) {
    if (encounter != data->battle_encounter) {
        data->battle_encounter = encounter;
        // Retain the last encounter on the field. Totals outlive the rolling log.
        if (encounter) {
            if (data->battle_serial) {
                if (data->prior_count < 4) ++data->prior_count;
                for (int i = data->prior_count - 1; i > 0; --i)
                    data->earlier[i] = data->earlier[i - 1];
                data->earlier[0].lost = data->hp_lost;
                data->earlier[0].restored = data->hp_restored;
                data->earlier[0].peak = data->peak_loss;
                copy_text(data->earlier[0].name, sizeof(data->earlier[0].name), data->peak_name);
                data->earlier[0].art = data->peak_art;
            }
            data->recap_offset = 0;
            data->peak_name[0] = 0;
            data->peak_art = 0;
            ++data->battle_serial;
            data->hp_lost = data->hp_restored = data->peak_loss = 0;
            data->show_recap = 0;
        }
        data->foes = 0;
        data->inspect_enemy = 0;
        data->log_start = data->log_count = 0;
        data->battle_view = BattleEnemies;
    }
    struct {
        uint64_t target;
        int hp, changes[HistoryRows], after[HistoryRows];
    } previous[EnemyMax];
    int peak_slot = -1;
    int previous_count = data->foes, inspect_found = 0;
    for (int i = 0; i < previous_count; ++i) {
        const Enemy *enemy = &data->enemies[i];
        previous[i].target = enemy->target;
        previous[i].hp = enemy->hp;
        for (int j = 0; j < HistoryRows; ++j) {
            previous[i].changes[j] = enemy->changes[j];
            previous[i].after[j] = enemy->change_hp[j];
        }
    }
    data->foes = 0;
    List targets = list_at(host, ptr(host, encounter + 0x198), 128);
    for (int i = 0; i < targets.size && data->foes < EnemyMax; ++i) {
        uint64_t target = list_ptr(host, targets, i);
        int hp = number(host, target + 0x9c, -1);
        if (!between(hp, 0, 999999)) continue;
        uint64_t owner = ptr(host, target + 0x80), target_data = ptr(host, target + 0x40);
        uint64_t enemy_data = ptr(host, owner + 0x108);
        if (!owner || (!target_data && !enemy_data)) continue;
        int slot = data->foes++;
        Enemy *actor = &data->enemies[slot];
        int same_slot = slot < previous_count && previous[slot].target == target;
        actor->target = target;
        actor->book_entry = 0;
        actor->hp = hp;
        actor->maximum = 0;
        read_enemy_portrait(host, actor, owner);
        actor->index = i + 1;
        inspect_found |= target == data->inspect_enemy;
        int old = 0;
        while (old < previous_count && previous[old].target != target) ++old;
        int change = old < previous_count ? hp - previous[old].hp : 0;
        for (int j = 0; j < HistoryRows; ++j) {
            int from = j - (change != 0);
            if (from < 0) {
                actor->changes[j] = change;
                actor->change_hp[j] = hp;
            } else {
                actor->changes[j] = old < previous_count ? previous[old].changes[from] : 0;
                actor->change_hp[j] = old < previous_count ? previous[old].after[from] : 0;
            }
        }
        read_enemy_casting(host, owner, actor);
        read_enemy_shields(host, actor);
        read_affinities(host, target_data, enemy_data, actor);
        uint64_t name_id = target_data + 0x48;
        uint64_t key = ptr(host, name_id + 8);
        if (!key) {
            name_id = enemy_data + 0x48;
            key = ptr(host, name_id + 8);
        }
        if (!same_slot || key != actor->key || refresh_names) {
            actor->key = key;
            localized(host, locale, name_id, actor->name, sizeof(actor->name), "");
            if (!actor->name[0] && name_id != enemy_data + 0x48) {
                name_id = enemy_data + 0x48;
                localized(host, locale, name_id, actor->name, sizeof(actor->name), "");
            }
            actor->named = actor->name[0] != 0;
            actor->species = actor->named ? enemy_identity(host, name_id) : 0;
            if (!actor->named) copy_text(actor->name, sizeof(actor->name), "Enemy");
        }
        if (change) {
            if (change < 0) {
                data->hp_lost += -change;
                if (-change > data->peak_loss) {
                    data->peak_loss = -change;
                    peak_slot = (int)(actor - data->enemies);
                }
            } else {
                data->hp_restored += change;
            }
            data->log_start = (data->log_start + BattleLogRows - 1) % BattleLogRows;
            if (data->log_count < BattleLogRows) ++data->log_count;
            BattleLogEntry *entry = &data->battle_log[data->log_start];
            copy_text(entry->name, sizeof(entry->name), actor->name);
            entry->index = actor->index;
            entry->delta = change;
            entry->hp = hp;
        }
    }
    if (!inspect_found) data->inspect_enemy = 0;
    read_enemy_snapshot(data, encounter);
    if (peak_slot >= 0) {
        const Enemy *peak = &data->enemies[peak_slot];
        copy_text(data->peak_name, sizeof(data->peak_name), peak->name);
        data->peak_art = peak->portrait;
    }
    record_bestiary(data, host);
}

static void tag(char out[40], const char *group, int i, const char *field) {
    size_t n = 0;
    while (*group) out[n++] = *group++;
    out[n++] = '.';
    if (i >= 10) out[n++] = (char)('0' + i / 10);
    out[n++] = (char)('0' + i % 10);
    out[n++] = '.';
    copy_text(out + n, 40 - n, field);
}

static void pub_int(const EdenDsmodHostApi *host, const char *key, int64_t value) {
    host->publish_i64(host->userdata, key, value);
}

static void pub_text(const EdenDsmodHostApi *host, const char *key, const char *text) {
    host->publish_text(host->userdata, key, text);
}

static void slot_int(const EdenDsmodHostApi *host, const char *group, int i, const char *field, int64_t value) {
    char key[40];
    tag(key, group, i, field);
    pub_int(host, key, value);
}

static void slot_text(const EdenDsmodHostApi *host, const char *group, int i, const char *field, const char *text) {
    char key[40];
    tag(key, group, i, field);
    pub_text(host, key, text);
}

static void publish_page(const EdenDsmodHostApi *host, const char *group, const Page *page) {
    for (int i = 0; i < page->count; ++i) {
        slot_int(host, group, i, "show", 1);
        slot_text(host, group, i, "left", page->rows[i].left);
        slot_text(host, group, i, "right", page->rows[i].right);
    }
}

static void publish_route(const State *data, const EdenDsmodHostApi *host, int trail) {
    pub_int(host, "route.ready", data->route_ready);
    if (!trail) return;
    float min_x = data->position.x, max_x = min_x, min_z = data->position.z, max_z = min_z;
    for (int i = 0; i < data->points; ++i) {
        Point p = data->route[i];
        if (p.x < min_x) min_x = p.x;
        if (p.x > max_x) max_x = p.x;
        if (p.z < min_z) min_z = p.z;
        if (p.z > max_z) max_z = p.z;
    }
    float width = max_x - min_x, height = max_z - min_z;
    float span = width > height ? width : height;
    if (span < 18) span = 18;
    float scale = 500 / span;
    float x = (min_x + max_x) * 0.5f, z = (min_z + max_z) * 0.5f;
    for (int i = 0; i < data->points; ++i) {
        slot_int(host, "route", i, "trail", 1);
        slot_int(host, "route", i, "x", (int)((data->route[i].x - x) * scale));
        slot_int(host, "route", i, "y", (int)((z - data->route[i].z) * scale));
    }
    pub_int(host, "route.x", (int)((data->position.x - x) * scale));
    pub_int(host, "route.y", (int)((z - data->position.z) * scale));
}

static int project_world(int region, Point position, float height, Point *pin) {
    /* StreamingWorldMapManager bounds and MapScreen cursor rectangles from this build.
     * Rectangles are offset to the lower-left corner of the cropped chart sprites. */
    static const struct {
        float center_x, center_z, size_x, size_z, left, bottom, width, height;
    } charts[] = {
        {180.68007f, 124.62833f, 195.20670f, 189.75656f, 74, -30.07612f, 464, 339},
        {59.47446f, 46.87399f, 149.18559f, 109.90735f, 97, 46.92388f, 415, 229},
        {8, -2, 104, 108, 152, 43.92388f, 295, 229},
    };
    if (!between(region, 1, 3)) return 0;
    int i = region - 1;
    float u = (position.x - charts[i].center_x) / charts[i].size_x + 0.5f;
    float v = (position.z + height - charts[i].center_z) / charts[i].size_z + 0.5f;
    Point projected = {charts[i].left + u * charts[i].width, charts[i].bottom + v * charts[i].height};
    if (!(u >= 0 && u <= 1 && v >= 0 && v <= 1 &&
          projected.x >= 0 && projected.x <= 604 && projected.z >= 0 && projected.z <= 339)) return 0;
    *pin = projected;
    return 1;
}

static const ChartArea *find_chart(const char *name) {
    for (size_t i = 0; i < sizeof(charted_areas) / sizeof(*charted_areas); ++i)
        if (text_equal(name, charted_areas[i].name)) return &charted_areas[i];
    return 0;
}

static int point_on_chart(const ChartArea *chart, Point point) {
    return chart && point.x >= chart->left && point.x <= chart->right &&
           point.z >= chart->bottom && point.z <= chart->top;
}

// Angles are measured on the displayed chart, where positive Z is up.
static const char *pin_direction(float x, float z) {
    float ax = x < 0 ? -x : x, az = z < 0 ? -z : z;
    if (ax * ax + az * az <= 1.0f) return "Here";
    // tan(22.5 degrees) separates the eight compass sectors.
    if (ax < az * 0.41421356f) return z > 0 ? "N" : "S";
    if (az < ax * 0.41421356f) return x > 0 ? "E" : "W";
    if (x > 0) return z > 0 ? "NE" : "SE";
    return z > 0 ? "NW" : "SW";
}

static void publish_navigation(State *data, const EdenDsmodHostApi *host, const ChartArea *chart, Point player) {
    int64_t seq = host->get_i64 ? host->get_i64(host->userdata, "@map_tap_seq", 0) : 0;
    if (data->current_chart != chart || data->tab != 0) {
        data->armed_chart = 0;
        data->pin_pending = 0;
    }
    data->current_chart = chart;
    data->chart_player = player;
    data->can_bookmark = data->tab == 0 && point_on_chart(chart, player);
    if (!chart) {
        data->last_map_tap = seq;
        return;
    }
    int area = (int)(chart - charted_areas);
    int slot = data->waypoints[area].selected;
    Waypoint *pin = &data->waypoints[area].pins[slot];
    if (data->pin_pending && data->armed_chart == chart && seq != data->last_map_tap) {
        if (host->get_f64) {
            Point next = {(float)host->get_f64(host->userdata, "@map_tap_x", -1000000),
                          (float)host->get_f64(host->userdata, "@map_tap_y", -1000000)};
            if (point_on_chart(chart, next)) {
                pin->position = next;
                pin->placed = 1;
            }
        }
        data->armed_chart = 0;
        data->pin_pending = 0;
    }
    data->last_map_tap = seq;
    int following = host->get_i64 && host->get_i64(host->userdata, "@flag:chart_follow", 0);
    int can_follow = point_on_chart(chart, player);
    pub_int(host, "chart.follow", following && can_follow);
    pub_int(host, "chart.follow_button", can_follow && !following);
    pub_int(host, "chart.browse", !following || !can_follow);
    pub_int(host, "chart.pin_button", !data->armed_chart);
    pub_int(host, "chart.pin_armed", data->armed_chart == chart);
    pub_int(host, "chart.pin_set", pin->placed);
    for (int i = 0; i < 3; ++i) {
        slot_int(host, "pin_slot", i, "selected", i == slot);
        slot_int(host, "pin_slot", i, "saved", data->waypoints[area].pins[i].placed);
    }
    int guide = pin->placed && can_follow && !data->armed_chart;
    pub_int(host, "chart.guide", guide);
    pub_int(host, "chart.pin_here", data->can_bookmark && !data->armed_chart && !pin->placed);
    pub_int(host, "chart.pin_clear", pin->placed && !data->armed_chart);
    pub_int(host, "chart.pin_remote", pin->placed && !can_follow && !data->armed_chart);
    pub_int(host, "chart.pin_empty", !pin->placed && !data->armed_chart);
    if (guide) {
        float x = pin->position.x - player.x, z = pin->position.z - player.z;
        pub_text(host, "chart.bearing", pin_direction(x, z));
        pub_int(host, "chart.distance", (int)(__builtin_sqrtf(x*x + z*z) + 0.5f));
    }
    if (!host->publish_f64) return;
    if (pin->placed) {
        host->publish_f64(host->userdata, "pin.x", pin->position.x);
        host->publish_f64(host->userdata, "pin.z", pin->position.z);
    }
    if (following && can_follow) {
        float half_x = (chart->right - chart->left) * 0.25f;
        float half_z = (chart->top - chart->bottom) * 0.25f;
        float x = player.x < chart->left + half_x ? chart->left + half_x :
                  player.x > chart->right - half_x ? chart->right - half_x : player.x;
        float z = player.z < chart->bottom + half_z ? chart->bottom + half_z :
                  player.z > chart->top - half_z ? chart->top - half_z : player.z;
        host->publish_f64(host->userdata, "follow.x0", x - half_x);
        host->publish_f64(host->userdata, "follow.x1", x + half_x);
        host->publish_f64(host->userdata, "follow.z0", z - half_z);
        host->publish_f64(host->userdata, "follow.z1", z + half_z);
    }
}

static void publish_chart(State *data, const EdenDsmodHostApi *host) {
    static const char *const world[] = {"", "WorldMap1", "WorldMap2", "SeaOfNightmare"};
    static const char *const headings[] = {"Explored route", "Home world", "Second world", "Sea of Nightmare"};
    int mode = host->get_i64 ? (int)host->get_i64(host->userdata, "@flag:chart", 0) : 0;
    int current_world = data->route_ready ? world_region(data->level_id) : 0;
    int selection = between(mode, 1, 3) ? mode : 0;
    if (!selection) mode = current_world;
    const ChartArea *chart = find_chart(mode ? world[mode] : data->route_ready ? data->level_id : "");
    const char *name = chart ? chart->name : "";
    const char *heading = headings[mode];
    if (!mode && chart) heading = "Area chart";
    pub_int(host, "chart.active", !data->combat && name[0] != 0);
    pub_int(host, "chart.local", !data->combat && !mode && name[0] != 0);
    int trail = !data->combat && name[0] == 0 && data->route_ready;
    pub_int(host, "chart.trail", trail);
    pub_int(host, "chart.wait", !data->combat && name[0] == 0 && !data->route_ready);
    pub_text(host, "chart.area", name);
    pub_text(host, "chart.heading", heading);
    for (int i = 0; i < 4; ++i)
        slot_int(host, "chart_tab", i, "pick", i == selection);
    int field = !data->combat && data->route_ready;
    pub_int(host, "chart.activity_show", field && data->activity[0]);
    pub_int(host, "chart.destination_show", field && data->destination[0]);
    pub_text(host, "chart.activity", data->activity);
    pub_text(host, "chart.destination", data->destination);
    /* Keep the player pin outside the map when another region is being browsed. */
    Point pin = {-1000000, -1000000};
    if (!mode && field) pin = data->position;
    if (mode && mode == current_world && field)
        project_world(mode, data->position, data->position_y, &pin);
    publish_navigation(data, host, data->combat ? 0 : chart, pin);
    if (host->publish_f64) {
        host->publish_f64(host->userdata, "chart.x", pin.x);
        host->publish_f64(host->userdata, "chart.z", pin.z);
    }
    publish_route(data, host, trail);
}

static int gear_type(const EdenDsmodHostApi *host, uint64_t item, int operation) {
    const char *expected = operation == TouchWeapon ? "CharacterWeapon" :
        operation == TouchArmor ? "CharacterArmor" : "CharacterTrinket";
    if (!class_is(host, item, expected)) return 0;
    if (operation >= TouchTrinket1) {
        unsigned char group = 0;
        return read_at(host, item + 0x90, &group, 1) && !!group == (operation == TouchGroup);
    }
    return 1;
}

static void read_touch_gear(State *data, const EdenDsmodHostApi *host, uint64_t locale) {
    data->choices.count = data->gear_more = 0;
    data->gear_dirty = 0;
    data->equipped[0] = 0;
    if (!data->members) return;
    const Actor *actor = &data->roster[0];
    for (int i = 0; i < data->members; ++i)
        if (data->roster[i].key == data->gear_actor) actor = &data->roster[i];
    data->gear_actor = actor->key;
    int op = data->gear_slot;
    uint64_t active = ptr(host, actor->object + 0x78), equipped;
    if (!active) return;
    if (op == TouchWeapon) equipped = ptr(host, active + 0xb0);
    else if (op == TouchArmor) equipped = ptr(host, active + 0xb8);
    else if (op == TouchGroup) {
        unsigned char allowed = 0;
        if (!read_at(host, active + 0xa0, &allowed, 1) || !allowed) return;
        equipped = ptr(host, active + 0xc8);
    } else {
        List slots = list_at(host, ptr(host, active + 0xc0), 8);
        if (op - TouchTrinket1 >= slots.size) return;
        equipped = list_ptr(host, slots, op - TouchTrinket1);
    }
    localized(host, locale, equipped + 0x20, data->equipped, sizeof(data->equipped), "Empty");
    uint64_t inventory = manager(host, InventoryManager);
    List catalog = dictionary(host, ptr(host, inventory + 0x60), 4096);
    List owned = dictionary(host, ptr(host, ptr(host, inventory + 0x78) + 0x20), 4096);
    int offset = data->gear_page * TouchRows, found = 0;
    for (int i = 0; i < owned.size; ++i) {
        Entry record;
        uint64_t item;
        if (!read_at(host, owned.items + 0x20 + (size_t)i * sizeof(record), &record, sizeof(record)) ||
            record.hash < 0 || !between((int)record.value, 1, 100000) ||
            !lookup(host, catalog, record.key, &item) || !gear_type(host, item, op)) continue;
        if (found++ < offset) continue;
        if (data->choices.count == TouchRows) { data->gear_more = 1; break; }
        data->options[data->choices.count] = (GearOption){record.key, (uint32_t)i, item};
        Row *option = row(&data->choices);
        localized(host, locale, item + 0x20, option->left, sizeof(option->left), "Gear");
        if (item == equipped) copy_text(option->right, sizeof(option->right), "Equipped");
    }
}

static int touch_load(State *data, uint32_t offset, uint32_t *value) {
    return data->touch.load_u32 && data->touch.load_u32(data->touch.userdata, offset, value);
}

static void read_vitals(State *data, uint64_t lineup) {
    uint32_t generation, after, hp[VitalActors], mp[VitalActors];
    uint64_t sampled_lineup, actors[VitalActors];
    EdenDsmodHostExtensions *touch = &data->touch;
    if (!lineup || !data->members || !touch->load_u64 ||
        !touch_load(data, TOUCH_FIELD(vitals_generation), &generation) || !generation || (generation & 1) ||
        !touch->load_u64(touch->userdata, TOUCH_FIELD(vitals_lineup), &sampled_lineup) || sampled_lineup != lineup)
        return;
    for (int i = 0; i < VitalActors; ++i) {
        uint32_t offset = TOUCH_FIELD(vitals) + (uint32_t)i * sizeof(((TouchMailbox *)0)->vitals[0]);
        if (!touch->load_u64(touch->userdata, offset, &actors[i]) ||
            !touch_load(data, offset + 8, &hp[i]) || !touch_load(data, offset + 12, &mp[i])) return;
    }
    if (!touch_load(data, TOUCH_FIELD(vitals_generation), &after) || after != generation) return;
    for (int i = 0; i < data->members; ++i) {
        Actor *actor = &data->roster[i];
        for (int j = 0; j < VitalActors; ++j) {
            if (actor->object != actors[j]) continue;
            if (hp[j] > 0 && hp[j] <= 9999 && hp[j] >= (uint32_t)actor->hp) actor->maximum = (int)hp[j];
            if (mp[j] > 0 && mp[j] <= 9999 && mp[j] >= (uint32_t)actor->mp) actor->maximum_mp = (int)mp[j];
            break;
        }
    }
}

static const char *enemy_portrait(uint64_t atlas, uint64_t palette) {
    if (!atlas) return 0;
    size_t low = 0, high = sizeof(enemy_portraits) / sizeof(*enemy_portraits);
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        const EnemyPortrait *entry = &enemy_portraits[mid];
        if (entry->atlas < atlas) low = mid + 1;
        else high = mid;
    }
    const char *fallback = 0;
    for (size_t i = low; i < sizeof(enemy_portraits) / sizeof(*enemy_portraits) &&
         enemy_portraits[i].atlas == atlas; ++i) {
        const EnemyPortrait *entry = &enemy_portraits[i];
        if (entry->palette == palette) return entry->source;
        if (!entry->palette) fallback = entry->source;
    }
    return fallback;
}

static void read_enemy_snapshot(State *data, uint64_t encounter) {
    uint32_t generation, after, maximum[EnemyMax];
    uint64_t battle, ids[EnemyMax], atlas[EnemyMax], palette[EnemyMax];
    EdenDsmodHostExtensions *touch = &data->touch;
    if (!encounter || !data->foes || !touch->load_u64 ||
        !touch_load(data, TOUCH_FIELD(battle_generation), &generation) || !generation || (generation & 1) ||
        !touch->load_u64(touch->userdata, TOUCH_FIELD(battle_encounter), &battle) || battle != encounter)
        return;
    for (int i = 0; i < EnemyMax; ++i) {
        uint32_t offset = TOUCH_FIELD(enemies) + (uint32_t)i * sizeof(((TouchMailbox *)0)->enemies[0]);
        uint32_t appearance = TOUCH_FIELD(appearance) + (uint32_t)i * sizeof(((TouchMailbox *)0)->appearance[0]);
        if (!touch->load_u64(touch->userdata, offset, &ids[i]) ||
            !touch_load(data, offset + 8, &maximum[i]) ||
            !touch->load_u64(touch->userdata, appearance, &atlas[i]) ||
            !touch->load_u64(touch->userdata, appearance + 8, &palette[i])) return;
    }
    if (!touch_load(data, TOUCH_FIELD(battle_generation), &after) || after != generation) return;
    for (int i = 0; i < data->foes; ++i) {
        Enemy *enemy = &data->enemies[i];
        for (int j = 0; j < EnemyMax; ++j) {
            if (enemy->target != ids[j]) continue;
            if (maximum[j] <= 999999 && maximum[j] > 0 && maximum[j] >= (uint32_t)enemy->hp)
                enemy->maximum = (int)maximum[j];
            uint64_t portrait_atlas = enemy->portrait ? enemy->portrait_atlas : atlas[j];
            const char *portrait = enemy_portrait(portrait_atlas, palette[j]);
            if (portrait) enemy->portrait = portrait;
            break;
        }
    }
}

static const char *lock_name(unsigned type) {
    switch (type) {
    case 1: return "Any";
    case 2: return "Sword";
    case 4: return "Sun";
    case 8: return "Moon";
    case 16: return "Ecl";
    case 32: return "Pois";
    case 64: return "Arc";
    case 128: return "Stun";
    case 256: return "Blunt";
    case 512: return "Bonk";
    case 1024: return "Flame";
    case 2048: return "Laser";
    case 4096: case 7420: return "Magic";
    case 7680: return "Circ";
    default: return "?";
    }
}

static int lock_matches(const State *data, unsigned type) {
    if (!type || !data->move_type_count) return 0;
    for (int i = 0; i < data->move_type_count; ++i)
        if (type == data->move_types[i]) return 1;
    return 0;
}

static const char *display_lock(unsigned type) {
    const char *name = lock_name(type);
    return name[0] == '?' ? "Hidden" : name;
}

static void format_multiplier(char out[16], float multiplier) {
    int milli = (int)(multiplier * 1000 + 0.5f);
    decimal(out, milli / 1000);
    size_t len = 0;
    while (out[len]) ++len;
    int fraction = milli % 1000;
    if (fraction) {
        out[len++] = '.';
        for (int divisor = 100; divisor > 0 && fraction; divisor /= 10) {
            out[len++] = (char)('0' + fraction / divisor);
            fraction %= divisor;
        }
    }
    out[len++] = 'x';
    out[len] = 0;
}

static int modifier_class(float amount) {
    if (amount == 0) return 3;
    if (amount < 0.9995f) return 2;
    return amount > 1.0005f ? 1 : 0;
}

/* The game averages explicit entries for the supplied types. Missing entries do
   not contribute 1.0 to that average. If none match, the result defaults to 1.0. */
static int listed_type_multiplier(const State *data, const Enemy *enemy, float *result) {
    if (!enemy->affinity_ready || !data->battle_move[0] || !data->move_type_count) return 0;
    int count = 0;
    float total = 0;
    for (int i = 0; i < data->move_type_count; ++i) {
        int index = affinity_index(data->move_types[i]);
        if (index < 0) return 0;
        if (enemy->affinity_mask & (1u << index)) {
            total += enemy->multipliers[index];
            ++count;
        }
    }
    *result = count ? total / count : 1.0f;
    return 1;
}

static int publish_affinity_rows(const State *data, const EdenDsmodHostApi *host, const char *group,
                                 unsigned mask, const float *multipliers) {
    int row = 0;
    for (int kind = 1; kind <= 3; ++kind) {
        for (int i = 0; i < AffinityTypes; ++i) {
            if (!(mask & (1u << i)) || modifier_class(multipliers[i]) != kind) continue;
            char factor[16];
            format_multiplier(factor, multipliers[i]);
            slot_int(host, group, row, "show", 1);
            slot_int(host, group, row, "weak", kind == 1);
            slot_int(host, group, row, "resist", kind == 2);
            slot_int(host, group, row, "immune", kind == 3);
            if (data) slot_int(host, group, row, "match", lock_matches(data, affinity_types[i].id));
            slot_text(host, group, row, "type", affinity_types[i].name);
            slot_text(host, group, row, "factor", factor);
            ++row;
        }
    }
    return row;
}

static void publish_affinities(const State *data, const EdenDsmodHostApi *host, const Enemy *enemy) {
    pub_int(host, "affinity.unavailable", !enemy->affinity_ready);
    if (!enemy->affinity_ready) return;
    int row = publish_affinity_rows(data, host, "affinity", enemy->affinity_mask, enemy->multipliers);
    pub_int(host, "affinity.neutral", row == 0);
    float modifier;
    if (listed_type_multiplier(data, enemy, &modifier)) {
        char factor[16];
        format_multiplier(factor, modifier);
        pub_int(host, "affinity.move_show", 1);
        pub_text(host, "affinity.move_factor", factor);
    }
}

static int bestiary_in_battle(const State *data, const BestiaryEntry *entry) {
    return data->combat && entry->last_battle == data->battle_serial;
}

static int bestiary_visible(const State *data, const BestiaryEntry *entry) {
    if (data->book_filter == BookBattle) return bestiary_in_battle(data, entry);
    if (data->book_filter == BookFavorites) return entry->favorite;
    return 1;
}

static int bestiary_order(const State *data, uint16_t *visible) {
    int count = 0;
    for (int i = 0; i < data->bestiary_count; ++i) {
        int index = data->book_az ? data->bestiary_az[i] : i;
        if (bestiary_visible(data, &data->bestiary[index])) visible[count++] = (uint16_t)index;
    }
    return count;
}

/* A tap belongs to the encounter that published it, even if a later fight reuses the pointer. */
static uint64_t enemy_tap_id(const State *data, const Enemy *enemy) {
    return ((uint64_t)(data->battle_serial & 0x7fff) << 48) | enemy->target;
}

static const Enemy *find_enemy_tap(const State *data, int64_t argument) {
    if (!data->combat || argument <= 0) return 0;
    for (int i = 0; i < data->foes; ++i)
        if ((uint64_t)argument == enemy_tap_id(data, &data->enemies[i])) return &data->enemies[i];
    return 0;
}

static int bestiary_living(const State *data, int entry_id) {
    int alive = 0;
    for (int i = 0; i < data->foes; ++i)
        alive += data->enemies[i].book_entry == entry_id && data->enemies[i].hp > 0;
    return alive;
}

static void publish_bestiary_live(const State *data, const EdenDsmodHostApi *host) {
    int row = 0;
    for (int i = 0; i < data->foes; ++i) {
        const Enemy *enemy = &data->enemies[i];
        if (enemy->book_entry != data->book_selection) continue;
        slot_int(host, "booklive", row, "show", 1);
        slot_int(host, "booklive", row, "id", (int64_t)enemy_tap_id(data, enemy));
        slot_int(host, "booklive", row, "index", enemy->index);
        slot_int(host, "booklive", row, "art_show", enemy->portrait != 0);
        slot_int(host, "booklive", row, "no_art", !enemy->portrait);
        slot_int(host, "booklive", row, "target", enemy->hp > 0 && enemy->target == data->main_target);
        slot_int(host, "booklive", row, "shield", enemy->shield_count > 0);
        slot_int(host, "booklive", row, "turn_show", enemy->hp > 0 && enemy->turns > 0);
        slot_int(host, "booklive", row, "turns", enemy->turns);
        slot_int(host, "booklive", row, "ready", enemy->hp > 0 && enemy->turns == 0);
        slot_int(host, "booklive", row, "defeated", enemy->hp == 0);
        slot_int(host, "booklive", row, "hp", enemy->hp);
        slot_int(host, "booklive", row, "max", enemy->maximum);
        slot_int(host, "booklive", row, "max_show", enemy->maximum > 0);
        slot_int(host, "booklive", row, "raw_show", enemy->maximum == 0);
        if (enemy->portrait) slot_text(host, "booklive", row, "art", enemy->portrait);
        ++row;
    }
    pub_int(host, "book.live_empty", row == 0);
}

static void publish_bestiary(State *data, const EdenDsmodHostApi *host) {
    if (data->tab != BestiaryTab) return;
    uint16_t visible[BestiaryCapacity];
    int count = bestiary_order(data, visible);
    int pages = (count + BestiaryRows - 1) / BestiaryRows;
    if (data->book_page >= pages) data->book_page = pages ? pages - 1 : 0;
    int start = data->book_page * BestiaryRows, end = start + BestiaryRows;
    if (end > count) end = count;
    int selection_visible = 0;
    for (int i = start; i < end; ++i) selection_visible |= visible[i] + 1 == data->book_selection;
    if (!selection_visible) {
        data->book_selection = count ? visible[start] + 1 : 0;
        data->book_view_live = 0;
    }

    pub_int(host, "book.count", data->bestiary_count);
    pub_int(host, "book.ready", count != 0);
    pub_int(host, "book.no_discoveries", data->book_filter == BookAll && !count);
    pub_int(host, "book.no_battle", data->book_filter == BookBattle && !count);
    pub_int(host, "book.no_favorites", data->book_filter == BookFavorites && !count);
    pub_int(host, "book.all", data->book_filter == BookAll);
    pub_int(host, "book.battle", data->book_filter == BookBattle);
    pub_int(host, "book.favorites", data->book_filter == BookFavorites);
    pub_int(host, "book.az", data->book_az);
    pub_int(host, "book.discovery", !data->book_az);
    pub_int(host, "book.page", data->book_page + 1);
    pub_int(host, "book.pages", pages);
    pub_int(host, "book.prev", data->book_page > 0);
    pub_int(host, "book.next", data->book_page + 1 < pages);
    for (int i = start; i < end; ++i) {
        int slot = i - start, index = visible[i];
        const BestiaryEntry *entry = &data->bestiary[index];
        slot_int(host, "bookrow", slot, "show", 1);
        slot_int(host, "bookrow", slot, "id", index + 1);
        slot_int(host, "bookrow", slot, "pick", index + 1 == data->book_selection);
        slot_int(host, "bookrow", slot, "art_show", entry->portrait != 0);
        slot_int(host, "bookrow", slot, "no_art", !entry->portrait);
        slot_int(host, "bookrow", slot, "favorite", entry->favorite);
        int active = bestiary_in_battle(data, entry);
        slot_int(host, "bookrow", slot, "active", active);
        if (active) slot_int(host, "bookrow", slot, "living", bestiary_living(data, index + 1));
        if (entry->portrait) slot_text(host, "bookrow", slot, "art", entry->portrait);
        slot_text(host, "bookrow", slot, "name", entry->name);
    }
    if (!data->book_selection) return;
    const BestiaryEntry *entry = &data->bestiary[data->book_selection - 1];
    pub_int(host, "book.id", data->book_selection);
    pub_text(host, "book.name", entry->name);
    pub_text(host, "book.area", entry->area);
    pub_int(host, "book.area_show", entry->area[0] != 0);
    pub_int(host, "book.art_show", entry->portrait != 0);
    pub_int(host, "book.no_art", !entry->portrait);
    if (entry->portrait) pub_text(host, "book.art", entry->portrait);
    pub_int(host, "book.battles", entry->battles);
    pub_int(host, "book.favorite", entry->favorite);
    pub_int(host, "book.can_favorite", !entry->favorite);
    pub_int(host, "book.hp_low", entry->hp_low);
    pub_int(host, "book.hp_high", entry->hp_high);
    pub_int(host, "book.hp_single", entry->hp_low && entry->hp_low == entry->hp_high);
    pub_int(host, "book.hp_range", entry->hp_low && entry->hp_low != entry->hp_high);
    pub_int(host, "book.hp_unknown", !entry->hp_low);
    int active = bestiary_in_battle(data, entry);
    if (!active) data->book_view_live = 0;
    pub_int(host, "book.live_show", active);
    pub_int(host, "book.live", active ? bestiary_living(data, data->book_selection) : 0);
    pub_int(host, "book.profile", !data->book_view_live);
    pub_int(host, "book.open_live", active && !data->book_view_live);
    pub_int(host, "book.open_profile", data->book_view_live);
    if (data->book_view_live) {
        publish_bestiary_live(data, host);
        return;
    }
    pub_int(host, "book.affinity_unknown", !entry->affinity_ready);
    int affinities = entry->affinity_ready ?
        publish_affinity_rows(0, host, "booktype", entry->affinity_mask, entry->multipliers) : 0;
    pub_int(host, "book.affinity_neutral", entry->affinity_ready && !affinities);
}

static void publish_affinity_summary(const State *data, const EdenDsmodHostApi *host,
                                     const Enemy *enemy, int slot) {
    float modifier;
    int match_show = enemy->hp > 0 && listed_type_multiplier(data, enemy, &modifier);
    slot_int(host, "foe", slot, "short_name", match_show);
    slot_int(host, "foe", slot, "wide_name", !match_show);
    if (match_show) {
        char factor[16];
        format_multiplier(factor, modifier);
        int kind = modifier_class(modifier);
        slot_text(host, "foe", slot, "factor", factor);
        slot_int(host, "foe", slot, "factor_weak", kind == 1);
        slot_int(host, "foe", slot, "factor_resist", kind >= 2);
        slot_int(host, "foe", slot, "factor_neutral", kind == 0);
    }
    if (!enemy->affinity_ready || enemy->locks || !enemy->hp) return;
    int weak = -1, resist = -1;
    for (int i = 0; i < AffinityTypes; ++i) {
        if (!(enemy->affinity_mask & (1u << i))) continue;
        int kind = modifier_class(enemy->multipliers[i]);
        if (kind == 1 && (weak < 0 || enemy->multipliers[i] > enemy->multipliers[weak])) weak = i;
        if (kind >= 2 && (resist < 0 || enemy->multipliers[i] < enemy->multipliers[resist])) resist = i;
    }
    if (weak >= 0) {
        slot_int(host, "foe", slot, "weak_show", 1);
        slot_text(host, "foe", slot, "weakness", affinity_types[weak].name);
    }
    if (resist >= 0) {
        int immune = enemy->multipliers[resist] == 0;
        slot_int(host, "foe", slot, "resist_show", !immune);
        slot_int(host, "foe", slot, "immune_show", immune);
        slot_text(host, "foe", slot, "resistance", affinity_types[resist].name);
    }
}

static void publish_inspector(const State *data, const EdenDsmodHostApi *host, const Enemy *enemy) {
    pub_int(host, "battle.inspect", 1);
    pub_int(host, "inspect.book_show", enemy->book_entry > 0);
    pub_int(host, "inspect.book_id", enemy->book_entry);
    pub_int(host, "inspect.art_show", enemy->portrait != 0);
    pub_int(host, "inspect.no_art", enemy->portrait == 0);
    pub_int(host, "inspect.index", enemy->index);
    if (enemy->portrait) pub_text(host, "inspect.art", enemy->portrait);
    pub_text(host, "inspect.name", enemy->name);
    pub_int(host, "inspect.hp", enemy->hp);
    pub_int(host, "inspect.maximum", enemy->maximum);
    pub_int(host, "inspect.max_show", enemy->maximum > 0);
    pub_int(host, "inspect.raw_show", enemy->maximum == 0);
    pub_int(host, "inspect.percent", enemy->maximum > 0 ?
            (enemy->hp * 100 + enemy->maximum - 1) / enemy->maximum : 0);
    pub_int(host, "inspect.turns", enemy->turns);
    pub_int(host, "inspect.turns_show", enemy->turns > 0);
    pub_int(host, "inspect.cast_ready", enemy->turns == 0);
    pub_int(host, "inspect.defeated", enemy->hp == 0);
    pub_int(host, "inspect.details", data->inspect_details == InspectCastHP);
    pub_int(host, "inspect.shields", data->inspect_details == InspectShields);
    pub_int(host, "inspect.affinities", data->inspect_details == InspectAffinities);
    if (data->inspect_details == InspectAffinities) {
        publish_affinities(data, host, enemy);
        return;
    }
    if (data->inspect_details == InspectShields) {
        pub_int(host, "shield.unavailable", enemy->hp > 0 && !enemy->shields_read);
        pub_int(host, "shield.empty", enemy->shields_read && !enemy->shield_count);
        for (int i = 0; i < enemy->shield_count; ++i) {
            const Shield *shield = &enemy->shields[i];
            slot_int(host, "shield", i, "show", 1);
            slot_int(host, "shield", i, "hp", shield->uses_hp);
            slot_int(host, "shield", i, "hits", !shield->uses_hp);
            slot_int(host, "shield", i, "remaining", shield->remaining);
            slot_text(host, "shield", i, "name", shield->name);
        }
        return;
    }
    pub_int(host, "inspect.lock_count", enemy->locks);
    pub_int(host, "inspect.lock_initial", enemy->initial_locks);
    pub_int(host, "inspect.lock_show", enemy->initial_locks > 0);
    pub_int(host, "inspect.more", enemy->locks - InspectLocks);
    pub_int(host, "inspect.more_show", enemy->locks > InspectLocks);
    int count = enemy->locks < InspectLocks ? enemy->locks : InspectLocks, matches = 0;
    for (int i = 0; i < count; ++i) {
        unsigned type = enemy->lock_type[i];
        int match = lock_matches(data, type);
        matches += match;
        slot_int(host, "inspectlock", i, "show", 1);
        slot_int(host, "inspectlock", i, "match", match);
        slot_text(host, "inspectlock", i, "name", display_lock(type));
    }
    pub_int(host, "inspect.match_show", count && data->move_type_count);
    pub_int(host, "inspect.matches", matches);
    for (int i = 0; i < HistoryRows; ++i) {
        int change = enemy->changes[i];
        if (!change) break;
        slot_int(host, "hpchange", i, "show", 1);
        slot_int(host, "hpchange", i, "loss", change < 0);
        slot_int(host, "hpchange", i, "gain", change > 0);
        slot_int(host, "hpchange", i, "delta", change);
        slot_int(host, "hpchange", i, "after", enemy->change_hp[i]);
    }
    pub_int(host, "inspect.history_empty", enemy->changes[0] == 0);
}

static int threat_countdown(const Enemy *enemy) {
    return enemy->turns < 0 ? 100 : enemy->turns;
}

static void publish_threats(const State *data, const EdenDsmodHostApi *host) {
    const Enemy *order[EnemyMax];
    int count = 0, ready = 0;
    for (int i = 0; i < data->foes; ++i) {
        const Enemy *enemy = &data->enemies[i];
        if (!enemy->hp) continue;
        ready += enemy->turns == 0;
        int position = count++;
        while (position) {
            const Enemy *prior = order[position - 1];
            if (data->sort_hp && prior->hp != enemy->hp) {
                if (prior->hp < enemy->hp) break;
            } else if (threat_countdown(prior) <= threat_countdown(enemy)) break;
            order[position] = order[position - 1];
            --position;
        }
        order[position] = enemy;
    }
    pub_int(host, "threat.by_hp", data->sort_hp);
    pub_int(host, "threat.by_turn", !data->sort_hp);
    pub_int(host, "threat.ready_count", ready);
    pub_int(host, "threat.ready_show", count > 0);
    pub_int(host, "threat.empty", count == 0);
    pub_int(host, "threat.move_show", data->battle_move[0] != 0);
    pub_int(host, "threat.move_art_show", data->battle_move[0] && data->battle_move_art);
    for (int i = 0; i < count; ++i) {
        const Enemy *enemy = order[i];
        int known = enemy->locks < InspectLocks ? enemy->locks : InspectLocks, matches = 0;
        for (int j = 0; j < known; ++j) matches += lock_matches(data, enemy->lock_type[j]);
        slot_int(host, "threat", i, "show", 1);
        slot_int(host, "threat", i, "id", (int64_t)enemy_tap_id(data, enemy));
        slot_int(host, "threat", i, "index", enemy->index);
        slot_int(host, "threat", i, "target", data->main_target == enemy->target);
        slot_int(host, "threat", i, "ready", enemy->turns == 0);
        slot_int(host, "threat", i, "turns_show", enemy->turns > 0);
        slot_int(host, "threat", i, "turns_unknown", enemy->turns < 0);
        slot_int(host, "threat", i, "turns", enemy->turns);
        slot_int(host, "threat", i, "locks_show", enemy->locks > 0);
        slot_int(host, "threat", i, "locks", enemy->locks);
        slot_int(host, "threat", i, "matches_show", enemy->locks > 0 && data->move_type_count > 0);
        slot_int(host, "threat", i, "matches", matches);
        slot_int(host, "threat", i, "shield", enemy->shield_count > 0);
        slot_int(host, "threat", i, "art_show", enemy->portrait != 0);
        slot_int(host, "threat", i, "no_art", !enemy->portrait);
        slot_int(host, "threat", i, "hp", enemy->hp);
        slot_int(host, "threat", i, "max", enemy->maximum);
        slot_int(host, "threat", i, "max_show", enemy->maximum > 0);
        slot_int(host, "threat", i, "raw_show", enemy->maximum == 0);
        slot_text(host, "threat", i, "name", enemy->name);
        if (enemy->portrait) slot_text(host, "threat", i, "art", enemy->portrait);
    }
}

static void publish_enemies(const State *data, const EdenDsmodHostApi *host) {
    int strip = data->combat && data->foes && data->tab != 0;
    pub_int(host, "battle.strip", strip);
    if (strip) {
        for (int i = 0; i < data->foes; ++i) {
            const Enemy *enemy = &data->enemies[i];
            slot_int(host, "enemy_strip", i, "show", 1);
            slot_int(host, "enemy_strip", i, "index", enemy->index);
            slot_int(host, "enemy_strip", i, "art_show", enemy->portrait != 0);
            slot_int(host, "enemy_strip", i, "no_art", enemy->portrait == 0);
            slot_int(host, "enemy_strip", i, "target", enemy->hp > 0 && enemy->target == data->main_target);
            slot_int(host, "enemy_strip", i, "hp_show", enemy->maximum > 0);
            slot_int(host, "enemy_strip", i, "hp", enemy->hp);
            slot_int(host, "enemy_strip", i, "max", enemy->maximum);
            slot_int(host, "enemy_strip", i, "id", (int64_t)enemy_tap_id(data, enemy));
            if (enemy->portrait) slot_text(host, "enemy_strip", i, "art", enemy->portrait);
        }
    }
    pub_int(host, "battle.move_show", data->combat && data->battle_move[0] != 0);
    pub_int(host, "battle.move_art_show", data->combat && data->battle_move[0] && data->battle_move_art);
    if (data->battle_move_art) pub_text(host, "battle.move_art", data->battle_move_art);
    pub_text(host, "battle.move", data->battle_move);
    int combo_cost = data->battle_move[0] && between(data->battle_move_combo, 1, 30);
    pub_int(host, "battle.move_combo_show", combo_cost);
    pub_int(host, "battle.move_mp_show", data->battle_move[0] && !combo_cost &&
            between(data->battle_move_mp, 1, 100));
    pub_int(host, "battle.move_combo", data->battle_move_combo);
    pub_int(host, "battle.move_mp", data->battle_move_mp);
    int log_show = data->combat && data->battle_view == BattleLog;
    int threats_show = data->combat && data->battle_view == BattleThreats && !data->inspect_enemy;
    pub_int(host, "battle.log_button", data->combat);
    pub_int(host, "battle.threat_button", data->combat);
    pub_int(host, "battle.threats", threats_show);
    pub_int(host, "battle.log", log_show);
    pub_int(host, "battle.log_empty", log_show && !data->log_count);
    if (log_show) {
        pub_int(host, "battle.inspect", 0);
        for (int i = 0; i < data->log_count; ++i) {
            const BattleLogEntry *entry = &data->battle_log[(data->log_start + i) % BattleLogRows];
            slot_int(host, "blog", i, "show", 1);
            slot_int(host, "blog", i, "index", entry->index);
            slot_int(host, "blog", i, "gain", entry->delta > 0);
            slot_int(host, "blog", i, "loss", entry->delta < 0);
            slot_int(host, "blog", i, "delta", entry->delta);
            slot_int(host, "blog", i, "hp", entry->hp);
            slot_text(host, "blog", i, "name", entry->name);
        }
        return;
    }
    if (threats_show) {
        pub_int(host, "battle.inspect", 0);
        publish_threats(data, host);
        return;
    }
    for (int i = 0; i < data->foes; ++i) {
        if (data->enemies[i].target == data->inspect_enemy) {
            publish_inspector(data, host, &data->enemies[i]);
            pub_int(host, "inspect.prev", i > 0);
            pub_int(host, "inspect.next", i + 1 < data->foes);
            pub_int(host, "battle.inspect_hint", 0);
            return;
        }
    }
    pub_int(host, "battle.inspect", 0);
    pub_int(host, "battle.inspect_hint", data->combat && data->foes > 0 &&
            !data->battle_move[0] && !data->main_target);
    pub_int(host, "battle.target_hint", data->combat && data->main_target && !data->battle_move[0]);
    int alive = 0;
    for (int i = 0; i < data->foes; ++i) {
        const Enemy *enemy = &data->enemies[i];
        alive += enemy->hp > 0;
        slot_int(host, "foe", i, "show", 1);
        slot_int(host, "foe", i, "hp", enemy->hp);
        slot_int(host, "foe", i, "maximum", enemy->maximum);
        slot_int(host, "foe", i, "max_show", enemy->maximum > 0);
        slot_int(host, "foe", i, "raw_show", enemy->maximum == 0);
        slot_int(host, "foe", i, "index", enemy->index);
        slot_int(host, "foe", i, "art_show", enemy->portrait != 0);
        slot_int(host, "foe", i, "shield_show", enemy->shield_count > 0);
        if (enemy->portrait) slot_text(host, "foe", i, "art", enemy->portrait);
        slot_int(host, "foe", i, "turn_show", enemy->turns > 0);
        slot_int(host, "foe", i, "ready", enemy->turns == 0);
        slot_int(host, "foe", i, "defeated", enemy->hp == 0);
        int primary = enemy->hp > 0 && data->main_target == enemy->target, affected = 0;
        for (int j = 0; j < data->splash_count; ++j)
            affected |= data->splash_targets[j] == enemy->target;
        slot_int(host, "foe", i, "target", primary);
        slot_int(host, "foe", i, "affected", enemy->hp > 0 && !primary && affected);
        slot_int(host, "foe", i, "turns", enemy->turns);
        slot_int(host, "foe", i, "more_show", enemy->locks > VisibleLocks);
        slot_int(host, "foe", i, "more", enemy->locks - VisibleLocks);
        slot_text(host, "foe", i, "name", enemy->name);
        publish_affinity_summary(data, host, enemy, i);
        int badges = enemy->locks < VisibleLocks ? enemy->locks : VisibleLocks;
        for (int j = 0; j < badges; ++j) {
            int slot = i * VisibleLocks + j;
            unsigned type = enemy->lock_type[j];
            slot_int(host, "lock", slot, "show", 1);
            slot_int(host, "lock", slot, "match", lock_matches(data, type));
            slot_text(host, "lock", slot, "name", display_lock(type));
        }
    }
    pub_int(host, "battle.alive_show", data->foes > 0 && !data->battle_move[0]);
    pub_int(host, "battle.alive", alive);
}

static int send_touch(State *data, unsigned operation, uint64_t character, uint64_t item, uint32_t index) {
    EdenDsmodHostExtensions *touch = &data->touch;
    if (!data->touch_ready || data->touch_pending || (!character && operation != TouchRelic) ||
        !item || !touch->store_u32 ||
        !touch->store_u64) return 0;
    uint32_t request = data->touch_request + 1;
    if (!request) request = 1;
    void *user = touch->userdata;
    if (!touch->store_u64(user, TOUCH_FIELD(scene), data->touch_scene) ||
        !touch->store_u64(user, TOUCH_FIELD(lineup), data->touch_lineup) ||
        !touch->store_u64(user, TOUCH_FIELD(character), character) ||
        !touch->store_u64(user, TOUCH_FIELD(item), item) ||
        !touch->store_u64(user, TOUCH_FIELD(equipped_item), operation == TouchRelic ?
                         (uint64_t)data->selected_item.enabled : data->preview_equipped) ||
        !touch->store_u32(user, TOUCH_FIELD(inventory_index), index) ||
        !touch->store_u32(user, TOUCH_FIELD(visible_frame), data->touch_frame) ||
        !touch->store_u32(user, TOUCH_FIELD(operation), operation) ||
        !touch->store_u32(user, TOUCH_FIELD(request), request)) return 0;
    data->touch_request = request;
    data->touch_status = 0;
    data->pending_operation = operation;
    data->touch_pending = 1;
    data->touch_deadline = 0;
    return 1;
}

static void configure_touch(void *memory, const EdenDsmodHostExtensions *host) {
    State *data = memory;
    if (host && host->mailbox_size >= TouchMailboxSize) data->touch = *host;
}

static void clear_preview(State *data) {
    data->preview.id = 0;
    data->preview_equipped = 0;
    data->preview_flags = 0;
    data->preview_complete = 0;
    data->preview_description[0] = 0;
}

static int receive_preview(State *data) {
    EdenDsmodHostExtensions *touch = &data->touch;
    uint32_t flags, number_value;
    if (!data->preview.id || !touch->load_u64 ||
        !touch->load_u64(touch->userdata, TOUCH_FIELD(equipped_item), &data->preview_equipped) ||
        !touch_load(data, TOUCH_FIELD(gear_flags), &flags)) return 0;
    const uint32_t stats[] = {TOUCH_FIELD(gear_current), TOUCH_FIELD(gear_old), TOUCH_FIELD(gear_new)};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < GearStats; ++i) {
            if (!touch_load(data, stats[j] + (uint32_t)i * 4, &number_value)) return 0;
            if (!between((int32_t)number_value, -99999, 99999)) return 0;
            data->preview_values[j][i] = (int32_t)number_value;
        }
    char text[GearDescription + 1];
    size_t length = 0;
    int markup = 0, done = 0;
    for (unsigned i = 0; i < GearDescription / 2 && !done; ++i) {
        if (!touch_load(data, TOUCH_FIELD(gear_description) + i * 4, &number_value)) return 0;
        for (unsigned shift = 0; shift < 32; shift += 16) {
            unsigned ch = (number_value >> shift) & 0xffff;
            if (!ch) { done = 1; break; }
            if (ch == '<') markup = 1;
            else if (ch == '>') markup = 0;
            else if (!markup && ch < 127) text[length++] = ch < 32 ? ' ' : (char)ch;
        }
    }
    text[length] = 0;
    if (length) copy_text(data->preview_description, sizeof(data->preview_description), text);
    data->preview_flags = flags;
    data->preview_complete = 1;
    return 1;
}

static void publish_gear_preview(State *data, const EdenDsmodHostApi *host, uint64_t locale) {
    if (!data->preview.id || data->tab != 1) return;
    pub_int(host, "gear.preview", 1);
    pub_int(host, "gear.compared", data->preview_complete);
    pub_int(host, "gear.back", !data->touch_pending);
    pub_int(host, "gear.confirm", data->preview_complete && data->touch_ready && !data->touch_pending &&
            (data->preview_flags & GearCanEquip));
    pub_int(host, "gear.special", data->preview_complete && (data->preview_flags & GearSpecialEffects));
    pub_text(host, "gear.item", data->preview_name);
    if (!data->preview_description[0] && data->preview.definition)
        localized(host, locale, data->preview.definition + 0x30, data->preview_description,
                  sizeof(data->preview_description), "");
    pub_int(host, "gear.desc_show", data->preview_description[0] != 0);
    pub_text(host, "gear.description", data->preview_description);
    for (int i = 0; i < data->members; ++i) {
        if (data->roster[i].key != data->gear_actor) continue;
        char src[64];
        portrait_src(src, sizeof(src), data->roster[i].portrait);
        pub_text(host, "gear.character", data->roster[i].name);
        pub_text(host, "gear.portrait", src);
        pub_int(host, "gear.portrait_show", src[0] != 0);
        break;
    }
    if (!data->preview_complete) return;
    for (int i = 0; i < GearStats; ++i) {
        int old = data->preview_values[1][i], next = data->preview_values[2][i];
        int delta = next - old;
        slot_int(host, "stat", i, "current", data->preview_values[0][i]);
        slot_int(host, "stat", i, "old", old);
        slot_int(host, "stat", i, "new", next);
        slot_int(host, "stat", i, "delta", delta);
        slot_int(host, "stat", i, "plus", delta > 0);
        slot_int(host, "stat", i, "minus", delta < 0);
        slot_int(host, "stat", i, "equal", delta == 0);
    }
}

static int inventory_action(State *data, const char *action, int64_t argument) {
    if (data->touch_pending) return 0;
    if (text_equal(action, "inventory_page")) {
        if (argument == -1 && data->inventory_page) --data->inventory_page;
        else if (argument == 1 && data->inventory_more) ++data->inventory_page;
        else return 0;
        clear_inventory_selection(data);
    } else if (data->tab == 3 && text_equal(action, "inventory_filter")) {
        data->food_only = argument == 1;
        data->inventory_page = 0;
        clear_inventory_selection(data);
    } else if (text_equal(action, "inventory_select") && !data->inventory_dirty &&
               argument >= 0 && argument < data->inventory.count) {
        clear_inventory_selection(data);
        data->selected_item = data->inventory_options[argument];
        copy_text(data->inventory_name, sizeof(data->inventory_name), data->inventory.rows[argument].left);
        data->inventory_description[0] = 0;
    } else if (data->tab == 3 && text_equal(action, "inventory_target") &&
               data->selected_item.id && data->selected_item.food && !data->selected_item.all &&
               data->touch_ready && argument >= 0 && argument < data->members) {
        data->inventory_target = data->roster[argument].key;
    } else if (text_equal(action, "inventory_apply") && !data->inventory_dirty && data->selected_item.id) {
        const InventoryOption *item = &data->selected_item;
        if (data->tab == 4) return send_touch(data, TouchRelic, 0, item->id, item->entry);
        if (!item->food || !data->members) return 0;
        uint64_t target = item->all ? data->roster[0].key : data->inventory_target;
        return send_touch(data, TouchSnack, target, item->id, item->entry);
    } else return 0;
    data->inventory_dirty = 1;
    data->touch_status = 0;
    return 1;
}

static void publish_inventory(State *data, const EdenDsmodHostApi *host) {
    int show = data->selected_item.id != 0;
    int food = show && data->tab == 3 && data->selected_item.food;
    int relic = show && data->tab == 4;
    int ready = data->touch_ready && !data->touch_pending && !data->inventory_dirty;
    const char *target = "";
    for (int i = 0; i < data->members; ++i) {
        int selected = data->roster[i].key == data->inventory_target;
        if (selected) target = data->roster[i].name;
        slot_int(host, "party", i, "food_target", food && !data->selected_item.all && ready);
        slot_int(host, "party", i, "food_pick", food && selected && !data->selected_item.all);
    }
    pub_int(host, "inventory.ready", data->inventory.count);
    pub_int(host, "inventory.all_items", !data->food_only);
    pub_int(host, "inventory.food_only", data->food_only);
    pub_int(host, "inventory.previous", data->inventory_page > 0 && !data->touch_pending);
    pub_int(host, "inventory.next", data->inventory_more && !data->touch_pending);
    pub_int(host, "inventory.selected", show);
    pub_int(host, "inventory.quantity", show ? data->selected_item.quantity : 0);
    pub_int(host, "inventory.use", food && ready && (data->selected_item.all || target[0]));
    pub_int(host, "inventory.enable", relic && ready && !data->selected_item.enabled);
    pub_int(host, "inventory.disable", relic && ready && data->selected_item.enabled);
    pub_text(host, "inventory.name", data->inventory_name);
    pub_text(host, "inventory.description", data->inventory_description);
    pub_int(host, "inventory.art_show", show && data->selected_item.art);
    if (show && data->selected_item.art) pub_text(host, "inventory.art", data->selected_item.art);
    pub_text(host, "inventory.target", food ? data->selected_item.all ? "Whole party" :
             target[0] ? target : "Tap a party member" : "");
    publish_page(host, "inventory", &data->inventory);
    for (int i = 0; i < data->inventory.count; ++i) {
        const char *art = data->inventory_options[i].art;
        slot_int(host, "inventory", i, "art_show", art != 0);
        if (art) slot_text(host, "inventory", i, "art", art);
        slot_int(host, "inventory", i, "tap", !data->touch_pending && !data->inventory_dirty);
        slot_int(host, "inventory", i, "pick", data->inventory_options[i].id == data->selected_item.id);
    }
}

static EdenDsmodBool inspect_from_strip_or_book(State *data, int64_t argument, int required_entry) {
    const Enemy *enemy = find_enemy_tap(data, argument);
    if (!enemy || (required_entry && enemy->book_entry != required_entry)) return 0;
    data->requested_tab = 0;
    data->inspect_enemy = enemy->target;
    data->inspect_details = InspectAffinities;
    data->battle_view = BattleEnemies;
    return 1;
}

static EdenDsmodBool open_bestiary_entry(State *data, int64_t argument) {
    if (argument <= 0 || argument > data->bestiary_count || !data->inspect_enemy) return 0;
    int found = 0;
    for (int i = 0; i < data->foes; ++i)
        found |= data->enemies[i].target == data->inspect_enemy && data->enemies[i].book_entry == argument;
    if (!found) return 0;
    data->book_filter = BookBattle;
    uint16_t visible[BestiaryCapacity];
    int count = bestiary_order(data, visible);
    for (int i = 0; i < count; ++i) {
        if (visible[i] + 1 != argument) continue;
        data->book_page = i / BestiaryRows;
        data->book_selection = (int)argument;
        data->book_view_live = 0;
        data->requested_tab = BestiaryTab;
        return 1;
    }
    return 0;
}

static EdenDsmodBool bestiary_touch(State *data, const char *action, int64_t argument) {
    if (text_equal(action, "book_inspect")) {
        if (!data->book_selection || !data->book_view_live) return 0;
        return inspect_from_strip_or_book(data, argument, data->book_selection);
    }
    if (text_equal(action, "book_mode") && (argument == 0 || argument == 1)) {
        if (!data->book_selection ||
            (argument && !bestiary_in_battle(data, &data->bestiary[data->book_selection - 1]))) return 0;
        data->book_view_live = (int)argument;
        return 1;
    }
    if (text_equal(action, "book_filter") && argument >= BookAll && argument <= BookFavorites) {
        if (data->book_filter == argument) return 1;
        data->book_filter = (int)argument;
    } else if (text_equal(action, "book_sort")) {
        data->book_az = !data->book_az;
    } else if (text_equal(action, "book_page") && (argument == -1 || argument == 1)) {
        uint16_t visible[BestiaryCapacity];
        int count = bestiary_order(data, visible), next = data->book_page + (int)argument;
        if (next < 0 || next * BestiaryRows >= count) return 0;
        data->book_page = next;
        data->book_selection = data->book_view_live = 0;
        return 1;
    } else if (argument > 0 && argument <= data->bestiary_count) {
        BestiaryEntry *entry = &data->bestiary[argument - 1];
        if (!bestiary_visible(data, entry)) return 0;
        if (text_equal(action, "book_select")) {
            if (data->book_selection != argument) data->book_view_live = 0;
            data->book_selection = (int)argument;
            return 1;
        }
        if (!text_equal(action, "book_favorite") || argument != data->book_selection) return 0;
        entry->favorite = !entry->favorite;
        return 1;
    } else return 0;
    data->book_page = data->book_selection = data->book_view_live = 0;
    return 1;
}

static EdenDsmodBool on_touch(void *memory, const char *action, int64_t argument) {
    State *data = memory;
    if (text_equal(action, "toggle_gold")) {
        if (!data->members || !data->gold_initialized || !between(data->gold, 0, 99999999)) return 0;
        data->show_net = !data->show_net;
        return 1;
    }
    if (text_equal(action, "recap_page")) {
        if (!data->show_recap || data->tab == BestiaryTab || !between(data->members, 1, 4) ||
            (argument != -1 && argument != 1)) return 0;
        int page = data->recap_offset + (int)argument;
        if (!between(page, 0, data->prior_count)) return 0;
        data->recap_offset = page;
        return 1;
    }
    if (text_equal(action, "toggle_recap")) {

        if (data->tab == BestiaryTab || !between(data->members, 1, 4) || !data->battle_serial) return 0;
        data->recap_offset = 0;
        data->show_recap = !data->show_recap;
        return 1;
    }
    if (text_equal(action, "companion_tab") && argument >= 0 && argument <= BestiaryTab) {
        data->requested_tab = (int)argument;
        return 1;
    }
    if (data->tab != 0 && text_equal(action, "strip_inspect")) return inspect_from_strip_or_book(data, argument, 0);
    if (data->tab == BestiaryTab) return bestiary_touch(data, action, argument);
    if (data->tab == 0 && data->combat) {
        if (text_equal(action, "battle_bestiary")) return open_bestiary_entry(data, argument);
        if (text_equal(action, "threat_sort")) {
            if (data->battle_view != BattleThreats || data->inspect_enemy ||
                (argument != 0 && argument != 1)) return 0;
            data->sort_hp = (int)argument;
            return 1;
        }
        if (text_equal(action, "threat_inspect") && data->battle_view == BattleThreats && !data->inspect_enemy) {
            const Enemy *enemy = find_enemy_tap(data, argument);
            if (!enemy || !enemy->hp) return 0;
            data->inspect_enemy = enemy->target;
            data->inspect_details = InspectCastHP;
            return 1;
        }
        if (text_equal(action, "battle_back")) {
            if (!data->inspect_enemy) data->battle_view = BattleEnemies;
            data->inspect_enemy = 0;
        }
        else if (text_equal(action, "battle_log")) {
            data->inspect_enemy = 0;
            data->battle_view = BattleLog;
        }
        else if (text_equal(action, "battle_threats")) {
            data->inspect_enemy = 0;
            data->battle_view = BattleThreats;
        }
        else if (text_equal(action, "battle_details") && data->inspect_enemy &&
                 argument >= InspectAffinities && argument <= InspectShields)
            data->inspect_details = (int)argument;
        else if (text_equal(action, "battle_page") && (argument == -1 || argument == 1) && data->inspect_enemy) {
            for (int i = 0; i < data->foes; ++i) {
                if (data->enemies[i].target == data->inspect_enemy && between(i + (int)argument, 0, data->foes - 1)) {
                    data->inspect_enemy = data->enemies[i + argument].target;
                    return 1;
                }
            }
            return 0;
        }
        else if (argument >= 0 && argument < data->foes && !data->inspect_enemy &&
                 data->battle_view == BattleEnemies) {
            const Enemy *enemy = &data->enemies[argument];
            int details = InspectAffinities;
            if (text_equal(action, "battle_shield_shortcut")) {
                if (!enemy->shield_count) return 0;
                details = InspectShields;
            } else if (text_equal(action, "battle_lock_shortcut")) {
                if (!enemy->locks) return 0;
                details = InspectCastHP;
            } else if (!text_equal(action, "battle_inspect")) return 0;
            data->inspect_enemy = enemy->target;
            data->inspect_details = details;
        }
        else return 0;
        return 1;
    }
    if (data->tab == 0 && data->current_chart) {
        int area = (int)(data->current_chart - charted_areas);
        Waypoint *pin = &data->waypoints[area].pins[data->waypoints[area].selected];
        if (text_equal(action, "waypoint_slot")) {
            if (argument < 0 || argument >= 3) return 0;
            data->waypoints[area].selected = (int)argument;
            data->armed_chart = 0;
            data->pin_pending = 0;
        } else if (text_equal(action, "waypoint_here")) {
            if (!data->can_bookmark || data->armed_chart || pin->placed) return 0;
            pin->position = data->chart_player;
            pin->placed = 1;
        } else if (text_equal(action, "waypoint_arm")) {
            data->armed_chart = data->armed_chart ? 0 : data->current_chart;
            data->pin_pending = 0;
        } else if (text_equal(action, "waypoint_tap") && data->armed_chart == data->current_chart) {
            data->pin_pending = 1;
        } else if (text_equal(action, "waypoint_clear")) {
            pin->placed = 0;
            data->armed_chart = 0;
            data->pin_pending = 0;
        } else return 0;
        return 1;
    }
    if (data->tab == 3 || data->tab == 4) return inventory_action(data, action, argument);
    if (data->tab == 2) {
        if (text_equal(action, "skill_actor") && argument >= 0 && argument < data->members) {
            data->skill_actor = data->roster[argument].key;
            data->skill_move = 0;
            data->skills.count = 0;
            data->selected_shortfall = data->selected_cost = 0;
        } else if (text_equal(action, "skill_select") && argument >= 0 && argument < data->skills.count) {
            data->skill_move = data->skills_ids[argument];
        } else return 0;
        data->next_read = data->next_details = 0;
        return 1;
    }
    if (data->tab == 1 && text_equal(action, "gear_back") && !data->touch_pending) {
        clear_preview(data);
        data->touch_status = 0;
        return 1;
    }
    if (!data->touch_ready || data->touch_pending) return 0;
    if (data->tab == 1 && text_equal(action, "gear_slot") &&
        argument >= TouchWeapon && argument <= TouchGroup) {
        data->gear_slot = (int)argument;
    } else if (data->tab == 1 && text_equal(action, "gear_actor") &&
               argument >= 0 && argument < data->members) {
        data->gear_actor = data->roster[argument].key;
    } else if (data->tab == 1 && text_equal(action, "gear_page")) {
        if (argument == -1 && data->gear_page > 0) --data->gear_page;
        else if (argument == 1 && data->gear_more) ++data->gear_page;
        else return 0;
        data->gear_dirty = 1;
        return 1;
    } else if (data->tab == 1 && text_equal(action, "gear_preview") && !data->preview.id &&
               !data->gear_dirty && argument >= 0 && argument < data->choices.count) {
        clear_preview(data);
        data->preview = data->options[argument];
        copy_text(data->preview_name, sizeof(data->preview_name), data->choices.rows[argument].left);
        if (send_touch(data, TouchPreview | (unsigned)data->gear_slot, data->gear_actor,
                       data->preview.id, data->preview.entry)) return 1;
        clear_preview(data);
        return 0;
    } else if (data->tab == 1 && text_equal(action, "gear_equip") && data->preview_complete &&
               (data->preview_flags & GearCanEquip)) {
        return send_touch(data, (unsigned)data->gear_slot, data->gear_actor,
                          data->preview.id, data->preview.entry);
    } else if (data->tab == 5 && text_equal(action, "lineup_select") &&
               argument >= 0 && argument < data->members) {
        uint64_t actor = data->roster[argument].key;
        if (!data->swap_actor) {
            data->swap_actor = actor;
            data->touch_status = 0;
            return 1;
        }
        uint64_t first = data->swap_actor;
        data->swap_actor = 0;
        return first == actor || send_touch(data, TouchSwap, first, actor, 0);
    } else return 0;
    data->gear_page = 0;
    data->gear_dirty = 1;
    data->touch_status = 0;
    clear_preview(data);
    return 1;
}

static void update_touch(State *data, const EdenDsmodHostApi *host, uint64_t tick,
                         uint64_t party, uint64_t locale, int refresh) {
    uint32_t frame = 0, ready = 0, response = 0;
    if (touch_load(data, TOUCH_FIELD(frame), &frame) && frame != data->touch_frame) {
        data->touch_frame = frame;
        data->touch_last_frame = tick;
    }
    uint64_t scene = ptr(host, manager(host, LevelManager) + 0xe0);
    uint64_t lineup = ptr(host, party + 0x98);
    if (data->touch_scene != scene || data->touch_lineup != lineup) {
        data->swap_actor = data->gear_actor = 0;
        data->gear_page = 0;
        data->gear_dirty = 1;
        data->touch_status = 0;
        clear_preview(data);
        clear_inventory_selection(data);
        data->inventory_dirty = 1;
    }
    data->touch_scene = scene;
    data->touch_lineup = lineup;
    data->touch_ready = frame && tick - data->touch_last_frame < 30 && scene && lineup &&
        data->members && !data->combat && touch_load(data, TOUCH_FIELD(ready), &ready) && ready;
    if (data->tab != 5 || !data->touch_ready) data->swap_actor = 0;
    if (data->tab != 1) clear_preview(data);
    if (data->preview.id) {
        int present = 0;
        for (int i = 0; i < data->members; ++i)
            if (data->roster[i].key == data->gear_actor) present = 1;
        if (!present || data->combat) clear_preview(data);
    }
    if (data->touch_pending) {
        uint32_t result;
        if (touch_load(data, TOUCH_FIELD(response), &response) && response == data->touch_request &&
            touch_load(data, TOUCH_FIELD(result), &result)) {
            data->touch_status = result;
            data->touch_pending = 0;
            if (result == TouchCompared && !receive_preview(data)) data->touch_status = TouchUnavailable;
            if (data->pending_operation == TouchSnack || data->pending_operation == TouchRelic) {
                clear_inventory_selection(data);
                data->inventory_dirty = 1;
            } else if (!(data->pending_operation & TouchPreview) && data->pending_operation != TouchSwap) {
                if (result == TouchApplied || result == TouchChanged) clear_preview(data);
                else data->preview_flags &= ~GearCanEquip;
            }
            data->gear_dirty = 1;
            data->next_read = tick;
        } else if (!data->touch_deadline) data->touch_deadline = tick + 90;
        else if (tick >= data->touch_deadline) {
            data->touch.store_u32(data->touch.userdata, TOUCH_FIELD(operation), 0);
            data->touch_status = TouchUnavailable;
            /* Keep waiting for the game's acknowledgment before changing mailbox arguments. */
        }
    }
    if (data->tab == 1 && (refresh || data->gear_dirty) && data->touch_ready)
        read_touch_gear(data, host, locale);
    if (data->tab == 3 || data->tab == 4) {
        if (data->combat) data->inventory_target = 0;
        if (!data->touch_pending && (tick >= data->next_inventory || data->inventory_dirty)) {
            data->next_inventory = tick + 30;
            data->inventory_dirty = 0;
            read_inventory(data, host, locale);
        }
        publish_inventory(data, host);
    }
    pub_int(host, "touch.helper", data->touch.mailbox_size >= TouchMailboxSize);
    pub_int(host, "touch.controller", data->members && !data->combat && !data->touch.mailbox_size);
    pub_int(host, "touch.ready", data->touch_ready && !data->touch_pending);
    pub_int(host, "touch.available", data->touch_ready);
    for (int i = TouchWeapon; i <= TouchGroup; ++i)
        slot_int(host, "gear_slot", i, "pick", data->touch.mailbox_size && data->gear_slot == i);
    int browsing = !data->preview.id;
    pub_int(host, "gear.browse", browsing && data->touch.mailbox_size >= TouchMailboxSize);
    pub_int(host, "touch.prev", browsing && data->gear_page > 0);
    pub_int(host, "touch.next", browsing && data->gear_more);
    pub_int(host, "touch.empty", browsing && data->touch_ready && !data->choices.count);
    pub_int(host, "touch.has_pick", data->swap_actor != 0);
    if (browsing)
        for (int i = 0; i < data->choices.count; ++i)
            slot_int(host, "choice", i, "tap", data->touch_ready && !data->touch_pending);
    pub_text(host, "touch.equipped", data->equipped[0] ? data->equipped : "Slot unavailable");
    const char *status = data->touch_status == TouchApplied ?
        (data->pending_operation == TouchSnack ? "Food used" :
         data->pending_operation == TouchRelic ? "Relic updated" : "Change applied") :
        data->touch_status == TouchIncompatible ? "This change is unavailable" :
        data->touch_status == TouchNoBenefit ? "No recovery needed for this target" :
        data->touch_status == TouchChanged ? "Inventory changed. Tap the item again" :
        data->touch_status == TouchUnavailable ? "Change unavailable right now" :
        data->touch_pending ? (data->pending_operation & TouchPreview ? "Calculating comparison..." :
            "Applying change...") :
        data->preview_complete && (data->preview_flags & GearAlreadyWorn) ? "Already equipped" :
        data->preview_complete && !(data->preview_flags & GearCanEquip) ? "Unavailable for this character" :
        !data->touch_ready ? "Available during exploration" : "";
    pub_text(host, "touch.status", status);
    publish_gear_preview(data, host, locale);
}

static void sample(void *memory, const EdenDsmodHostApi *host) {
    State *data = memory;
    uint64_t tick = host->get_tick(host->userdata);
    uint64_t party = manager(host, PartyManager), locale = manager(host, LocalizationManager);
    int tab = data->requested_tab;
    int refresh = tick >= data->next_read || tab != data->tab;
    if (refresh) {
        data->next_read = tick + 6;
        uint64_t combat_manager = manager(host, CombatManager);
        uint64_t encounter = ptr(host, combat_manager + 0x140);
        uint64_t stats = manager(host, StatsManager);
        data->combat = encounter != 0;
        data->combo_amount = number(host, stats + 0xb0, -1);
        data->combo = data->combo_amount / ComboUnit;
        data->combo_max = number(host, stats + 0x60, 0);
        read_ultimate(data, host, party, stats, combat_manager);
        uint64_t progress = ptr(host, stats + (number(host, party + 0x8c, 1) == 2 ? 0xa0 : 0x98));
        data->level = number(host, progress + 0x14, -1);
        read_party(data, host, party, stats, encounter);
        read_vitals(data, ptr(host, party + 0x98));
        read_progress(data, host);
        read_enemies(data, host, locale, encounter, tick % 60 < 6);
        read_battle_selection(data, host, locale, encounter);
        if (tab == 2 && (tick >= data->next_details || tab != data->tab)) {
            data->next_details = tick + 36;
            read_skills(data, host, locale);
        }
        if (tab != data->tab && (tab == 3 || tab == 4)) {
            data->inventory_page = 0;
            data->inventory.count = data->inventory_more = 0;
            data->inventory_dirty = 1;
            clear_inventory_selection(data);
            if (!data->touch_pending) data->touch_status = 0;
        }
        if (tab != 0) {
            data->inspect_enemy = 0;
            data->battle_view = BattleEnemies;
        }
        data->tab = tab;
    }
    read_world(data, host, party, locale, tick);
    update_touch(data, host, tick, party, locale, refresh);
    pub_int(host, "ui.tab", data->tab);
    pub_int(host, "party.ready", data->members != 0);
    pub_int(host, "edit.ready", data->members && !data->combat);
    pub_int(host, "battle.active", data->combat);
    pub_int(host, "battle.foes", data->foes);
    int combo_show = data->combat && between(data->combo_max, 1, 30) &&
        between(data->combo_amount, 0, data->combo_max * ComboUnit);
    pub_int(host, "battle.combo_show", combo_show);
    pub_int(host, "battle.combo", data->combo);
    pub_int(host, "battle.combo_max", data->combo_max);
    pub_int(host, "battle.combo_amount", data->combo_amount);
    pub_int(host, "battle.combo_cap", combo_show ? data->combo_max * ComboUnit : 0);
    int ultimate_show = data->combat && data->ultimate_max > 0;
    int ultimate_full = ultimate_show && data->ultimate_points == data->ultimate_max;
    pub_int(host, "battle.ultimate_show", ultimate_show);
    pub_int(host, "battle.ultimate_full", ultimate_full);
    pub_int(host, "battle.ultimate_charging", ultimate_show && !ultimate_full);
    pub_int(host, "battle.ultimate_percent", ultimate_show ?
            100 * data->ultimate_points / data->ultimate_max : 0);
    pub_int(host, "battle.ultimate_points", data->ultimate_points);
    pub_int(host, "battle.ultimate_max", data->ultimate_max);
    pub_int(host, "party.level_show", data->members && between(data->level, 1, 100));
    pub_int(host, "party.level", data->level);
    int gold_valid = data->members && between(data->gold, 0, 99999999);
    if (gold_valid && !data->gold_initialized) {
        data->starting_gold = data->gold;
        data->gold_initialized = 1;
    }
    pub_int(host, "party.gold_show", gold_valid);
    pub_int(host, "party.balance", gold_valid && !data->show_net);
    pub_int(host, "party.net", gold_valid && data->show_net);
    if (gold_valid && data->show_net) {
        int delta = data->gold - data->starting_gold;
        char net[24] = "Net +";
        if (delta < 0) net[4] = '-';
        decimal(net + 5, delta < 0 ? -delta : delta);
        pub_text(host, "party.net_text", net);
    }
    pub_int(host, "party.gold", data->gold);
    pub_int(host, "party.time_show", data->members && data->play_time[0]);
    pub_text(host, "party.time", data->play_time);
    pub_text(host, "area.name", data->members && data->area[0] ? data->area : "Sea of Stars");
#ifdef COMPANION_VERSION
    pub_text(host, "companion.diag", "Sea of Stars Thor " COMPANION_VERSION);
#endif
    int team_hp = 0, team_mp = 0, hp_cap = 0, mp_cap = 0;
    int known_hp = 0, known_mp = 0, least_mp = 0, focus = -1, down_count = 0, low_count = 0;
    int portraits = 0;
    for (int i = 0; i < data->members; ++i) {
        Actor *actor = &data->roster[i];
        int down = data->combat && actor->hp == 0;
        int low = data->combat && actor->hp > 0 && actor->maximum > 0 && actor->hp * 4 <= actor->maximum;
        team_hp += actor->hp;
        team_mp += actor->mp;
        if (actor->mp < data->roster[least_mp].mp) least_mp = i;
        hp_cap += actor->maximum;
        mp_cap += actor->maximum_mp;
        known_hp += actor->maximum > 0;
        known_mp += actor->maximum_mp > 0;
        down_count += down;
        low_count += low;
        if (actor->maximum > 0 && (focus < 0 ||
                actor->hp * data->roster[focus].maximum < data->roster[focus].hp * actor->maximum))
            focus = i;
        slot_int(host, "party", i, "show", 1);
        slot_int(host, "party", i, "down", down);
        slot_int(host, "party", i, "low", low);
        slot_int(host, "party", i, "warning", down || low);
        slot_int(host, "party", i, "normal_name", !down && !low);
        slot_int(host, "party", i, "max_show", actor->maximum > 0);
        slot_int(host, "party", i, "raw_show", actor->maximum == 0);
        slot_int(host, "party", i, "hp", actor->hp);
        slot_int(host, "party", i, "mp", actor->mp);
        slot_int(host, "party", i, "max", actor->maximum);
        slot_int(host, "party", i, "mp_max", actor->maximum_mp);
        slot_int(host, "party", i, "mp_max_show", actor->maximum_mp > 0);
        slot_int(host, "party", i, "mp_raw_show", actor->maximum_mp == 0);
        slot_int(host, "party", i, "skill_pick", actor->key == data->skill_actor);
        slot_int(host, "party", i, "gear_pick", actor->key == data->gear_actor);
        slot_int(host, "party", i, "swap_pick", actor->key == data->swap_actor);
        slot_int(host, "party", i, "touch", data->touch_ready && !data->touch_pending);
        char src[64];
        portrait_src(src, sizeof(src), actor->portrait);
        portraits += src[0] != 0;
        slot_int(host, "party", i, "portrait_show", src[0] != 0);
        slot_text(host, "party", i, "portrait", src);
        slot_text(host, "party", i, "name", actor->name);
    }
    // The sidebar has room for the totals below six rows and a focus card below four.
    int compact = between(data->members, 1, 6);
    int room = between(data->members, 1, 4);
    pub_int(host, "session.show", data->members && data->tab != 0);
    pub_int(host, "session.battles", data->battle_serial);
    pub_int(host, "session.species", data->bestiary_count);
    int can_switch = room && data->battle_serial && data->tab != BestiaryTab;
    int recap = can_switch && data->show_recap;
    pub_int(host, "team.recap", recap);
    pub_int(host, "team.switch", can_switch);
    pub_int(host, "team.open_recap", can_switch && !recap);
    int previous = data->recap_offset - 1;
    pub_int(host, "team.older", recap && data->recap_offset < data->prior_count);
    pub_int(host, "team.newer", recap && previous >= 0);
    pub_int(host, "team.history", recap && data->prior_count > 0);
    pub_int(host, "team.fight", data->battle_serial - data->recap_offset);
    pub_text(host, "team.recap_title", previous >= 0 ? "Earlier battle" :
             data->combat ? "Live enemy HP" : "Last battle");
    pub_int(host, "team.lost", previous >= 0 ? data->earlier[previous].lost : data->hp_lost);
    pub_int(host, "team.restored", previous >= 0 ? data->earlier[previous].restored : data->hp_restored);
    pub_int(host, "team.peak", previous >= 0 ? data->earlier[previous].peak : data->peak_loss);
    const char *name = previous >= 0 ? data->earlier[previous].name : data->peak_name;
    const char *art = previous >= 0 ? data->earlier[previous].art : data->peak_art;
    int show_peak = recap && data->members <= 3 && name[0];
    pub_int(host, "team.peak_show", show_peak);
    pub_int(host, "team.peak_image", show_peak && art);
    if (show_peak) {
        pub_text(host, "team.peak_name", name);
        if (art) pub_text(host, "team.peak_art", art);
    }
    int history = recap && data->prior_count > 0;
    room = room && !recap;
    int measured = room && known_hp == data->members && focus >= 0;
    pub_int(host, "team.show", compact);
    pub_int(host, "team.hp", team_hp);
    pub_int(host, "team.mp", team_mp);
    pub_int(host, "team.hp_cap", hp_cap);
    pub_int(host, "team.mp_cap", mp_cap);
    pub_int(host, "team.hp_bar", compact && known_hp == data->members);
    pub_int(host, "team.mp_bar", compact && known_mp == data->members);
    pub_int(host, "team.field", compact && !history && !data->combat);
    pub_int(host, "team.battle", compact && !history && data->combat);
    pub_int(host, "team.low", low_count);
    pub_int(host, "team.down", down_count);
    pub_int(host, "team.focus", measured);
    pub_int(host, "team.overview", room && !measured);
    pub_int(host, "team.count", data->members);
    pub_int(host, "team.card", room);
    if (room) {
        Actor *chosen = &data->roster[measured ? focus : least_mp];
        char src[64];
        portrait_src(src, sizeof(src), chosen->portrait);
        pub_text(host, "team.face", src);
        pub_text(host, "team.name", chosen->name);
        pub_int(host, "team.percent", measured ? 100 * chosen->hp / chosen->maximum : 0);
        pub_int(host, "team.missing", measured ? chosen->maximum - chosen->hp : 0);
        pub_int(host, "team.least_mp", chosen->mp);
    }
    pub_int(host, "party_portraits_supported", portraits);
    publish_enemies(data, host);
    publish_bestiary(data, host);
    pub_int(host, "skills.ready", data->skills.count);
    pub_int(host, "skills.selected", data->skills.count > 0 && data->skill_move != 0);
    pub_int(host, "skills.shortfall", data->selected_shortfall);
    int castable = data->skills.count && data->selected_cost && !data->selected_shortfall;
    pub_int(host, "skills.castable", castable);
    pub_int(host, "skills.casts", castable ? data->selected_mp / data->selected_cost : 0);
    pub_int(host, "skills.after", castable ? data->selected_mp - data->selected_cost : 0);
    pub_text(host, "skills.actor", data->skill_actor_name);
    pub_text(host, "skills.name", data->skill_name);
    pub_text(host, "skills.description", data->skill_description);
    pub_int(host, "skills.more_types_show", data->skill_type_count > SkillTypeBadges);
    pub_int(host, "skills.more_types", data->skill_type_count - SkillTypeBadges);
    for (int i = 0; i < data->skill_type_count && i < SkillTypeBadges; ++i) {
        slot_int(host, "skilltype", i, "show", 1);
        slot_text(host, "skilltype", i, "name", affinity_types[data->skill_type_indices[i]].name);
    }
    pub_int(host, "skills.art_show", data->skills.count && data->selected_skill_art);
    if (data->skills.count && data->selected_skill_art) pub_text(host, "skills.art", data->selected_skill_art);
    publish_page(host, "skills", &data->skills);
    for (int i = 0; i < data->skills.count; ++i) {
        slot_int(host, "skills", i, "short", data->mp_shortfall[i]);
        slot_int(host, "skills", i, "pick", data->skills_ids[i] == data->skill_move);
        slot_int(host, "skills", i, "art_show", data->skills_art[i] != 0);
        if (data->skills_art[i]) slot_text(host, "skills", i, "art", data->skills_art[i]);
    }
    if (!data->preview.id) publish_page(host, "choice", &data->choices);
    publish_chart(data, host);
}

static EdenDsmodBool supports(const char *build) { return build && text_equal(build, BUILD); }

static void *create(const EdenDsmodHostApi *host, const char *config) {
    (void)config;
    if (!host || host->title_id != TITLE || host->abi_version != EDEN_DSMOD_MODULE_ABI_VERSION ||
        host->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH || host->struct_size < sizeof(*host) ||
        !host->get_tick || !host->read_memory || !host->publish_text || !host->publish_i64) return NULL;
    static const unsigned char expected[32] = {
        0xa9,0x8a,0xed,0x47,0xb3,0x17,0x10,0x6c,0xce,0x87,0xc4,0xa6,0x82,0x91,0x62,0x16};
    for (unsigned i = 0; i < 32; ++i) if (host->build_id[i] != expected[i]) return NULL;
    volatile unsigned char *bytes = (volatile unsigned char *)&state;
    for (size_t i = 0; i < sizeof(state); ++i) bytes[i] = 0;
    state.gear_slot = TouchWeapon;
    return &state;
}

static void destroy(void *memory) { (void)memory; }
static void tick(void *memory, const EdenDsmodHostApi *host) { (void)memory; (void)host; }

EXPORT const EdenDsmodModuleApi *eden_dsmod_get_module(uint32_t version, uint64_t hash) {
    static const EdenDsmodModuleApi api = {
        .abi_version = EDEN_DSMOD_MODULE_ABI_VERSION, .struct_size = sizeof(api),
        .abi_hash = EDEN_DSMOD_MODULE_ABI_HASH, .title_id = TITLE,
        .name = "Sea of Stars Thor Companion",
        .capabilities = EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN | EDEN_DSMOD_CAP_EXTENSIONS,
        .supports_build = supports, .create = create, .destroy = destroy, .sample = sample, .tick = tick,
    };
    return version == api.abi_version && hash == api.abi_hash ? &api : NULL;
}

EXPORT const EdenDsmodModuleExtensions *eden_dsmod_get_extensions(uint32_t version, uint64_t hash) {
    static const EdenDsmodModuleExtensions api = {
        .version = EDEN_DSMOD_EXT_VERSION, .struct_size = sizeof(api), .abi_hash = EDEN_DSMOD_EXT_HASH,
        .configure = configure_touch, .on_action = on_touch,
    };
    return version == api.version && hash == api.abi_hash ? &api : NULL;
}

static EdenDsmodBool load_data(void *memory, const EdenDsmodHostApi *host, const char *key,
                               void *receiver, EdenDsmodDataSink sink) {
    (void)memory;
    // The host serializes these worker calls and copies the bytes before the sink returns.
    static uint8_t bytes[512 * 1024];
    static const char path[] = "user:charts/map-areas.json";
    if (!key || !text_equal(key, "module:sea-of-stars:areas") || !host->read_romfs) return 0;
    size_t length = host->read_romfs(host->userdata, path, 0, NULL, 0);
    if (!length || length > sizeof(bytes)) return 0;
    if (host->read_romfs(host->userdata, path, 0, bytes, length) != length) return 0;
    sink(receiver, bytes, length);
    return 1;
}

EXPORT const EdenDsmodModuleDataExtensions *eden_dsmod_get_data_extensions(uint32_t version,
                                                                           uint64_t hash) {
    static const EdenDsmodModuleDataExtensions api = {
        .version = EDEN_DSMOD_DATA_EXT_VERSION, .struct_size = sizeof(api),
        .abi_hash = EDEN_DSMOD_DATA_EXT_HASH, .load_data = load_data,
    };
    return version == api.version && hash == api.abi_hash ? &api : NULL;
}
