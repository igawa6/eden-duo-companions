#pragma once
#include <cstdint>
#include "dsmod_module_abi.h"
#include "loadout/snapshot.h"
#include "x/progress.h"
#include "tracker/captures.h"

namespace spira {
enum class Game : uint8_t { Unknown, X, X2 };
enum class Mode : uint8_t { Unknown, Field, Battle, Menu };
struct Member {
    const char* name = nullptr;
    const char* status = nullptr; // Short condition or role when known.
    uint32_t hp = 0, max_hp = 0, mp = 0, max_mp = 0;
    int gauge = -1; // 0..100 when known, e.g. overdrive or ATB
    bool active = true;
    int level = -1; // 1..99 for validated X-2 party members
    x::Progress growth{}; // FFX field record, optional even for a valid party
};
// A snapshot of the current visible subtitle. Kept in memory for the current session only.
struct Utterance {
    char speaker[48]{};
    char text[480]{};
};
struct Frame {
    Game game = Game::Unknown;
    Mode mode = Mode::Unknown;
    int count = 0;
    Member party[10]{}; // active first
    int64_t gil = -1;
    int64_t primers = -1; // bit 0 = I
    int64_t dresspheres = -1;
    int chapter = -1;
    int progress_percent = -1;
    int story = -1;
    int location = -1;
    int play_seconds = -1;
    const char* label = nullptr; // optional short location or mode label
    Utterance line{};
    loadout::Snapshot loadout{};
    captures::Arena arena{};
    captures::Creator creator{};
};
}  // namespace spira
