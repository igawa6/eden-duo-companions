#include "dialogue/codec.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;
using spira::Utterance;
using spira::dialogue::decode;

// Synthetic sentences only. These fixtures are generated in memory.
void add(Bytes& dst, const std::string& s) {
    for (unsigned char c : s) {
        assert(c >= 32 && c <= 125);
        dst.push_back(uint8_t(c <= '/' ? c + 0x1a : c <= '9' ? c : c <= '?' ? c + 16 : c + 15));
    }
}

void explicit_speaker() {
    Bytes b{0x09, 0x35, 0x0a, 0x01};
    add(b, "Captain Gray:");
    b.push_back(3);
    add(b, "  Is the tide ");
    b.insert(b.end(), {7, 0x32, 3});
    add(b, "still high?");
    b.push_back(1);
    add(b, "This page is not visible.");
    b.push_back(0);
    Utterance out;
    assert(decode(b.data(), b.size(), out));
    assert(!std::strcmp(out.speaker, "Captain Gray"));
    assert(!std::strcmp(out.text, "Is the tide still high?"));
    b = {0x13, 0x31};
    const char* names[] = {"Robin", "Harper"};
    add(b, ": It's late.");
    b.push_back(0);
    assert(decode(b.data(), b.size(), out, names, 2));
    assert(!std::strcmp(out.speaker, "Harper"));
    assert(!std::strcmp(out.text, "It's late."));
    assert(!decode(b.data(), b.size(), out, names, 1));
    assert(!*out.text && !*out.speaker);
}

void name_row() {
    const char* names[] = {"Ivy", "Robin"};
    Bytes b{0x0a,0x01,0x13,0x31,0x0a,0x02,3};
    add(b, "The waves are high.");
    b.push_back(0);
    Utterance out;
    assert(decode(b.data(), b.size(), out, names, 2));
    assert(!std::strcmp(out.speaker, "Robin"));
    assert(!std::strcmp(out.text, "The waves are high."));
    assert(decode(b.data(), b.size(), out) && !out.speaker[0]);
    assert(!std::strcmp(out.text, "The waves are high."));
    b[3] = 0xe0;
    assert(decode(b.data(), b.size(), out, names, 2) && !out.speaker[0]);
    b[7] = 0x13; // Unknown macros inside a sentence cannot be reconstructed.
    assert(!decode(b.data(), b.size(), out));

    // A spoken name can also occur inside the current sentence.
    b = {0x13, 0x31, 3};
    add(b, "Did you see ");
    b.insert(b.end(), {0x13, 0x30, 0x4f, 0});
    assert(decode(b.data(), b.size(), out, names, 2));
    assert(!std::strcmp(out.speaker, "Robin") && !std::strcmp(out.text, "Did you see Ivy?"));
    assert(!decode(b.data(), b.size(), out));
    b = {0x13, 0x30, 3};
    add(b, "Yes!");
    b.push_back(0);
    assert(decode(b.data(), b.size(), out, names, 2) && !std::strcmp(out.text, "Yes!"));
}

void unknown_speaker() {
    Bytes b;
    add(b, "Meet at 13:25.");
    b.push_back(0);
    Utterance out;
    assert(decode(b.data(), b.size(), out));
    assert(!*out.speaker && !std::strcmp(out.text, "Meet at 13:25."));
    b = {0x94};
    add(b, "A caf");
    b.insert(b.end(), {0xc0,0xd3,0x3c,2});
    assert(decode(b.data(), b.size(), out) && !*out.speaker);
    assert(!std::strcmp(out.text, "\"A cafe...\""));
    b.clear();
    add(b, "???: Hello.");
    b.push_back(0);
    assert(decode(b.data(), b.size(), out) && !std::strcmp(out.speaker, "???"));
}

void malformed_or_invisible() {
    Utterance out;
    assert(!decode(nullptr, 2, out));
    for (const Bytes& b : std::vector<Bytes>{{}, {0}, {3,0}, {0x50}, {9}, {0x50,10},
        {4,0x32,0}, {0x50,0x10,0x32,0}, {0x50,0x13,0x34,0}, {0x09,0x02},
        {0x0b, 0x32, 0}, {0x50, 0xff, 0}}) {
        out.text[0] = 'X';
        assert(!decode(b.data(), b.size(), out) && !out.text[0] && !out.speaker[0]);
    }
    Bytes b(sizeof out.text, 0x51);
    b.push_back(0);
    assert(!decode(b.data(), b.size(), out));
    b.erase(b.begin());
    assert(decode(b.data(), b.size(), out) && std::strlen(out.text) == sizeof out.text - 1);
    b.clear();
    add(b, "Guide: Test the last byte.");
    b.push_back(0);
    for (size_t n = 0; n < b.size(); ++n) assert(!decode(b.data(), n, out));
    assert(decode(b.data(), b.size(), out));
}
} // namespace
int main() {
    explicit_speaker();
    name_row();
    unknown_speaker();
    malformed_or_invisible();
    std::puts("Dialogue codec tests passed");
}
