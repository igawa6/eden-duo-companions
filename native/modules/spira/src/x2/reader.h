#pragma once

#include "live.h"
#include "loadout/read.h"
#include "dialogue/codec.h"
#include "x/nro.h"
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace spira::x2 {
namespace detail {
using Address = std::uint64_t;

// The X-2 program is loaded independently from the launcher and X.
// The remaining 16 bytes are zero and participate in the comparison.
inline constexpr uint8_t kModuleBuild[32] = {
    0x9a, 0xbe, 0x8e, 0x20, 0x8a, 0x2a, 0xa1, 0x47,
    0xb8, 0x3c, 0x96, 0x5c, 0x88, 0x59, 0x29, 0x51
};
constexpr Address kImageSize = 0x138b000, kWritableSize = 0x395d3000;
constexpr Address kLiveHealth = 0x38732c3c; // From the writable segment start.
// A writable program slot owns the current combat allocation. Within
// that allocation, actor rows follow player IDs across formation changes.
constexpr Address kOwnerBeforeState = 0x750, kActorMax = 0x3b8, kActorStride = 0x1868;

// SaveData offsets. The serialized header is absent from the live object.
// Tests and public layout references are in tests/x2/README.md.
constexpr std::size_t kPly = 0x81b0, kHealth = kPly + 0x1c, kStride = 0x80;
constexpr std::size_t kConfig = 0x77d0, kSlots = 0x77e8, kPrimers = 0x77d4, kGil = 0x77d8;
constexpr std::size_t kInventory = 0x780c, kChapter = 0x114c, kStory = 0xbec;
constexpr std::size_t kSize = 2 * kStride + 28;
constexpr std::size_t kJob = 26, kLevel = 25, kFlags = 16;

// The tracker uses compact bit positions. Sparse job IDs also include
// partner forms and character-specific variants.
inline constexpr uint8_t kDressIds[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 18, 21, 28, 29};
inline constexpr const char* kNames[] = {
    "Yuna", "Rikku", "Paine", "Right Pistil", "Left Pistil", "Smasher", "Crusher",
    "Dextral Wing", "Sinistral Wing", "Kogoro", "Ghiki", "Flurry", "Gullwings",
    nullptr, nullptr, "Creature 1", "Creature 2", "Creature 3", "Creature 4", "Creature 5",
    "Creature 6", "Creature 7", "Creature 8"
};
inline constexpr const char* kJobs[] = {
    nullptr, "Gunner", "Gun Mage", "Alchemist", "Warrior", "Samurai", "Dark Knight",
    "Berserker", "Songstress", "Black Mage", "White Mage", "Thief", "Trainer",
    "Lady Luck", "Mascot", "Floral Fallal", nullptr, nullptr, "Machina Maw",
    nullptr, nullptr, "Full Throttle", nullptr, nullptr, "Trainer", "Trainer",
    "Mascot", "Mascot", "Psychic", "Festivalist", "Festivalist", "Festivalist",
    "Freelancer", "Goon"
};

inline uint32_t word(const uint8_t* b) {
    return uint32_t(b[0]) | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) | (uint32_t(b[3]) << 24);
}

inline uint16_t half(const uint8_t* b) {
    return static_cast<uint16_t>(unsigned(b[0]) | (unsigned(b[1]) << 8));
}

inline Address pointer(const uint8_t* p) {
    return Address(word(p)) | (Address(word(p + 4)) << 32);
}

// Constrain every read to the verified program's writable pages. The host
// checks that a mapping is still live on each copy.
struct Range {
    Address first, end;

    bool contains(Address hp) const {
        return first && hp >= first && hp <= end && hp - first >= kHealth && end - hp >= kSize;
    }

    bool read(const EdenDsmodHostApi& host, Address a, void* dst, size_t n) const {
        return first && a >= first && a < end && n && n <= end - a &&
               host.read_memory && host.read_memory(host.userdata, a, dst, n);
    }
};

inline bool member(const uint8_t* p, unsigned who, Member& m) {
    const unsigned job = p[kJob];
    if (who >= sizeof(kNames)/sizeof(*kNames) || !kNames[who]) return false;
    if (who < 3 && (!p[kLevel] || p[kLevel] > 99 || !job ||
                    job >= sizeof(kJobs)/sizeof(*kJobs) || p[kJob+1] != 0x50)) return false;
    m = {};
    m.hp = word(p);
    m.mp = word(p + 4);
    m.max_hp = word(p + 8);
    m.max_mp = word(p + 12);
    if (!m.max_hp || m.max_hp > 99999 || m.max_mp > 9999 ||
        m.hp > m.max_hp || m.mp > m.max_mp) return false;
    m.name = kNames[who];
    if (who < 3) m.level = p[kLevel];
    if (!m.hp) m.status = "KO";
    else if (who < 3) m.status = kJobs[job];
    return true;
}

inline int64_t owned(const uint8_t* quantities) {
    int64_t mask = 0;
    unsigned bit = 0;
    for (auto id : kDressIds) {
        if (quantities[id] > 99) return -1;
        if (quantities[id]) mask |= int64_t{1} << bit;
        ++bit;
    }
    return mask ? mask : -1;
}

struct Lineup {
    uint32_t settings = 0;
    uint8_t ids[3]{0xff, 0xff, 0xff};
    uint8_t levels[3]{};
};

// The equipped pair is part of each regular player's record. Keep each
// equipped slot separate from the accessory bag. A count in the bag alone
// can never establish that someone is wearing the accessory.
template<class Read>
inline bool accessories(const Read& read, const uint8_t* actors, Frame& frame) {
    constexpr std::size_t pair = 30;
    uint8_t bag[128 * 3], current[2 * kStride + pair + 4];
    if (!loadout::read_detail::stable(read, 0x7c80, bag) ||
        !loadout::read_detail::stable(read, kHealth, current)) return false;
    int count = 0;
    auto& out = frame.loadout;
    uint16_t wearers = 0;
    for (int i = 0; i < frame.count; ++i) {
        unsigned id = 0;
        while (id < 3 && frame.party[i].name != kNames[id]) ++id;
        if (id == 3) continue; // Special forms and creatures have other rules.
        const auto* p = current + id * kStride;
        const auto* before = actors + id * kStride;
        if (before[kFlags] != p[kFlags] || before[kLevel] != p[kLevel] ||
            half(before + kJob) != half(p + kJob)) return false;
        wearers |= uint16_t(1u << i);
        for (unsigned slot = 0; slot < 2; ++slot) {
            const auto type = half(p + pair + slot * 2);
            if (loadout::read_detail::vacant(type)) continue;
            if (type < 0x9000 || type > 0x907f) return false;
            auto& g = out.gear[count++];
            g.id = type;
            g.kind = loadout::Kind::Accessory;
            g.quantity = 1;
            g.wearer = int8_t(i);
            g.slot = uint8_t(slot);
        }
    }
    if (!loadout::read_detail::stacks<128, 0x9000, 128>(
        bag, [&](unsigned slot, uint16_t id, uint8_t quantity) {
            auto& g = out.gear[count++];
            g.id = id;
            g.kind = loadout::Kind::Accessory;
            g.quantity = quantity;
            g.slot = uint8_t(slot);
        })) return false;
    out.wearers = wearers;
    out.gear_count = count;
    return true;
}

inline void inventory(const EdenDsmodHostApi& host, const Range& range, Address origin,
                      const uint8_t* actors, const uint8_t* slots, Frame& frame) {
    const auto read = [&](std::size_t offset, void* dst, std::size_t size) {
        return offset < range.end - origin && range.read(host, origin + offset, dst, size);
    };
    loadout::read_detail::items<68>(read, 0x7940, frame.loadout);
    frame.loadout.gear_known = accessories(read, actors, frame);
    uint8_t check[3], room[2], story[2];
    if (!read(kSlots, check, sizeof check) || std::memcmp(check, slots, sizeof check) ||
        !read(0, room, sizeof room) || half(room) != frame.location ||
        !read(kStory, story, sizeof story) || half(story) != frame.story)
        frame.loadout = {};
}

// Use the default species string only. Custom nicknames and the player's
// character name table are deliberately outside the requested range.
inline void species(const uint8_t* src, captures::Creature& out) {
    std::array<char, 40> name{};
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (!src[i]) {
            if (i && dialogue::detail::alpha(name.front())) out.species = name;
            return;
        }
        const char c = dialogue::detail::letter(src[i]);
        if (!c || c < ' ' || c > '~') return;
        name[i] = c;
    }
}

