// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// UE 4.27 .pak (version 11, unencrypted): files by path, stored or Oodle-compressed.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mlb_iostore.h"

namespace MlbUe {

class Pak {
public:
    bool Open(FileReader read, const std::string& path);
    // `path` below the mount point, e.g. "Vermillion/Content/Localization/gametext/it/gametext.locres"
    bool Read(std::string_view path, std::vector<std::uint8_t>& out) const;
    std::vector<std::string> List() const;

private:
    struct Entry {
        std::uint64_t offset, size, usize;
        std::uint32_t method, block_size;
        std::vector<std::pair<std::uint64_t, std::uint64_t>> blocks; // relative to `offset`
    };
    std::optional<Entry> Decode(std::uint32_t at) const;

    FileReader read;
    std::string path, mount;
    std::vector<bool> oodle;
    std::vector<std::uint8_t> encoded;
    std::vector<std::pair<std::string, std::uint32_t>> files; // sorted path, encoded entry offset
};

} // namespace MlbUe
