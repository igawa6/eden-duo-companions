// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for dq11_lz5: the LZ5 2.0 block decoder, on blocks built by hand from the format (no game data).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "dq11_lz5.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

namespace {
using Bytes = std::vector<std::uint8_t>;

void U24(Bytes& b, std::size_t v) {
    b.push_back(static_cast<std::uint8_t>(v));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
    b.push_back(static_cast<std::uint8_t>(v >> 16));
}
/// A stream written as is: u24 length, then the bytes.
void Plain(Bytes& b, const Bytes& s) {
    U24(b, s.size());
    b.insert(b.end(), s.begin(), s.end());
}
Bytes Of(const std::string& s) {
    return Bytes(s.begin(), s.end());
}
/// One sub-block with every stream written as is (flags 0): lengths (empty), 16-bit offsets, 24-bit offsets, tokens, literals.
Bytes SubBlock(const Bytes& o16, const Bytes& o24, const Bytes& tokens, const Bytes& literals) {
    Bytes b{0};
    Plain(b, {});
    Plain(b, o16);
    Plain(b, o24);
    Plain(b, tokens);
    Plain(b, literals);
    return b;
}
Bytes Block(int level, const Bytes& sub) {
    Bytes b{static_cast<std::uint8_t>(level)};
    b.insert(b.end(), sub.begin(), sub.end());
    return b;
}
std::string Decode(const Bytes& block, std::size_t size, long* result = nullptr) {
    std::string out(size, '\0');
    const long r = dq_lz5_decode(block.data(), block.size(), reinterpret_cast<std::uint8_t*>(out.data()), size);
    if (result)
        *result = r;
    return r == static_cast<long>(size) ? out : std::string("<failed>");
}

void stored_sub_block_is_copied() {
    Bytes b{20, 0x80};
    U24(b, 5);
    for (char c : std::string("hello"))
        b.push_back(static_cast<std::uint8_t>(c));
    CHECK(Decode(b, 5) == "hello");
}

void literals_then_a_match_with_a_16_bit_offset() {
    // token 0x33: 3 literals, a new 16-bit offset (bit 7 clear), match length 6; "X" is left over as the last literals
    const Bytes b = Block(20, SubBlock({3, 0}, {}, {0x33}, Of("abcX")));
    CHECK(Decode(b, 10) == "abcabcabcX");
}

void repeat_offset_token_reuses_the_last_offset() {
    // 0x22: 2 literals "ab", offset 2, match 4 -> "ababab"; 0x89: bit 7 = last offset, 1 literal "c", match 1 -> "cb"
    const Bytes b = Block(20, SubBlock({2, 0}, {}, {0x22, 0x89}, Of("abc")));
    CHECK(Decode(b, 8) == "abababcb");
}

void match_with_a_24_bit_offset() {
    // then token 1: a 24-bit offset match of 1 + 16 = 17 bytes from 9 back (overlapping its own output); "X" comes last
    const Bytes b = Block(40, SubBlock({3, 0}, {9, 0, 0}, {0x33, 0x01}, Of("abcX")));
    CHECK(Decode(b, 27) == "abcabcabcabcabcabcabcabcabX");
}

void long_literal_run_uses_the_extended_length() {
    // 7 in the literal field: 7 + the next literal-stream byte (3) = 10 literals; match 0 with bit 7 needs an offset first
    Bytes lits{3};
    const std::string ten = "0123456789";
    lits.insert(lits.end(), ten.begin(), ten.end());
    const Bytes b = Block(20, SubBlock({1, 0}, {}, {0x2F}, lits));   // 0x2F: 7 literals (+3), offset 1, match 5
    CHECK(Decode(b, 15) == "012345678999999");
}

void run_length_and_raw_coded_streams() {
    // F_LITERALS: the literal stream is "coded"; coded length 1 means one byte repeated, coded == decoded means raw
    Bytes rle{20, 1};
    Plain(rle, {});
    Plain(rle, {});
    Plain(rle, {});
    Plain(rle, {});
    U24(rle, 6);
    U24(rle, 1);
    rle.push_back('z');
    CHECK(Decode(rle, 6) == "zzzzzz");
    Bytes raw{20, 1};
    Plain(raw, {});
    Plain(raw, {});
    Plain(raw, {});
    Plain(raw, {});
    U24(raw, 3);
    U24(raw, 3);
    for (char c : std::string("xyz"))
        raw.push_back(static_cast<std::uint8_t>(c));
    CHECK(Decode(raw, 3) == "xyz");
}

void two_sub_blocks_follow_each_other() {
    Bytes b{20, 0x80};
    U24(b, 2);
    b.push_back('h');
    b.push_back('i');
    const Bytes second = SubBlock({2, 0}, {}, {0x20}, {});   // no literals, offset 2, match 4: "hi" twice more
    b.insert(b.end(), second.begin(), second.end());
    CHECK(Decode(b, 6) == "hihihi");
}

void malformed_or_unsupported_input_is_refused() {
    long r = 0;
    const Bytes good = Block(20, SubBlock({3, 0}, {}, {0x33}, Of("abcX")));
    Decode(Block(10, SubBlock({3, 0}, {}, {0x33}, Of("abcX"))), 10, &r);
    CHECK(r == -1);   // levels 10-19 use LZ4 codewords
    Decode(Block(35, SubBlock({3, 0}, {}, {0x33}, Of("abcX"))), 10, &r);
    CHECK(r == -1);
    Decode(Bytes(good.begin(), good.end() - 1), 10, &r);
    CHECK(r == -1);   // a stream runs past the end
    Decode(good, 11, &r);
    CHECK(r == -1);   // decodes to 10 bytes, not 11
    Decode(good, 9, &r);
    CHECK(r == -1);   // would write past the output
    Decode(Block(20, SubBlock({4, 0}, {}, {0x33}, Of("abcX"))), 10, &r);
    CHECK(r == -1);   // offset 4 points before the start
    Decode(Block(20, SubBlock({0, 0}, {}, {0x33}, Of("abcX"))), 10, &r);
    CHECK(r == -1);   // offset 0
    Decode(Block(20, SubBlock({}, {}, {0x33}, Of("abcX"))), 10, &r);
    CHECK(r == -1);   // no offset left in the stream
    Bytes flags = good;
    flags[1] = 0x40;
    Decode(flags, 10, &r);
    CHECK(r == -1);   // unknown flag
    Bytes rle{20, 1};
    for (int i = 0; i < 4; ++i)
        Plain(rle, {});
    U24(rle, 6);
    U24(rle, 7);   // coded longer than decoded
    rle.insert(rle.end(), 7, 'z');
    Decode(rle, 6, &r);
    CHECK(r == -1);
    CHECK(dq_lz5_decode(nullptr, 3, reinterpret_cast<std::uint8_t*>(&r), 1) == -1);
    std::uint8_t out[4];
    CHECK(dq_lz5_decode(good.data(), 0, out, sizeof out) == -1);
}
} // namespace

int main() {
    stored_sub_block_is_copied();
    literals_then_a_match_with_a_16_bit_offset();
    repeat_offset_token_reuses_the_last_offset();
    match_with_a_24_bit_offset();
    long_literal_run_uses_the_extended_length();
    run_length_and_raw_coded_streams();
    two_sub_blocks_follow_each_other();
    malformed_or_unsupported_input_is_refused();
    std::printf(failures ? "dq11_lz5_test: %d failure(s)\n" : "dq11_lz5_test: all passed\n", failures);
    return failures ? 1 : 0;
}