// Roster slots can have gaps after releases. Unlike the three formation
// slots, a joined creature in reserve is still in the collection.
template<class Read>
inline bool roster(const Read& read, const uint8_t* slots, captures::Creator& out) {
    constexpr unsigned first = 15, capacity = 8;
    uint8_t n, verify, records[capacity * kStride];
    if (!read(0x11b1, &n, 1) || n > capacity) return false;
    uint8_t defaults[capacity * 40];
    const bool names = n && loadout::read_detail::stable(read, 0xce84 + first * 40, defaults);
    if (!loadout::read_detail::stable(read, kPly + first * kStride, records) ||
        !read(0x11b1, &verify, 1) || n != verify) return false;
    int count = 0;
    for (unsigned i = 0; i < capacity; ++i) {
        const uint8_t* row = records + i * kStride;
        const auto* hp = row + kHealth - kPly;
        const bool active = std::find(slots, slots + 3, first + i) != slots + 3;
        if (!(hp[kFlags] & 1)) {
            if (active) return false;
            continue;
        }
        Member member_data;
        if (!member(hp, first + i, member_data) || !hp[kLevel] || hp[kLevel] > 99) return false;
        ++count;
        auto& c = out.roster[i];
        c.active = active;
        c.hp = member_data.hp;
        c.max_hp = member_data.max_hp;
        c.mp = member_data.mp;
        c.max_mp = member_data.max_mp;
        c.level = hp[kLevel];
        c.size = row[0x7a] <= 3 ? row[0x7a] : 0;
        if (names) species(defaults + i * 40, c);
    }
    if (count != n) return false;
    out.count = count;
    return true;
}

