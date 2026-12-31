// The companion's data points, read by the module (companion/points_native.py writes the table).
// Same names and meaning as when the host read them from dualscreen/E99DFFA39354B606.json (Eden
// mod_state.cpp SampleState / ResolvePoint / ReadPoint): the address is published for every point
// (0 when the chain fails), the value only when it could be read; shift then mask on the raw bits;
// an f32 publishes its saturated integer and its exact value; an index_bind hop that cannot be read
// uses index 0. Each pointer in a sample is read once, however many chains pass through it, and
// fields side by side in one object are read in one block: on Peanuts Native every read of the
// game's heap is a system call. A full read runs every other tick (30 Hz); the ticks between
// publish the last values again (publishes belong to the tick's snapshot).
// SPDX-License-Identifier: GPL-3.0-or-later

namespace kkpoints {

struct PointHop { int64_t offset; int32_t stride; int16_t bind; };
struct PointDef {
    const char* name; uint8_t type; uint8_t shift; uint8_t has_mask; uint64_t mask; uint64_t base;
    uint8_t hops; PointHop hop[16]; int16_t group;
};
#include "kk_points_gen.inc"

struct Value { uint64_t addr = 0; int64_t v = 0; double f = 0; bool ok = false; };

struct Reader {
    Value last[kPointCount];
    unsigned tick = 0;
    bool have = false;

    void Publish(const EdenDsmodHostApi* h) const {
        for (int i = 0; i < kPointCount; ++i) {
            const PointDef& p = kPoints[i];
            const Value& x = last[i];
            if (h->publish_address) h->publish_address(h->userdata, p.name, x.addr);
            if (!x.ok) continue;
            h->publish_i64(h->userdata, p.name, x.v);
            if (p.type == 5 && h->publish_f64) h->publish_f64(h->userdata, p.name, x.f);
        }
    }

    void Read(const EdenDsmodHostApi* h) {
        std::unordered_map<uint64_t, std::pair<bool, uint64_t>> deref;
        const auto rd64 = [&](uint64_t a, uint64_t& v) {
            auto it = deref.find(a);
            if (it == deref.end()) {
                uint64_t x = 0;
                const bool got = a > 0xFFFF && h->read_memory(h->userdata, a, &x, 8);
                it = deref.emplace(a, std::make_pair(got, got ? x : 0)).first;
            }
            v = it->second.second;
            return it->second.first;
        };
        struct Block { bool tried = false; uint64_t at = 0; std::vector<uint8_t> bytes; };
        std::vector<Block> block(kPointGroupCount);
        const auto read_value = [&](const PointDef& p, uint64_t parent, uint64_t a, void* out, size_t n) {
            if (p.group >= 0) {
                Block& b = block[size_t(p.group)];
                const uint64_t at = parent + uint64_t(kPointGroupLo[p.group]);
                if (!b.tried || b.at != at) {
                    b.tried = true;
                    b.at = at;
                    b.bytes.assign(kPointGroupSpan[p.group], 0);
                    if (parent <= 0xFFFF || !h->read_memory(h->userdata, at, b.bytes.data(), b.bytes.size()))
                        b.bytes.clear();
                }
                if (!b.bytes.empty() && a >= at && a + n <= at + b.bytes.size()) {
                    std::memcpy(out, b.bytes.data() + (a - at), n);
                    return true;
                }
            }
            return a > 0xFFFF && h->read_memory(h->userdata, a, out, n);
        };
        static const uint8_t kSize[6] = {1, 2, 4, 4, 8, 4};
        for (int i = 0; i < kPointCount; ++i) {
            const PointDef& p = kPoints[i];
            Value& x = last[i];
            x = Value{};
            uint64_t a = h->main_base + p.base, parent = 0;
            bool good = true;
            for (int k = 0; k < p.hops; ++k) {
                const PointHop& hop = p.hop[k];
                uint64_t next = 0;
                if (!rd64(a, next)) { good = false; break; }
                int64_t index = 0;
                if (hop.bind >= 0 && last[hop.bind].ok) index = last[hop.bind].v;  // bound points come first
                parent = next;
                a = next + uint64_t(hop.offset + index * int64_t(hop.stride));
            }
            if (!good) continue;
            x.addr = a;
            uint64_t raw = 0;
            if (!read_value(p, parent, a, &raw, kSize[p.type])) continue;
            if (p.type == 5) {
                float f;
                const uint32_t r32 = uint32_t(raw);
                std::memcpy(&f, &r32, 4);
                x.f = f;
                x.v = !(f == f) ? 0 : f >= 9.2233720e18f ? INT64_MAX : f <= -9.2233720e18f ? INT64_MIN : int64_t(f);
            } else {
                uint64_t r = raw;
                if (p.shift || p.has_mask) {
                    if (p.shift) r = p.shift >= 64 ? 0 : r >> p.shift;
                    if (p.has_mask) r &= p.mask;
                } else if (p.type == 3) {
                    r = uint64_t(int64_t(int32_t(uint32_t(raw))));
                }
                x.v = int64_t(r);
            }
            x.ok = true;
        }
        have = true;
    }

    // Call first in sample(), before anything asks get_i64 / get_f64 for a point.
    void Sample(const EdenDsmodHostApi* h) {
        if (!have || (tick++ & 1) == 0) Read(h);
        Publish(h);
    }
};

}  // namespace kkpoints
