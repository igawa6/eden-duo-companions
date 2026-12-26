#include "archive.h"

#include <algorithm>
#include <cstring>
#include <new>
#include <zlib.h>

namespace spira::icons {
namespace {
using Byte = std::uint8_t;
constexpr std::uint32_t block_size = 65536;
constexpr std::uint32_t max_blocks = 128;

std::uint32_t le32(const Byte* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24);
}

std::uint64_t le64(const Byte* p) {
    return le32(p) | (std::uint64_t(le32(p + 4)) << 32);
}

bool expand(Byte* src, unsigned size, Byte* dst, unsigned expected) {
    z_stream stream{};
    stream.next_in = src;
    stream.avail_in = size;
    stream.next_out = dst;
    stream.avail_out = expected;
    if (inflateInit(&stream) != Z_OK) return false;
    bool complete = inflate(&stream, Z_FINISH) == Z_STREAM_END &&
                    stream.avail_in == 0 && stream.avail_out == 0;
    inflateEnd(&stream);
    return complete;
}
}  // namespace

bool Archive::read(std::uint64_t offset, void* output, std::size_t size) const {
    return offset <= length && size <= length - offset &&
           host.read_romfs(host.userdata, file, offset, output, size) == size;
}

Archive::Archive(const EdenDsmodHostApi& h, const char* path) : host(h), file(path) {
    if (!file || !host.read_romfs) return;
    length = host.read_romfs(host.userdata, file, 0, nullptr, 0);
    Byte head[16];
    if (!read(0, head, sizeof(head)) || std::memcmp(head, "SRYK", 4)) return;
    const std::uint64_t n = le64(head + 8);
    ceiling = le32(head + 4);
    if (ceiling > length || ceiling < 20 || n > (ceiling - 20) / 64) return;

    // Two 16-byte tables and one 32-byte record per member precede names.
    const std::uint32_t start = 16 + 64 * static_cast<std::uint32_t>(n);
    if (!read(start, head, 4)) return;
    const auto span = le32(head);
    if (span < 4 || span > ceiling - start) return;
    names = start + 4;
    blocks = start + span;
    count = static_cast<std::uint32_t>(n);
}

Blob Archive::member(std::uint32_t slot, const char* path) const {
    if (slot >= count || !path || !*path) return {};
    Byte record[32];
    if (!read(16 + 32 * (count + slot), record, sizeof(record))) return {};
    const auto size = le64(record + 8);
    auto offset = le64(record + 16);
    const auto name = le64(record + 24);
    if (size == 0 || size > block_size * max_blocks || offset < ceiling ||
        offset >= length || name >= blocks - names) return {};

    char actual[256];
    const auto nchars = std::strlen(path) + 1;
    if (nchars > sizeof(actual) || nchars > blocks - names - name ||
        !read(names + name, actual, nchars) || std::memcmp(actual, path, nchars)) return {};

    Byte sizes[2 * max_blocks];
    const auto n = (size + block_size - 1) / block_size;
    const std::uint64_t entries = std::uint64_t(blocks) + 2ULL * le32(record);
    if (entries + 2 * n > ceiling || !read(entries, sizes, 2 * n)) return {};

    Blob output{std::unique_ptr<Byte[]>(new(std::nothrow) Byte[size]), std::size_t(size)};
    if (!output.bytes) return {};
    std::unique_ptr<Byte[]> packed;
    for (unsigned i = 0; i < n; ++i) {
        unsigned stored = sizes[i * 2] | (sizes[i * 2 + 1] << 8);
        if (!stored) stored = block_size;
        const unsigned wanted = std::min<unsigned>(block_size, unsigned(size) - i * block_size);
        Byte* dst = output.bytes.get() + i * block_size;
        if (stored == wanted) {
            if (!read(offset, dst, stored)) return {};
        } else {
            if (!packed) packed.reset(new(std::nothrow) Byte[block_size]);
            if (!packed || !read(offset, packed.get(), stored) ||
                !expand(packed.get(), stored, dst, wanted)) return {};
        }
        offset += stored;
    }
    return output;
}
}  // namespace spira::icons
