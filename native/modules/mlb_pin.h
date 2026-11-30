// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// Globals of the running main, decoded from the game's own instructions at build-pinned code offsets.
#pragma once

#include <cstddef>
#include <cstdint>

#include "core/mods/dsmod_module_abi.h"

namespace MlbPin {

bool Read(const EdenDsmodHostApi& host, std::uint64_t at, void* out, std::size_t size);

// The address an ADRP + ADD (64-bit immediate, no shift) pair on `reg` at main+`at` builds; 0 when the
// instructions are not that pair (only the immediates may vary).
std::uint64_t AdrpAdd(const EdenDsmodHostApi& host, std::uint64_t at, std::uint32_t reg);
// The global an ADRP `base` + LDR (64-bit, unsigned offset) pair at main+`at` loads from; 0 otherwise.
std::uint64_t AdrpLdr(const EdenDsmodHostApi& host, std::uint64_t at, std::uint32_t base);

} // namespace MlbPin
