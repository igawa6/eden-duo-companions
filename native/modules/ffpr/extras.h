/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Battle enemies, target highlight, party ailments, marker easing and
 * world-map landmarks shared by the FFI-V Pixel Remaster companions.
 *
 * Included by ffi_live.c and live.c after their memory helpers. Everything
 * here only reads game memory. Offsets come from extras_profile.h, which
 * make_extras.py generates for one exact executable build; a feature whose
 * data was not found for a title compiles to nothing (FEATURE_... 0). */

typedef struct IdLabel { int id; const char *label; } IdLabel;
typedef struct IdKind { int id; int kind; } IdKind;

#include "extras_profile.h"

/* build_all.py builds the tests once more with the vehicle markers switched
 * off, to prove that the module then publishes none of their values. */
#ifdef FFPR_TEST_WITHOUT_VEHICLES
#undef FEATURE_VEHICLES
#define FEATURE_VEHICLES 0
#endif

enum {
    EnemySlots = 9, RosterSize = 16, LandmarkSlots = 24, NameBytes = 64,
    TextBytes = 96, KeyUnits = 64, MaxConditions = 32,
    /* State<T> objects keep their tag first; StateMachine<T> keeps the
     * current state first. Both follow the 0x10 object header. */
    MachineCurrent = 0x10, StateTag = 0x10,
    DictionaryBuckets = 0x10, DictionaryEntries = 0x18, DictionaryCount = 0x20,
    MarkerSpan = 684, LandmarkPeriod = 20, NearRadius = 30,
    /* parked vehicles drawn on the world map, and the most monitors a list may
     * hold: a sanity bound no game reaches (FF V's list holds 17, one per
     * vehicle the game can show), not a limit on the slots */
    VehicleSlots = 6, VehicleScan = 64,
};

typedef struct Foe {
    uint64_t object;      /* BattleEnemyData address: one per enemy instance */
    uint64_t master;
    int hp, maximum, alive, targeted, letter;
    int seen, last_hp, change, change_ticks;   /* last HP change, shown for a moment */
    int bar;              /* HP bar fill in 1/64 HP, eased towards the real value */
    int exp, gil, level, attack, defense;
    int boss;             /* the game's own boss flag for this kind of enemy */
    int log;              /* this enemy's row in the session's enemy log, or -1 */
    char name[NameBytes];
    char weak[TextBytes], resist[TextBytes], ailments[TextBytes], buffs[TextBytes];
} Foe;

/* One kind of enemy met this session, for the Enemies page. */
enum { LogSlots = 14, HistorySlots = 4, TrailSlots = 6 };
typedef struct LogEntry {
    char name[NameBytes];
    char weak[TextBytes], resist[TextBytes];
    int maximum, level, exp, gil, met, defeated;
    int boss;
} LogEntry;

typedef struct Fight { int seconds, dealt, taken, gil; } Fight;

typedef struct Extras {
    LogEntry log[LogSlots];
    int log_count;
    Fight history[HistorySlots];       /* newest first */
    int history_count;
    /* where the marker has just been, newest first, in 1/16 whole-map pixels */
    int trail_x[TrailSlots], trail_y[TrailSlots], trail_count;
    int places_total, places_visited;
    Foe roster[RosterSize];
    int roster_count;
    int was_battle;
    int details;          /* the dashboard's optional details switch */
    /* since the companion started: battles entered and enemies defeated */
    int battles, defeated;
    /* last HP change per party slot, shown for a moment */
    uint64_t hit_owner[8];
    int hit_seen[8], hit_last[8], hit_change[8], hit_ticks[8];
    int bar[8];           /* party HP bar fill in 1/64 HP, eased */
    /* level and magic line per slot, re-read a few times a second, not every sample */
    uint64_t info_owner[8];
    int info_known[8], info_level[8], levelup_ticks[8];
    char info_mp[8][TextBytes];
    /* the game's cached experience to the next level, re-read with the level */
    uint64_t next_owner[8];
    int next_known[8], next_cache[8], next_check[8];
    uint64_t clock;       /* samples since the companion started */
    /* this fight: length, damage dealt and taken, gil when it began */
    int fight_ticks, dealt, taken, gil, gil_at_start;
    /* the fight that just ended, shown for a while on the field */
    int recap_ticks, recap_seconds, recap_gil_start;
    /* a change in gil, shown beside it for a moment */
    int gil_seen, gil_last, gil_change, gil_ticks;
    /* session records, for the Stats page */
    int64_t total_dealt, total_taken, fight_gil, battle_ticks;
    int best_hit, fight_gil_last;
    /* the map follower (whole-map dashboard pixels) and the current view */
    int marker_valid, follow_span, follow_elapsed, still_ticks, step_span;
    /* the encounter counter last seen on this map, and whether it has moved */
    int lot_seen, lot_last, lot_moved;
    float landmark_fx[LandmarkSlots], landmark_fy[LandmarkSlots];
    float follow_x, follow_y, from_x, from_y, goal_x, goal_y;
    int view_k, view_sx, view_sy, view_crop;
    /* picture pixels across the view (0 = the whole picture), and whether the
     * map is a stitched one that scrolls under a camera */
    int view_n, scroll_mode;
    /* the place the party is inside, matched by area id */
    uint64_t area_point, area_tick;
    int area_seen;
    /* totals kept between sessions in the dashboard's saved switches */
    int life_read;
    int64_t life_base[4];
    uint64_t landmark_tick;
    int landmark_count;
    int landmark_x[LandmarkSlots], landmark_y[LandmarkSlots], landmark_kind[LandmarkSlots];
    uint64_t landmark_point[LandmarkSlots];
    uint64_t near_point;
    int near_vehicle;     /* near_point is a vehicle's monitor, not a place */
    char near_name[NameBytes], near_shops[TextBytes];
    /* parked vehicles on the world map, placed like the landmarks */
    int vehicle_count;
    int vehicle_x[VehicleSlots], vehicle_y[VehicleSlots];
    float vehicle_fx[VehicleSlots], vehicle_fy[VehicleSlots];
    uint64_t vehicle_monitor[VehicleSlots];
    /* the current map's own title, read once per map: the map number it is
     * for, the map row it came from, and the row of the map left before */
    char map_title[NameBytes];
    int title_map, title_done, title_wait;
    uint64_t title_master, title_stale, title_tick;
} Extras;

/* With the enemy list on screen the map panel needs no "In battle" text. */
#if FEATURE_ENEMIES
#define BATTLE_MAP_STATUS ""
#else
#define BATTLE_MAP_STATUS "In battle"
#endif

static Extras extras;

/* ---- small text helpers ------------------------------------------------ */

static int text_append(char *out, int used, int capacity, const char *text) {
    while (*text && used < capacity - 1) out[used++] = *text++;
    out[used] = 0;
    return used;
}

static void slot_key(char out[40], const char *prefix, int slot, const char *suffix) {
    int used = text_append(out, 0, 40, prefix);
    if (slot >= 10) out[used++] = (char)('0' + slot / 10);
    out[used++] = (char)('0' + slot % 10);
    out[used] = 0;
    text_append(out, used, 40, suffix);
}

static void slot_number(const EdenDsmodHostApi *host, const char *prefix, int slot,
                        const char *suffix, int64_t value) {
    char key[40];
    slot_key(key, prefix, slot, suffix);
    host->publish_i64(host->userdata, key, value);
}

static void slot_text(const EdenDsmodHostApi *host, const char *prefix, int slot,
                      const char *suffix, const char *value) {
    char key[40];
    slot_key(key, prefix, slot, suffix);
    host->publish_text(host->userdata, key, value);
}

static int text_number(char *out, int used, int capacity, int64_t value) {
    char digits[24];
    int count = 0;
    if (value < 0) value = 0;
    do { digits[count++] = (char)('0' + value % 10); value /= 10; } while (value && count < 20);
    while (count && used < capacity - 1) out[used++] = digits[--count];
    out[used] = 0;
    return used;
}

/* Reads a Dictionary<int, int> into parallel arrays. Returns the pair count. */
static int int_dictionary(const EdenDsmodHostApi *host, uint64_t dictionary,
                          int *keys, int *values, int capacity) {
    typedef struct IntEntry { int32_t hash; int32_t next; int32_t key; int32_t value; } IntEntry;
    uint64_t entries = pointer(host, dictionary + DictionaryEntries);
    int count = integer(host, dictionary + DictionaryCount), found = 0;
    if (!dictionary || count < 1 || count > 64 || integer(host, entries + ArrayCount) < count) return 0;
    for (int i = 0; i < count && found < capacity; ++i) {
        IntEntry entry;
        if (!read_value(host, entries + ArrayData + (size_t)i * sizeof(entry), &entry, sizeof(entry)) ||
            entry.hash < 0) continue;
        keys[found] = entry.key;
        values[found++] = entry.value;
    }
    return found;
}

static const char *label_for(const IdLabel *table, size_t count, int id) {
    for (size_t i = 0; i < count; ++i)
        if (table[i].id == id) return table[i].label;
    return NULL;
}

#define LABEL(table, id) label_for(table, sizeof(table) / sizeof(*table), id)

/* Reads a managed string as UTF-16 units. Returns the unit count or 0. */
static int string_units(const EdenDsmodHostApi *host, uint64_t string,
                        uint16_t *units, int capacity) {
    int length = integer(host, string + StringLength);
    if (!string || length < 1 || length > capacity ||
        !read_value(host, string + StringData, units, (size_t)length * 2)) return 0;
    return length;
}

