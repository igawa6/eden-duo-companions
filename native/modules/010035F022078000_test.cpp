// SPDX-FileCopyrightText: Copyright 2026 bitesnake3
// SPDX-License-Identifier: GPL-3.0-or-later
//
// DRAGON BALL Sparking! ZERO companion (dsmod-sz): checks that need no game. The build gate refuses every build but
// update 2.0.76's (all 32 bytes), and the embedded drawing steps inflate to their recorded size and load, with a
// recipe for every picture the four tabs open on.

#include "010035F022078000.cpp"

#include <cassert>
#include <cstdio>

int main() {
    // Build gate: the whole 64-digit ID, upper case, zero padded; a 16-digit prefix or another build is refused.
    assert(SupportsBuild("68EDAFD68C7BC1A1AF50B82AAC83801800000000000000000000000000000000") == EDEN_DSMOD_TRUE);
    assert(SupportsBuild("68EDAFD68C7BC1A1") == EDEN_DSMOD_FALSE);
    assert(SupportsBuild("68EDAFD68C7BC1A1AF50B82AAC83801900000000000000000000000000000000") == EDEN_DSMOD_FALSE);
    assert(SupportsBuild(nullptr) == EDEN_DSMOD_FALSE);
    EdenDsmodHostApi host{};
    std::memset(host.build_id, 0xAB, sizeof(host.build_id));
    assert(Create(&host, "") == nullptr);

    // Drawing steps: inflate, size, format, and the pictures every tab starts on.
    int raw = 0;
    unsigned char* blob = reinterpret_cast<unsigned char*>(stbi_zlib_decode_malloc_guesssize_headerflag(
        reinterpret_cast<const char*>(kArtRecipesZ), int(sizeof kArtRecipesZ), int(kArtRecipesRaw), &raw, 1));
    assert(blob && raw == int(kArtRecipesRaw));
    std::vector<uint8_t> recipes(blob, blob + raw);
    std::free(blob);
    art::Renderer renderer;
    assert(renderer.Load(recipes.data(), recipes.size()));
    assert(renderer.recipes().Nodes() > 0);
    for (const char* name : {"wait_all.png", "page_hud.png", "page_battle.png", "page_objectives.png", "page_stats.png"}) {
        uint32_t root = 0;
        assert(renderer.recipes().Root(name, root));
    }
    for (const auto& tex : kArtTex) assert(ArtTexturePath(tex[0]) != nullptr);
    std::printf("dsmod-sz: build gate and %u drawing steps OK\n", unsigned(renderer.recipes().Nodes()));
    return 0;
}
