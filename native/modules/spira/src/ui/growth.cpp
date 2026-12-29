#include "growth.h"
#include "icons/archive.h"

namespace spira::ui {
namespace {
uint16_t u16(const uint8_t* p) {
    return uint16_t(p[0]) | uint16_t(p[1] << 8);
}
}

x::ApCurve GrowthTable::decode(const uint8_t* data, size_t size, unsigned hero) {
    // The 20-byte index is followed by twenty 44-byte player rows and
    // their optional text. The growth fields follow four string references.
    constexpr unsigned header = 20, rows = 20, stride = 44, body = rows * stride;
    if (!data || hero >= x::Progress::heroes || size < header + body ||
        size > header + body + 65536 || u16(data + 8) != 0 || u16(data + 10) != rows - 1 ||
        u16(data + 12) != stride || u16(data + 14) != body) return {};
    const auto* row = data + header + hero * stride;
    const uint32_t late = u16(row + 20) | (uint32_t(u16(row + 22)) << 16);
    if (!row[19] || !late || late > x::Progress::ap_limit) return {};
    return {row[17], row[18], row[19], late};
}

uint32_t GrowthTable::target(const EdenDsmodHostApi* host, const x::Progress& p) {
    if (!host || !host->read_romfs || !p.present() || p.levels < 0 || p.levels >= 99)
        return 0;
    if (!checked) {
        if (host->get_i64 && !host->get_i64(host->userdata, "__source:romfs", -1)) return 0;
        icons::Archive archive(*host, "data/FFX_Data.vbf");
        auto table = archive.member(28732, "ffx_ps2/ffx/master/new_uspc/battle/kernel/ply_rom.bin");
        if (!table.bytes) table = archive.find("battle/kernel/ply_rom.bin", "new_uspc");
        for (unsigned i = 0; i < curves.size(); ++i)
            curves[i] = decode(table.bytes.get(), table.size, i);
        checked = true;
    }
    return curves[p.hero].target(p);
}
} // namespace spira::ui
