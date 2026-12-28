// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The words the module writes into Kirby's shaders, from its own code: shader_changes <Model.bfres> (gen_shader_changes.py)
#include "kirby_colour.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

// (kirby_colour.cpp reads the characters' names with these; no name is read here)
namespace KirbyAssets {
std::vector<std::string> MsbtLabels(std::span<const std::uint8_t>) { return {}; }
std::optional<std::u32string> MsbtText(std::span<const std::uint8_t>, std::string_view) { return std::nullopt; }
} // namespace KirbyAssets

int main(int argc, char** argv) {
    if (argc < 2)
        return 2;
    std::ifstream in(argv[1], std::ios::binary);
    const std::vector<std::uint8_t> model{std::istreambuf_iterator<char>(in), {}};
    const auto hex = [](std::uint64_t v) { return static_cast<unsigned long long>(v); };
    for (const auto& p : KirbyColour::Presets) {
        std::printf("preset %.*s\n", int(p.key.size()), p.key.data());
        for (const auto& w : KirbyColour::PresetWrites(model, p))
            if (w.code) {
                std::uint64_t v;
                std::memcpy(&v, w.bytes.data(), 8);
                std::printf("w %x %llx\n", w.at, hex(v));
            }
    }
    for (const auto& prog : KirbyColour::YyEyePrograms) {
        std::printf("eyes %x %x %x\n", prog.code[0], prog.code[1], prog.code[2]);
        for (const auto& w : prog.words)
            std::printf("e %x %llx %llx\n", w.at, hex(w.game), hex(w.ours));
    }
}
