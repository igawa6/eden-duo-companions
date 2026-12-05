// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Where the player is: map paths ("Town/Town/Step", "Level2/Stage1/Step") in a synthetic scene heap.
#include "kfl_place.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using u64 = std::uint64_t;
constexpr u64 Base = 0x2167C00738; // not 8-aligned on purpose: the scene heap starts like this
constexpr u64 Size = 0x300000;

struct Heap {
    std::vector<unsigned char> bytes = std::vector<unsigned char>(Size);
    void Put(u64 at, const char* text) { std::memcpy(&bytes[at - Base], text, std::strlen(text) + 1); }
    KflPlace::ReadFn Read() {
        return [this](u64 at, void* out, std::size_t n) {
            if (at < Base || at + n > Base + Size)
                return false;
            std::memcpy(out, &bytes[at - Base], n);
            return true;
        };
    }
};

KflPlace::Place Run(KflPlace::Finder& f, Heap& h, u64 token = 1, int samples = 64) {
    KflPlace::Place p;
    for (int i = 0; i < samples; ++i)
        p = f.Sample(h.Read(), Base, Base + Size, token);
    return p;
}

void ParsesPaths() {
    using KflPlace::Kind;
    auto p = KflPlace::Parse("Level2/Stage1/Step");
    assert(p.kind == Kind::Stage && p.level == 2 && p.stage == 1);
    assert(KflPlace::Parse("Town/Town/Step").kind == Kind::Town);
    assert(KflPlace::Parse("Wmap/Wmap/Step").kind == Kind::Wmap);
    assert(KflPlace::Parse("Arena/Lobby/Step").kind == Kind::Other);
    assert(KflPlace::Parse("Level2/Stage1/Stop").kind == Kind::None);
    assert(KflPlace::Parse("Actor/Gimmick/TwAbilityRoomDoor").kind == Kind::None);
    assert(KflPlace::Parse("Level/Stage1/Step").kind == Kind::Other); // no number: not a story stage
}

void FindsTown() {
    Heap h;
    h.Put(0x2167D00000, "Town/Town/Step");
    KflPlace::Finder f;
    const auto p = Run(f, h);
    assert(p.kind == KflPlace::Kind::Town);
    assert(p.path == "Town/Town/Step");
}

void StagePathWinsOverOthers() {
    Heap h;
    h.Put(0x2167C80000, "Wmap/Wmap/Step");
    h.Put(0x2167E00000, "Level3/Stage4/Step");
    KflPlace::Finder f;
    const auto p = Run(f, h);
    assert(p.kind == KflPlace::Kind::Stage && p.level == 3 && p.stage == 4);
}

void UnknownUntilAFullPass() {
    Heap h;
    h.Put(0x2167C00740, "Level1/Stage2/Step");
    KflPlace::Finder f;
    // 3 MiB at 1 MiB per sample: the first two samples have not seen the whole heap yet
    assert(f.Sample(h.Read(), Base, Base + Size, 1).kind == KflPlace::Kind::None);
    assert(Run(f, h).kind == KflPlace::Kind::Stage);
}

void SceneChangeStartsOver() {
    Heap h;
    h.Put(0x2167D00000, "Town/Town/Step");
    KflPlace::Finder f;
    assert(Run(f, h, 1).kind == KflPlace::Kind::Town);
    h.Put(0x2167D00000, "Level2/Stage2/Step");
    const auto first = f.Sample(h.Read(), Base, Base + Size, 2); // new scene: nothing known yet
    assert(first.kind == KflPlace::Kind::None);
    assert(Run(f, h, 2).kind == KflPlace::Kind::Stage);
}

void PathOverwrittenStartsOver() {
    Heap h;
    h.Put(0x2167D00000, "Level2/Stage2/Step");
    KflPlace::Finder f;
    assert(Run(f, h).kind == KflPlace::Kind::Stage);
    h.Put(0x2167D00000, "xxxx");
    assert(f.Sample(h.Read(), Base, Base + Size, 1).kind == KflPlace::Kind::None);
}

void NothingFound() {
    Heap h;
    KflPlace::Finder f;
    assert(Run(f, h).kind == KflPlace::Kind::None);
}
} // namespace

int main() {
    ParsesPaths();
    FindsTown();
    StagePathWinsOverOthers();
    UnknownUntilAFullPass();
    SceneChangeStartsOver();
    PathOverwrittenStartsOver();
    NothingFound();
    std::puts("kfl_place_test: all passed");
}
