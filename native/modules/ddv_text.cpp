// SPDX-License-Identifier: GPL-3.0-or-later
#include "ddv_text.h"
#include "dread_mapgen_util.h"
#include <algorithm>
#include <limits>
#if defined(__linux__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace ddv {
namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
constexpr std::size_t MaxFile = 32u << 20; // an item list, the zip's directory or one member, read at once
constexpr std::size_t MaxTables = 64;      // text tables kept parsed (a quest's name and steps share one)

u16 Le16(const u8* p) {
    return static_cast<u16>(p[0] | p[1] << 8);
}
u32 Le32(const u8* p) {
    return u32{p[0]} | u32{p[1]} << 8 | u32{p[2]} << 16 | u32{p[3]} << 24;
}
bool Varint(std::span<const u8> b, std::size_t& p, u64& v) {
    v = 0;
    for (int shift = 0; shift < 64 && p < b.size(); shift += 7) {
        const u8 c = b[p++];
        v |= u64{c & 0x7Fu} << shift;
        if (c < 0x80)
            return true;
    }
    return false;
}
// Walks the fields of one protobuf message: num(field, value) for varints, len(field, bytes) for
// length-delimited ones; fixed-size fields are stepped over. False on a fault.
template <class Num, class Len> bool Walk(std::span<const u8> b, Num&& num, Len&& len) {
    std::size_t p = 0;
    while (p < b.size()) {
        u64 tag, v;
        if (!Varint(b, p, tag) || (tag >> 3) == 0)
            return false;
        switch (tag & 7) {
        case 0:
            if (!Varint(b, p, v))
                return false;
            num(tag >> 3, v);
            break;
        case 1:
            if (b.size() - p < 8)
                return false;
            p += 8;
            break;
        case 5:
            if (b.size() - p < 4)
                return false;
            p += 4;
            break;
        case 2:
            if (!Varint(b, p, v) || v > b.size() - p)
                return false;
            len(tag >> 3, b.subspan(p, static_cast<std::size_t>(v)));
            p += static_cast<std::size_t>(v);
            break;
        default:
            return false;
        }
    }
    return true;
}
std::string_view View(std::span<const u8> s) {
    return {reinterpret_cast<const char*>(s.data()), s.size()};
}
char Lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}
std::string LowerCopy(std::string_view s) {
    std::string out{s};
    for (char& c : out)
        c = Lower(c);
    return out;
}
// FNV-1a 64 of the lower-case name: zip members are matched without regard to case.
u64 NameHash(std::string_view s) {
    u64 h = 0xcbf29ce484222325ULL;
    for (char c : s)
        h = (h ^ static_cast<u8>(Lower(c))) * 0x100000001b3ULL;
    return h;
}
bool SameName(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return Lower(x) == Lower(y); });
}
std::optional<std::vector<u8>> ReadWhole(const ce_unity::RangeReader& r, std::string_view path) {
    if (!r)
        return std::nullopt;
    const auto size = r.size(path);
    if (!size || *size > MaxFile)
        return std::nullopt;
    std::vector<u8> out(static_cast<std::size_t>(*size));
    if (!out.empty() && !r.read(path, 0, out.data(), out.size()))
        return std::nullopt;
    return out;
}
// UTF-8 to code points; a byte that does not start a well-formed sequence becomes U+FFFD, which
// the 32-255 filter then drops.
std::u32string Decode(std::string_view s) {
    std::u32string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const u8 c = static_cast<u8>(s[i]);
        const int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        char32_t cp = n == 0 ? c : n == 1 ? c & 0x1Fu : n == 2 ? c & 0x0Fu : c & 0x07u;
        bool ok = n >= 0 && i + static_cast<std::size_t>(n) < s.size();
        for (int k = 1; ok && k <= n; ++k) {
            const u8 d = static_cast<u8>(s[i + static_cast<std::size_t>(k)]);
            ok = (d & 0xC0) == 0x80;
            cp = cp << 6 | (d & 0x3Fu);
        }
        static constexpr char32_t Least[]{0, 0x80, 0x800, 0x10000};
        if (ok && n > 0 && (cp < Least[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)))
            ok = false;
        if (!ok) {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        out.push_back(cp);
        i += static_cast<std::size_t>(n) + 1;
    }
    return out;
}
void Encode(std::string& out, char32_t c) { // only code points 32-255 reach here
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}
bool Space(char32_t c) { // what Python's \s and strip() match among code points 32-255
    return c == U' ' || c == 0x85 || c == 0xA0;
}
} // namespace