template<class Read>
inline void creator(const Read& read, const uint8_t* slots, Frame& frame) {
    captures::Creator result;
    if (!roster(read, slots, result)) result = {};
    uint8_t pods[9];
    if (loadout::read_detail::stable(read, 0x10fc, pods) && pods[0] <= 8) {
        constexpr uint8_t ids[] = {0x14, 0x1e, 0x32, 0x50};
        result.pod_count = pods[0];
        for (int i = 1; i <= pods[0]; ++i) {
            const auto* id = std::find(ids, ids + 4, pods[i]);
            if (id == ids + 4) { result.pods = {}; result.pod_count = -1; break; }
            ++result.pods[id - ids];
        }
    }
    // The ten bytes are entries in cups. They do not record victories.
    uint8_t cups[0xf7];
    if (loadout::read_detail::stable(read, 0x44d, cups)) {
        result.unlocked = cups[0xef] | ((cups[0xf5] & 3) << 8);
        std::copy_n(cups, result.entries.size(), result.entries.begin());
    }
    uint8_t check[3], room[2], event[2], chapter;
    if (read(kSlots, check, sizeof check) && !std::memcmp(check, slots, sizeof check) &&
        read(0, room, 2) && half(room) == frame.location &&
        read(kStory, event, 2) && half(event) == frame.story &&
        read(kChapter, &chapter, 1) && chapter == std::max(0, frame.chapter))
        frame.creator = result;
}

