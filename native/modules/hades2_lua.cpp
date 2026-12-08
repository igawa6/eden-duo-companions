// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hades2_lua.h"

#include <cstring>
#include <vector>

namespace Hades2 {
namespace {

// Verified live on Hades II (both builds) with the dev console: the VM uses the Lua 5.4 struct
// layout (64-bit), NOT 5.2. Table: lsizenode @0x0B, alimit u64 @0x10, array @0x20, node @0x28,
// metatable @0x30, gclist @0x38 (the first draft read the array size at 0x38, i.e. the gclist
// pointer: every array-part read then saw size 0, which is why traits/stuff pages stayed empty
// while every hash-part read - health, mana, currencies - worked fine).
// lua_State: l_G @0x18; global_State: mainthread @0x08, l_registry TValue @0x40.
// Registry array[1] = globals (LUA_RIDX_GLOBALS = 2, 1-based). A hexdump of Hero.Traits showed
// alimit = 7 at +0x10 with 7 table TValues at the array pointer - the layout proof.
constexpr std::uint64_t kOffLuaStateGlobal = 0x18;      // lua_State::l_G
constexpr std::uint64_t kOffGlobalRegistry = 0x40;      // global_State::l_registry (TValue, 16B)
constexpr std::uint64_t kOffTableLsizenode = 0x0B;      // Table::lsizenode (u8)
constexpr std::uint64_t kOffTableArray = 0x18;          // Table::array (TValue*)
constexpr std::uint64_t kOffTableNode = 0x20;           // Table::node (Node*)
constexpr std::uint64_t kOffTableAlimit = 0x38;         // Table::alimit (u64)

constexpr std::size_t kTValueSize = 16;                 // value (8) + tt_ (4) + pad (4)
constexpr std::size_t kNodeSize = 0x28;                 // i_val (16) + i_key (16) + next (8)
constexpr std::uint64_t kOffNodeKeyVal = 0x10;          // Node::i_key.nk.value_
constexpr std::uint64_t kOffNodeKeyTt = 0x18;           // Node::i_key.nk.tt_

constexpr std::uint64_t kOffTStringLen = 0x10;          // TString::len (u64)
constexpr std::uint64_t kOffTStringData = 0x18;         // char data[]

// Lua 5.2 string hash (luaS_hash): seed = g->seed? Note: in Lua 5.2, string hash depends on
// global_State::seed, so instead of hashing on the host we scan the table's node array directly
// when the table is small (<= 1024 nodes) or match TString* by reading key strings.
// For _G itself (which has ~2000-4000 globals), scanning 4096 nodes in 1-2 bulk read_memory calls
// takes < 0.2ms, and once CurrentRun / GameState Table* are found we can cache them!

struct RawNode {
    std::uint64_t val_u64;
    std::int32_t val_tt;
    std::uint32_t pad0;
    std::uint64_t key_u64;
    std::int32_t key_tt;
    std::uint32_t pad1;
    std::uint64_t next;
};
static_assert(sizeof(RawNode) == kNodeSize);

} // namespace

double LuaReader::TValue::AsNumber() const {
    double d = 0.0;
    std::memcpy(&d, &val_u64, sizeof(d));
    return d;
}

std::uint64_t LuaReader::ResolveGlobalsTable(const EdenDsmodHostApi& host,
                                             std::uint64_t state_ptr_addr) {
    std::uint64_t L = 0;
    if (!Read(host, state_ptr_addr, L) || !L)
        return 0;
    std::uint64_t l_G = 0;
    if (!Read(host, L + kOffLuaStateGlobal, l_G) || !l_G)
        return 0;
    std::uint64_t registry_table = 0;
    std::int32_t registry_tt = 0;
    if (!Read(host, l_G + kOffGlobalRegistry, registry_table) ||
        !Read(host, l_G + kOffGlobalRegistry + 8, registry_tt))
        return 0;
    if ((registry_tt & 0x0F) != 5 || !registry_table)
        return 0;

    // LUA_RIDX_GLOBALS = 2 -> array[1] (1-based index 2)
    std::uint64_t alimit = 0;
    std::uint64_t array_ptr = 0;
    if (!Read(host, registry_table + kOffTableAlimit, alimit) || alimit < 2)
        return 0;
    if (!Read(host, registry_table + kOffTableArray, array_ptr) || !array_ptr)
        return 0;

    std::uint64_t globals_table = 0;
    std::int32_t globals_tt = 0;
    if (!Read(host, array_ptr + kTValueSize, globals_table) ||
        !Read(host, array_ptr + kTValueSize + 8, globals_tt))
        return 0;
    if ((globals_tt & 0x0F) != 5)
        return 0;
    return globals_table;
}

std::optional<std::string> LuaReader::ReadString(const EdenDsmodHostApi& host,
                                                 std::uint64_t tstring_addr,
                                                 std::size_t max_len) {
    if (!tstring_addr || !host.read_memory)
        return std::nullopt;
    std::uint64_t len = 0;
    if (!Read(host, tstring_addr + kOffTStringLen, len))
        return std::nullopt;
    if (len > max_len)
        len = max_len;
    std::string out(len, '\0');
    if (len > 0 &&
        host.read_memory(host.userdata, tstring_addr + kOffTStringData, out.data(), len) !=
            EDEN_DSMOD_TRUE) {
        return std::nullopt;
    }
    return out;
}

std::optional<LuaReader::TValue> LuaReader::GetField(const EdenDsmodHostApi& host,
                                                     std::uint64_t table_addr,
                                                     std::string_view key) {
    if (!table_addr || !host.read_memory)
        return std::nullopt;

    std::uint8_t lsizenode = 0;
    std::uint64_t node_ptr = 0;
    if (!Read(host, table_addr + kOffTableLsizenode, lsizenode) ||
        !Read(host, table_addr + kOffTableNode, node_ptr) || !node_ptr) {
        return std::nullopt;
    }
    if (lsizenode > 16)
        return std::nullopt; // sanity cap (65536 nodes)

    const std::size_t count = std::size_t{1} << lsizenode;
    std::vector<RawNode> nodes(count);
    if (host.read_memory(host.userdata, node_ptr, nodes.data(), count * sizeof(RawNode)) !=
        EDEN_DSMOD_TRUE) {
        return std::nullopt;
    }

    for (const auto& n : nodes) {
        if ((n.key_tt & 0x0F) != 4 || !n.key_u64) // LUA_TSTRING
            continue;
        if ((n.val_tt & 0x0F) == 0) // nil value (dead entry)
            continue;
        std::uint64_t len = 0;
        if (!Read(host, n.key_u64 + kOffTStringLen, len) || len != key.size())
            continue;
        std::string buf(len, '\0');
        if (len > 0 &&
            host.read_memory(host.userdata, n.key_u64 + kOffTStringData, buf.data(), len) !=
                EDEN_DSMOD_TRUE) {
            continue;
        }
        if (buf == key) {
            return TValue{n.val_u64, n.val_tt};
        }
    }
    return std::nullopt;
}

bool LuaReader::WriteNumberField(const EdenDsmodHostApi& host, std::uint64_t table_addr,
                                 std::string_view key, double value) {
    if (!table_addr || !host.read_memory || !host.write_memory)
        return false;

    std::uint8_t lsizenode = 0;
    std::uint64_t node_ptr = 0;
    if (!Read(host, table_addr + kOffTableLsizenode, lsizenode) ||
        !Read(host, table_addr + kOffTableNode, node_ptr) || !node_ptr) {
        return false;
    }
    if (lsizenode > 10)
        return false; // mailbox tables are tiny; refuse huge tables as a safety guard

    const std::size_t count = std::size_t{1} << lsizenode;
    std::vector<RawNode> nodes(count);
    if (host.read_memory(host.userdata, node_ptr, nodes.data(), count * sizeof(RawNode)) !=
        EDEN_DSMOD_TRUE) {
        return false;
    }

    for (std::size_t i = 0; i < count; ++i) {
        const auto& n = nodes[i];
        if ((n.key_tt & 0x0F) != 4 || !n.key_u64) // LUA_TSTRING
            continue;
        if ((n.val_tt & 0x0F) != 3) // LUA_TNUMBER only (never mutate types or GC refs)
            continue;
        std::uint64_t len = 0;
        if (!Read(host, n.key_u64 + kOffTStringLen, len) || len != key.size())
            continue;
        std::string buf(len, '\0');
        if (len > 0 &&
            host.read_memory(host.userdata, n.key_u64 + kOffTStringData, buf.data(), len) !=
                EDEN_DSMOD_TRUE) {
            continue;
        }
        if (buf == key) {
            std::uint64_t bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            const std::uint64_t dst = node_ptr + i * sizeof(RawNode);
            return host.write_memory(host.userdata, dst, &bits, sizeof(bits)) == EDEN_DSMOD_TRUE;
        }
    }
    return false;
}

std::optional<LuaReader::TValue> LuaReader::GetPath(const EdenDsmodHostApi& host,
                                                    std::uint64_t table_addr,
                                                    std::initializer_list<std::string_view> keys) {
    std::uint64_t cur = table_addr;
    std::optional<TValue> res;
    std::size_t i = 0;
    for (std::string_view k : keys) {
        res = GetField(host, cur, k);
        if (!res)
            return std::nullopt;
        ++i;
        if (i < keys.size()) {
            if (!res->IsTable() || !res->val_u64)
                return std::nullopt;
            cur = res->val_u64;
        }
    }
    return res;
}

int LuaReader::CountTableEntries(const EdenDsmodHostApi& host, std::uint64_t table_addr) {
    if (!table_addr || !host.read_memory)
        return 0;
    std::uint8_t lsizenode = 0;
    std::uint64_t node_ptr = 0;
    if (!Read(host, table_addr + kOffTableLsizenode, lsizenode) ||
        !Read(host, table_addr + kOffTableNode, node_ptr) || !node_ptr) {
        return 0;
    }
    int total = 0;
    if (lsizenode <= 12) {
        const std::size_t count = std::size_t{1} << lsizenode;
        std::vector<RawNode> nodes(count);
        if (host.read_memory(host.userdata, node_ptr, nodes.data(), count * sizeof(RawNode)) ==
            EDEN_DSMOD_TRUE) {
            for (const auto& n : nodes) {
                if ((n.key_tt & 0x0F) != 0 && (n.val_tt & 0x0F) != 0)
                    ++total;
            }
        }
    }
    return total;
}

std::optional<std::string> LuaReader::FirstStringKey(const EdenDsmodHostApi& host,
                                                     std::uint64_t table_addr) {
    if (!table_addr || !host.read_memory)
        return std::nullopt;
    std::uint8_t lsizenode = 0;
    std::uint64_t node_ptr = 0;
    if (!Read(host, table_addr + kOffTableLsizenode, lsizenode) ||
        !Read(host, table_addr + kOffTableNode, node_ptr) || !node_ptr || lsizenode > 10) {
        return std::nullopt;
    }
    const std::size_t count = std::size_t{1} << lsizenode;
    std::vector<RawNode> nodes(count);
    if (host.read_memory(host.userdata, node_ptr, nodes.data(), count * sizeof(RawNode)) !=
        EDEN_DSMOD_TRUE) {
        return std::nullopt;
    }
    for (const auto& n : nodes) {
        if ((n.key_tt & 0x0F) == 4 && n.key_u64 && (n.val_tt & 0x0F) != 0) {
            return ReadString(host, n.key_u64, 64);
        }
    }
    return std::nullopt;
}

std::vector<LuaReader::TValue> LuaReader::ReadArray(const EdenDsmodHostApi& host,
                                                    std::uint64_t table_addr,
                                                    std::size_t max_items) {
    std::vector<TValue> out;
    if (!table_addr || !host.read_memory)
        return out;
    std::uint64_t alimit = 0;
    std::uint64_t array_ptr = 0;
    if (!Read(host, table_addr + kOffTableAlimit, alimit) || alimit == 0)
        return out;
    if (!Read(host, table_addr + kOffTableArray, array_ptr) || !array_ptr)
        return out;
    std::size_t count = static_cast<std::size_t>(alimit);
    if (count > max_items)
        count = max_items;

    struct RawTValue {
        std::uint64_t val_u64;
        std::int32_t tt;
        std::uint32_t pad;
    };
    static_assert(sizeof(RawTValue) == kTValueSize);
    std::vector<RawTValue> raw(count);
    if (host.read_memory(host.userdata, array_ptr, raw.data(), count * sizeof(RawTValue)) !=
        EDEN_DSMOD_TRUE) {
        return out;
    }
    out.reserve(count);
    for (const auto& r : raw) {
        if ((r.tt & 0x0F) != 0)
            out.push_back(TValue{r.val_u64, r.tt});
    }
    return out;
}

void LuaReader::ForEachHash(
    const EdenDsmodHostApi& host, std::uint64_t table_addr,
    const std::function<void(std::string_view key, const TValue& val)>& cb) {
    if (!table_addr || !host.read_memory)
        return;
    std::uint8_t lsizenode = 0;
    std::uint64_t node_ptr = 0;
    if (!Read(host, table_addr + kOffTableLsizenode, lsizenode) ||
        !Read(host, table_addr + kOffTableNode, node_ptr) || !node_ptr || lsizenode > 14) {
        return;
    }
    const std::size_t count = std::size_t{1} << lsizenode;
    std::vector<RawNode> nodes(count);
    if (host.read_memory(host.userdata, node_ptr, nodes.data(), count * sizeof(RawNode)) !=
        EDEN_DSMOD_TRUE) {
        return;
    }
    for (const auto& n : nodes) {
        if ((n.key_tt & 0x0F) != 4 || !n.key_u64 || (n.val_tt & 0x0F) == 0)
            continue;
        if (auto k = ReadString(host, n.key_u64, 96)) {
            cb(*k, TValue{n.val_u64, n.val_tt});
        }
    }
}

void LuaReader::ForEachHashEntries(
    const EdenDsmodHostApi& host, std::uint64_t table_addr,
    const std::function<void(const TValue& key, const TValue& val)>& cb) {
    if (!table_addr || !host.read_memory)
        return;
    std::uint8_t lsizenode = 0;
    std::uint64_t node_ptr = 0;
    if (!Read(host, table_addr + kOffTableLsizenode, lsizenode) ||
        !Read(host, table_addr + kOffTableNode, node_ptr) || !node_ptr || lsizenode > 12) {
        return;
    }
    const std::size_t count = std::size_t{1} << lsizenode;
    std::vector<RawNode> nodes(count);
    if (host.read_memory(host.userdata, node_ptr, nodes.data(), count * sizeof(RawNode)) !=
        EDEN_DSMOD_TRUE) {
        return;
    }
    for (const auto& n : nodes) {
        if ((n.key_tt & 0x0F) == 0 || (n.val_tt & 0x0F) == 0)
            continue;
        cb(TValue{n.key_u64, n.key_tt}, TValue{n.val_u64, n.val_tt});
    }
}

void LuaReader::ForEachHashValues(
    const EdenDsmodHostApi& host, std::uint64_t table_addr,
    const std::function<void(const TValue& val)>& cb) {
    ForEachHashEntries(host, table_addr, [&](const TValue&, const TValue& val) { cb(val); });
}

} // namespace Hades2
