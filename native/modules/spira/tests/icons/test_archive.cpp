#include "icons/archive.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <vector>
#include <zlib.h>

namespace {
using Data = std::vector<std::uint8_t>;
constexpr char name[] = "synthetic/texture.bin";
constexpr std::uint32_t slot = 1;
constexpr std::size_t record = 112;
constexpr std::size_t names = 144;
constexpr std::size_t blocks = names + 4 + sizeof(name);
constexpr std::size_t head = blocks + 4;
constexpr std::size_t full = 65536;
constexpr std::size_t tail = 1031;

void put(Data& data, std::size_t at, std::uint64_t value, int bytes = 4) {
    for (int i = 0; i < bytes; i++) {
        data.at(at + i) = value & 0xff;
        value >>= 8;
    }
}

struct Source {
    Data contents;
    EdenDsmodHostApi host{};
    std::size_t max_read = 0;
    unsigned calls = 0;

    static std::size_t read(void* user, const char* path, std::uint64_t off,
                            void* out, std::size_t n) {
        auto& self = *static_cast<Source*>(user);
        const auto& bytes = self.contents;
        if (std::strcmp(path, "synthetic.vbf")) return 0;
        ++self.calls;
        self.max_read = std::max(self.max_read, n);
        if (!out) return bytes.size();
        assert(off <= bytes.size() && n <= bytes.size() - off);
        std::memcpy(out, &bytes[off], n);
        return n;
    }

    Source() {
        host.userdata = this;
        host.read_romfs = read;
        contents.resize(head + full, 0);
        std::memcpy(contents.data(), "SRYK", 4);
        put(contents, 4, head);
        put(contents, 8, 2);
        put(contents, record + 8, full + tail);
        put(contents, record + 16, head);
        put(contents, names, blocks - names);
        std::memcpy(&contents[names + 4], name, sizeof(name));
        for (unsigned i = 0; i < full; ++i) contents[head + i] = i & 0xff;
        Data input(tail, 29);
        Data output(compressBound(input.size()));
        uLongf n = output.size();
        assert(compress(output.data(), &n, input.data(), input.size()) == Z_OK);
        put(contents, blocks + 2, n, 2);
        contents.insert(contents.end(), output.begin(), output.begin() + n);
    }

    spira::icons::Blob get() {
        return spira::icons::Archive(host, "synthetic.vbf").member(slot, name);
    }
};

void damaged(std::size_t index, std::uint64_t value, int bytes = 4) {
    Source src;
    put(src.contents, index, value, bytes);
    auto data = src.get();
    assert(!data.bytes && !data.size);
}
}  // namespace

int main() {
    Source src;
    auto data = src.get();
    assert(data.bytes && data.size == full + tail && src.max_read <= full);
    for (unsigned i = 0; i < full; ++i) assert(data.bytes[i] == (i & 0xff));
    for (unsigned i = 0; i < tail; ++i) assert(data.bytes[i + full] == 29);
    spira::icons::Archive archive(src.host, "synthetic.vbf");
    auto partial=archive.slice(slot,name,full+tail,full-9,20);
    assert(partial.bytes&&partial.size==20);
    for(unsigned i=0;i<20;i++)assert(partial.bytes[i]==(i<9?247+i:29));
    assert(!archive.slice(slot,name,full+tail+1,0,10).bytes);
    assert(!archive.slice(slot,name,full+tail,full+tail-1,2).bytes);
    assert(!archive.slice(slot,name,full+tail,0,UINT32_MAX).bytes);
    assert(!archive.slice(slot,name,full+tail,0,0).bytes);
    assert(archive.find("Texture.BIN", "SYNTHETIC").size == full + tail);
    assert(archive.find("/SYNTHETIC/texture.bin").size == full + tail);
    assert(!archive.find("exture.bin").bytes);
    assert(!archive.find("texture.bin", "other").bytes);
    assert(!archive.find(nullptr).bytes && !archive.find("/").bytes);
    assert(!archive.member(0, name).bytes);
    assert(!archive.member(UINT32_MAX, name).bytes);
    assert(!archive.member(slot, "synthetic/texture").bytes);
    assert(!archive.member(slot, nullptr).bytes);
    assert(!spira::icons::Archive(src.host, "missing.vbf").member(slot, name).bytes);
    damaged(0, 0);
    damaged(4, 0);
    damaged(4, UINT32_MAX);
    damaged(8, UINT64_MAX, 8);
    damaged(record, UINT32_MAX);
    damaged(record + 8, 0);
    damaged(record + 8, 8U * 1024 * 1024 + 1);
    damaged(record + 16, head - 1);
    damaged(record + 16, UINT64_MAX, 8);
    damaged(record + 24, UINT64_MAX, 8);
    damaged(names, 3);
    damaged(names, UINT32_MAX);
    damaged(blocks - 1, 1, 1);
    damaged(blocks + 2, 65535, 2);
    damaged(head + full, 0);
    src.contents.pop_back();
    assert(!src.get().bytes);
    src.host.read_romfs = nullptr;
    assert(!src.get().bytes);
}
