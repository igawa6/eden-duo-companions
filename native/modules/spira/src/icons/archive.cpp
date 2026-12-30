#include "archive.h"

#include <algorithm>
#include <cstring>
#include <new>
#include <string_view>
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

namespace {
bool same_path(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    const auto fold = [](char c) {
        return c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : c;
    };
    for (std::size_t i = 0; i < a.size(); ++i)
        if (fold(a[i]) != fold(b[i])) return false;
    return true;
}
bool matches(std::string_view name, std::string_view suffix, const char* component) {
    if (name.size() < suffix.size()) return false;
    const auto index = name.size() - suffix.size();
    if (index && name[index - 1] != '/' && name[index - 1] != '\\') return false;
    if (!same_path(name.substr(index), suffix)) return false;
    if (!component || !*component) return true;
    while (!name.empty()) {
        const auto slash = name.find_first_of("/\\");
        if (slash == name.npos) break;
        if (same_path(name.substr(0, slash), component)) return true;
        name.remove_prefix(slash + 1);
    }
    return false;
}
}  // namespace

Blob Archive::find(const char* suffix, const char* component) const {
    // Stream the directory only. Keep the record check and all block checks
    // in member(), including the exact spelling of the selected entry.
    if (!count || count > (1u << 20) || blocks - names > (32u << 20) ||
        !suffix || !*suffix || std::strlen(suffix) >= 256) return {};
    while (*suffix == '/' || *suffix == '\\') ++suffix;
    if (!*suffix) return {};
    std::unique_ptr<Byte[]> buffer(new(std::nothrow) Byte[block_size]);
    if (!buffer) return {};
    char path[256]{}, selected[256]{};
    std::uint32_t chosen = UINT32_MAX, start = 0;
    for (std::uint32_t at = 0; at < blocks - names;) {
        const auto take = std::min(block_size, blocks - names - at);
        if (!read(names + at, buffer.get(), take)) return {};
        for (std::uint32_t i = 0; i < take; ++i, ++at) {
            const auto len = at - start;
            if (len < sizeof(path)) path[len] = static_cast<char>(buffer[i]);
            if (buffer[i]) continue;
            if (len && len < sizeof(path) && matches({path, len}, suffix, component)) {
                if (chosen != UINT32_MAX) return {};
                chosen = start;
                std::memcpy(selected, path, len + 1);
            }
            start = at + 1;
        }
    }
    if (chosen == UINT32_MAX) return {};
    std::uint32_t slot = count;
    for (std::uint32_t i = 0; i < count;) {
        const auto take = std::min(block_size / 32, count - i);
        if (!read(16 + 32 * (count + i), buffer.get(), take * 32)) return {};
        for (std::uint32_t j = 0; j < take; ++j) {
            const auto* r = buffer.get() + j * 32;
            if (le64(r + 24) != chosen || !le64(r + 8) || le64(r + 16) == UINT64_MAX) continue;
            if (slot != count) return {};
            slot = i + j;
        }
        i += take;
    }
    return member(slot, selected);
}

bool Archive::visit(void* context, bool (*entry)(void*, std::uint32_t, const char*)) const {
    if (!entry || !count || count > (1u << 20) || blocks - names > (32u << 20)) return false;
    std::unique_ptr<Byte[]> buffer(new(std::nothrow) Byte[block_size * 2]);
    if (!buffer) return false;
    auto* strings = buffer.get() + block_size;
    const auto length = blocks - names;
    // Name offsets in the supported directories increase monotonically.
    // Limit refills even if a later archive interleaves distant entries.
    unsigned remaining = 2 + length / (block_size - 256);
    unsigned begin = 0, end = 0;
    for (std::uint32_t i = 0; i < count;) {
        const auto take = std::min(block_size / 32, count - i);
        if (!read(16 + 32 * (count + i), buffer.get(), take * 32)) return false;
        for (std::uint32_t j = 0; j < take; ++j) {
            const auto* r = buffer.get() + j * 32;
            const auto offset = le64(r + 24);
            if (!le64(r + 8) || le64(r + 16) == UINT64_MAX || offset >= length) continue;
            const auto at = static_cast<unsigned>(offset);
            const unsigned size = std::min(256u, length - at);
            if (at < begin || at + size > end) {
                if (!remaining) return false;
                --remaining;
                begin = at;
                end = at + std::min(block_size, length - at);
                if (!read(names + begin, strings, end - begin)) return false;
            }
            const auto* name = reinterpret_cast<const char*>(strings + (at - begin));
            if (*name && std::memchr(name, 0, size) && !entry(context, i + j, name)) return false;
        }
        i += take;
    }
    return true;
}

