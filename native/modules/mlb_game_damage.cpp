// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The damage the brothers take in their colours. The battle's pooled BattleDamegeNumber widgets showing Mario's damage
// (type 1, BattleCharaUI's CheckDamageType) get their digits' material Color, which the sprite material adds to the font's
// colours and the game never sets: a negative green and blue turn the yellow-orange red, the dark outline kept. It goes
// back to zero once the widget shows anything else. Those showing Luigi's (type 2) get the font's green row (Tex_V 1),
// which the game's SetDamage puts back to 0 on every hit of a combo. Both are checked on the materials themselves.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "mlb_game.h"

namespace MlbGame {
namespace {

using u8 = std::uint8_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u32 CallRequest = 0x100, CallDone = 0x104, CallCount = 0x108, CallRecords = 0x110, CallParams = 0x800, CallEnd = 0x2000;
// the hook runs at most 40 calls a batch (their records end where Hard Mode's data begins)
constexpr u32 RoomSize = 32, MaxCalls = 40, NoOffset = ~0u;
constexpr int TintCall = 13;
constexpr u8 MarioDamage = 1, LuigiDamage = 2;
constexpr s32 MaxNumbers = 64, MaxParams = 64;
constexpr float GreenRow = 1;
constexpr const char* Digits[]{"Img_Num1", "Img_Num10", "Img_Num100", "Img_Num1000", "Img_Num10000", "Img_Num100000"};
constexpr std::size_t DigitCount = std::size(Digits);

struct Rgba {
    float r, g, b, a;
    bool operator==(const Rgba&) const = default;
};
// Mario's red: most of the font's green and some of its blue taken away (its yellow top turns orange, the rest red)
constexpr Rgba Neutral{0, 0, 0, 0}, MarioRed{0, -0.6f, -0.2f, 1};

std::string Hex(u64 v) {
    char s[24];
    std::snprintf(s, sizeof s, "%llX", static_cast<unsigned long long>(v));
    return s;
}

} // namespace

bool Game::MaterialParam(u64 mid, bool vector, u32 name, void* out) {
    const std::string_view array = vector ? "VectorParameterValues" : "ScalarParameterValues";
    ParamLayout& layout = vector ? vector_layout : scalar_layout;
    if (!layout.stride) {
        const auto [strct, stride] = ue.ArrayStruct(ue.Class(mid), array);
        u32 value{};
        if (strct)
            ue.Properties(strct, [&](const std::string& field, const std::string&, u32 offset) {
                if (field == "ParameterValue")
                    value = offset;
            });
        if (!stride || !value)
            return false;
        layout = {stride, value};
    }
    const u64 at = Field(mid, array);
    u64 data{};
    s32 count{};
    if (!name || !at || !ue.Get(at, data) || !ue.Get(at + 8, count) || count < 0 || count > MaxParams)
        return false;
    // each entry starts with its parameter's FName
    for (s32 k = 0; k < count; ++k) {
        const u64 entry = data + u64{layout.stride} * static_cast<u64>(k);
        if (u32 id{}; ue.Get(entry, id) && id == name)
            return ue.Read(entry + layout.value, out, vector ? sizeof(Rgba) : sizeof(float));
    }
    return false;
}

void Game::SampleDamageTint(const EdenDsmodHostApi& host, bool battle, bool trace) {
    // the pool goes with the battle
    if (!battle) {
        damage_red.clear();
        return;
    }
    if (call_pending || !Hooked() || hook->mailbox_size < CallEnd || !ui_manager)
        return;
    const u64 list = Field(ui_manager, "BattleDamageNumber");
    u64 data{};
    s32 n{};
    if (!list || !ue.Get(list, data) || !ue.Get(list + 8, n) || n <= 0)
        return;
    std::vector<u64> numbers(static_cast<std::size_t>(std::min(n, MaxNumbers)));
    if (!ue.Read(data, numbers.data(), numbers.size() * 8) || !numbers[0])
        return;
    const u64 cls = ue.Class(numbers[0]);
    const u32 type_at = Offset(cls, "UIDamageType");
    if (type_at == NoOffset)
        return;
    if (!color_looked) {
        color_name = ue.FindName("Color"), color_looked = true;
        if (!color_name && trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, "MLB DSMod damage colours: no Color name");
    }

    // an image's own material instance (the dynamic one the game's first SetDamage makes for each digit)
    const auto material = [&](u64 image) -> u64 {
        if (!image)
            return 0;
        if (!brush_object) {
            const auto brush = ue.PropertyOffset(ue.Class(image), "Brush");
            const u64 strct = brush ? ue.PropertyStruct(ue.Class(image), "Brush") : 0;
            if (strct)
                ue.Properties(strct, [&](const std::string& name, const std::string&, u32 offset) {
                    if (name == "ResourceObject")
                        brush_object = *brush + offset;
                });
            if (!brush_object)
                return 0;
        }
        const u64 mid = Ptr(image + brush_object);
        if (mid && !mid_class && ClassName(mid) == "MaterialInstanceDynamic")
            mid_class = ue.Class(mid);
        return mid && mid_class && ue.Class(mid) == mid_class ? mid : 0;
    };
    struct Call {
        u64 object, function;
        u8 params[RoomSize];
        u32 size;
    };
    std::vector<Call> batch;
    std::string traced;
    // a parameter (its FName, then its value) set on the six digits' materials
    const auto give = [&](u64 w, Callable& call, u32 name, const void* value, std::size_t size) {
        for (const char* digit : Digits) {
            const u64 mid = material(Ptr(Field(w, digit)));
            if (!mid)
                continue;
            Call c{mid, call.function, {}, call.size};
            std::memcpy(c.params + call.offsets[0], &name, sizeof name);
            std::memcpy(c.params + call.offsets[1], value, size);
            batch.push_back(c);
        }
    };

    for (const u64 w : numbers) {
        if (!w || batch.size() + 2 * DigitCount > MaxCalls)
            continue;
        u8 type{};
        const auto red_at = std::find(damage_red.begin(), damage_red.end(), w);
        const bool red = red_at != damage_red.end();
        if (ue.Class(w) != cls || !ue.Get(w + type_at, type) || (type != MarioDamage && type != LuigiDamage && !red))
            continue;
        const bool on = OnScreen(w), mario = on && type == MarioDamage, luigi = on && type == LuigiDamage;
        if (!mario && !luigi && !red)
            continue;
        const u64 first = material(Ptr(Field(w, Digits[0])));
        if (!first)
            continue;
        // the Color the digits have now (none set: zero) against the one they should have
        Rgba colour = Neutral;
        MaterialParam(first, true, color_name, &colour);
        const Rgba want = mario ? MarioRed : Neutral;
        if (mario && !red)
            damage_red.push_back(w);
        if (colour != want && color_name &&
            (tint_vector_call.function || Bind(tint_vector_call, first, "SetVectorParameterValue", {"Name", "Struct"})))
            give(w, tint_vector_call, color_name, &want, sizeof want), traced += " " + Hex(w) + (mario ? " Mario" : " back");
        else if (!mario && red)
            damage_red.erase(red_at);
        if (!luigi)
            continue;
        // the Tex_V the game gives each digit, by its name among the material's own parameters
        if (!tex_v_name) {
            const u64 at = Field(first, "ScalarParameterValues");
            const u32 stride = ue.ArrayStruct(ue.Class(first), "ScalarParameterValues").second;
            u64 values{};
            s32 count{};
            if (at && stride && ue.Get(at, values) && ue.Get(at + 8, count) && count > 0 && count <= MaxParams)
                for (s32 k = 0; k < count && !tex_v_name; ++k)
                    if (u32 id{}; ue.Get(values + u64{stride} * static_cast<u64>(k), id) && ue.Name(id) == "Tex_V")
                        tex_v_name = id;
        }
        float row{};
        if (MaterialParam(first, false, tex_v_name, &row) && row != GreenRow &&
            (tint_scalar_call.function || Bind(tint_scalar_call, first, "SetScalarParameterValue", {"Name", "Float"})))
            give(w, tint_scalar_call, tex_v_name, &GreenRow, sizeof GreenRow), traced += " " + Hex(w) + " Luigi";
    }
    if (batch.empty())
        return;
    u32 request{}, done{};
    if (!hook->load_u32(hook->userdata, CallRequest, &request) || !hook->load_u32(hook->userdata, CallDone, &done) || request != done)
        return;
    bool ok = true;
    for (u32 k = 0; ok && k < batch.size(); ++k) {
        const Call& c = batch[k];
        const u32 record = CallRecords + 24 * k, room = CallParams + RoomSize * k;
        for (u32 b = 0; ok && b < RoomSize; b += 8) {
            u64 word{};
            std::memcpy(&word, c.params + b, 8);
            ok = hook->store_u64(hook->userdata, room + b, word);
        }
        ok = ok && hook->store_u64(hook->userdata, record, c.object) && hook->store_u64(hook->userdata, record + 8, c.function) &&
             hook->store_u64(hook->userdata, record + 16, hook->mailbox_address + room);
    }
    ok = ok && hook->store_u32(hook->userdata, CallCount, static_cast<u32>(batch.size())) && hook->store_u32(hook->userdata, CallRequest, request + 1);
    if (!ok)
        return;
    calls = {Sent{CallParams, RoomSize, TintCall, 0, 0, 0}};
    call_pending = request + 1, call_waited = 0;
    if (trace && host.log)
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod damage colours:" + traced).c_str());
}

} // namespace MlbGame
