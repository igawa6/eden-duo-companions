// DRAGON QUEST XI S: build-pinned pak member reads (see dq11_pak.h).
#include "dq11_pak.h"

#include <array>

#include "dq11_lz5.h"

namespace dq11 {
namespace {

constexpr u32 kBlockSize = 0x10000;
constexpr u32 kLimit = 64u * 1024 * 1024;

std::array<std::uint32_t, 256> MakeCrcTable() {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        t[i] = c;
    }
    return t;
}

} // namespace

std::uint32_t Crc32(std::span<const u8> bytes) {
    static const auto table = MakeCrcTable();
    std::uint32_t c = 0xFFFFFFFFu;
    for (u8 b : bytes) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

std::optional<std::vector<u8>> ReadMember(const PicturePin& pin, std::span<const u32> blocks, const RomfsRead& read,
                                          std::string* why) {
    const auto fail = [why](const char* reason) -> std::optional<std::vector<u8>> {
        if (why) *why = reason;
        return std::nullopt;
    };
    if (pin.pak >= std::size(kPakPaths) || !read) return fail("pak pin");
    if (!pin.raw || pin.raw > kLimit || !pin.span || pin.span > kLimit) return fail("size pin");
    if (pin.first_block > blocks.size() || pin.block_count > blocks.size() - pin.first_block ||
        pin.block_count != (pin.raw + kBlockSize - 1) / kBlockSize)
        return fail("block pin");
    // The stored span: the v4 in-data FPakEntry (53 bytes + u32 count + 16 per block), then the blocks back to back.
    std::uint64_t stored = 0;
    for (u32 i = 0; i < pin.block_count; ++i) stored += blocks[pin.first_block + i];
    const std::uint64_t head = 53 + 4 + 16ull * pin.block_count;
    if (head + stored != pin.span) return fail("span pin");

    std::vector<u8> span(pin.span);
    if (read(kPakPaths[pin.pak], pin.offset, span.data(), span.size()) != span.size()) return fail("archive read");
    if (Crc32(span) != pin.crc_stored) return fail("stored bytes differ from the pinned build");

    std::vector<u8> out(pin.raw);
    std::size_t at = head, pos = 0;
    for (u32 i = 0; i < pin.block_count; ++i) {
        const u32 n = blocks[pin.first_block + i];
        const std::size_t k = std::min<std::size_t>(kBlockSize, out.size() - pos);
        if (dq_lz5_decode(span.data() + at, n, out.data() + pos, k) != static_cast<long>(k)) return fail("block decode");
        at += n;
        pos += k;
    }
    if (pos != out.size() || Crc32(out) != pin.crc_decoded) return fail("decoded bytes differ from the pinned build");
    return out;
}

} // namespace dq11
