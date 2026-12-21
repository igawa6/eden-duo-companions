// SPDX-License-Identifier: GPL-3.0-or-later
#include "ddv_world.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include <algorithm>
#include <cstring>

namespace ddv {
namespace {
bool Read(const EdenDsmodHostApi& h, u64 at, void* out, std::size_t n) {
    return at && dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(h, at, out, n);
}
u64 Ptr(const EdenDsmodHostApi& h, u64 at) {
    u64 v = 0;
    return Read(h, at, &v, sizeof v) ? v : 0;
}
template <class T> T Val(const EdenDsmodHostApi& h, u64 at, T fallback = {}) {
    T v{};
    return Read(h, at, &v, sizeof v) ? v : fallback;
}
// The class name of a managed object (empty when unreadable).
std::string ClassOf(const EdenDsmodHostApi& h, u64 obj) {
    char name[32]{};
    const u64 klass = Ptr(h, obj), p = klass ? Ptr(h, klass + off::ClassName) : 0;
    if (!p)
        return {};
    for (std::size_t i = 0; i + 1 < sizeof name && Read(h, p + i, name + i, 1) && name[i]; ++i) {
    }
    return name;
}
std::u16string ManagedString(const EdenDsmodHostApi& h, u64 s, std::size_t cap = 400) {
    const std::int32_t n = Val<std::int32_t>(h, s + off::StringLength, -1);
    if (!s || n <= 0)
        return {};
    std::u16string out(std::min<std::size_t>(static_cast<std::size_t>(n), cap), u'\0');
    return Read(h, s + off::StringChars, out.data(), 2 * out.size()) ? out : std::u16string{};
}
std::string Ascii(const std::u16string& s) {
    std::string out;
    for (char16_t c : s)
        out += c < 128 ? static_cast<char>(c) : '?';
    return out;
}
// The elements of a List<T> / RepeatedField<T> of references (at most max).
std::vector<u64> Items(const EdenDsmodHostApi& h, u64 list, std::size_t max = 256) {
    std::vector<u64> out;
    const std::int32_t n = Val<std::int32_t>(h, list + off::ListSize, -1);
    const u64 arr = list ? Ptr(h, list + off::ListItems) : 0;
    if (!arr || n <= 0)
        return out;
    out.resize(std::min<std::size_t>(static_cast<std::size_t>(n), max));
    if (!Read(h, arr + off::ArrayData, out.data(), 8 * out.size()))
        out.clear();
    return out;
}
// Google.Protobuf RepeatedField<T> keeps its items in a List<T> one pointer in.
std::vector<u64> Repeated(const EdenDsmodHostApi& h, u64 field, std::size_t max = 256) {
    return field ? Items(h, Ptr(h, field + off::RepeatedList), max) : std::vector<u64>{};
}
void Append(std::string& out, char32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}
} // namespace

std::string GameText(std::u16string_view s) {
    std::string out;
    bool space = true;   // drops leading spaces and runs of spaces
    for (std::size_t i = 0; i < s.size(); ++i) {
        char32_t c = s[i];
        if (c == u'<') {   // a rich-text tag: <color=#fff>, </b>, <ActivityItem>, <sprite name="x">
            const std::size_t end = s.find(u'>', i);
            if (end != std::u16string_view::npos && end - i <= 80 &&
                s.substr(i + 1, end - i - 1).find(u'<') == std::u16string_view::npos) {
                i = end;
                continue;
            }
        }
        const char* swap = nullptr;
        switch (c) {
        case 0x2018: case 0x2019: swap = "'"; break;
        case 0x201C: case 0x201D: swap = "\""; break;
        case 0x2013: case 0x2022: swap = "-"; break;
        case 0x2014: swap = " - "; break;
        case 0x2026: swap = "..."; break;
        case 0x00A0: case u'\n': case u'\r': case u'\t': swap = " "; break;
        default: break;
        }
        if (swap) {
            for (const char* p = swap; *p; ++p) {
                if (*p == ' ') {
                    if (!space) out += ' ';
                    space = true;
                } else {
                    out += *p;
                    space = false;
                }
            }
            continue;
        }
        if (c < 32 || c > 255 || c == 0xAD)
            continue;
        if (c == u' ') {
            if (!space) out += ' ';
            space = true;
            continue;
        }
        Append(out, c);
        space = false;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

u64 SystemRootInstance(const EdenDsmodHostApi& h) {
    u64 klass = Ptr(h, h.main_base + off::SystemRootClassVar);
    auto named = [&](u64 k) {
        char name[16]{};
        const u64 p = k ? Ptr(h, k + off::ClassName) : 0;
        return p && Read(h, p, name, 11) && std::strcmp(name, "SystemRoot") == 0;
    };
    if (!named(klass)) {
        const u64 table = Ptr(h, h.main_base + off::TypeInfoTableVar);
        klass = table ? Ptr(h, table + off::SystemRootTypeIndex * 8) : 0;
        if (!named(klass))
            return 0;
    }
    const u64 statics = Ptr(h, klass + off::ClassStatics);
    return statics ? Ptr(h, statics) : 0;
}

bool ReadQuests(const EdenDsmodHostApi& h, u64 root, std::vector<Quest>& out) {
    out.clear();
    const u64 client = Ptr(h, root + off::RootClient), meta = Ptr(h, client + off::ClientMeta),
              profile = Ptr(h, meta + off::MetaProfile), world = Ptr(h, profile + off::ProfileWorld),
              map = Ptr(h, world + off::WorldMissionSlots), list = Ptr(h, map + off::MapFieldList);
    if (!list)
        return false;
    const std::int32_t queues = Val<std::int32_t>(h, list + off::LinkedCount, -1);
    if (queues < 0 || queues > 4096)
        return false;
    u64 node = Ptr(h, list + off::LinkedHead);
    for (std::int32_t q = 0; q < queues && node; ++q, node = Ptr(h, node + off::NodeNext)) {
        for (u64 slot : Repeated(h, Ptr(h, Ptr(h, node + off::NodeValue) + off::QueueSlots))) {
            if (!slot || Val<std::int32_t>(h, slot + off::SlotState) != off::SlotOnGoing)
                continue;
            Quest quest;
            quest.mission = Val<std::int32_t>(h, slot + off::SlotMissionId);
            quest.slot_class = Val<std::int32_t>(h, slot + off::SlotClass);
            // The step in progress, then its first sub-step that is not done.
            const std::int32_t index = Val<std::int32_t>(h, slot + off::SlotStepIndex, -1);
            const std::vector<u64> steps = Repeated(h, Ptr(h, slot + off::SlotSteps), 64);
            u64 step = steps.empty() ? 0 : steps.back();
            for (u64 s : steps)
                if (s && Val<std::int32_t>(h, s + off::StepIndex, -2) == index)
                    step = s;
            for (u64 sub : Repeated(h, Ptr(h, step + off::StepSubSteps), 32)) {
                u64 first_open = 0;
                int villager = 0;
                for (u64 o : Repeated(h, Ptr(h, sub + off::SubStepObjectives), 32)) {
                    const std::int32_t status = Val<std::int32_t>(h, o + off::ObjectiveStatus);
                    if (status != off::StatusCompleted && status != off::StatusConfirmed) {
                        if (!first_open)
                            first_open = o;
                        if (!villager)
                            villager = Val<std::int32_t>(h, o + off::ObjectiveTargetCharacter);
                    }
                }
                if (!first_open)
                    continue;
                // The text's key is on the open objective's data; older data kept it on the sub-step.
                const u64 data = Ptr(h, first_open + off::ObjectiveData);
                std::string key = Ascii(ManagedString(h, Ptr(h, data + off::ObjectiveDataDescription)));
                if (key.empty())
                    key = Ascii(ManagedString(h, Ptr(h, Ptr(h, sub + off::SubStepData) + off::SubStepDataDescription)));
                quest.step_key = std::move(key);
                quest.villager = villager;
                break;
            }
            out.push_back(std::move(quest));
            if (out.size() >= 64)
                return true;
        }
    }
    return true;
}

bool ReadTracked(const EdenDsmodHostApi& h, Tracked& out) {
    out = {};
    const u64 table = Ptr(h, h.main_base + off::TypeInfoTableVar);
    const u64 klass = table ? Ptr(h, table + off::BaseUiRootTypeIndex * 8) : 0;
    char name[16]{};
    const u64 p = klass ? Ptr(h, klass + off::ClassName) : 0;
    if (!p || !Read(h, p, name, 11) || std::strcmp(name, "BaseUiRoot") != 0)
        return false;
    const u64 statics = Ptr(h, klass + off::ClassStatics), ui = statics ? Ptr(h, statics) : 0;
    if (!ui || ClassOf(h, ui) != "UiRoot")
        return false;
    u64 tracker = 0;
    for (u64 menu : Items(h, Ptr(h, Ptr(h, ui + off::UiMenuStack) + off::MenuStackList), 32))
        if (menu && ClassOf(h, menu) == "HudMenu")
            tracker = Ptr(h, menu + off::HudQuestTracker);
    if (!tracker)
        return false;
    const u64 slot = Ptr(h, tracker + off::TrackerSlot);
    out.mission = slot ? Val<std::int32_t>(h, slot + off::SlotMissionId) : 0;
    for (u64 info : Items(h, Ptr(h, tracker + off::TrackerObjectives), 12)) {
        if (!info)
            continue;
        Objective o;
        o.text = GameText(ManagedString(h, Ptr(h, info + off::InfoDescription)));
        o.done = Val<std::uint8_t>(h, info + off::InfoCompleted) != 0;
        const u64 objective = Ptr(h, info + off::InfoObjective);
        o.villager = objective ? Val<std::int32_t>(h, objective + off::ObjectiveTargetCharacter) : 0;
        if (Val<std::uint8_t>(h, info + off::InfoCurrent) && Val<std::uint8_t>(h, info + off::InfoTarget)) {
            o.has_amount = true;
            o.cur = Val<float>(h, info + off::InfoCurrent + 4);
            o.target = Val<float>(h, info + off::InfoTarget + 4);
        }
        if (!o.text.empty())
            out.objectives.push_back(std::move(o));
    }
    return true;
}

bool ReadVillagers(const EdenDsmodHostApi& h, u64 root, std::vector<Villager>& out) {
    out.clear();
    const u64 dict = Ptr(h, root + off::RootSystems), entries = Ptr(h, dict + off::DictEntries);
    const std::int32_t n = Val<std::int32_t>(h, dict + off::DictCount, -1);
    if (!entries || n < 0 || n > 1024)
        return false;
    u64 chars = 0;
    for (std::int32_t i = 0; i < n && !chars; ++i) {
        const u64 entry = entries + off::ArrayData + static_cast<u64>(i) * off::DictEntrySize;
        const u64 sys = Ptr(h, entry + off::DictEntryValue);
        if (sys && ClassOf(h, sys) == "CharacterManager")
            chars = sys;
    }
    const u64 set = Ptr(h, chars + off::CharsInScene), slots = Ptr(h, set + off::SetSlots);
    const std::int32_t last = Val<std::int32_t>(h, set + off::SetLastIndex, -1);
    if (!slots || last < 0 || last > 4096)
        return false;
    for (std::int32_t i = 0; i < last && out.size() < 64; ++i) {
        const u64 at = slots + off::ArrayData + static_cast<u64>(i) * off::SetSlotSize;
        const u64 inst = Ptr(h, at + off::SetSlotValue);
        if (!inst || Val<std::int32_t>(h, at, -1) < 0)
            continue;
        const u64 ch = Ptr(h, inst + off::InstanceCharacter);
        Villager v;
        v.id = Val<std::int32_t>(h, Ptr(h, inst + off::InstanceData) + off::ItemId);
        if (ch && v.id && TransformPosition(h, Ptr(h, ch + off::CharacterTransform), v.x, v.y, v.z))
            out.push_back(v);
    }
    return true;
}
} // namespace ddv
