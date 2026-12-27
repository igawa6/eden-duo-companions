// SPDX-License-Identifier: GPL-3.0-or-later
// Hades reader tests, no game files needed:
//  - Duo / Legendary requirement logic (one owned trait per set unlocks the linked upgrade);
//  - boon descriptions filled from a trait table laid out in synthetic guest memory the way
//    TraitScripts.lua SetTraitTextData leaves it (Lua 5.2 Table / Node / TString, 64-bit);
//  - tap actions.

#include "hades1_reader.h"

#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {
using TV = Hades1::LuaReader::TValue;

// One English text table (the reader loads Content/Game/Text/en/*.sjson).
const std::string kHelpText = R"({
  Texts = [
    { Id = "Attack" DisplayName = "Attack" }
    {
      Id = "ZeusWeaponTrait"
      DisplayName = "Lightning Strike"
      Description = "Your {$Keywords.Attack} emits chain-lightning when you damage a foe. \n {!Icons.Bullet}{#PropertyFormat}Lightning Damage: \Column 380 {#PreviousFormat}{$TooltipData.DisplayDelta1}"
    }
  ]
})";

std::size_t ReadRomfs(void*, const char* path, std::uint64_t offset, void* out, std::size_t size) {
    if (std::string_view(path) != "Content/Game/Text/en/HelpText.en.sjson" || offset >= kHelpText.size())
        return 0;
    const std::size_t n = std::min(size, kHelpText.size() - static_cast<std::size_t>(offset));
    std::memcpy(out, kHelpText.data() + offset, n);
    return n;
}

// Synthetic guest heap.
constexpr std::uint64_t kBase = 0x10000000;
std::vector<std::uint8_t> heap(1 << 16);
std::uint64_t top = 0x100;

std::uint64_t Alloc(std::size_t n) {
    const std::uint64_t a = kBase + top;
    top += (n + 15) & ~std::size_t{15};
    assert(top <= heap.size());
    return a;
}
std::uint8_t* At(std::uint64_t a) { return heap.data() + (a - kBase); }

EdenDsmodBool ReadMemory(void*, std::uint64_t a, void* out, std::size_t n) {
    if (a < kBase || a + n > kBase + heap.size())
        return EDEN_DSMOD_FALSE;
    std::memcpy(out, At(a), n);
    return EDEN_DSMOD_TRUE;
}

TV Str(const std::string& s) { // TString: len @0x10, chars @0x18
    const std::uint64_t a = Alloc(0x18 + s.size() + 1);
    const std::uint64_t len = s.size();
    std::memcpy(At(a) + 0x10, &len, 8);
    std::memcpy(At(a) + 0x18, s.data(), s.size());
    TV v;
    v.val_u64 = a;
    v.tt = 4;
    return v;
}
TV Num(double d) {
    TV v;
    std::memcpy(&v.val_u64, &d, 8);
    v.tt = 3;
    return v;
}
// Table: lsizenode @0x0B, array @0x18, node @0x20, sizearray @0x38; Node = val, key, next (0x28).
TV Table(const std::map<std::string, TV>& fields, const std::vector<TV>& array = {}) {
    const std::uint64_t t = Alloc(0x40);
    std::uint8_t ls = 0;
    while ((std::size_t{1} << ls) < fields.size())
        ++ls;
    const std::uint64_t nodes = Alloc((std::size_t{1} << ls) * 0x28);
    std::size_t i = 0;
    for (const auto& [k, v] : fields) {
        std::uint8_t* n = At(nodes + i++ * 0x28);
        const TV key = Str(k);
        std::memcpy(n, &v.val_u64, 8);
        std::memcpy(n + 8, &v.tt, 4);
        std::memcpy(n + 16, &key.val_u64, 8);
        std::memcpy(n + 24, &key.tt, 4);
    }
    At(t)[0x0B] = ls;
    std::memcpy(At(t) + 0x20, &nodes, 8);
    if (!array.empty()) {
        const std::uint64_t a = Alloc(array.size() * 16);
        for (std::size_t j = 0; j < array.size(); ++j) {
            std::memcpy(At(a + j * 16), &array[j].val_u64, 8);
            std::memcpy(At(a + j * 16) + 8, &array[j].tt, 4);
        }
        const std::uint32_t size = static_cast<std::uint32_t>(array.size());
        std::memcpy(At(t) + 0x18, &a, 8);
        std::memcpy(At(t) + 0x38, &size, 4);
    }
    TV v;
    v.val_u64 = t;
    v.tt = 5;
    return v;
}
} // namespace