std::optional<std::vector<std::pair<std::int32_t, std::string>>> ParseItemList(std::span<const std::uint8_t> list) {
    std::vector<std::pair<std::int32_t, std::string>> out;
    for (std::size_t p = 0; p < list.size();) {
        u64 index, n;
        if (!Varint(list, p, index) || !Varint(list, p, n) || n > list.size() - p)
            return std::nullopt;
        const auto record = list.subspan(p, static_cast<std::size_t>(n));
        p += static_cast<std::size_t>(n);
        u64 id = 0;
        bool has_id = false;
        std::string_view key;
        if (!Walk(
                record,
                [&](u64 f, u64 v) {
                    if (f == 1)
                        id = v, has_id = true;
                },
                [&](u64 f, std::span<const u8> s) {
                    if (f == 3)
                        key = View(s);
                }))
            return std::nullopt;
        if (has_id && id <= static_cast<u64>(std::numeric_limits<std::int32_t>::max()) && !key.empty())
            out.emplace_back(static_cast<std::int32_t>(id), std::string{key});
    }
    return out;
}

bool ForEachLocEntry(std::span<const std::uint8_t> table,
                     const std::function<void(std::string_view, std::string_view)>& fn) {
    bool ok = true;
    const bool walked = Walk(
        table, [](u64, u64) {},
        [&](u64 field, std::span<const u8> entry) {
            if (field != 1 || !ok)
                return;
            std::string_view key, text;
            ok = Walk(
                entry, [](u64, u64) {},
                [&](u64 f, std::span<const u8> s) {
                    if (f == 1)
                        key = View(s);
                    else if (f == 2)
                        text = View(s);
                });
            if (ok)
                fn(key, text);
        });
    return walked && ok;
}

