#pragma once
#include "live.h"
#include "nro.h"

namespace spira::x {

// The collection main is shared by the launcher and both games. Check the
// whole loaded program ID before interpreting its data as the FFX roster.
inline constexpr uint8_t program_id[32]{
    0xec, 0xf2, 0xb3, 0x02, 0xc9, 0xdb, 0xba, 0x3f,
    0x7d, 0xed, 0x98, 0x8f, 0xf4, 0x7d, 0x68, 0xd6,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Offsets from the start of the verified NRO writable segment. Never
// apply these to the collection main, the launcher or the sequel.
inline constexpr uint64_t image_size = 0x11e5000, data_size = 0x39e38000;
inline constexpr uint64_t live_offset = 0x389dc2f0;

// One reader per guest. No host pointer or borrowed byte survives sample().
class Reader {
public:
    const NroData& program() const {return module_;}
    bool program_loaded() const {
        return module_.image_bytes() == image_size && module_.end() - module_.begin() == data_size;
    }
    bool sample(const EdenDsmodHostApi& host, Frame& out, bool with_loadout = false,
                const NroData* previous = nullptr, bool with_captures = false);

private:
    NroData module_;
};
} // namespace spira::x
