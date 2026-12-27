#include "names.h"
#include "read.h"
#include "dialogue/codec.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

namespace spira::loadout {
namespace {
struct Source {
    unsigned slot;
    const char* path;
    unsigned rows, stride, base;
    bool sequel;
};

unsigned word(const uint8_t* p) {
    return unsigned(read_detail::half(p)) | (unsigned(read_detail::half(p + 2)) << 16);
}

// X and X-2 use different headers. Validate the index range and the table
// span against the expected layout before following a single string offset.
bool valid(const icons::Blob& table, const Source& source) {
    const auto* p = table.bytes.get();
    const unsigned header = source.sequel ? 32 : 20;
    const unsigned bytes = source.rows * source.stride;
    if (!p || table.size <= header + bytes || table.size > header + bytes + 65536) return false;
    if (source.sequel)
        return word(p + 16) == source.rows - 1 && word(p + 20) == source.stride &&
               word(p + 24) == bytes && word(p + 28) == header;
    const unsigned first = read_detail::half(p + 8);
    return (first == 0 || first == source.base) && read_detail::half(p + 10) == first + source.rows - 1 &&
           read_detail::half(p + 12) == source.stride && read_detail::half(p + 14) == bytes;
}
} // namespace

std::string Names::read(const EdenDsmodHostApi* host, Table kind, unsigned row, unsigned field) {
    // The verified slot avoids a directory scan on the supported collection.
    // A reordered archive must still have exactly one matching English table.
    static constexpr Source sources[] = {
        {28738, "ffx_ps2/ffx/master/new_uspc/battle/kernel/w_name.bin", 170, 72, 0x5000, false},
        {28721, "ffx_ps2/ffx/master/new_uspc/battle/kernel/item.bin", 112, 96, 0x2000, false},
        {43960, "ffx_ps2/ffx2/master/new_uspc/battle/kernel/item.bin", 68, 160, 0x2000, true},
        {43954, "ffx_ps2/ffx2/master/new_uspc/battle/kernel/accessory.bin", 128, 84, 0x9000, true},
    };
    static_assert(std::size(sources) == Count);
    const auto& source = sources[kind];
    if (row >= source.rows || field > source.stride - 2 || !host || !host->read_romfs) return {};
    auto& cache = tables[kind];
    if (!cache.tried) {
        const char* query = source.sequel ? "__source:aoc" : "__source:romfs";
        if (host->get_i64 && !host->get_i64(host->userdata, query, -1)) return {};
        icons::Archive archive(*host, source.sequel ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf");
        auto data = archive.member(source.slot, source.path);
        if (!data.bytes)
            data = archive.find(std::strstr(source.path, "battle/kernel/"), "new_uspc");
        if (valid(data, source)) cache.data = std::move(data);
        cache.tried = true;
    }
    const auto* p = cache.data.bytes.get();
    if (!p) return {};
    const auto header = source.sequel ? 32u : 20u;
    const auto pool = header + source.rows * source.stride;
    const auto at = pool + read_detail::half(p + header + row * source.stride + field);
    if (at >= cache.data.size) return {};
    Utterance line{};
    const auto limit = kind == Equipment ? 64u : 192u;
    if (!dialogue::decode(p + at, std::min<std::size_t>(limit, cache.data.size - at), line) ||
        line.speaker[0] || std::strlen(line.text) > 95) return {};
    return line.text;
}

std::string Names::name(const EdenDsmodHostApi* h, Game game, const Gear& gear) {
    if (game == Game::X && gear.kind != Kind::Accessory && gear.character < 7 && gear.id >= 0x5000) {
        // The owner selects one of seven pairs of string offsets and translation keys.
        auto text = read(h, Equipment, gear.id - 0x5000, 4 * gear.character);
        if (!text.empty()) return text;
    }
    return loadout::name(game, gear);
}

std::string Names::detail(const EdenDsmodHostApi* h, Game game, const Item& item) {
    if ((game == Game::X || game == Game::X2) && item.id >= 0x2000) {
        const bool sequel = game == Game::X2;
        // X inserts a simplified name between the name and help fields.
        auto text = read(h, sequel ? SequelItems : Items, item.id - 0x2000, sequel ? 4 : 8);
        if (!text.empty()) return text;
    }
    return loadout::detail(game, item);
}

std::string Names::detail(const EdenDsmodHostApi* h, Game game, const Gear& gear) {
    if (game == Game::X2 && gear.kind == Kind::Accessory && gear.id >= 0x9000) {
        auto text = read(h, Accessories, gear.id - 0x9000, 4);
        if (!text.empty()) return text;
    }
    return loadout::detail(game, gear);
}
} // namespace spira::loadout