std::optional<std::pair<std::string, std::string>> SplitTextKey(std::string_view full) {
    const std::size_t dot = full.find('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 == full.size())
        return std::nullopt;
    return std::pair{std::string{full.substr(0, dot)} + ".locbin", std::string{full.substr(dot + 1)}};
}

std::string CleanText(std::string_view utf8) {
    const std::u32string in = Decode(utf8);
    // 1. <tags>: a '<', then anything but '<' and '>', then '>' (the tool's <[^<>]*>).
    std::u32string a;
    a.reserve(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (in[i] == U'<') {
            std::size_t j = i + 1;
            while (j < in.size() && in[j] != U'<' && in[j] != U'>')
                ++j;
            if (j < in.size() && in[j] == U'>') {
                i = j;
                continue;
            }
        }
        a.push_back(in[i]);
    }
    // 2. punctuation the font lacks, 3. only code points 32-255.
    std::u32string b;
    b.reserve(a.size());
    for (const char32_t c : a) {
        std::u32string_view swap;
        switch (c) {
        case 0x2018:
        case 0x2019:
            swap = U"'";
            break;
        case 0x201C:
        case 0x201D:
            swap = U"\"";
            break;
        case 0x2013:
        case 0x2022:
            swap = U"-";
            break;
        case 0x2014:
            swap = U" - ";
            break;
        case 0x2026:
            swap = U"...";
            break;
        case 0x00A0:
            swap = U" ";
            break;
        case 0x2122:
        case 0x00AE:
        case 0x2665:
            swap = U"";
            break;
        default:
            swap = std::u32string_view{&c, 1};
            break;
        }
        for (const char32_t s : swap)
            if (s >= 32 && s <= 255)
                b.push_back(s);
    }
    // 4. spaces run together, trimmed.
    std::string out;
    bool pending = false;
    for (const char32_t c : b) {
        if (Space(c)) {
            pending = !out.empty();
            continue;
        }
        if (pending)
            out += ' ', pending = false;
        Encode(out, c);
    }
    return out;
}

std::string FillIn(std::string text, std::string_view villager) {
    for (std::size_t at = text.find('{'); at != std::string::npos; at = text.find('{', at)) {
        const std::size_t end = text.find('}', at);
        if (end == std::string::npos)
            break;
        const std::string key = LowerCopy(std::string_view{text}.substr(at + 1, end - at - 1));
        std::string with;
        if (key == "targetnpc" || key == "targetcharacter")
            with = villager.empty() ? "a villager" : std::string{villager};
        else if (key == "itemname")
            with = "the items";
        text.replace(at, end - at + 1, with);
        at += with.size();
    }
    std::string tidy; // a dropped placeholder can leave "  " or " ."
    for (const char c : text) {
        if (c == ' ' && (tidy.empty() || tidy.back() == ' '))
            continue;
        if ((c == '.' || c == ',' || c == '!' || c == '?') && !tidy.empty() && tidy.back() == ' ')
            tidy.pop_back();
        tidy += c;
    }
    while (!tidy.empty() && tidy.back() == ' ')
        tidy.pop_back();
    return tidy;
}

bool LocZip::Open(const ce_unity::RangeReader& reader, std::string_view zip) {
    entries_.clear();
    reader_ = nullptr;
    try {
        if (!reader)
            return false;
        const auto size = reader.size(zip);
        if (!size || *size < 22)
            return false;
        // End of central directory: the last 22 bytes, or up to 64 KiB earlier with a comment.
        const u64 tail = std::min<u64>(*size, 22 + 0xFFFF);
        std::vector<u8> end(static_cast<std::size_t>(tail));
        if (!reader.read(zip, *size - tail, end.data(), end.size()))
            return false;
        std::size_t e = end.size() - 22;
        while (e > 0 && Le32(&end[e]) != 0x06054b50u)
            --e;
        if (Le32(&end[e]) != 0x06054b50u)
            return false;
        const u32 dir_size = Le32(&end[e + 12]), dir_at = Le32(&end[e + 16]);
        if (dir_size > MaxFile || u64{dir_at} + dir_size > *size)
            return false;
        std::vector<u8> dir(dir_size);
        if (!dir.empty() && !reader.read(zip, dir_at, dir.data(), dir.size()))
            return false;
        std::vector<Entry> entries;
        for (std::size_t p = 0; p < dir.size();) {
            if (dir.size() - p < 46 || Le32(&dir[p]) != 0x02014b50u)
                return false;
            const u8* d = &dir[p];
            const std::size_t n = Le16(d + 28), extra = Le16(d + 30), note = Le16(d + 32);
            if (dir.size() - p - 46 < n)
                return false;
            entries.push_back({NameHash(View({d + 46, n})), Le32(d + 42), Le32(d + 20), Le32(d + 24), Le16(d + 10),
                               Le16(d + 8)});
            p += 46 + n + extra + note;
        }
        std::sort(entries.begin(), entries.end(), [](const Entry& x, const Entry& y) { return x.hash < y.hash; });
        entries_ = std::move(entries);
        reader_ = &reader;
        zip_ = std::string{zip};
        size_ = *size;
        return true;
    } catch (...) {
        entries_.clear();
        return false;
    }
}

std::optional<std::vector<std::uint8_t>> LocZip::Read(std::string_view member) const {
    try {
        if (!reader_)
            return std::nullopt;
        const u64 hash = NameHash(member);
        auto it = std::lower_bound(entries_.begin(), entries_.end(), hash,
                                   [](const Entry& x, u64 h) { return x.hash < h; });
        for (; it != entries_.end() && it->hash == hash; ++it) {
            if ((it->flags & 1) || (it->method != 0 && it->method != 8) || it->packed > MaxFile ||
                it->plain > MaxFile)
                continue;
            u8 head[30];
            if (u64{it->local} + sizeof head > size_ || !reader_->read(zip_, it->local, head, sizeof head) ||
                Le32(head) != 0x04034b50u)
                continue;
            const std::size_t n = Le16(head + 26), extra = Le16(head + 28);
            std::string name(n, '\0');
            if (u64{it->local} + 30 + n > size_ ||
                (n && !reader_->read(zip_, it->local + 30, reinterpret_cast<u8*>(name.data()), n)) ||
                !SameName(name, member))
                continue;
            const u64 at = u64{it->local} + 30 + n + extra;
            if (at + it->packed > size_)
                return std::nullopt;
            std::vector<u8> raw(it->packed);
            if (!raw.empty() && !reader_->read(zip_, at, raw.data(), raw.size()))
                return std::nullopt;
            if (it->method == 0)
                return it->plain == it->packed ? std::optional{std::move(raw)} : std::nullopt;
            std::vector<u8> out;
            out.reserve(it->plain);
            if (!dread_mapgen::Inflate(raw, out, it->plain) || out.size() != it->plain)
                return std::nullopt;
            return out;
        }
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

Text::Text(ce_unity::RangeReader romfs) : romfs_{std::move(romfs)} {}

Text::~Text() {
    {
        std::lock_guard lock{mutex_};
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable())
        thread_.join();
}

void Text::Start() {
    std::lock_guard lock{mutex_};
    if (thread_.joinable() || stop_ || state_ != State::Loading)
        return;
    try {
        thread_ = std::thread([this] { Run(); });
    } catch (...) {
        state_ = State::Failed; // no thread, no text: the map and the quest card's HUD lines still work
        idle_.notify_all();
    }
}

Text::State Text::state() const {
    std::lock_guard lock{mutex_};
    return state_;
}

std::optional<std::string> Text::Villager(std::int32_t id) const {
    std::lock_guard lock{mutex_};
    if (state_ != State::Ready)
        return std::nullopt;
    const auto it = villagers_.find(id);
    return it == villagers_.end() ? std::string{} : it->second;
}

std::optional<std::string> Text::Quest(std::int32_t mission) {
    std::lock_guard lock{mutex_};
    if (state_ == State::Failed)
        return std::nullopt;
    if (const auto it = quests_.find(mission); it != quests_.end())
        return it->second;
    quests_.emplace(mission, std::nullopt);
    quest_asks_.push_back(mission);
    wake_.notify_one();
    return std::nullopt;
}

std::optional<std::string> Text::Step(std::string_view key) {
    std::lock_guard lock{mutex_};
    if (state_ == State::Failed)
        return std::nullopt;
    if (const auto it = steps_.find(key); it != steps_.end())
        return it->second;
    steps_.emplace(std::string{key}, std::nullopt);
    step_asks_.emplace_back(key);
    wake_.notify_one();
    return std::nullopt;
}

bool Text::WaitIdle(std::chrono::milliseconds limit) {
    std::unique_lock lock{mutex_};
    return idle_.wait_for(lock, limit, [&] {
        return state_ == State::Failed ||
               (state_ == State::Ready && quest_asks_.empty() && step_asks_.empty() && !busy_);
    });
}

void Text::Run() {
#if defined(__linux__)
    // Below the game's own threads, like the Dread map job and the P5R prewarm: this is background work.
    setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 10);
#endif
    bool ok = false;
    try {
        ok = Load();
    } catch (...) {
        ok = false;
    }
    {
        std::lock_guard lock{mutex_};
        state_ = ok ? State::Ready : State::Failed;
        if (!ok)
            quest_asks_.clear(), step_asks_.clear();
    }
    idle_.notify_all();
    while (ok) {
        std::int32_t quest = 0;
        std::string step;
        bool is_quest = false;
        {
            std::unique_lock lock{mutex_};
            wake_.wait(lock, [&] { return stop_ || !quest_asks_.empty() || !step_asks_.empty(); });
            if (stop_)
                return;
            if (!quest_asks_.empty()) {
                quest = quest_asks_.front(), is_quest = true;
                quest_asks_.pop_front();
            } else {
                step = std::move(step_asks_.front());
                step_asks_.pop_front();
            }
            busy_ = true;
        }
        std::string answer;
        try {
            if (!is_quest)
                answer = Lookup(step).value_or("");
            else if (const auto k = quest_keys_.find(quest); k != quest_keys_.end())
                answer = Lookup(k->second).value_or("");
        } catch (...) {
            answer.clear();
        }
        {
            std::lock_guard lock{mutex_};
            if (is_quest)
                quests_[quest] = std::move(answer);
            else if (const auto it = steps_.find(step); it != steps_.end())
                it->second = std::move(answer);
            busy_ = false;
        }
        idle_.notify_all();
    }
}

bool Text::Load() {
    const auto stopping = [&] {
        std::lock_guard lock{mutex_};
        return stop_;
    };
    if (!zip_.Open(romfs_, LocZipPath) || stopping())
        return false;
    const auto chars = ReadWhole(romfs_, CharacterList);
    const auto villagers = chars ? ParseItemList(*chars) : std::nullopt;
    if (!villagers || stopping())
        return false;
    std::unordered_map<std::int32_t, std::string> names;
    for (const auto& [id, key] : *villagers)
        names[id] = Lookup(key).value_or("");
    if (stopping())
        return false;
    // The quest list is the biggest file (about 4 MB in 1.25.3): only each quest's name key is kept.
    const auto missions = ReadWhole(romfs_, MissionList);
    auto quests = missions ? ParseItemList(*missions) : std::nullopt;
    if (!quests)
        return false;
    for (auto& [id, key] : *quests)
        quest_keys_[id] = std::move(key);
    std::lock_guard lock{mutex_};
    villagers_ = std::move(names);
    return true;
}

std::optional<std::string> Text::Lookup(std::string_view full_key) {
    const auto split = SplitTextKey(full_key);
    if (!split)
        return std::nullopt;
    const std::string member = LowerCopy(split->first);
    auto table = tables_.find(member);
    if (table == tables_.end()) {
        if (tables_.size() >= MaxTables)
            tables_.clear();
        std::unordered_map<std::string, std::string> entries;
        if (const auto bytes = zip_.Read(split->first))
            ForEachLocEntry(*bytes, [&](std::string_view k, std::string_view v) {
                entries.insert_or_assign(std::string{k}, std::string{v});
            });
        table = tables_.emplace(member, std::move(entries)).first;
    }
    const auto it = table->second.find(split->second);
    if (it == table->second.end())
        return std::nullopt;
    return CleanText(it->second);
}

} // namespace ddv