inline bool party(const EdenDsmodHostApi& host, const Range& range, Address hp, Frame& out,
                  Lineup* lineup = nullptr, bool with_loadout = false, bool with_captures = false) {
    if (!range.contains(hp)) return false;
    const Address origin = hp - kHealth;
    uint8_t actors[kSize], common[kInventory + 30 - kConfig], head[0xc0], story[2], chapter;
    if (!range.read(host, hp, actors, sizeof actors) ||
        !range.read(host, origin + kConfig, common, sizeof common) ||
        !range.read(host, origin, head, sizeof head) ||
        !range.read(host, origin + kStory, story, sizeof story) ||
        !range.read(host, origin + kChapter, &chapter, 1)) return false;

    const uint8_t* slots = common + (kSlots - kConfig);
    const uint32_t gil = word(common + (kGil - kConfig));
    const uint32_t seconds = word(head + 0xbc);
    if (gil > 999999999 || seconds > INT32_MAX || chapter > 5 || slots[3] > 2) return false;

    Frame f;
    f.game = Game::X2;
    f.gil = gil;
    f.play_seconds = int(seconds);
    if (lineup) lineup->settings = word(common);
    const auto primers = word(common + (kPrimers - kConfig));
    if (primers <= 0x03ffffffu) f.primers = primers;
    f.dresspheres = owned(common + (kInventory - kConfig));
    f.chapter = chapter ? chapter : -1;
    f.location = half(head);
    f.story = half(story);
    // A fresh title has no room. After Game Over the same demo lineup
    // occupies room 23 with the previous clock still running. The two
    // opening characters are already real before the first chapter.
    const bool demo = f.location == 23 && slots[0] == 0 && slots[1] == 1 && slots[2] == 2;
    if ((!f.location || demo) && !f.story && !chapter) return false;

    // Preserve the game's order. Add joined reserves after the active slots.
    unsigned seen = 0;
    for (int i = 0; i < 3; ++i) {
        const unsigned id = slots[i];
        if (id == 0xff) continue;
        if (id > 22 || (seen & (1u << id))) return false;
        seen |= 1u << id;
        uint8_t extra[28];
        const uint8_t* p = nullptr;
        if (id < 3) {
            p = actors + id*kStride;
        } else {
            const auto delta = id*kStride;
            if (delta >= range.end - hp || !range.read(host, hp + delta, extra, sizeof extra)) return false;
            p = extra;
        }
        if ((p[kFlags] & 3) != 1 || !member(p, id, f.party[f.count])) return false;
        if (lineup && id < 3) {
            lineup->ids[f.count] = static_cast<uint8_t>(id);
            lineup->levels[f.count] = p[kLevel];
        }
        ++f.count;
    }
    if (!f.count) return false;
    for (unsigned i = 0; i < 3; ++i) {
        const auto* p = actors + i*kStride;
        if ((seen & (1u << i)) || (p[kFlags] & 3) != 1) continue;
        if (!member(p, i, f.party[f.count])) return false;
        f.party[f.count++].active = false;
    }
    if (with_loadout) inventory(host, range, origin, actors, slots, f);
    if (with_captures)
        creator([&](std::size_t offset, void* dst, std::size_t n) {
            return offset < range.end - origin && range.read(host, origin + offset, dst, n);
        }, slots, f);
    out = f;
    return true;
}

inline Address owner(const EdenDsmodHostApi& host, const Range& range, Address hp) {
    if (!range.contains(hp) || hp - range.first < kHealth + kOwnerBeforeState) return 0;
    uint8_t ptr[8];
    if (!range.read(host, hp - kHealth - kOwnerBeforeState, ptr, sizeof ptr)) return 0;
    const auto address = pointer(ptr);
    if ((address & 7) || address < range.first || address >= range.end ||
        range.end - address < kActorMax + 2*kActorStride + 56) return 0;
    return address;
}

inline bool combatant(const uint8_t* data, uint8_t level, Member& member) {
    // Level precedes the maximum HP/MP pair. Current HP/MP follow it by
    // 0x30 bytes. Validate the base maxima and primary attributes as well.
    const auto hp = word(data + 52), mp = word(data + 56);
    const auto max_hp = word(data + 4), max_mp = word(data + 8);
    if (!level || word(data) != level || !max_hp || max_hp > 99999 || max_mp > 9999 ||
        hp > max_hp || mp > max_mp || !word(data + 12) || word(data + 12) > 99999 ||
        word(data + 16) > 9999 || !data[22] || !data[23] || !data[24] || !data[25]) return false;

    // A change of dressphere can change both maxima while the field
    // record still lists the previous job.
    if (!member.hp || max_hp != member.max_hp || max_mp != member.max_mp) member.status = nullptr;
    member.hp = hp;
    member.mp = mp;
    member.max_hp = max_hp;
    member.max_mp = max_mp;
    if (!hp) member.status = "KO";
    return true;
}

