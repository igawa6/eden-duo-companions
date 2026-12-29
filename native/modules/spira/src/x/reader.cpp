#include "reader.h"
#include "loadout/read.h"
#include "dialogue/window.h"
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace spira::x {
namespace {
// SaveData and PlySave relative fields, corroborated on Switch. The file header
// is not part of the live data. See tests/x/README.md for the layout sources.
constexpr size_t party = 0x3d58, primers = 0x3d10, gil = 0x3d48, config = 0x3d0c;
constexpr dialogue::Window event_line{0x393acea0, 0x1e0, 0x98, 0, true, live_offset + 0x634c};
constexpr size_t clock_offset = 0xbc, story = 0xbec;
constexpr size_t actors = 0x55cc, stride = 0x94, cap = 0x3a;
constexpr size_t normal = Progress::heroes, records = 8;
static_assert(live_offset + actors + records * stride <= data_size);
constexpr const char* names[records] = {
    "Tidus", "Yuna", "Auron", "Kimahri", "Wakka", "Lulu", "Rikku", "Seymour"
};

uint16_t word(const uint8_t* b) {
    return uint16_t(b[0]) | uint16_t(b[1]) << 8;
}
uint32_t dword(const uint8_t* b) {
    return uint32_t(word(b)) | uint32_t(word(b + 2)) << 16;
}

bool health(const uint8_t* p) {
    const uint32_t hp = dword(p + 0x24), mp = dword(p + 0x28);
    return hp > 0 && hp <= 99999 && mp <= 9999 &&
           dword(p + 0x1c) <= hp && dword(p + 0x20) <= mp &&
           p[cap] == 100 && p[0x39] <= p[cap];
}

// Use only bytes already sampled for HP/MP. Optional fields can be in
// transition while the party is valid. Do not discard the formation or
// carry results forward from a previous save when a check fails.
Progress read_progress(unsigned id, const uint8_t* p) {
    Progress out;
    if (id >= normal) return out;
    out.hero = uint8_t(id);
    std::copy_n(p + 0x2f, out.stats.size(), out.stats.begin());
    const uint32_t total = dword(p + 0x14), carried = dword(p + 0x18);
    if (p[0x3b] <= 99 && p[0x3c] <= 101 && total <= Progress::ap_limit && carried <= total) {
        out.levels = int8_t(p[0x3b]);
        out.spent = p[0x3c];
        out.total = total;
        out.carried = carried;
    }
    // The tail of the 20-entry table is for unused modes and summons.
    // A counter can reach zero before the learned bit is awarded.
    const uint32_t learned = dword(p + 0x88);
    if (p[0x38] < Progress::modes && (learned & (1u << p[0x38])) &&
        !(learned >> Progress::modes)) {
        out.drive = int8_t(p[0x38]);
        out.learned = learned;
        for (unsigned i = 0; i < Progress::modes; ++i)
            out.remaining[i] = word(p + 0x60 + 2 * i);
    }
    return out;
}

struct FieldInfo {
    uint32_t settings = 0;
    uint32_t phase = UINT32_MAX;
    unsigned known = 0;
};

// Equipment is stored separately from the consumables. Require the owner
// and the player's slot index to agree for every equipped piece. Supply only
// the current roster, never hidden equipment or future members' starting gear.
template<class Read>
bool equipment(const Read& read, const uint8_t* players, Frame& frame) {
    using loadout::Kind;
    constexpr size_t start = 0x449c, width = 22, capacity = 200;
    static_assert(start + width * capacity == actors);
    uint8_t bag[width * capacity];
    if (!loadout::read_detail::stable(read, start, bag)) return false;
    auto& out = frame.loadout;
    uint16_t wearers = 0;
    int8_t party_index[normal];
    for (size_t id = 0; id < normal; ++id) {
        party_index[id] = -1;
        for (int i = 0; i < frame.count; ++i) {
            if (names[id] != frame.party[i].name) continue;
            uint8_t check[3];
            const auto at = id * stride + 0x2c;
            if (!read(actors + at, check, sizeof check) ||
                std::memcmp(players + at, check, sizeof check)) return false;
            party_index[id] = int8_t(i);
            wearers |= uint16_t(1u << i);
        }
    }

    int count = 0;
    for (unsigned slot = 0; slot < capacity; ++slot) {
        const auto* row = bag + slot * width;
        const unsigned owner = row[4];
        if (!(row[2] & 1) || (row[3] & 2) || owner >= normal || party_index[owner] < 0)
            continue;
        const auto id = word(row);
        if (id < 0x5000 || id > 0x50a9 || row[5] > 1 || row[11] > 4) return false;
        const bool worn = row[6] != 0xff;
        if ((worn && row[6] != owner) ||
            worn != (players[owner * stride + 0x2d + row[5]] == slot)) return false;
        auto& g = out.gear[count++];
        g.id = id;
        g.kind = row[5] ? Kind::Armor : Kind::Weapon;
        g.quantity = 1;
        g.owner = party_index[owner];
        g.wearer = worn ? g.owner : -1;
        g.character = uint8_t(owner);
        g.slot = uint8_t(slot);
        g.slots = row[11];
        for (unsigned i = 0; i < g.slots; ++i) {
            const auto ability = word(row + 14 + i * 2);
            if (loadout::read_detail::vacant(ability)) continue;
            if (ability < 0x8000 || ability > 0x8080) return false;
            g.abilities[i] = ability;
        }
    }
    std::sort(out.gear, out.gear + count, [](const auto& a, const auto& b) {
        if (a.wearer < 0 || b.wearer < 0) {
            if (a.wearer == b.wearer) return a.slot < b.slot;
            return a.wearer >= 0;
        }
        if (a.wearer != b.wearer) return a.wearer < b.wearer;
        return a.kind < b.kind;
    });
    out.wearers = wearers;
    out.gear_count = count;
    return true;
}

void inventory(const EdenDsmodHostApi& h, uint64_t address, Frame& frame,
               const uint8_t* players, const uint8_t* lineup, uint32_t phase,
               bool with_loadout, bool with_captures) {
    const auto read = [&](size_t offset, void* data, size_t size) {
        constexpr auto span = actors + records * stride;
        return offset < span && size <= span - offset &&
               h.read_memory(h.userdata, address + offset, data, size);
    };
    if (with_loadout) {
        loadout::read_detail::items<112>(read, 0x3ecc, frame.loadout);
        frame.loadout.gear_known = equipment(read, players, frame);
    }
    if (with_captures) {
        // The arena menu order differs from the capture counter order.
        // Two unused indices are skipped by the catalog.
        uint8_t counts[captures::Arena::span];
        if (loadout::read_detail::stable(read, 0x420c, counts)) {
            auto& arena = frame.arena;
            arena.known = true;
            for (int i = 0; i < arena.span; ++i) {
                if (i == 43 || i == 59) continue;
                if (counts[i] > 10) { arena = {}; break; }
                arena.counts[i] = counts[i];
            }
        }
    }
    // A load or combat transition can replace otherwise valid tables.
    uint8_t ids[20], room[2], event[2], current[4];
    if (!read(party, ids, sizeof ids) || std::memcmp(ids, lineup, sizeof ids) ||
        !read(0, room, sizeof room) || word(room) != frame.location ||
        !read(story, event, sizeof event) || word(event) != frame.story ||
        !h.read_memory(h.userdata, address - 0x30, current, sizeof current) ||
        dword(current) != phase) {
        frame.loadout = {};
        frame.arena = {};
    }
}

bool field(const EdenDsmodHostApi& h, uint64_t address, Frame& value, FieldInfo& info,
           bool with_loadout, bool with_captures) {
    // The caller bounds the span against its guest mapping. The SDK can fail a
    // read when the guest unmaps memory between consecutive samples.
    uint8_t players[records * stride], common[party + 20 - config];
    uint8_t head[clock_offset + 4], progress[2];
    if (!h.read_memory(h.userdata, address + actors, players, sizeof players)) return false;
    for (size_t i = 0; i < normal; ++i)
        if (!health(players + i * stride)) return false;
    if (!h.read_memory(h.userdata, address + config, common, sizeof common) ||
        !h.read_memory(h.userdata, address, head, sizeof head) ||
        !h.read_memory(h.userdata, address + story, progress, sizeof progress)) return false;

    const uint8_t* lineup = common + (party - config);
    const uint32_t seconds = dword(head + clock_offset);
    const uint32_t money = dword(common + (gil - config));
    if (seconds > INT32_MAX || money > 999999999) return false;
    // A serialized copy has a summary that repeats the lineup, clock and
    // gil immediately before the record. In the live state the clock's
    // position in that summary holds the current game phase instead.
    uint8_t header[24];
    if (!h.read_memory(h.userdata, address - 0x40, header, sizeof header)) return false;
    if (std::memcmp(header + 5, lineup, 3) == 0 &&
        dword(header + 0x10) == seconds && dword(header + 0x14) == money) return false;
    info.phase = dword(header + 0x10);

    value.game = Game::X;
    // This is the field roster. The save's battle_status_sys bit can remain
    // set out of combat. A battle requires its separate, live actor records.
    value.mode = Mode::Unknown;
    value.gil = money;
    value.primers = dword(common + (primers - config)) & 0x03ffffffu;
    value.play_seconds = int(seconds);
    value.location = word(head);
    value.story = word(progress);
    // The title and load screens initialize a valid-looking party with a
    // running clock. Room zero can already be playable on a new game.
    if (value.location == 23 || value.location == 348 || value.location == 349)
        return false;

    unsigned seen = 0;
    for (int i = 0; i < 20; ++i) {
        const unsigned who = lineup[i];
        if (who == 255) continue;
        if (who >= 18 || (seen & (1u << who))) return false;
        seen |= 1u << who;
        if (who >= records) continue; // Summons have separate battle records.
        const uint8_t* p = players + who * stride;
        // Bit 0 means present now. Bit 4 can stay set long after a
        // member leaves. Never reveal a historical or unjoined reserve.
        if (!(p[0x2c] & 1)) {
            if (i < 3) return false; // A front line in transition.
            continue;
        }
        if (!health(p)) return false;
        Member& m = value.party[value.count++];
        m.name = names[who];
        m.active = i < 3;
        m.hp = dword(p + 0x1c);
        m.mp = dword(p + 0x20);
        m.max_hp = dword(p + 0x24);
        m.max_mp = dword(p + 0x28);
        m.gauge = p[0x39];
        m.growth = read_progress(who, p);
        if (!m.hp) m.status = "KO";
    }
    if (!value.count || !value.party[0].active) return false;
    info.settings = dword(common);
    if (with_loadout || with_captures)
        inventory(h, address, value, players, lineup, info.phase, with_loadout, with_captures);
    // A past member can speak on screen after leaving the formation.
    // Never add them to the roster on this evidence alone.
    for (size_t id = 0; id < records; ++id)
        if (players[id * stride + 0x2c] & 0x11) info.known |= 1u << id;
    return true;
}

// The actor array is allocated afresh for each battle. Its owner and the
// game phase live at stable offsets in this build. Check both again after
// the reads to discard a sample that straddles an encounter transition.
void battle(const EdenDsmodHostApi& h, const NroData& module, Frame& frame) {
    constexpr uint64_t owner = live_offset - 0x1e20;
    constexpr uint64_t phase = live_offset - 0x30;
    constexpr uint64_t ram = 0x554, row = 0xfd0;
    constexpr size_t max_hp = 0x54, gauge = 0x7c, hp = 0x90;
    constexpr size_t conditions = 0xc6, extra = 0xd6, end = extra + 2;
    constexpr uint64_t span = ram + row * (records - 1) + end;
    const auto actor_array = [&]() -> uint64_t {
        uint8_t p[8];
        if (!h.read_memory(h.userdata, module.begin() + owner, p, sizeof p)) return 0;
        return dword(p) | (uint64_t(dword(p + 4)) << 32);
    };
    const auto first = actor_array();
    if (!first || (first & 7) || first < module.begin() || first >= module.end() ||
        span > module.end() - first || !h.is_mapped(h.userdata, first, span)) return;

    Frame result = frame;
    for (int i = 0; i < result.count; ++i) {
        auto& m = result.party[i];
        if (!m.active) continue;
        size_t id = 0;
        while (id < records && names[id] != m.name) ++id;
        if (id == records) return;
        // Only the active, joined field members can receive combat stats.
        // A missing or mismatched row invalidates the whole formation.
        uint8_t values[end - max_hp];
        if (!h.read_memory(h.userdata, first + ram + row * id + max_hp,
                           values, sizeof values)) return;
        if (dword(values) != m.max_hp || dword(values + 4) != m.max_mp ||
            values[gauge - max_hp + 1] != 100 || values[gauge - max_hp] > 100) return;
        m.hp = dword(values + (hp - max_hp));
        m.mp = dword(values + (hp - max_hp + 4));
        if (m.hp > m.max_hp || m.mp > m.max_mp) return;
        m.gauge = values[gauge - max_hp];
        m.status = m.hp ? nullptr : "KO";
        // Defend was observed toggling for the acting character only.
        // Keep KO authoritative and ignore contradictory or reserved bits.
        const unsigned flags = word(values + (conditions - max_hp));
        const unsigned extended = word(values + (extra - max_hp));
        if (m.hp && !(flags & 0xf001) && !(extended & 0x8000) && (extended & (1u << 11)))
            m.status = "Defend";
    }
    uint8_t current[4];
    if (actor_array() != first ||
        !h.read_memory(h.userdata, module.begin() + phase, current, sizeof current) ||
        dword(current) != 8) return;
    result.mode = Mode::Battle;
    frame = result;
}
} // namespace

bool Reader::sample(const EdenDsmodHostApi& h, Frame& out, bool with_loadout,
                    const NroData* previous, bool with_captures) {
    if (!module_.sample(h, program_id, previous) || !program_loaded())
        return false;

    Frame next;
    FieldInfo info;
    if (!field(h, module_.begin() + live_offset, next, info, with_loadout, with_captures)) return false;
    if (info.phase == 8) battle(h, module_, next);
    // The event caption window is separate from the script data. Only
    // the selected page of an open window can enter dialogue history.
    if (info.settings & (1u << 9)) {
        const char* known[records]{};
        for (size_t id = 0; id < records; ++id)
            if (info.known & (1u << id)) known[id] = names[id];
        const bool show_name = (info.settings & (1u << 5)) != 0;
        auto window = event_line;
        if (!show_name) window.name_slots = 0;
        Utterance spoken{};
        if (dialogue::visible(h, module_.begin(), module_.end(), window, spoken,
                              known, records)) {
            if (!show_name)
                std::memset(spoken.speaker, 0, sizeof spoken.speaker);
            next.line = spoken;
        }
    }
    out = next;
    return true;
}
} // namespace spira::x
