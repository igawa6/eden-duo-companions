// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for dq11_pak: build-pinned member reads through read_romfs, on a made-up archive (no game data).
#include <cstdio>
#include <string>

#include "dq11_test_files.h"

using namespace dq11;
using namespace dq11::test;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

namespace {
Bytes File(std::size_t n) {
    Bytes b(n);
    for (std::size_t i = 0; i < n; ++i)
        b[i] = static_cast<u8>((i * 7 + i / 251) & 0xFF);
    return b;
}

void crc32_matches_the_usual_check_value() {
    const std::string s = "123456789";
    CHECK(Crc32(std::span<const u8>(reinterpret_cast<const u8*>(s.data()), s.size())) == 0xCBF43926u);
}

void reads_a_member_over_two_blocks() {
    const Bytes file = File(70000);   // 64 KiB + 4464: two blocks
    PicturePin pin;
    std::vector<u32> blocks;
    const auto files = std::vector<std::pair<std::string, Bytes>>{{kPakPaths[0], Pak(file, 4096, &pin, &blocks)}};
    std::string why;
    const auto out = ReadMember(pin, blocks, Reader(files), &why);
    CHECK(out && why.empty() && *out == file);
    CHECK(blocks.size() == 2 && pin.span == 53 + 4 + 32 + blocks[0] + blocks[1]);
}

void reads_from_the_second_archive() {
    const Bytes file = File(1000);
    PicturePin pin;
    std::vector<u32> blocks;
    const auto files = std::vector<std::pair<std::string, Bytes>>{{kPakPaths[1], Pak(file, 10, &pin, &blocks)}};
    pin.pak = 1;
    const auto out = ReadMember(pin, blocks, Reader(files));
    CHECK(out && *out == file);
}

void another_build_or_a_damaged_archive_is_refused() {
    const Bytes file = File(70000);
    PicturePin pin;
    std::vector<u32> blocks;
    auto files = std::vector<std::pair<std::string, Bytes>>{{kPakPaths[0], Pak(file, 4096, &pin, &blocks)}};
    std::string why;
    files[0].second[4096 + 53 + 4 + 32 + 100] ^= 1;   // one stored byte changed
    CHECK(!ReadMember(pin, blocks, Reader(files), &why) && why == "stored bytes differ from the pinned build");
    files[0].second[4096 + 53 + 4 + 32 + 100] ^= 1;
    PicturePin p = pin;
    p.crc_decoded ^= 1;
    CHECK(!ReadMember(p, blocks, Reader(files), &why) && why == "decoded bytes differ from the pinned build");
    p = pin;
    p.offset = 4095;   // the member moved: the CRC of the span no longer matches
    CHECK(!ReadMember(p, blocks, Reader(files), &why) && why == "stored bytes differ from the pinned build");
    p = pin;
    p.offset = files[0].second.size() - 10;
    CHECK(!ReadMember(p, blocks, Reader(files), &why) && why == "archive read");
    const auto none = std::vector<std::pair<std::string, Bytes>>{};
    CHECK(!ReadMember(pin, blocks, Reader(none), &why) && why == "archive read");
}

void pins_that_do_not_add_up_are_refused_before_reading() {
    const Bytes file = File(70000);
    PicturePin pin;
    std::vector<u32> blocks;
    const auto files = std::vector<std::pair<std::string, Bytes>>{{kPakPaths[0], Pak(file, 0, &pin, &blocks)}};
    int reads = 0;
    const RomfsRead counting = [&](const char* path, u64 offset, void* out, std::size_t size) {
        ++reads;
        return Reader(files)(path, offset, out, size);
    };
    std::string why;
    PicturePin p = pin;
    p.pak = 2;
    CHECK(!ReadMember(p, blocks, counting, &why) && why == "pak pin");
    p = pin;
    p.raw = 0;
    CHECK(!ReadMember(p, blocks, counting, &why) && why == "size pin");
    p = pin;
    p.span = 65u * 1024 * 1024;
    CHECK(!ReadMember(p, blocks, counting, &why) && why == "size pin");
    p = pin;
    p.block_count = 1;   // 70000 bytes need two 64 KiB blocks
    CHECK(!ReadMember(p, blocks, counting, &why) && why == "block pin");
    p = pin;
    p.first_block = 1;   // runs past the block list
    CHECK(!ReadMember(p, blocks, counting, &why) && why == "block pin");
    p = pin;
    p.span += 1;
    CHECK(!ReadMember(p, blocks, counting, &why) && why == "span pin");
    CHECK(!ReadMember(pin, blocks, RomfsRead{}, &why) && why == "pak pin");
    CHECK(reads == 0);
}

void a_block_that_decodes_short_is_refused() {
    const Bytes file = File(70000);
    PicturePin pin;
    std::vector<u32> blocks;
    auto pak = Pak(file, 0, &pin, &blocks);
    // the second block stores one byte fewer than the 4464 it must decode to; CRCs pinned to the damaged span
    const std::size_t second = 53 + 4 + 32 + blocks[0];
    pak[second + 2] = static_cast<u8>(4463);
    pak[second + 3] = static_cast<u8>(4463 >> 8);
    pin.crc_stored = Crc32(std::span<const u8>(pak.data(), pin.span));
    const auto files = std::vector<std::pair<std::string, Bytes>>{{kPakPaths[0], pak}};
    std::string why;
    CHECK(!ReadMember(pin, blocks, Reader(files), &why) && why == "block decode");
}
} // namespace

int main() {
    crc32_matches_the_usual_check_value();
    reads_a_member_over_two_blocks();
    reads_from_the_second_archive();
    another_build_or_a_damaged_archive_is_refused();
    pins_that_do_not_add_up_are_refused_before_reading();
    a_block_that_decodes_short_is_refused();
    std::printf(failures ? "dq11_pak_test: %d failure(s)\n" : "dq11_pak_test: all passed\n", failures);
    return failures ? 1 : 0;
}