static void units_to_utf8(const uint16_t *units, int length, char *out, int capacity) {
    int written = 0;
    for (int i = 0; i < length && written < capacity - 4; ++i) {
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
    out[written] = 0;
}

static int master_int(const EdenDsmodHostApi *host, uint64_t master, int index) {
    uint64_t values = pointer(host, master + MasterInts);
    if (index < 0 || integer(host, values + ArrayCount) <= index) return 0;
    return integer(host, values + ArrayData + (size_t)index * 4);
}

/* ---- message table ------------------------------------------------------ */

#if FEATURE_ENEMIES
/* The game's own non-randomised string hash (String.GetHashCode in this
 * build), so a message is found through its bucket instead of a scan. */
static uint32_t managed_hash(const uint16_t *units, int length) {
    uint32_t first = 5381, second = 5381;
    for (int i = 0; i < length; i += 2) {
        first = ((first << 5) + first) ^ units[i];
        if (i + 1 >= length) break;
        second = ((second << 5) + second) ^ units[i + 1];
    }
    return first + second * UINT32_C(1566083941);
}

typedef struct StringEntry { int32_t hash; int32_t next; uint64_t key; uint64_t value; } StringEntry;

/* Looks a key up in a Dictionary<string, string>. The key text is compared
 * in full, so a wrong guess about the table can only return "not found". */
static uint64_t dictionary_find(const EdenDsmodHostApi *host, uint64_t dictionary,
                                const uint16_t *key, int length) {
    uint64_t buckets = pointer(host, dictionary + DictionaryBuckets);
    uint64_t entries = pointer(host, dictionary + DictionaryEntries);
    int size = integer(host, buckets + ArrayCount);
    int capacity = integer(host, entries + ArrayCount);
    if (!buckets || !entries || size < 1 || capacity < 1) return 0;
    int32_t hash = (int32_t)(managed_hash(key, length) & 0x7fffffff);
    int first = integer(host, buckets + ArrayData + (size_t)(hash % size) * 4);
    /* Newer runtimes store index + 1 in a bucket, older ones the index. */
    for (int bias = 1; bias >= 0; --bias) {
        int index = first - bias;
        for (int steps = 0; steps < 64 && index >= 0 && index < capacity; ++steps) {
            StringEntry entry;
            uint16_t other[KeyUnits];
            if (!read_value(host, entries + ArrayData + (size_t)index * sizeof(entry),
                            &entry, sizeof(entry))) break;
            if (entry.hash == hash && entry.key >= 0x1000 &&
                string_units(host, entry.key, other, KeyUnits) == length) {
                int same = 1;
                for (int i = 0; i < length && same; ++i) same = other[i] == key[i];
                if (same) return entry.value;
            }
            index = entry.next;
        }
    }
    return 0;
}

/* Resolves a message ID string object to its displayed text. */
static int message_text(const EdenDsmodHostApi *host, uint64_t id_string, char *out, int capacity) {
    uint16_t key[KeyUnits], text[NameBytes / 2];
    out[0] = 0;
    int length = string_units(host, id_string, key, KeyUnits);
    if (!length) return 0;
    uint64_t manager = singleton(host, MessageSlot);
    uint64_t value = dictionary_find(host, pointer(host, manager + MessageDictionary), key, length);
    int count = integer(host, value + StringLength);
    if (count > NameBytes / 2) count = NameBytes / 2;
    if (!value || count < 1 || !read_value(host, value + StringData, text, (size_t)count * 2)) return 0;
    units_to_utf8(text, count, out, capacity);
    return out[0] != 0;
}
#endif

/* ---- ailments ----------------------------------------------------------- */

/* Writes the ailment names of one character and, in the same walk, its
 * helpful conditions (Haste, Protect ...) to `buffs` when that is given, all
 * of them, with their number in `buff_count`. Returns 1 when a condition the
 * game treats as untargetable (target_type 1) is present. */
static int condition_text(const EdenDsmodHostApi *host, uint64_t parameter,
                          char out[TextBytes], int *ko, char *buffs, int *buff_count) {
    int untargetable = 0, used = 0, shown = 0, buff_used = 0, buffs_found = 0;
    out[0] = 0;
    if (ko) *ko = 0;
    if (buffs) buffs[0] = 0;
    if (buff_count) *buff_count = 0;
#if FEATURE_STATUS
    uint64_t list = pointer(host, parameter + ConditionList);
    int count = integer(host, list + ListCount);
    uint64_t array = pointer(host, list + ListArray);
    if (count < 1 || count > MaxConditions || integer(host, array + ArrayCount) < count) return 0;
    uint32_t seen = 0, buffs_seen = 0;
    for (int i = 0; i < count; ++i) {
        uint64_t condition = pointer(host, array + ArrayData + (size_t)i * 8);
        if (!condition) continue;
        int type = master_int(host, condition, ConditionTypeIndex);
        untargetable |= master_int(host, condition, ConditionTargetIndex) == 1;
        for (size_t row = 0; buffs && row < sizeof(buff_labels) / sizeof(*buff_labels) && row < 32; ++row) {
            if (buff_labels[row].id != type || (buffs_seen & (1u << row))) continue;
            buffs_seen |= 1u << row;
            if (buffs_found++) buff_used = text_append(buffs, buff_used, TextBytes, ", ");
            buff_used = text_append(buffs, buff_used, TextBytes, buff_labels[row].label);
        }
        for (size_t row = 0; row < sizeof(condition_labels) / sizeof(*condition_labels); ++row) {
            if (condition_labels[row].id != type || (seen & (1u << row))) continue;
            seen |= 1u << row;
            if (ko && same_text(condition_labels[row].label, "KO")) *ko = 1;
            if (shown == 3) { used = text_append(out, used, TextBytes, " +"); ++shown; break; }
            if (shown > 3) break;
            if (shown) used = text_append(out, used, TextBytes, ", ");
            used = text_append(out, used, TextBytes, condition_labels[row].label);
            ++shown;
        }
    }
    if (buff_count) *buff_count = buffs_found;
#else
    (void)host; (void)parameter; (void)used; (void)shown; (void)buff_used; (void)buffs_found;
#endif
    return untargetable;
}

/* Publishes party.N.status and the HP state flags of one visible member, and
 * in battle its helpful conditions: party.N.buffs in full and
 * party.N.buffs_short as the first one and how many more ("Haste +2"). The
 * buffs share their place with LEVEL UP, which wins, so this runs after
 * publish_member_info. */
static void publish_member_state(const EdenDsmodHostApi *host, const Extras *state, int slot, int present,
                                 int in_battle, uint64_t parameter, int hp, int maximum) {
    char status[TextBytes], buffs[TextBytes], short_buffs[TextBytes];
    int ko = 0, buff_count = 0;
    status[0] = buffs[0] = short_buffs[0] = 0;
    if (present) condition_text(host, parameter, status, &ko, buffs, &buff_count);
    if (!present || !in_battle) buffs[0] = 0;
    if (buffs[0]) {
        int used = 0;
        while (buffs[used] && buffs[used] != ',' && used < TextBytes - 1) {
            short_buffs[used] = buffs[used];
            ++used;
        }
        short_buffs[used] = 0;
        if (buff_count > 1) {
            used = text_append(short_buffs, used, TextBytes, " +");
            text_number(short_buffs, used, TextBytes, buff_count - 1);
        }
    }
    int levelup = slot >= 0 && slot < 8 && state->levelup_ticks[slot] > 0;
    slot_number(host, "party.", slot, ".buffs_show", buffs[0] != 0 && !levelup);
    slot_text(host, "party.", slot, ".buffs", buffs);
    slot_text(host, "party.", slot, ".buffs_short", short_buffs);
    ko = present && (ko || hp <= 0);
    if (ko && !status[0]) text_append(status, 0, TextBytes, "KO");
    int low = present && !ko && (int64_t)hp * 4 <= maximum;
    slot_number(host, "party.", slot, ".ko", ko);
    slot_number(host, "party.", slot, ".low", low);
    slot_number(host, "party.", slot, ".ok", present && !ko && !low);
    slot_number(host, "party.", slot, ".ailing", present && status[0] != 0);
    slot_text(host, "party.", slot, ".status", present ? status : "");
}

/* A signed HP change as text: "-12" for damage, "+30" for healing. */
static void change_text(char *out, int capacity, int change) {
    int used = text_append(out, 0, capacity, change < 0 ? "-" : "+");
    text_number(out, used, capacity, change < 0 ? -(int64_t)change : change);
}

/* Shows a party member's last HP change for a moment (HitTicks samples). The
 * number comes from comparing HP between samples, so it is the sum of what
 * happened within one sample. A new member in the slot starts clean. */
enum { HitTicks = 100, RecapTicks = 600, GilTicks = 180 };
static int ease_bar(int shown, int goal);
static void publish_member_hit(const EdenDsmodHostApi *host, Extras *state, int slot, int present,
                               uint64_t parameter, int hp, int maximum) {
    char text[16];
    text[0] = 0;
    if (slot < 0 || slot >= 8) return;
    if (!present || parameter != state->hit_owner[slot]) {
        state->hit_owner[slot] = present ? parameter : 0;
        state->hit_seen[slot] = 0;
        state->hit_ticks[slot] = 0;
    }
    if (present) {
        if (state->hit_seen[slot] && hp != state->hit_last[slot]) {
            state->hit_change[slot] = hp - state->hit_last[slot];
            state->hit_ticks[slot] = HitTicks;
            if (state->was_battle && hp < state->hit_last[slot]) {
                state->taken += state->hit_last[slot] - hp;
                state->total_taken += state->hit_last[slot] - hp;
            }
        }
        /* the bar starts at the real value and then glides after it */
        if (hp < 0) hp = 0;
        state->bar[slot] = state->hit_seen[slot] ? ease_bar(state->bar[slot], hp * 64) : hp * 64;
        state->hit_seen[slot] = 1;
        state->hit_last[slot] = hp;
    }
    int shown = present && state->hit_ticks[slot] > 0;
    if (shown) {
        --state->hit_ticks[slot];
        change_text(text, 16, state->hit_change[slot]);
    }
    slot_number(host, "party.", slot, ".bar", present ? state->bar[slot] : 0);
    /* the HP number rolls with the bar instead of jumping */
    slot_number(host, "party.", slot, ".roll", present ? (state->bar[slot] + 32) / 64 : 0);
    slot_number(host, "party.", slot, ".bar_max", present && maximum > 0 ? (int64_t)maximum * 64 : 64);
    slot_number(host, "party.", slot, ".hurt", shown && state->hit_change[slot] < 0);
    slot_number(host, "party.", slot, ".healed", shown && state->hit_change[slot] > 0);
    slot_text(host, "party.", slot, ".hit", text);
}

/* Publishes party.N.level and one MP line. Games with spell charges per
 * spell level (the charge tables are filled) show the charges left on each
 * level the character can cast (I and III only: SpellCharges); the others
 * show current / maximum MP. The
 * maximum leaves out equipment and passive bonuses, like maximum HP. */
static int read_member_info(const EdenDsmodHostApi *host, int present, uint64_t parameter,
                            char line[TextBytes]) {
    int level = 0, used = 0;
    line[0] = 0;
#if FEATURE_PARTYINFO
    if (present && parameter) {
        uint64_t save = pointer(host, parameter + ParameterSave);
        level = integer(host, parameter + TempLevel) + integer(host, save + AddLevel);
        if (level < 1 || level > 99 || !HasLevels) level = 0;
        int keys[16], values[16], left[10] = {0}, most[10] = {0}, top = 0;
        int count = int_dictionary(host, pointer(host, parameter + MpCountBase), keys, values, 16);
        for (int i = 0; i < count; ++i)
            if (keys[i] >= 1 && keys[i] <= 9 && values[i] > 0) most[keys[i]] += values[i];
        count = int_dictionary(host, pointer(host, parameter + MpCountAdd), keys, values, 16);
        for (int i = 0; i < count; ++i)
            if (keys[i] >= 1 && keys[i] <= 9 && values[i] > 0) most[keys[i]] += values[i];
        count = int_dictionary(host, pointer(host, parameter + MpCounts), keys, values, 16);
        for (int i = 0; i < count; ++i)
            if (keys[i] >= 1 && keys[i] <= 9 && values[i] >= 0 && values[i] <= 99) left[keys[i]] = values[i];
        for (int i = 1; i <= 9; ++i)
            if (most[i] > 0) top = i;
        if (!SpellCharges) top = 0;
        if (top) {
            used = text_append(line, used, TextBytes, "Spells ");
            for (int i = 1; i <= top; ++i) {
                if (i > 1) used = text_append(line, used, TextBytes, "-");
                used = text_number(line, used, TextBytes, left[i]);
            }
        } else {
            int mp = integer(host, parameter + CurrentMp);
            int64_t maximum = (int64_t)integer(host, parameter + BaseMaxMp) +
                integer(host, save + AddMaxMp) + integer(host, parameter + TempMaxMp);
            if (maximum < mp) maximum = mp;
            if (mp >= 0 && maximum > 0 && maximum <= 9999) {
                used = text_append(line, used, TextBytes, "MP ");
                used = text_number(line, used, TextBytes, mp);
                used = text_append(line, used, TextBytes, " / ");
                used = text_number(line, used, TextBytes, maximum);
            }
        }
    }
#else
    (void)host; (void)parameter; (void)present; (void)used;
#endif
    return level;
}

/* Level and magic change rarely and cost many reads (three tables per
 * member), so each slot is re-read every InfoPeriod samples, the slots taking
 * turns, and the last result is published in between. A new member in a slot
 * is read at once. A level that rises while the same member holds the slot
 * raises "LEVEL UP" for a few seconds. */
enum { InfoPeriod = 12, LevelUpTicks = 480 };
static void publish_member_info(const EdenDsmodHostApi *host, Extras *state, int slot, int present,
                                uint64_t parameter) {
    if (slot < 0 || slot >= 8) return;
    if (!present || parameter != state->info_owner[slot]) {
        state->info_owner[slot] = present ? parameter : 0;
        state->info_known[slot] = 0;
        state->info_level[slot] = 0;
        state->levelup_ticks[slot] = 0;
        state->info_mp[slot][0] = 0;
    }
    if (present && (!state->info_known[slot] || (state->clock + (uint64_t)slot * 3) % InfoPeriod == 0)) {
        int level = read_member_info(host, present, parameter, state->info_mp[slot]);
        if (state->info_known[slot] && state->info_level[slot] > 0 && level > state->info_level[slot])
            state->levelup_ticks[slot] = LevelUpTicks;
        state->info_level[slot] = level;
        state->info_known[slot] = 1;
    }
    int level = present ? state->info_level[slot] : 0;
    if (state->levelup_ticks[slot] > 0) --state->levelup_ticks[slot];
    slot_number(host, "party.", slot, ".level_show", level > 0);
    slot_number(host, "party.", slot, ".level", level);
    slot_number(host, "party.", slot, ".levelup", present && state->levelup_ticks[slot] > 0);
    slot_number(host, "party.", slot, ".mp_show", present && state->info_mp[slot][0] != 0);
    slot_text(host, "party.", slot, ".mp", present ? state->info_mp[slot] : "");
}

/* Total experience as the game itself computes it: the character's starting
 * experience from its master row plus what the save record has added. Also HP
 * as a percentage for the Party page's history line; that key is left out
 * while there is nothing to read, so the line records no false drop to zero.
 *
 * Experience to the next level is the game's own cache (GetNextExp keeps the
 * experience still needed and the experience sum it was worked out for). The
 * game refreshes it only when something asks for it, such as the menu, so it
 * is shown only while it was worked out for the experience the character has
 * now; at the level cap the sum is clamped and never matches, so it hides
 * there too. Read with the level, every InfoPeriod samples. */
static void publish_member_more(const EdenDsmodHostApi *host, Extras *state, int slot, int present,
                                uint64_t owned, uint64_t save, int hp, int maximum) {
    int64_t exp = -1;
    int next = 0, next_shown = 0;
#if FEATURE_EXP
    int32_t gained = -1;
    if (present && owned && save && HasLevels &&
        read_value(host, save + SaveExp, &gained, sizeof(gained)) && gained >= 0) {
        int start = master_int(host, pointer(host, owned + OwnedStatus), StatusExpIndex);
        exp = (int64_t)gained + (start > 0 ? start : 0);
    }
    if (exp > 99999999) exp = -1;
#if FEATURE_NEXTEXP
    if (slot >= 0 && slot < 8) {
        if (!present || owned != state->next_owner[slot]) {
            state->next_owner[slot] = present ? owned : 0;
            state->next_known[slot] = state->next_cache[slot] = state->next_check[slot] = 0;
        }
        /* a new member is read at once, then in turn with the others */
        if (present && owned && (!state->next_known[slot] ||
                                 (state->clock + (uint64_t)slot * 3) % InfoPeriod == 0)) {
            state->next_cache[slot] = integer(host, owned + NextExpCache);
            state->next_check[slot] = integer(host, owned + NextExpCheck);
            state->next_known[slot] = 1;
        }
        next = state->next_cache[slot];
        next_shown = present && HasLevels && exp >= 0 && next > 0 && next <= 99999999 &&
            state->next_check[slot] == exp && state->levelup_ticks[slot] <= 0;
    }
#endif
#else
    (void)save; (void)owned;
#endif
    (void)state;
    slot_number(host, "party.", slot, ".exp_show", present && exp >= 0);
    slot_number(host, "party.", slot, ".exp", exp < 0 ? 0 : exp);
    slot_number(host, "party.", slot, ".next_show", next_shown);
    slot_number(host, "party.", slot, ".next", next_shown ? next : 0);
    if (present && maximum > 0)
        slot_number(host, "party.", slot, ".pct", hp < 0 ? 0 : hp > maximum ? 100 : hp * 100 / maximum);
}

/* Moves a bar fill a sixth of the way to its goal each sample (at least one
 * step), so an HP bar drains or fills over about a quarter of a second. */
static int ease_bar(int shown, int goal) {
    int step = (goal - shown) / 6;
    if (!step) step = goal > shown ? 1 : goal < shown ? -1 : 0;
    return shown + step;
}

/* The dashboard's colour theme: a saved switch the player cycles by tapping.
 * Published as a plain number because widgets are hidden by number range. */
enum { ThemeCount = 9 };
static void publish_theme(const EdenDsmodHostApi *host) {
    int64_t theme = host->get_i64 ? host->get_i64(host->userdata, "@flag:theme", 0) : 0;
    if (theme < 0 || theme >= ThemeCount) theme = 0;
    host->publish_i64(host->userdata, "theme", theme);
}

/* Gil and play time from the live save record. The stored step counter stayed
 * at 0 on the device while the party walked, so it is not shown. */
static void publish_game_info(const EdenDsmodHostApi *host, Extras *state, uint64_t user) {
    state->gil = -1;
    char line[TextBytes];
    line[0] = 0;
#if FEATURE_GAMEINFO
    uint64_t save = pointer(host, user + UserSave);
    int gil = -1, used = 0;
    double seconds = -1;
    if (save && read_value(host, save + SaveGil, &gil, sizeof(gil)) && gil >= 0 && gil <= 99999999) {
        state->gil = gil;
        if (state->gil_seen && gil != state->gil_last) {
            state->gil_change = gil - state->gil_last;
            state->gil_ticks = GilTicks;
        }
        state->gil_seen = 1;
        state->gil_last = gil;
        used = text_append(line, used, TextBytes, "Gil ");
        used = text_number(line, used, TextBytes, gil);
        if (state->gil_ticks > 0) {       /* "Gil 450 (-50)" for a moment after it changes */
            --state->gil_ticks;
            used = text_append(line, used, TextBytes, state->gil_change < 0 ? " (-" : " (+");
            used = text_number(line, used, TextBytes,
                               state->gil_change < 0 ? -(int64_t)state->gil_change : state->gil_change);
            used = text_append(line, used, TextBytes, ")");
        }
    } else {
        state->gil_seen = 0;              /* no save loaded: the next value is not a change */
        state->gil_ticks = 0;
    }
    if (save && read_value(host, save + SavePlayTime, &seconds, sizeof(seconds)) &&
        seconds >= 0 && seconds < 36000000.0) {
        int total = (int)seconds, minutes = total / 60 % 60;
        used = text_append(line, used, TextBytes, used ? "   Time " : "Time ");
        used = text_number(line, used, TextBytes, total / 3600);
        used = text_append(line, used, TextBytes, minutes < 10 ? ":0" : ":");
        used = text_number(line, used, TextBytes, minutes);
    }
#else
    (void)user;
#endif
    host->publish_i64(host->userdata, "info.show", line[0] != 0);
    host->publish_text(host->userdata, "info.text", line);
}

/* ---- battle enemies ----------------------------------------------------- */

#if FEATURE_ENEMIES
static void resistance_text(const EdenDsmodHostApi *host, uint64_t parameter, Foe *foe) {
    foe->weak[0] = foe->resist[0] = 0;
#if FEATURE_DETAILS
    int keys[32], values[32];
    int count = int_dictionary(host, pointer(host, parameter + ResistAttributes), keys, values, 32);
    int weak = 0, resist = 0;
    for (int i = 0; i < count; ++i) {
        const char *element = LABEL(attribute_labels, keys[i]);
        if (!element) continue;
        if (values[i] == ResistWeak) {
            if (weak) weak = text_append(foe->weak, weak, TextBytes, ", ");
            weak = text_append(foe->weak, weak, TextBytes, element);
        } else if (values[i] == ResistHalf || values[i] == ResistInvalid ||
                   values[i] == ResistAbsorb) {
            if (resist) resist = text_append(foe->resist, resist, TextBytes, ", ");
            resist = text_append(foe->resist, resist, TextBytes, element);
            if (values[i] == ResistInvalid) resist = text_append(foe->resist, resist, TextBytes, " (immune)");
            if (values[i] == ResistAbsorb) resist = text_append(foe->resist, resist, TextBytes, " (absorbs)");
        }
    }
#else
    (void)host; (void)parameter;
#endif
}

/* Notes an enemy in the session's log: one row per name, in the order met.
 * When the log is full, further kinds are simply not listed. */
static void log_enemy(Extras *state, Foe *foe) {
    foe->log = -1;
    for (int i = 0; i < state->log_count; ++i)
        if (same_text(state->log[i].name, foe->name)) foe->log = i;
    if (foe->log < 0) {
        if (state->log_count == LogSlots) return;
        foe->log = state->log_count++;
        LogEntry *entry = &state->log[foe->log];
        memset(entry, 0, sizeof(*entry));
        text_append(entry->name, 0, NameBytes, foe->name);
        text_append(entry->weak, 0, TextBytes, foe->weak);
        text_append(entry->resist, 0, TextBytes, foe->resist);
        entry->level = foe->level;
        entry->exp = foe->exp;
        entry->gil = foe->gil;
    }
    state->log[foe->log].boss |= foe->boss;
    ++state->log[foe->log].met;
}

static Foe *roster_find(Extras *state, uint64_t object) {
    for (int i = 0; i < state->roster_count; ++i)
        if (state->roster[i].object == object) return &state->roster[i];
    return NULL;
}

/* Gives repeated names a letter each (Goblin A, Goblin B). A letter stays
 * with its enemy for the whole encounter, also after another one dies. */
static void roster_letters(Extras *state, Foe *added) {
    int same = 0;
    Foe *first = NULL;
    for (int i = 0; i < state->roster_count; ++i) {
        Foe *other = &state->roster[i];
        if (other == added || !same_text(other->name, added->name)) continue;
        if (!first) first = other;
        ++same;
    }
    if (!same) return;
    if (first && !first->letter) first->letter = 1;
    added->letter = same + 1;
}

#if FEATURE_TARGET
/* Mirrors BattleTargetSelectController.GetEnemyTarget: with a single-enemy
 * cursor the target is entry [cursor index] of the selectable enemies, and
 * the two "all" states select every one of them. */
static void read_targets(const EdenDsmodHostApi *host, Extras *state,
                         const uint64_t *selectable, int selectable_count) {
    uint64_t ui = singleton(host, BattleUiSlot);
    uint64_t menu = pointer(host, ui + BattleUiController);
    uint64_t select = pointer(host, pointer(host, menu + MenuInformation) + InformationTarget);
    uint64_t current = pointer(host, pointer(host, select + TargetMachine) + MachineCurrent);
    int mode = current ? integer(host, current + StateTag) : 0;
    if (!select || !selectable_count) return;
    if (mode == TargetStateEnemyAll || mode == TargetStateAll) {
        for (int i = 0; i < selectable_count; ++i) {
            Foe *foe = roster_find(state, selectable[i]);
            if (foe) foe->targeted = 1;
        }
        return;
    }
    if (mode != TargetStateEnemy) return;
    uint64_t cursor = pointer(host, select + TargetCursor);
    int index = cursor ? integer(host, cursor + CursorIndex) : -1;
    /* The controller's own candidate list is used when it is a plain list of
     * enemies this battle knows; otherwise the battle's enemy order is. */
    uint64_t candidates[EnemySlots];
    uint64_t listed = pointer(host, select + TargetEnemies);
    int count = integer(host, listed + ListCount);
    uint64_t array = pointer(host, listed + ListArray);
    int plain = count >= 1 && count <= EnemySlots && integer(host, array + ArrayCount) >= count;
    for (int i = 0; plain && i < count; ++i) {
        candidates[i] = pointer(host, array + ArrayData + (size_t)i * 8);
        plain = roster_find(state, candidates[i]) != NULL;
    }
    if (plain) {
        int kept = 0;
        for (int i = 0; i < count; ++i)
            for (int j = 0; j < selectable_count; ++j)
                if (selectable[j] == candidates[i]) { candidates[kept++] = candidates[i]; break; }
        count = kept;
    } else {
        count = selectable_count;
        for (int i = 0; i < count; ++i) candidates[i] = selectable[i];
    }
    if (index < 0 || index >= count) return;
    Foe *foe = roster_find(state, candidates[index]);
    if (foe) foe->targeted = 1;
}
#endif

static void battle_enemies(const EdenDsmodHostApi *host, Extras *state, uint64_t battle) {
    uint64_t status = pointer(host, battle + BattleStatus);
    uint64_t info = pointer(host, status + StatusInfo);
    uint64_t live[RosterSize], selectable[EnemySlots];
    int count = list_read(host, pointer(host, info + BattleEnemies), live, RosterSize);
    int selectable_count = 0;
    for (int i = 0; i < state->roster_count; ++i) state->roster[i].alive = state->roster[i].targeted = 0;
    for (int i = 0; i < count; ++i) {
        uint64_t enemy = live[i];
        uint64_t parameter = pointer(host, pointer(host, enemy + UnitInfo) + UnitParameter);
        int hp = -1;
        if (!enemy || !parameter || !read_value(host, parameter + CurrentHp, &hp, sizeof(hp)) ||
            hp < 0 || hp > 9999999) continue;
        Foe *foe = roster_find(state, enemy);
        if (!foe) {
            if (state->roster_count == RosterSize) continue;
            foe = &state->roster[state->roster_count];
            memset(foe, 0, sizeof(*foe));
            foe->object = enemy;
            foe->master = pointer(host, enemy + EnemyMaster);
            uint64_t names = pointer(host, foe->master + MasterStrings);
            if (integer(host, names + ArrayCount) > MonsterNameIndex)
                message_text(host, pointer(host, names + ArrayData + MonsterNameIndex * 8),
                             foe->name, NameBytes - 4);
            if (!foe->name[0]) text_append(foe->name, 0, NameBytes, "Enemy");
            foe->exp = master_int(host, foe->master, MonsterExpIndex);
            foe->gil = master_int(host, foe->master, MonsterGilIndex);
            if (foe->exp < 0 || foe->exp > 9999999) foe->exp = 0;
            if (foe->gil < 0 || foe->gil > 9999999) foe->gil = 0;
            foe->level = master_int(host, foe->master, MonsterLevelIndex);
            if (foe->level < 0 || foe->level > 999) foe->level = 0;
            foe->attack = foe->defense = -1;
#if FEATURE_FOESTATS
            foe->attack = master_int(host, foe->master, MonsterAttackIndex);
            foe->defense = master_int(host, foe->master, MonsterDefenseIndex);
            if (foe->attack < 0 || foe->attack > 9999 || foe->defense < 0 || foe->defense > 9999)
                foe->attack = foe->defense = -1;
            /* Monster.IsBoss: the column is exactly 1 (a short row reads as 0) */
            foe->boss = master_int(host, foe->master, MonsterBossIndex) == 1;
#endif
            roster_letters(state, foe);
            ++state->roster_count;
            resistance_text(host, parameter, foe);
            log_enemy(state, foe);
        }
        int64_t maximum = (int64_t)integer(host, parameter + BaseMaxHp) + integer(host, parameter + TempMaxHp);
        if (maximum > foe->maximum) foe->maximum = maximum > 9999999 ? 9999999 : (int)maximum;
        if (hp > foe->maximum) foe->maximum = hp;
        foe->hp = hp;
        uint8_t removed = 0;
        read_value(host, enemy + UnitRemoved, &removed, 1);
        int untargetable = condition_text(host, parameter, foe->ailments, NULL, foe->buffs, NULL);
        foe->alive = hp > 0 && removed != 1;
        if (foe->alive && !untargetable && selectable_count < EnemySlots)
            selectable[selectable_count++] = enemy;
    }
#if FEATURE_TARGET
    read_targets(host, state, selectable, selectable_count);
#else
    (void)selectable;
#endif
}
#endif

static void publish_battle(const EdenDsmodHostApi *host, Extras *state, uint64_t battle, int in_battle) {
#if FEATURE_ENEMIES
    ++state->clock;
    if (in_battle) {
        if (!state->was_battle) {
            state->roster_count = 0;
            state->fight_ticks = state->dealt = state->taken = 0;
            state->gil_at_start = state->gil;
            state->fight_gil_last = state->gil;
            state->recap_ticks = 0;
        }
        ++state->fight_ticks;
        ++state->battle_ticks;
        int before = state->roster_count;
        battle_enemies(host, state, battle);
        if (!before && state->roster_count) ++state->battles;   /* first enemies of a new fight */
    } else {
        if (state->was_battle && state->roster_count) {   /* a fight just ended: keep a short recap */
            state->recap_ticks = RecapTicks;
            state->recap_seconds = state->fight_ticks / 60;
            state->recap_gil_start = state->gil_at_start;
            for (int i = HistorySlots - 1; i > 0; --i) state->history[i] = state->history[i - 1];
            state->history[0] = (Fight){state->recap_seconds, state->dealt, state->taken, 0};
            if (state->history_count < HistorySlots) ++state->history_count;
        }
        state->roster_count = 0;
    }
    state->was_battle = in_battle;
    int shown = in_battle ? state->roster_count : 0;
    if (shown > EnemySlots) shown = EnemySlots;
    host->publish_i64(host->userdata, "battle.active", in_battle);
    host->publish_i64(host->userdata, "battle.enemies", shown);
    host->publish_i64(host->userdata, "battle.empty", in_battle && !shown);
    host->publish_i64(host->userdata, "battle.details", in_battle && state->details);
    /* Whole-fight summary. Every enemy counts, also past the rows shown. */
    int alive = 0, total = 0;
    int64_t hp_now = 0, hp_all = 0, exp = 0, gil = 0;
    for (int i = 0; in_battle && i < state->roster_count; ++i) {
        Foe *foe = &state->roster[i];
        int now = foe->alive ? foe->hp : 0;
        if (foe->seen && now != foe->last_hp) {
            foe->change = now - foe->last_hp;
            foe->change_ticks = HitTicks;
            if (now < foe->last_hp) {
                state->dealt += foe->last_hp - now;
                state->total_dealt += foe->last_hp - now;
                if (foe->last_hp - now > state->best_hit) state->best_hit = foe->last_hp - now;
            }
            if (!now && foe->last_hp > 0) {
                ++state->defeated;
                if (foe->log >= 0) ++state->log[foe->log].defeated;
            }
        }
        foe->bar = foe->seen ? ease_bar(foe->bar, now * 64) : now * 64;
        if (foe->log >= 0 && foe->maximum > state->log[foe->log].maximum)
            state->log[foe->log].maximum = foe->maximum;
        foe->seen = 1;
        foe->last_hp = now;
        ++total;
        alive += foe->alive;
        hp_now += now;
        hp_all += foe->maximum;
        exp += foe->exp;
        gil += foe->gil;
    }
    char summary[TextBytes], reward[TextBytes], session[TextBytes];
    int used = text_append(summary, 0, TextBytes, "Left ");
    used = text_number(summary, used, TextBytes, alive);
    used = text_append(summary, used, TextBytes, " of ");
    used = text_number(summary, used, TextBytes, total);
    used = text_append(summary, used, TextBytes, "   Total HP ");
    used = text_number(summary, used, TextBytes, hp_now);
    used = text_append(summary, used, TextBytes, " / ");
    text_number(summary, used, TextBytes, hp_all);
    /* What the enemies carry, straight from their data rows. The game may
     * share or adjust it, so it is labelled as the enemies' total. */
    reward[0] = 0;
    used = 0;
    if (HasLevels && exp > 0) {
        used = text_append(reward, used, TextBytes, "Enemies carry ");
        used = text_number(reward, used, TextBytes, exp);
        used = text_append(reward, used, TextBytes, " EXP");
    }
    if (gil > 0) {
        used = text_append(reward, used, TextBytes, used ? ", " : "Enemies carry ");
        used = text_number(reward, used, TextBytes, gil);
        used = text_append(reward, used, TextBytes, " gil");
    }
    host->publish_i64(host->userdata, "battle.summary_show", in_battle && total > 0);
    host->publish_text(host->userdata, "battle.summary", in_battle && total > 0 ? summary : "");
    host->publish_i64(host->userdata, "battle.reward_show", in_battle && state->details && reward[0] != 0);
    host->publish_text(host->userdata, "battle.reward", in_battle ? reward : "");
    /* Second line: how long the fight has run and the damage both ways. */
    char stats[TextBytes];
    int seconds = state->fight_ticks / 60;
    used = text_append(stats, 0, TextBytes, "Time ");
    used = text_number(stats, used, TextBytes, seconds / 60);
    used = text_append(stats, used, TextBytes, seconds % 60 < 10 ? ":0" : ":");
    used = text_number(stats, used, TextBytes, seconds % 60);
    used = text_append(stats, used, TextBytes, "   Dealt ");
    used = text_number(stats, used, TextBytes, state->dealt);
    used = text_append(stats, used, TextBytes, "   Taken ");
    text_number(stats, used, TextBytes, state->taken);
    host->publish_text(host->userdata, "battle.stats", in_battle && total > 0 ? stats : "");
    /* How the fight opened and whether the party can run, from the game's own
     * battle record. Nothing is shown for an ordinary opening. */
    /* A boss still standing is named between the two: "Back attack   Boss   No escape". */
    char opening[TextBytes];
    const char *label = NULL;
    int no_escape = 0, boss_standing = 0;
    opening[0] = 0;
#if FEATURE_OPENING
    if (in_battle && battle) {
        int kind = integer(host, pointer(host, battle + BattlePop) + PopFixedState);
        int escape = integer(host, battle + BattleEscapeType);
        label = kind == OpeningFirst ? "Preemptive strike" :
            kind == OpeningBack ? "Back attack" : kind == OpeningEnemyFirst ? "Enemies strike first" :
            kind == OpeningEnemySide ? "Pincer attack" : kind == OpeningSide ? "Side attack" : NULL;
        no_escape = escape == EscapeAll || escape == EscapeAllRedraw || escape == EscapePlayer;
    }
#endif
    for (int i = 0; in_battle && i < state->roster_count; ++i)
        boss_standing |= state->roster[i].boss && state->roster[i].alive;
    used = label ? text_append(opening, 0, TextBytes, label) : 0;
    if (boss_standing) used = text_append(opening, used, TextBytes, used ? "   Boss" : "Boss");
    if (no_escape) text_append(opening, used, TextBytes, used ? "   No escape" : "No escape");
    host->publish_i64(host->userdata, "battle.opening_show", opening[0] != 0);
    host->publish_text(host->userdata, "battle.opening", opening);
    /* Totals over every session: the saved switches hold the totals up to the
     * start of this session (read once), and the dashboard stores the sums
     * published here back into them every little while. */
    if (!state->life_read) {
        static const char *const names[4] = {"@flag:life_battles", "@flag:life_defeated",
                                             "@flag:life_dealt", "@flag:life_minutes"};
        state->life_read = 1;
        for (int i = 0; i < 4; ++i) {
            int64_t saved = host->get_i64(host->userdata, names[i], 0);
            state->life_base[i] = saved < 0 || saved > INT64_C(4000000000000) ? 0 : saved;
        }
    }
    host->publish_i64(host->userdata, "life.battles", state->life_base[0] + state->battles);
    host->publish_i64(host->userdata, "life.defeated", state->life_base[1] + state->defeated);
    host->publish_i64(host->userdata, "life.dealt", state->life_base[2] + state->total_dealt);
    {
        int64_t minutes = state->life_base[3] + (int64_t)(state->clock / 3600);
        char life[24];
        int length = text_number(life, 0, 24, minutes / 60);
        length = text_append(life, length, 24, minutes % 60 < 10 ? ":0" : ":");
        text_number(life, length, 24, minutes % 60);
        host->publish_i64(host->userdata, "life.minutes", minutes);
        host->publish_text(host->userdata, "life.time", life);
    }
    /* After a fight, for a few seconds on the field: its length and the gil gained. */
    char recap[TextBytes];
    recap[0] = 0;
    if (!in_battle && state->recap_ticks > 0) {
        --state->recap_ticks;
        used = text_append(recap, 0, TextBytes, "Last fight ");
        used = text_number(recap, used, TextBytes, state->recap_seconds / 60);
        used = text_append(recap, used, TextBytes, state->recap_seconds % 60 < 10 ? ":0" : ":");
        used = text_number(recap, used, TextBytes, state->recap_seconds % 60);
        if (state->recap_gil_start >= 0 && state->gil > state->recap_gil_start) {
            used = text_append(recap, used, TextBytes, "   +");
            used = text_number(recap, used, TextBytes, (int64_t)state->gil - state->recap_gil_start);
            used = text_append(recap, used, TextBytes, " gil");
        }
    }
    /* The newest fight's gil keeps filling in while its recap is on screen. */
    if (!in_battle && state->recap_ticks > 0 && state->history_count && state->recap_gil_start >= 0 &&
        state->gil > state->recap_gil_start)
        state->history[0].gil = state->gil - state->recap_gil_start;
    for (int i = 0; i < HistorySlots; ++i) {
        char row[TextBytes];
        row[0] = 0;
        if (i < state->history_count) {
            const Fight *fight = &state->history[i];
            used = text_number(row, 0, TextBytes, fight->seconds / 60);
            used = text_append(row, used, TextBytes, fight->seconds % 60 < 10 ? ":0" : ":");
            used = text_number(row, used, TextBytes, fight->seconds % 60);
            used = text_append(row, used, TextBytes, "   Dealt ");
            used = text_number(row, used, TextBytes, fight->dealt);
            used = text_append(row, used, TextBytes, "   Taken ");
            used = text_number(row, used, TextBytes, fight->taken);
            if (fight->gil > 0) {
                used = text_append(row, used, TextBytes, "   +");
                used = text_number(row, used, TextBytes, fight->gil);
                used = text_append(row, used, TextBytes, " gil");
            }
        }
        slot_number(host, "hist.", i, ".show", row[0] != 0);
        slot_text(host, "hist.", i, ".text", row);
    }
    host->publish_i64(host->userdata, "hist.none", !state->history_count);
    /* The session's enemy log, for the Enemies page. */
    host->publish_i64(host->userdata, "log.none", !state->log_count);
    host->publish_i64(host->userdata, "log.full", state->log_count == LogSlots);
    for (int i = 0; i < LogSlots; ++i) {
        const LogEntry *entry = &state->log[i];
        int listed = i < state->log_count;
        char row[TextBytes], extra[3 * TextBytes];
        row[0] = extra[0] = 0;
        if (listed) {
            used = text_append(row, 0, TextBytes, "HP ");
            used = text_number(row, used, TextBytes, entry->maximum);
            used = text_append(row, used, TextBytes, "   Met ");
            used = text_number(row, used, TextBytes, entry->met);
            used = text_append(row, used, TextBytes, "   Defeated ");
            text_number(row, used, TextBytes, entry->defeated);
            /* a boss is marked also with details off */
            used = entry->boss ? text_append(extra, 0, (int)sizeof(extra), "Boss") : 0;
            if (state->details && entry->level > 0) {
                used = text_append(extra, used, (int)sizeof(extra), used ? "   Lv " : "Lv ");
                used = text_number(extra, used, (int)sizeof(extra), entry->level);
            }
            if (state->details && entry->weak[0]) {
                used = text_append(extra, used, (int)sizeof(extra), used ? "   Weak: " : "Weak: ");
                used = text_append(extra, used, (int)sizeof(extra), entry->weak);
            }
            if (state->details && entry->resist[0]) {
                used = text_append(extra, used, (int)sizeof(extra), used ? "   Resists: " : "Resists: ");
                used = text_append(extra, used, (int)sizeof(extra), entry->resist);
            }
        }
        slot_number(host, "log.", i, ".show", listed);
        slot_text(host, "log.", i, ".name", listed ? entry->name : "");
        slot_text(host, "log.", i, ".line", row);
        slot_number(host, "log.", i, ".extra_show", extra[0] != 0);
        slot_text(host, "log.", i, ".extra", extra);
    }
    host->publish_i64(host->userdata, "recap.show", recap[0] != 0);
    host->publish_text(host->userdata, "recap.text", recap);
    used = text_append(session, 0, TextBytes, "Battles ");
    used = text_number(session, used, TextBytes, state->battles);
    used = text_append(session, used, TextBytes, "   Defeated ");
    text_number(session, used, TextBytes, state->defeated);
    /* Gil that arrived during a fight or in the recap window after it. */
    if ((in_battle || state->recap_ticks > 0) && state->gil >= 0) {
        if (state->fight_gil_last >= 0 && state->gil > state->fight_gil_last)
            state->fight_gil += state->gil - state->fight_gil_last;
        state->fight_gil_last = state->gil;
    }
    char clock_text[24];
    int64_t whole = (int64_t)(state->clock / 60), fought = state->battle_ticks / 60;
    used = text_number(clock_text, 0, 24, whole / 3600);
    used = text_append(clock_text, used, 24, whole / 60 % 60 < 10 ? ":0" : ":");
    used = text_number(clock_text, used, 24, whole / 60 % 60);
    used = text_append(clock_text, used, 24, whole % 60 < 10 ? ":0" : ":");
    text_number(clock_text, used, 24, whole % 60);
    host->publish_text(host->userdata, "stats.session_time", clock_text);
    used = text_number(clock_text, 0, 24, fought / 60);
    used = text_append(clock_text, used, 24, fought % 60 < 10 ? ":0" : ":");
    text_number(clock_text, used, 24, fought % 60);
    host->publish_text(host->userdata, "stats.battle_time", clock_text);
    host->publish_i64(host->userdata, "stats.dealt", state->total_dealt);
    host->publish_i64(host->userdata, "stats.taken", state->total_taken);
    host->publish_i64(host->userdata, "stats.best", state->best_hit);
    host->publish_i64(host->userdata, "stats.gil", state->fight_gil);
    host->publish_i64(host->userdata, "session.battles", state->battles);
    host->publish_i64(host->userdata, "session.defeated", state->defeated);
    host->publish_i64(host->userdata, "session.show", state->battles > 0 && !recap[0]);
    host->publish_text(host->userdata, "session.text", state->battles > 0 ? session : "");
    for (int i = 0; i < EnemySlots; ++i) {
        Foe *foe = &state->roster[i];
        int present = i < shown;
        slot_number(host, "enemy.", i, ".present", present);
        int weak_now = present && foe->alive && (int64_t)foe->hp * 4 <= foe->maximum;
        slot_number(host, "enemy.", i, ".alive", present && foe->alive);
        /* the name is drawn in one of two colours: exactly one of these is set */
        slot_number(host, "enemy.", i, ".boss_alive", present && foe->alive && foe->boss);
        slot_number(host, "enemy.", i, ".plain_alive", present && foe->alive && !foe->boss);
        slot_number(host, "enemy.", i, ".fine", present && foe->alive && !weak_now);
        slot_number(host, "enemy.", i, ".low", weak_now);
        int flash = present && foe->change_ticks > 0;
        char hit[16];
        hit[0] = 0;
        if (flash) {
            --foe->change_ticks;
            change_text(hit, 16, foe->change);
        }
        slot_number(host, "enemy.", i, ".hurt", flash && foe->change < 0);
        slot_number(host, "enemy.", i, ".healed", flash && foe->change > 0);
        slot_text(host, "enemy.", i, ".hit", hit);
        slot_number(host, "enemy.", i, ".down", present && !foe->alive);
        slot_number(host, "enemy.", i, ".target", present && foe->alive && foe->targeted);
        if (!present) {
            slot_number(host, "enemy.", i, ".note_show", 0);
            continue;
        }
        char name[NameBytes];
        int used = text_append(name, 0, NameBytes - 3, foe->name);
        if (foe->letter > 0 && foe->letter <= 26) {
            name[used++] = ' ';
            name[used++] = (char)('A' + foe->letter - 1);
            name[used] = 0;
        }
        slot_text(host, "enemy.", i, ".name", name);
        slot_number(host, "enemy.", i, ".hp", foe->alive ? foe->hp : 0);
        slot_number(host, "enemy.", i, ".roll", foe->alive ? (foe->bar + 32) / 64 : 0);
        slot_number(host, "enemy.", i, ".max_hp", foe->maximum > 0 ? foe->maximum : 1);
        slot_number(host, "enemy.", i, ".bar", foe->alive ? foe->bar : 0);
        slot_number(host, "enemy.", i, ".bar_max", foe->maximum > 0 ? (int64_t)foe->maximum * 64 : 64);
        /* One line under the bar: ailments always, then the optional details. */
        char note[3 * TextBytes + 32];
        int length = 0;
        note[0] = 0;
        if (foe->alive && foe->ailments[0])
            length = text_append(note, length, (int)sizeof(note), foe->ailments);
        if (foe->alive && foe->buffs[0]) {          /* its helpful conditions, after the ailments */
            if (length) length = text_append(note, length, (int)sizeof(note), "   ");
            length = text_append(note, length, (int)sizeof(note), foe->buffs);
        }
        if (foe->alive && state->details && foe->level > 0) {
            length = text_append(note, length, (int)sizeof(note), length ? "   Lv " : "Lv ");
            length = text_number(note, length, (int)sizeof(note), foe->level);
        }
        if (foe->alive && state->details && (foe->attack > 0 || foe->defense > 0)) {
            length = text_append(note, length, (int)sizeof(note), length ? "   Atk " : "Atk ");
            length = text_number(note, length, (int)sizeof(note), foe->attack);
            length = text_append(note, length, (int)sizeof(note), "   Def ");
            length = text_number(note, length, (int)sizeof(note), foe->defense);
        }
        if (foe->alive && state->details && foe->weak[0]) {
            length = text_append(note, length, (int)sizeof(note), length ? "   Weak: " : "Weak: ");
            length = text_append(note, length, (int)sizeof(note), foe->weak);
        }
        if (foe->alive && state->details && foe->resist[0]) {
            length = text_append(note, length, (int)sizeof(note), length ? "   Resists: " : "Resists: ");
            length = text_append(note, length, (int)sizeof(note), foe->resist);
        }
        slot_number(host, "enemy.", i, ".note_show", length > 0);
        slot_text(host, "enemy.", i, ".note", note);
    }
#else
    (void)state; (void)battle;
    host->publish_i64(host->userdata, "battle.active", 0);
    host->publish_i64(host->userdata, "battle.fallback", in_battle);
#endif
}

/* ---- map view and marker -------------------------------------------------
 *
 * Positions arrive as offsets from the map centre at whole-map scale
 * (dashboard pixels, MarkerSpan across the game's position range), the unit
 * the first version drew the marker in. Everything on the map is kept in that
 * unit and converted when published, so the same numbers serve all zooms.
 *
 * The follower: the game's position may change on every sample or in steps
 * (one per tile). Each time it changes, the marker is sent to the new
 * position over as many samples as passed since the previous change, in a
 * straight line. A position that changes every sample is therefore followed
 * exactly, and a stepped one turns into one even glide instead of a rush and
 * a crawl. The step length is learned from the walk: a gap much longer than
 * the last step means the party had stopped, and the move after a stop takes
 * no longer than a usual step. A change that arrives while a glide is still
 * under way (the two halves of a diagonal step, or motion that starts smooth)
 * redirects the glide and keeps the time it had left, so nothing jumps.
 *
 * The view: zoom level 1 or 2 shows a window of the picture at exactly 2 or
 * 4 dashboard pixels per picture pixel, centred on the marker and kept on the
 * picture. The app snaps a bound view to whole picture pixels, so the window
 * origin is chosen as a whole pixel here and the marker, trail and landmarks
 * are placed from that same origin: they can never drift against the map.
 *
 * Scale. One position unit is one picture pixel: the game's own tests use
 * the picture size as the position range. The whole-map view nevertheless
 * draws positions MarkerSpan (684) wide on a 704 px picture, as every version
 * since the first has; that keeps the 18 px marker inside the panel and puts
 * things at most 10 px towards the centre at the very edge. A zoomed view
 * would multiply that, so it converts back to true picture pixels. */
enum { TrailGap = 14, MapSide = 704, FirstStep = 8, LongStep = 16, StillLimit = 45, JumpSpan = 40 };

static int floor_int(float value) {
    int whole = (int)value;
    return whole > value ? whole - 1 : whole;
}

/* Converts a whole-map offset to an offset in the current view. `snap` puts
 * the point on the middle of its picture pixel (the marker in a zoomed view).
 * Returns 0 when the point is outside the picture shown. */
static int view_place(const Extras *state, float base_x, float base_y, int snap, int *out_x, int *out_y) {
    if (!state->view_k) {
        *out_x = floor_int(base_x + 0.5f);
        *out_y = floor_int(base_y + 0.5f);
        return 1;
    }
    /* the small bias keeps a position that sits exactly on a pixel edge from
     * flickering between two pixels through float rounding */
    float tx = state->view_crop * (0.5f + base_x / MarkerSpan) + 0.02f;
    float ty = state->view_crop * (0.5f + base_y / MarkerSpan) + 0.02f;
    if (snap) {
        tx = floor_int(tx) + 0.5f;
        ty = floor_int(ty) + 0.5f;
    }
    int x = floor_int((tx - state->view_sx) * state->view_k);
    int y = floor_int((ty - state->view_sy) * state->view_k);
    *out_x = x - MapSide / 2;
    *out_y = y - MapSide / 2;
    return x >= 0 && x <= MapSide && y >= 0 && y <= MapSide;
}

static void publish_view(const EdenDsmodHostApi *host, const Extras *state, int level) {
    double zoom = 1.0, cx = 0.5, cy = 0.5;
    if (state->view_n) {
        /* Half a picture pixel of slack on both numbers keeps the app's own
         * truncation on the intended whole pixel. */
        double window = state->view_n + 0.5;
        zoom = state->view_crop / window;
        cx = (state->view_sx + 0.5 + window / 2) / state->view_crop;
        cy = (state->view_sy + 0.5 + window / 2) / state->view_crop;
    }
    if (host->publish_f64) {
        host->publish_f64(host->userdata, "map.zoom", zoom);
        host->publish_f64(host->userdata, "map.cx", cx);
        host->publish_f64(host->userdata, "map.cy", cy);
    }
    /* whole numbers that change exactly when the view does */
    host->publish_i64(host->userdata, "map.sx", state->view_n ? state->view_sx : 0);
    host->publish_i64(host->userdata, "map.sy", state->view_n ? state->view_sy : 0);
    /* the level actually shown: the whole map while there is no marker to follow */
    host->publish_i64(host->userdata, "map.level", state->view_n ? level : 0);
    host->publish_i64(host->userdata, "map.zoomed", state->view_n != 0 && level > 0);
}

static void ease_marker(const EdenDsmodHostApi *host, Extras *state, int visible,
                        int reset, float target_x, float target_y, int crop) {
    int level = host->get_i64 && host->publish_f64 ? (int)host->get_i64(host->userdata, "@flag:zoom", 0) : 0;
    if (level < 0 || level > 2) level = 0;
    host->publish_i64(host->userdata, "minimap.marker", visible);
    if (state->still_ticks < 100000) ++state->still_ticks;
    if (state->scroll_mode) {              /* coming back from a stitched map */
        state->scroll_mode = 0;
        state->marker_valid = 0;
        state->trail_count = 0;
    }
    if (!visible) {
        state->marker_valid = 0;
        state->trail_count = 0;
        state->view_k = state->view_n = 0;
        publish_view(host, state, level);
        for (int i = 1; i < TrailSlots; ++i) slot_number(host, "trail.", i, ".show", 0);
        return;
    }
    float dx = target_x - state->goal_x, dy = target_y - state->goal_y;
    if (reset || !state->marker_valid || dx > JumpSpan || dx < -JumpSpan || dy > JumpSpan || dy < -JumpSpan) {
        state->follow_x = state->from_x = state->goal_x = target_x;
        state->follow_y = state->from_y = state->goal_y = target_y;
        state->follow_span = state->follow_elapsed = 1;
        state->still_ticks = 0;
        state->trail_count = 0;       /* a new place: no dots leading in from the old one */
    } else if (dx != 0 || dy != 0) {
        int gap = state->still_ticks, left = state->follow_span - state->follow_elapsed;
        int usual = state->step_span ? state->step_span : FirstStep;
        if (gap <= 1) {
            state->follow_span = left > 1 ? left : 1;      /* keep what the glide had left */
        } else if (gap > StillLimit) {
            state->follow_span = usual < LongStep ? usual : LongStep;   /* walking on after a stop */
        } else {
            int walking = !state->step_span || gap <= state->step_span * 3 / 2 + 2;
            state->follow_span = walking ? gap : usual < LongStep ? usual : LongStep;
            state->step_span = gap;
        }
        state->follow_elapsed = 0;
        state->from_x = state->follow_x;
        state->from_y = state->follow_y;
        state->goal_x = target_x;
        state->goal_y = target_y;
        state->still_ticks = 0;
    }
    if (state->follow_elapsed < state->follow_span) ++state->follow_elapsed;
    if (state->follow_elapsed >= state->follow_span) {
        state->follow_x = state->goal_x;
        state->follow_y = state->goal_y;
    } else {
        float part = (float)state->follow_elapsed / (float)state->follow_span;
        state->follow_x = state->from_x + (state->goal_x - state->from_x) * part;
        state->follow_y = state->from_y + (state->goal_y - state->from_y) * part;
    }
    state->marker_valid = 1;

    /* the view for this sample */
    int k = level == 1 ? 2 : level == 2 ? 4 : 0;
    int window = k ? MapSide / k : 0;
    if (!k || crop <= window + 1) k = 0;
    state->view_k = k;
    state->view_n = k ? window : 0;
    state->view_crop = crop;
    if (k) {
        int sx = floor_int(crop * (0.5f + state->follow_x / MarkerSpan) + 0.02f) - window / 2;
        int sy = floor_int(crop * (0.5f + state->follow_y / MarkerSpan) + 0.02f) - window / 2;
        int last = crop - window - 1;
        state->view_sx = sx < 0 ? 0 : sx > last ? last : sx;
        state->view_sy = sy < 0 ? 0 : sy > last ? last : sy;
    }
    publish_view(host, state, level);

    /* Breadcrumbs: a dot is dropped each time the marker has moved TrailGap
     * dashboard pixels (in the current view) from the last one. Slot 0 sits
     * under the marker and is not drawn. Kept in 1/16 whole-map pixels. */
    {
        int gap = k ? TrailGap * 16 * MarkerSpan / (k * crop) : TrailGap * 16;
        int here_x = floor_int(state->follow_x * 16), here_y = floor_int(state->follow_y * 16);
        int tx = here_x - state->trail_x[0], ty = here_y - state->trail_y[0];
        if (gap < 16) gap = 16;
        if (!state->trail_count || tx > gap || tx < -gap || ty > gap || ty < -gap) {
            for (int i = TrailSlots - 1; i > 0; --i) {
                state->trail_x[i] = state->trail_x[i - 1];
                state->trail_y[i] = state->trail_y[i - 1];
            }
            state->trail_x[0] = here_x;
            state->trail_y[0] = here_y;
            if (state->trail_count < TrailSlots) ++state->trail_count;
        }
        for (int i = 1; i < TrailSlots; ++i) {
            int x = 0, y = 0;
            int shown = i < state->trail_count &&
                view_place(state, state->trail_x[i] / 16.0f, state->trail_y[i] / 16.0f, 0, &x, &y);
            slot_number(host, "trail.", i, ".show", shown);
            if (!shown) continue;
            slot_number(host, "trail.", i, ".x", x);
            slot_number(host, "trail.", i, ".y", y);
        }
    }
    int x = 0, y = 0;
    view_place(state, state->follow_x, state->follow_y, k != 0, &x, &y);
    host->publish_i64(host->userdata, "minimap.x", x);
    host->publish_i64(host->userdata, "minimap.y", y);
}

/* Places a point of a stitched map (picture pixels) in the current view.
 * `snap` puts it on the middle of its picture pixel. Returns 0 when the point
 * is outside the window shown. The app draws picture column sx + c * n / 704
 * at dashboard column c, so a picture pixel p starts at (p - sx) * 704 / n. */
static int scroll_place(const Extras *state, float px, float py, int snap, int *out_x, int *out_y) {
    if (snap) {
        px = floor_int(px) + 0.5f;
        py = floor_int(py) + 0.5f;
    }
    int x = floor_int((px - state->view_sx) * MapSide / state->view_n);
    int y = floor_int((py - state->view_sy) * MapSide / state->view_n);
    *out_x = x - MapSide / 2;
    *out_y = y - MapSide / 2;
    return x >= 0 && x <= MapSide && y >= 0 && y <= MapSide;
}

/* The marker, trail and view on a stitched map. Everything is in picture
 * pixels: `side` is the picture's size, (cam_x, cam_y) the point the game's
 * minimap camera looks at and (pos_x, pos_y) the party. Nothing is eased
 * here: the game moves both smoothly itself. Zoomed, the window is centred
 * on the party. Without zoom it is 448 pixels around the game's camera, 48
 * less on every side than the 544 the game shows and each fetched picture
 * covers: new ground arrives about twice a second, and that margin is the
 * ground the party covers meanwhile, so the edge ahead is not empty. Where
 * the camera stops at the edge of the map and the party walks on, the window
 * goes with the party for those 48 pixels and so still reaches the edge. */
static void scroll_marker(const EdenDsmodHostApi *host, Extras *state, int reset, int side,
                          float cam_x, float cam_y, float pos_x, float pos_y) {
    int level = host->get_i64 && host->publish_f64 ? (int)host->get_i64(host->userdata, "@flag:zoom", 0) : 0;
    if (level < 0 || level > 2) level = 0;
    if (!state->scroll_mode || reset) state->trail_count = 0;
    state->scroll_mode = 1;
    state->marker_valid = 0;
    if (state->still_ticks < 100000) ++state->still_ticks;
    int window = level == 1 ? MapSide / 2 : level == 2 ? MapSide / 4 : 448;
    if (!host->publish_f64 || side <= window + 1) {
        /* no view to move: show the whole picture */
        state->view_k = state->view_n = 0;
        publish_view(host, state, 0);
        host->publish_i64(host->userdata, "minimap.marker", 0);
        for (int i = 1; i < TrailSlots; ++i) slot_number(host, "trail.", i, ".show", 0);
        return;
    }
    float lead_x = pos_x - cam_x, lead_y = pos_y - cam_y;
    lead_x = lead_x < -48 ? -48 : lead_x > 48 ? 48 : lead_x;
    lead_y = lead_y < -48 ? -48 : lead_y > 48 ? 48 : lead_y;
    float centre_x = level ? pos_x : cam_x + lead_x, centre_y = level ? pos_y : cam_y + lead_y;
    /* the window and the marker round the same way, so the marker does not
     * flicker by a pixel while the map slides under it */
    int sx = floor_int(centre_x + 0.02f) - window / 2;
    int sy = floor_int(centre_y + 0.02f) - window / 2;
    int last = side - window - 1;
    state->view_k = 0;
    state->view_n = window;
    state->view_crop = side;
    state->view_sx = sx < 0 ? 0 : sx > last ? last : sx;
    state->view_sy = sy < 0 ? 0 : sy > last ? last : sy;
    publish_view(host, state, level);
    /* map.level says which zoom label to show; on a stitched map level 0 is
     * a window too, and publish_view has reported it as such */

    /* breadcrumbs, in 1/16 picture pixels, a fixed distance apart on screen */
    int gap = TrailGap * 16 * window / MapSide;
    int here_x = floor_int(pos_x * 16), here_y = floor_int(pos_y * 16);
    int tx = here_x - state->trail_x[0], ty = here_y - state->trail_y[0];
    if (tx > JumpSpan * 16 || tx < -JumpSpan * 16 || ty > JumpSpan * 16 || ty < -JumpSpan * 16)
        state->trail_count = 0;             /* a door or a stair: no line across the map */
    if (!state->trail_count || tx > gap || tx < -gap || ty > gap || ty < -gap) {
        for (int i = TrailSlots - 1; i > 0; --i) {
            state->trail_x[i] = state->trail_x[i - 1];
            state->trail_y[i] = state->trail_y[i - 1];
        }
        state->trail_x[0] = here_x;
        state->trail_y[0] = here_y;
        if (state->trail_count < TrailSlots) ++state->trail_count;
        state->still_ticks = 0;
    }
    for (int i = 1; i < TrailSlots; ++i) {
        int x = 0, y = 0;
        int shown = i < state->trail_count &&
            scroll_place(state, state->trail_x[i] / 16.0f, state->trail_y[i] / 16.0f, 0, &x, &y);
        slot_number(host, "trail.", i, ".show", shown);
        if (!shown) continue;
        slot_number(host, "trail.", i, ".x", x);
        slot_number(host, "trail.", i, ".y", y);
    }
    int x = 0, y = 0;
    int visible = scroll_place(state, pos_x + 0.02f, pos_y + 0.02f, 1, &x, &y);
    host->publish_i64(host->userdata, "minimap.marker", visible);
    host->publish_i64(host->userdata, "minimap.x", x);
    host->publish_i64(host->userdata, "minimap.y", y);
}

/* How close the next random encounter is, from the game's own counter: the
 * game draws a target, adds to a counter as the party walks (by an amount
 * that depends on the map and the ground, so not one per step), and starts a
 * fight when the counter reaches the target. The game keeps these numbers,
 * unchanged, on maps where no fight can happen and while encounters are
 * switched off, so the bar is shown only once the counter has been seen to
 * move on the current map. It is information the game hides, so it also
 * needs the details switch. `reset` is a map change. */
static void publish_encounter(const EdenDsmodHostApi *host, Extras *state, uint64_t monitor,
                              int allowed, int reset) {
    int show = 0, value = 0, most = 1;
    if (reset) state->lot_seen = state->lot_moved = 0;
#if FEATURE_ENCOUNTER
    if (allowed && monitor) {
        uint64_t lot = pointer(host, pointer(host, monitor + MonitorHandle) + FieldEncounter);
        uint8_t enabled = 0;
        int range[2] = {0, 0}, target = 0, counter = -1;
        if (lot && read_value(host, lot + LotEnable, &enabled, 1) && enabled == 1 &&
            read_value(host, lot + LotRange, range, sizeof(range)) &&
            read_value(host, lot + LotTarget, &target, sizeof(target)) &&
            read_value(host, lot + LotCounter, &counter, sizeof(counter)) &&
            range[0] > 0 && range[0] <= range[1] && range[1] <= 100000 &&
            target > 0 && target <= 100000 && counter >= 0) {
            if (state->lot_seen && counter != state->lot_last) state->lot_moved = 1;
            state->lot_seen = 1;
            state->lot_last = counter;
            if (state->lot_moved && host->get_i64 && host->get_i64(host->userdata, "@flag:details", 0)) {
                show = 1;
                most = target;
                value = counter > target ? target : counter;
            }
        }
    }
#else
    (void)monitor; (void)allowed;
#endif
    host->publish_i64(host->userdata, "encounter.show", show);
    host->publish_i64(host->userdata, "encounter.value", value);
    host->publish_i64(host->userdata, "encounter.max", most);
}

/* ---- the map's title ----------------------------------------------------
 *
 * The title the game shows for the current map (MapModel.GetTitleId: the
 * map's own Map row, string column map_title, nothing for the key "None"),
 * looked up in the message table: a floor or room name in a dungeon, the
 * name of a town. Nothing on the world map. Read once per map, when the map
 * number changes, and again every LandmarkPeriod while the way to it is not
 * there yet. An empty title leaves the header's plain "Minimap"; the last
 * title is not kept across maps, so a wrong name is never shown.
 *
 * The map number changes a moment before the game sets up the new map, so
 * for a while after a change the controller still holds the map just left.
 * The row it holds at the change (whether or not that row was ever taken as a
 * title, and also when the party comes back after a load) is not taken for
 * the new number until TitleStaleWait reads have passed (going back into the
 * same map quickly is the only way to meet it again then). */
enum { TitleStaleWait = 6 };

#if FEATURE_MAPINFO && FEATURE_ENEMIES
/* The Map row the controller holds now, or 0 while the way to it is not there. */
static uint64_t current_map_row(const EdenDsmodHostApi *host, uint64_t monitor) {
    uint64_t field = pointer(host, monitor + MapMonitorHandle);
    uint64_t model = pointer(host, pointer(host, field + MapFieldManager) + MapCurrentModel);
    return pointer(host, model + MapModelMaster);
}
#endif

static void publish_map_title(const EdenDsmodHostApi *host, Extras *state, uint64_t monitor,
                              int map_id, int have_party, int in_battle, uint64_t now) {
#if FEATURE_MAPINFO && FEATURE_ENEMIES
    if (!have_party || map_id <= 0) {
        /* the rows seen so far are kept: the party may come back (a save
         * loaded) while the controller still holds the old map */
        state->map_title[0] = 0;
        state->title_map = state->title_done = state->title_wait = 0;
    } else {
        if (map_id != state->title_map) {
            /* the row in place right now belongs to the map just left; with
             * no way to it yet, the last row known stands in for it */
            uint64_t held = current_map_row(host, monitor);
            state->title_stale = held ? held : state->title_master ? state->title_master : state->title_stale;
            state->title_map = map_id;
            state->map_title[0] = 0;
            state->title_done = state->title_wait = 0;
            state->title_master = 0;
            state->title_tick = now;
        }
        if (!state->title_done && now >= state->title_tick) {
            state->title_tick = now + LandmarkPeriod;
            uint64_t model = pointer(host, pointer(host, pointer(host, monitor + MapMonitorHandle) +
                                                   MapFieldManager) + MapCurrentModel);
            uint64_t master = pointer(host, model + MapModelMaster);
            if (master && (master != state->title_stale || ++state->title_wait > TitleStaleWait)) {
                uint8_t world = 0;
                uint16_t key[KeyUnits];
                uint64_t strings = pointer(host, master + MasterStrings);
                uint64_t id = integer(host, strings + ArrayCount) > MapTitleIndex ?
                    pointer(host, strings + ArrayData + (size_t)MapTitleIndex * 8) : 0;
                int length = string_units(host, id, key, KeyUnits);
                int none = length == 4 && key[0] == 'N' && key[1] == 'o' && key[2] == 'n' && key[3] == 'e';
                state->title_master = master;
                state->title_done = 1;
                read_value(host, model + MapModelWorld, &world, 1);
                if (!world && length && !none) message_text(host, id, state->map_title, NameBytes);
            }
        }
    }
#else
    (void)monitor; (void)map_id; (void)have_party; (void)now;
#endif
    int shown = state->map_title[0] != 0 && !in_battle;
    host->publish_text(host->userdata, "map.title", state->map_title);
    host->publish_i64(host->userdata, "map.title_show", shown);
    host->publish_i64(host->userdata, "map.title_or_battle", shown || in_battle);
}

/* ---- world-map landmarks ------------------------------------------------ */

enum { LandmarkUnvisited = 4 };

static void clear_landmarks(Extras *state) {
    state->landmark_count = 0;
    state->vehicle_count = 0;
    state->near_vehicle = 0;
    state->places_total = state->places_visited = 0;
    state->near_point = 0;
    state->area_point = 0;
    state->area_tick = 0;
    state->area_seen = 0;
    state->near_name[0] = state->near_shops[0] = 0;
    state->landmark_tick = 0;
}

#if FEATURE_LANDMARKS && FEATURE_ENEMIES && FEATURE_VEHICLES
/* Parked vehicles: the world map's own transportation monitors (the game's
 * GPS draws its vehicle icons from them), in the player marker's UI space. A
 * monitor counts only while the game watches it and its vehicle object is
 * alive: a vehicle on the other world (IV, V) keeps a stale position. The one
 * the party rides is left out (the marker is the party); on foot the game's
 * current transport is of type 1 (GpsPlayerMonitor.UseTrasnportationId). */
static void find_vehicles(const EdenDsmodHostApi *host, Extras *state, uint64_t ui, uint64_t monitor, int crop) {
    state->vehicle_count = 0;
    uint64_t list = pointer(host, ui + VehicleList);
    uint64_t array = pointer(host, list + ListArray);
    int count = integer(host, list + ListCount);
    if (!list || !array || count < 0 || count > VehicleScan || integer(host, array + ArrayCount) < count) return;
    uint64_t current = pointer(host, pointer(host, monitor + PlayerTransportHandle) + TransportCurrent);
    int riding = current && integer(host, current + TransportInfoType) != 1 ?
        integer(host, current + TransportInfoId) : 0;
    for (int i = 0; i < count && state->vehicle_count < VehicleSlots; ++i) {
        uint64_t vehicle = pointer(host, array + ArrayData + (size_t)i * 8);
        uint64_t entity = pointer(host, vehicle + EntityMonitorEntity), native = 0;
        uint8_t watched = 0;
        float position[2] = {0};
        if (!vehicle || !entity || !read_value(host, vehicle + VehicleMonitoring, &watched, 1) || watched != 1 ||
            !read_value(host, entity + UnityCachedPtr, &native, sizeof(native)) || !native ||
            (riding && integer(host, vehicle + VehicleTransportId) == riding) ||
            !read_value(host, vehicle + MonitorPosition, position, sizeof(position))) continue;
        float x = position[0] - WorldSide / 2, y = position[1] - WorldSide / 2;
        if (x < -crop / 2 || x > crop / 2 || y < -crop / 2 || y > crop / 2) continue;
        int slot = state->vehicle_count++;
        state->vehicle_monitor[slot] = vehicle;
        state->vehicle_fx[slot] = x * MarkerSpan / crop;
        state->vehicle_fy[slot] = y * MarkerSpan / crop;
        state->vehicle_x[slot] = (int)(x * MarkerSpan / crop);
        state->vehicle_y[slot] = (int)(y * MarkerSpan / crop);
    }
}
#endif

/* Lists the places on the game's own world-map overlay. The game enables
 * every point from the start (seen on the device: squares everywhere in a new
 * game) and keeps a separate "visited" flag per point, which it reads from its
 * own progress flags when it builds the list. A point not yet visited is shown
 * as a plain grey square with no name, shops or chest count. Positions use the
 * same UI space as the player marker. Parked vehicles are looked for at the
 * same time; the nearest one is named like a place when no place is nearer. */
static void publish_landmarks(const EdenDsmodHostApi *host, Extras *state, uint64_t ui, uint64_t monitor,
                              int active, int reset, uint64_t now, int crop,
                              float player_x, float player_y, int player_known, int area_id) {
#if FEATURE_LANDMARKS && FEATURE_ENEMIES
    /* area_id: the place the party is inside (0 on the world map or when unknown) */
    if (!active && area_id > 0) {
        /* Inside a place: its line stays through doors and stairs. The game
         * rebuilds its point list on a map change, so look again shortly. */
        state->landmark_count = state->places_total = state->places_visited = 0;
        if (reset && state->area_seen == area_id) state->area_tick = now + LandmarkPeriod;
    } else if (reset || !active) {
        clear_landmarks(state);
    }
    if (!active) state->vehicle_count = 0;
    if (active && now >= state->landmark_tick) {
        state->landmark_tick = now + LandmarkPeriod;
        state->landmark_count = 0;
        state->places_total = state->places_visited = 0;
        uint64_t points = pointer(host, pointer(host, ui + GpsOverlay) + OverlayPoints);
        int count = integer(host, points + ArrayCount);
        if (!points || count < 0 || count > 256) count = 0;
        for (int i = 0; i < count; ++i) {
            uint64_t point = pointer(host, points + ArrayData + (size_t)i * 8);
            uint8_t enabled = 0, icon_off = 1, visited = 0;
            float position[2] = {0};
            if (!point || !read_value(host, point + PointEnabled, &enabled, 1) ||
                !read_value(host, point + PointIconOff, &icon_off, 1) ||
                !read_value(host, point + PointVisited, &visited, 1) ||
                enabled != 1 || icon_off != 0 ||
                !read_value(host, point + PointPosition, position, sizeof(position))) continue;
            int kind = 0, icon = integer(host, point + PointIcon);
            for (size_t row = 0; row < sizeof(icon_kinds) / sizeof(*icon_kinds); ++row)
                if (icon_kinds[row].id == icon) kind = icon_kinds[row].kind;
            float x = position[0] - WorldSide / 2, y = position[1] - WorldSide / 2;
            if (!kind || x < -crop / 2 || x > crop / 2 || y < -crop / 2 || y > crop / 2) continue;
            ++state->places_total;        /* every place counts, also past the squares shown */
            state->places_visited += visited == 1;
            if (state->landmark_count == LandmarkSlots) continue;
            int slot = state->landmark_count++;
            state->landmark_point[slot] = point;
            state->landmark_kind[slot] = visited == 1 ? kind : LandmarkUnvisited;
            state->landmark_fx[slot] = x * MarkerSpan / crop;
            state->landmark_fy[slot] = y * MarkerSpan / crop;
            state->landmark_x[slot] = (int)(x * MarkerSpan / crop);
            state->landmark_y[slot] = (int)(y * MarkerSpan / crop);
        }
#if FEATURE_VEHICLES
        find_vehicles(host, state, ui, monitor, crop);
#endif
    }
    uint64_t nearest = 0;
    int near_vehicle = 0;
    if (active && player_known) {
        int px = (int)(player_x * MarkerSpan / crop), py = (int)(player_y * MarkerSpan / crop);
        int best = NearRadius * NearRadius + 1;
        for (int i = 0; i < state->landmark_count; ++i) {
            int dx = state->landmark_x[i] - px, dy = state->landmark_y[i] - py;
            if (state->landmark_kind[i] != LandmarkUnvisited && dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                nearest = state->landmark_point[i];
            }
        }
#if FEATURE_VEHICLES
        for (int i = 0; i < state->vehicle_count; ++i) {   /* a place at the same distance wins */
            int dx = state->vehicle_x[i] - px, dy = state->vehicle_y[i] - py;
            if (dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                nearest = state->vehicle_monitor[i];
                near_vehicle = 1;
            }
        }
#endif
    }
#if FEATURE_AREAINFO
    /* Inside a town or dungeon: the world-map point that leads here names the
     * place and carries its shop and chest lines. */
    if (!active && area_id > 0) {
        if (now >= state->area_tick || state->area_seen != area_id) {
            state->area_tick = now + LandmarkPeriod * 3;
            state->area_seen = area_id;
            state->area_point = 0;
            uint64_t points = pointer(host, pointer(host, ui + GpsOverlay) + OverlayPoints);
            int count = integer(host, points + ArrayCount);
            if (!points || count < 0 || count > 256) count = 0;
            for (int i = 0; i < count && !state->area_point; ++i) {
                uint64_t point = pointer(host, points + ArrayData + (size_t)i * 8);
                if (point && integer(host, point + PointAreaId) == area_id) state->area_point = point;
            }
        }
        nearest = state->area_point;
    }
#else
    (void)area_id;
#endif
    if (nearest != state->near_point) {
        state->near_point = nearest;
        state->near_vehicle = near_vehicle;
        state->near_name[0] = state->near_shops[0] = 0;
#if FEATURE_VEHICLES
        if (nearest && near_vehicle)       /* a vehicle: its name, nothing more */
            message_text(host, pointer(host, nearest + VehicleMessageId), state->near_name, NameBytes);
#endif
        if (nearest && !near_vehicle) {
            message_text(host, pointer(host, nearest + PointName), state->near_name, NameBytes);
            uint64_t signs[12];
            int count = list_read(host, pointer(host, nearest + PointShops), signs, 12);
            int used = 0;
            uint32_t seen = 0;
            for (int i = 0; i < count; ++i) {
                int type = master_int(host, signs[i], ShopSignTypeIndex);
                const char *label = LABEL(shop_labels, type);
                if (!label || type < 0 || type > 31 || (seen & (1u << type))) continue;
                seen |= 1u << type;
                if (used) used = text_append(state->near_shops, used, TextBytes, ", ");
                used = text_append(state->near_shops, used, TextBytes, label);
            }
        }
    }
    char chests[40];
    chests[0] = 0;
#if FEATURE_TREASURE
    if (nearest && !state->near_vehicle) {
        /* The game's own counter for the place, shown as it shows it. */
        int most = integer(host, nearest + PointTreasure + TreasureMax);
        int have = integer(host, nearest + PointTreasure + TreasureValue);
        if (most >= 1 && most <= 999 && have >= 0 && have <= most) {
            int length = text_append(chests, 0, 40, "Chests ");
            length = text_number(chests, length, 40, have);
            length = text_append(chests, length, 40, " / ");
            text_number(chests, length, 40, most);
        }
    }
#endif
    host->publish_i64(host->userdata, "landmark.chests_known", chests[0] != 0 && state->near_name[0]);
    host->publish_text(host->userdata, "landmark.chests", chests);
    char progress[40];
    progress[0] = 0;
    if (active && state->places_total > 0) {
        int length = text_append(progress, 0, 40, "Visited ");
        length = text_number(progress, length, 40, state->places_visited);
        length = text_append(progress, length, 40, " of ");
        text_number(progress, length, 40, state->places_total);
    }
    host->publish_i64(host->userdata, "landmark.progress_show", progress[0] != 0);
    host->publish_text(host->userdata, "landmark.progress", progress);
    host->publish_i64(host->userdata, "landmark.any", state->landmark_count > 0);
    host->publish_i64(host->userdata, "landmark.near", nearest && state->near_name[0]);
    host->publish_i64(host->userdata, "landmark.shops_known", nearest && state->near_shops[0]);
    host->publish_text(host->userdata, "landmark.name", state->near_name);
    host->publish_text(host->userdata, "landmark.shops", state->near_shops);
    int place_x[LandmarkSlots], place_y[LandmarkSlots];
    for (int i = 0; i < LandmarkSlots; ++i) {
        int kind = i < state->landmark_count ? state->landmark_kind[i] : 0;
        /* a square outside a zoomed view is not drawn */
        if (kind && state->view_k) {
            if (!view_place(state, state->landmark_fx[i], state->landmark_fy[i], 0,
                            &place_x[i], &place_y[i])) kind = 0;
        } else if (kind) {                /* whole map: exactly where every version drew it */
            place_x[i] = state->landmark_x[i];
            place_y[i] = state->landmark_y[i];
        }
        slot_number(host, "lm.", i, ".place", kind == 1);
        slot_number(host, "lm.", i, ".exit", kind == 2);
        slot_number(host, "lm.", i, ".gate", kind == 3);
        slot_number(host, "lm.", i, ".dim", kind == LandmarkUnvisited);
        if (!kind) continue;
        slot_number(host, "lm.", i, ".x", place_x[i]);
        slot_number(host, "lm.", i, ".y", place_y[i]);
    }
#if FEATURE_VEHICLES
    /* white squares, also hidden outside a zoomed view */
    for (int i = 0; i < VehicleSlots; ++i) {
        int x = 0, y = 0, shown = i < state->vehicle_count;
        if (shown && state->view_k) {
            shown = view_place(state, state->vehicle_fx[i], state->vehicle_fy[i], 0, &x, &y);
        } else if (shown) {
            x = state->vehicle_x[i];
            y = state->vehicle_y[i];
        }
        slot_number(host, "veh.", i, ".show", shown);
        if (!shown) continue;
        slot_number(host, "veh.", i, ".x", x);
        slot_number(host, "veh.", i, ".y", y);
    }
    host->publish_i64(host->userdata, "vehicle.any", state->vehicle_count > 0);
#endif
    (void)monitor;
#else
    (void)host; (void)state; (void)ui; (void)monitor; (void)active; (void)reset; (void)now; (void)crop;
    (void)player_x; (void)player_y; (void)player_known; (void)area_id;
#endif
}