inline void battle(const EdenDsmodHostApi& host, const Range& range, Address hp,
                   Address base, const Lineup& lineup, Frame& f) {
    if (!base) return;
    // The same phase value can occur in combat and on the field. An
    // allocated, valid actor set distinguishes fights from field events.
    Member updated[3];
    unsigned seen = 0;
    for (int i = 0; i < std::min(3, f.count); ++i) {
        const auto id = lineup.ids[i];
        if (!f.party[i].active || id >= 3) continue;
        uint8_t data[60];
        const auto maximum = base + kActorMax + id*kActorStride;
        updated[i] = f.party[i];
        if (!range.read(host, maximum - 4, data, sizeof data) ||
            !combatant(data, lineup.levels[i], updated[i])) return;
        seen |= 1u << i;
    }
    // A scene change can free or replace the allocation during a sample.
    if (!seen || owner(host, range, hp) != base) return;
    for (int i = 0; i < 3; ++i) {
        if (seen & (1u << i)) f.party[i] = updated[i];
    }
    f.mode = Mode::Battle;
}

// The event controller and the display window can retain a page
// after the window closes. Require a fresh selection and a second stable
// sample before copying that page. A closed or mismatched window ends it.
class Captions {
    static constexpr Address kDisplay = 0x39390de8, kEvent = 0x38db76a0;
    struct Selection { Address page = 0; uint32_t state = 0; };
    Address seen_ = 0;
    bool seeded_ = false, opening_ = false, active_ = false;
    int clock_ = -1;

    static bool inspect(const EdenDsmodHostApi& h, const Range& r, Selection& s) {
        uint8_t panel[0x140], event[32];
        if (!r.read(h, r.first + kDisplay - 0xd8, panel, sizeof panel) ||
            !r.read(h, r.first + kEvent - 16, event, sizeof event)) return false;
        const auto page = pointer(event + 16);
        constexpr unsigned offsets[]{0, 8, 0x28, 0x30, 0x58, 0x60};
        for (unsigned at : offsets)
            if (pointer(panel + 0xd8 + at) != page) return true;
        s.page = page;
        // Ordinary subtitles can have bit 14 set at both +0x4c and +0x58.
        // Check the live display and event states instead.
        if (page && panel[0] == 1 && word(panel + 0x48) == 2 &&
            panel[0x88] == 1 && (panel[0x8c] == 1 || panel[0x8c] == 3) &&
            event[1] == 1 && event[3] == 1 && pointer(event + 8) == page)
            s.state = word(event + 28);
        return true;
    }

public:
    void reset() { *this = {}; }

