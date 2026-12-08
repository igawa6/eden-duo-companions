// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/mods/dsmod_module_abi.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Hades2 {

/// Read-only Lua 5.2 VM memory walker for Hades II (AArch64, 64-bit double LUA_NUMBER).
class LuaReader {
public:
    static constexpr std::uint64_t kInvalidAddr = 0;

    /// Read a guest pointer/value using the host's read_memory callback.
    template <typename T>
    static bool Read(const EdenDsmodHostApi& host, std::uint64_t addr, T& out) {
        if (!addr || !host.read_memory)
            return false;
        return host.read_memory(host.userdata, addr, &out, sizeof(T)) == EDEN_DSMOD_TRUE;
    }

    /// Resolve the _G (LUA_RIDX_GLOBALS) Table* from the static lua_State** at (main_base + state_offset).
    static std::uint64_t ResolveGlobalsTable(const EdenDsmodHostApi& host, std::uint64_t state_ptr_addr);

    /// Read a TValue (16 bytes) from a Lua Table by string key (linear/hash scan).
    struct TValue {
        std::uint64_t val_u64 = 0;
        std::int32_t tt = 0;

        int BaseType() const { return tt & 0x0F; }
        bool IsNil() const { return BaseType() == 0; }
        bool IsBool() const { return BaseType() == 1; }
        bool IsNumber() const { return BaseType() == 3; }
        bool IsString() const { return BaseType() == 4; }
        bool IsTable() const { return BaseType() == 5; }

        double AsNumber() const;
    };

    /// Look up a string key in a Lua Table*. Returns std::nullopt on memory error or missing key.
    static std::optional<TValue> GetField(const EdenDsmodHostApi& host, std::uint64_t table_addr,
                                          std::string_view key);

    /// Safely overwrite an existing LUA_TNUMBER (double) field in a pre-allocated Lua Table*.
    /// Never allocates or changes type tags; returns false if the key is missing or not a number.
    static bool WriteNumberField(const EdenDsmodHostApi& host, std::uint64_t table_addr,
                                 std::string_view key, double value);

    /// Convenience: follow a chain of string keys starting from table_addr.
    static std::optional<TValue> GetPath(const EdenDsmodHostApi& host, std::uint64_t table_addr,
                                         std::initializer_list<std::string_view> keys);

    /// Read a Lua TString* into std::string (clamped to max_len).
    static std::optional<std::string> ReadString(const EdenDsmodHostApi& host,
                                                 std::uint64_t tstring_addr,
                                                 std::size_t max_len = 128);

    /// Count non-nil entries in a Lua Table's hash + array parts (for ActiveEnemies, etc.).
    static int CountTableEntries(const EdenDsmodHostApi& host, std::uint64_t table_addr);

    /// Return the first non-nil string key in a Lua Table's hash part (e.g. equipped weapon).
    static std::optional<std::string> FirstStringKey(const EdenDsmodHostApi& host,
                                                     std::uint64_t table_addr);

    /// Read array[0..sizearray-1] of a Lua Table* (clamped to max_items).
    static std::vector<TValue> ReadArray(const EdenDsmodHostApi& host, std::uint64_t table_addr,
                                         std::size_t max_items = 128);

    /// Iterate non-nil string-keyed entries in a Lua Table's hash part.
    static void ForEachHash(
        const EdenDsmodHostApi& host, std::uint64_t table_addr,
        const std::function<void(std::string_view key, const TValue& val)>& cb);

    /// Iterate ALL non-nil hash entries (including integer/table keys, e.g. OfferedExitDoors).
    static void ForEachHashValues(
        const EdenDsmodHostApi& host, std::uint64_t table_addr,
        const std::function<void(const TValue& val)>& cb);

    /// Iterate ALL non-nil hash entries with both key and value (e.g. integer-keyed ObjectStates).
    static void ForEachHashEntries(
        const EdenDsmodHostApi& host, std::uint64_t table_addr,
        const std::function<void(const TValue& key, const TValue& val)>& cb);
};

} // namespace Hades2
