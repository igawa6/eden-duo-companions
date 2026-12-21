// SPDX-License-Identifier: GPL-3.0-or-later
// Disney Dreamlight Valley companion: quest names, quest step text and villager names, in English,
// read at runtime from the player's own game files. None of the game's text is shipped.
//
//   - The item lists: Data/StreamingAssets/itemlist/Mission.json and Character.json. Despite the
//     name they are not JSON but a run of records, each {varint, varint length, protobuf message};
//     in the message, field 1 is the item's id (a quest's missionId, a villager's item id) and
//     field 3 the text key of its name.
//   - The text: Data/StreamingAssets/Localization/LocDB_en-US.zip (the table 1.0.0 already reads the
//     area names from). A text key "<table>.<key>" names its table: the zip member "<table>.locbin",
//     matched without regard to case (a key may say "Story/ABC_010" for a member stored as
//     "Story/Abc_010"), holds {key, text} entries. A step's key comes from the game's memory
//     (ddv_world.h), a quest's name key from Mission.json, a villager's from Character.json.
//
// Threading: Text reads on its own thread, below the game's threads. The tick thread and the asset
// worker only ever look up what is already read, under a mutex, and never wait for a file.
#pragma once
#include "chained_echoes_unity.h"
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ddv {

inline constexpr std::string_view MissionList = "Data/StreamingAssets/itemlist/Mission.json";
inline constexpr std::string_view CharacterList = "Data/StreamingAssets/itemlist/Character.json";
inline constexpr std::string_view LocZipPath = "Data/StreamingAssets/Localization/LocDB_en-US.zip";

// ---- pure parsers, exposed for the tests ----
// Each record of an item list that has both an id and a name key: {id, key}. nullopt when the list
// is cut short or a record does not parse.
std::optional<std::vector<std::pair<std::int32_t, std::string>>> ParseItemList(std::span<const std::uint8_t> list);
// Calls fn(key, text) for every entry of a .locbin table (protobuf: repeated {1: key, 2: text}).
// False when the table does not parse (entries before the fault were still passed on).
bool ForEachLocEntry(std::span<const std::uint8_t> table,
                     const std::function<void(std::string_view key, std::string_view text)>& fn);
// "<table>.<key>" -> {"<table>.locbin", "<key>"}; nullopt without a table.
std::optional<std::pair<std::string, std::string>> SplitTextKey(std::string_view full_key);
// Game text (UTF-8) as the bottom screen's font can draw it, by the same rules as the private
// build's text tool: <tags> removed, curly quotes, dashes, ellipses and bullets made plain, trade
// marks and hearts dropped, then only code points 32-255 kept (UTF-8 out), spaces run together and
// trimmed.
std::string CleanText(std::string_view utf8);
// A step text with its placeholders filled: {TargetNPC} / {TargetCharacter} (any case) become the
// villager's name ("a villager" when it is not known), {ItemName} "the items", anything else in
// braces is dropped; spaces left before punctuation are tidied.
std::string FillIn(std::string text, std::string_view villager);

// A zip's directory kept small: per member, a hash of its lower-case name and where it is.
class LocZip {
public:
    bool Open(const ce_unity::RangeReader& reader, std::string_view zip);
    // The member's bytes, its name matched without regard to case; nullopt when it is not there.
    std::optional<std::vector<std::uint8_t>> Read(std::string_view member) const;
    std::size_t Members() const { return entries_.size(); }

private:
    struct Entry {
        std::uint64_t hash;
        std::uint32_t local, packed, plain;
        std::uint16_t method, flags;
    };
    const ce_unity::RangeReader* reader_ = nullptr;
    std::string zip_;
    std::uint64_t size_ = 0;
    std::vector<Entry> entries_; // sorted by hash
};

// The quest and villager text from the player's own files. Looking up never blocks: an answer not
// read yet is asked for, and the reading thread fills it in.
class Text {
public:
    enum class State { Loading, Ready, Failed };
    // `romfs` must outlive the Text. Start() begins reading on Text's own thread.
    explicit Text(ce_unity::RangeReader romfs);
    ~Text();
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
    void Start();
    State state() const;

    // nullopt: not read yet (asked for now); "": the game has no text for it.
    std::optional<std::string> Villager(std::int32_t id) const;
    std::optional<std::string> Quest(std::int32_t mission);
    std::optional<std::string> Step(std::string_view key);
    // Waits until everything asked for so far has an answer (tests and tools). False on timeout.
    bool WaitIdle(std::chrono::milliseconds limit);

private:
    void Run();
    bool Load();                                                // villagers, the quests' name keys
    std::optional<std::string> Lookup(std::string_view full_key); // reading thread only

    ce_unity::RangeReader romfs_;
    LocZip zip_;                                                        // reading thread only
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> tables_; // ditto
    std::unordered_map<std::int32_t, std::string> quest_keys_;          // ditto, after Load

    // Shared with the lookups, under mutex_. In quests_ and steps_, nullopt = asked, not read yet.
    mutable std::mutex mutex_;
    std::condition_variable wake_, idle_;
    std::thread thread_;
    bool stop_ = false, busy_ = false;
    State state_ = State::Loading;
    std::unordered_map<std::int32_t, std::string> villagers_;
    std::unordered_map<std::int32_t, std::optional<std::string>> quests_;
    std::map<std::string, std::optional<std::string>, std::less<>> steps_;
    std::deque<std::int32_t> quest_asks_;
    std::deque<std::string> step_asks_;
};

} // namespace ddv
