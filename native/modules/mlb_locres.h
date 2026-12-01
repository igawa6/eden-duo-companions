// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// UE4 .locres (versions 2 and 3): one localized string by namespace and key, as UTF-8.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace MlbUe {

std::optional<std::string> LocresLookup(std::span<const std::uint8_t> locres, std::string_view ns, std::string_view key);
// several strings of a namespace in one pass: key -> string, for the keys found
std::unordered_map<std::string, std::string> LocresLookup(std::span<const std::uint8_t> locres, std::string_view ns,
                                                          const std::unordered_set<std::string>& keys);

} // namespace MlbUe
