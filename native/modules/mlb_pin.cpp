// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_pin.h"

#include <array>

#include "core/mods/modules/dsmod_module_sdk.h"

namespace MlbPin {
namespace {
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s64 = std::int64_t;

bool Pair(const EdenDsmodHostApi& host, u64 at, std::array<u32, 2>& w) {
    const u64 pc = host.main_base + at;
    return dsmod_sdk::InMain(host.main_base, host.main_size, pc, 8) && Read(host, pc, w.data(), 8);
}

u64 Page(u64 pc, u32 adrp) {
    const s64 off = static_cast<s64>(((adrp >> 29) & 3) | ((adrp >> 5) & 0x7FFFF) << 2) << 43 >> 31;
    return (pc & ~u64{0xFFF}) + static_cast<u64>(off);
}

} // namespace

bool Read(const EdenDsmodHostApi& host, u64 at, void* out, std::size_t size) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, at, out, size);
}

u64 AdrpAdd(const EdenDsmodHostApi& host, u64 at, u32 reg) {
    std::array<u32, 2> w{};
    if (!Pair(host, at, w) || (w[0] & 0x9F00001F) != (0x90000000 | reg) || (w[1] & 0xFFC003FF) != (0x91000000 | reg << 5 | reg))
        return 0;
    return Page(host.main_base + at, w[0]) + ((w[1] >> 10) & 0xFFF);
}

u64 AdrpLdr(const EdenDsmodHostApi& host, u64 at, u32 base) {
    std::array<u32, 2> w{};
    if (!Pair(host, at, w) || (w[0] & 0x9F00001F) != (0x90000000 | base) || (w[1] & 0xFFC003E0) != (0xF9400000 | base << 5))
        return 0;
    return Page(host.main_base + at, w[0]) + ((w[1] >> 10) & 0xFFF) * 8;
}

} // namespace MlbPin