Blob Archive::member(std::uint32_t slot, const char* path) const {
    return range(slot, path, 0, 0, 0);
}

Blob Archive::slice(std::uint32_t slot, const char* path, unsigned exact,
                    unsigned first, unsigned bytes) const {
    if (!exact || !bytes || first >= exact || bytes > exact - first) return {};
    return range(slot, path, exact, first, bytes);
}

Blob Archive::range(std::uint32_t slot, const char* path, unsigned exact,
                    unsigned first, unsigned bytes) const {
    if (slot >= count || !path || !*path) return {};
    Byte record[32];
    if (!read(16 + 32 * (count + slot), record, sizeof(record))) return {};
    const auto size = le64(record + 8);
    auto offset = le64(record + 16);
    const auto name = le64(record + 24);
    constexpr unsigned atlas_blocks = 513;
    if (size == 0 || size > block_size * atlas_blocks || offset < ceiling ||
        offset >= length || name >= blocks - names) return {};
    if (exact ? size != exact : size > block_size * max_blocks) return {};
    if (!exact) bytes = unsigned(size);
    if (bytes > block_size * max_blocks) return {};

    char actual[256];
    const auto nchars = std::strlen(path) + 1;
    if (nchars > sizeof(actual) || nchars > blocks - names - name ||
        !read(names + name, actual, nchars) || std::memcmp(actual, path, nchars)) return {};

    Byte sizes[2 * atlas_blocks];
    const auto n = (size + block_size - 1) / block_size;
    const std::uint64_t entries = std::uint64_t(blocks) + 2ULL * le32(record);
    if (entries + 2 * n > ceiling || !read(entries, sizes, 2 * n)) return {};

    Blob output{std::unique_ptr<Byte[]>(new(std::nothrow) Byte[bytes]), bytes};
    if (!output.bytes) return {};
    std::unique_ptr<Byte[]> packed, partial;
    for (unsigned i = 0; i * block_size < first + bytes; ++i) {
        unsigned stored = sizes[i * 2] | (sizes[i * 2 + 1] << 8);
        if (!stored) stored = block_size;
        if (stored > length - offset) return {};
        const unsigned at = i * block_size;
        if (at + block_size <= first) {
            offset += stored;
            continue;
        }
        const unsigned wanted = std::min<unsigned>(block_size, unsigned(size) - at);
        const unsigned start = std::max(first, at), end = std::min(first + bytes, at + wanted);
        const bool whole = end - start == wanted;
        if (!whole && !partial) {
            partial.reset(new(std::nothrow) Byte[block_size]);
            if (!partial) return {};
        }
        Byte* target = output.bytes.get() + (start - first);
        Byte* dst = whole ? target : partial.get();
        if (stored == wanted) {
            if (!read(offset, dst, stored)) return {};
        } else {
            if (!packed) packed.reset(new(std::nothrow) Byte[block_size]);
            if (!packed || !read(offset, packed.get(), stored) ||
                !expand(packed.get(), stored, dst, wanted)) return {};
        }
        if (!whole) std::memcpy(target, dst + (start - at), end - start);
        offset += stored;
    }
    return output;
}
}  // namespace spira::icons