    void sample(const EdenDsmodHostApi& h, const Range& r, Address origin,
                const Lineup& lineup, bool in_combat, Frame& f) {
        if (f.play_seconds < clock_) reset();
        clock_ = f.play_seconds;
        Selection s;
        if (!inspect(h, r, s)) { reset(); return; }
        const bool fresh = seeded_ && s.page && seen_ != s.page;
        const bool opened = opening_ && seen_ == s.page;
        const bool enabled = !in_combat && (lineup.settings & 0x200);
        // A fresh page may spend one sample opening. Require two open
        // samples even when it advances directly from state 1 to state 2.
        opening_ = fresh && enabled && s.state == 1;
        seeded_ = true;
        if (s.page) seen_ = s.page;
        if (s.state != 2 || !enabled) { active_ = false; return; }
        if (fresh || opened) { active_ = true; return; }
        if (!active_) return;

        uint8_t data[512];
        if (!r.read(h, s.page, data, sizeof data)) {
            const Range heap{h.get_heap_begin ? h.get_heap_begin(h.userdata) : 0,
                             h.get_heap_end ? h.get_heap_end(h.userdata) : 0};
            if (!heap.read(h, s.page, data, sizeof data)) { active_ = false; return; }
        }
        const char* names[3]{};
        for (int i = 0; i < std::min(3, f.count); ++i) {
            const auto id = lineup.ids[i];
            if (id < 3 && f.party[i].active) names[id] = f.party[i].name;
        }
        Utterance line{};
        if (!dialogue::decode(data, sizeof data, line, names, 3)) return;
        if (!(lineup.settings & 32)) std::memset(line.speaker, 0, sizeof line.speaker);
        // A change of page, visibility setting or scene can race the copy.
        Selection after;
        uint8_t settings[4], actor[8];
        if (!inspect(h, r, after) || after.state != 2 || after.page != s.page ||
            !r.read(h, origin + kConfig, settings, sizeof settings) || word(settings) != lineup.settings ||
            !r.read(h, origin - kOwnerBeforeState, actor, sizeof actor) || pointer(actor)) {
            active_ = false;
            return;
        }
        f.line = line;
    }
};

inline int completion(const EdenDsmodHostApi& host, const Range& range, Address hp) {
    // Each heard story line clears one of 525 flags. The game displays
    // whole percentage points and stops at 100 after 500 lines.
    if (!range.contains(hp)) return -1;
    const auto origin = hp - kHealth;
    uint8_t total[4];
    if (!range.read(host, origin + 0x138, total, sizeof total) || word(total) != 525) return -1;
    unsigned pending = 0;
    uint8_t page[4096];
    for (size_t at = 0; at < 0x4000; at += sizeof page) {
        if (!range.read(host, origin + 0x21ec + at, page, sizeof page)) return -1;
        for (unsigned b : page) {
            for (; b; b &= b - 1) ++pending;
        }
        if (pending > 525) return -1;
    }
    return int(std::min(100u, (525u - pending) / 5));
}
}  // namespace detail

class Reader {
public:
    const NroData& program() const {return nro_;}
    bool program_loaded() const {
        return nro_.image_bytes() == detail::kImageSize &&
               nro_.end() - nro_.begin() == detail::kWritableSize;
    }
    bool sample(const EdenDsmodHostApi& host, Frame& out, bool with_loadout = false,
                const NroData* previous = nullptr, bool with_captures = false) {
        if (!nro_.sample(host, detail::kModuleBuild, previous) || !program_loaded()) {
            progress_at_ = 0;
            captions_.reset();
            return false;
        }
        const detail::Range module{nro_.begin(), nro_.end()};
        const auto hp = module.first + detail::kLiveHealth;
        const auto base = detail::owner(host, module, hp);
        detail::Lineup lineup;
        if (!detail::party(host, module, hp, out, &lineup, with_loadout, with_captures)) {
            progress_at_ = 0;
            captions_.reset();
            return false;
        }
        detail::battle(host, module, hp, base, lineup, out);
        captions_.sample(host, module, hp - detail::kHealth, lineup, base != 0, out);
        progress(host, module, hp, out);
        return true;
    }

private:
    NroData nro_;
    detail::Captions captions_;
    detail::Address progress_at_ = 0;
    int percent_ = -1, story_ = -1, time_ = -1;
    unsigned remaining_ = 0;

    void progress(const EdenDsmodHostApi& host, const detail::Range& range, detail::Address hp, Frame& f) {
        // Check the 16 KiB flag table every two seconds, or on a scene or save change.
        if (progress_at_ != hp || story_ != f.story || f.play_seconds < time_ ||
            f.play_seconds - time_ >= 2 || !remaining_) {
            percent_ = detail::completion(host, range, hp);
            progress_at_ = hp;
            story_ = f.story;
            time_ = f.play_seconds;
            remaining_ = 10;
        }
        --remaining_;
        f.progress_percent = percent_;
    }
};
}  // namespace spira::x2