int main() {
    using Hades1::LinkedUpgrade;
    using Hades1::Reader;
    const LinkedUpgrade duo{"CurseSickTrait", {"AresUpgrade", "AthenaUpgrade"},
                            {{"AresWeaponTrait", "AresSecondaryTrait"}, {"AthenaWeaponTrait"}}, true};
    assert(Reader::SetsMet(duo, {}) == 0);
    assert(Reader::SetsMet(duo, {"AresSecondaryTrait"}) == 1);
    assert(Reader::SetsMet(duo, {"AresWeaponTrait", "AresSecondaryTrait"}) == 1); // same set
    assert(Reader::SetsMet(duo, {"AresWeaponTrait", "AthenaWeaponTrait"}) == 2);

    const LinkedUpgrade legendary{"ZeusChargedBoltTrait", {"ZeusUpgrade"},
                                  {{"ZeusWeaponTrait", "ZeusSecondaryTrait"}}, false};
    assert(Reader::SetsMet(legendary, {"ZeusSecondaryTrait"}) == 1);

    // Taking the missing Athena boon completes the Duo; an owned or unrelated pick does not.
    const std::vector<LinkedUpgrade> linked{duo, legendary};
    const auto* u = Reader::Unlocks(linked, {"AresWeaponTrait"}, "AthenaWeaponTrait");
    assert(u && u->trait == "CurseSickTrait");
    assert(!Reader::Unlocks(linked, {"AresWeaponTrait"}, "AresSecondaryTrait"));
    assert(!Reader::Unlocks(linked, {"AresWeaponTrait", "AthenaWeaponTrait"}, "AthenaWeaponTrait"));

    // Descriptions. One Sample with no game loads the texts (English: no language found).
    EdenDsmodHostApi host{};
    host.read_romfs = &ReadRomfs;
    host.read_memory = &ReadMemory;
    Reader r(0x1000, 0, "test");
    r.Sample(host);
    const std::string head = "Your Attack emits chain-lightning when you damage a foe.";
    const auto describe = [&](const TV& t, std::uint64_t def = 0) {
        return r.Describe(host, "ZeusWeaponTrait", t.val_u64, def);
    };
    // Boon menu: DisplayDelta1 -> "Increase1" = OldTotal[1] -> NewTotal[1]
    assert(describe(Table({{"DisplayDelta1", Str("Increase1")}, {"OldTotal1", Str("OldTotal1")},
                           {"NewTotal1", Str("NewTotal1")}, {"OldTotal", Table({}, {Num(10)})},
                           {"NewTotal", Table({}, {Num(15)})}})) ==
           head + "\n\xC2\xB7 Lightning Damage: 10 \xC2\xBB 15");
    // Trait tray (held boon): "Total1" = OldTotal[1]
    assert(describe(Table({{"DisplayDelta1", Str("Total1")}, {"OldTotal", Table({}, {Num(12)})}})) ==
           head + "\n\xC2\xB7 Lightning Damage: 12");
    // Percent template, one decimal
    assert(describe(Table({{"DisplayDelta1", Str("PercentTotal1")}, {"OldTotal", Table({}, {Num(1.5)})}}))
               .ends_with(": 1.5%"));
    // Never shown by the game's UI: the first ExtractValues entry's total, from TraitData
    const TV def = Table({{"ExtractValues", Table({}, {Table({{"ExtractAs", Str("TooltipDamage")}})})}});
    assert(describe(Table({{"TooltipDamageTotal", Num(20)}}), def.val_u64).ends_with(": 20"));
    // No value anywhere (a Duo not owned yet): the stat line goes, the sentence stays
    assert(describe(Table({{"Name", Str("ZeusWeaponTrait")}})) == head);

    // A new boon in the menu: no old value (0), only the new one, as the game shows it
    assert(describe(Table({{"DisplayDelta1", Str("Increase1")}, {"OldTotal1", Str("OldTotal1")},
                           {"NewTotal1", Str("NewTotal1")}, {"OldTotal", Table({}, {Num(0)})},
                           {"NewTotal", Table({}, {Num(38)})}})) ==
           head + "\n\xC2\xB7 Lightning Damage: 38");
    // A held boon keeps the menu's leftovers (0 -> 38): its own current value wins
    const TV held = Table({{"DisplayDelta1", Str("Increase1")}, {"OldTotal1", Str("OldTotal1")},
                           {"NewTotal1", Str("NewTotal1")}, {"OldTotal", Table({}, {Num(0)})},
                           {"NewTotal", Table({}, {Num(38)})}, {"TooltipDamageTotal", Num(45)}});
    assert(r.Describe(host, "ZeusWeaponTrait", held.val_u64, def.val_u64, true).ends_with(": 45"));

    // Tap actions
    assert(r.HandleAction("detail", 103));
    assert(r.HandleAction("detail_close", 0));
    assert(!r.HandleAction("unknown", 0));
    return 0;
}
