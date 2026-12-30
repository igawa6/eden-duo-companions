#pragma once
#include "dsmod_module_abi.h"
#include <cstddef>
#include <cstdint>
#include <memory>

namespace spira::icons {

struct Blob {
    std::unique_ptr<std::uint8_t[]> bytes;
    std::size_t size = 0;
};

// Read individual SRYK members using the host's read-only range API. The
// directory slot is a hint for the supported release. Its path has to match
// before any payload is read. A different archive layout is a safe miss.
class Archive {
    const EdenDsmodHostApi& host;
    const char* file;
    std::uint64_t length = 0;
    std::uint32_t ceiling = 0;
    std::uint32_t count = 0;
    std::uint32_t names = 0;
    std::uint32_t blocks = 0;

    bool read(std::uint64_t offset, void* output, std::size_t size) const;
    Blob range(std::uint32_t slot, const char* path, unsigned exact,
               unsigned first, unsigned bytes) const;

public:
    Archive(const EdenDsmodHostApi& h, const char* path);
    // For language tables whose slot can vary, the caller caches the result.
    // Only a unique path suffix at a directory boundary is accepted.
    Blob find(const char* suffix, const char* component = nullptr) const;
    // Visit live directory entries without reading any payload. The path
    // passed to the callback is valid only for the duration of that call.
    // A false result from the visitor stops the scan and rejects the index.
    bool visit(void* context, bool (*entry)(void*, std::uint32_t, const char*)) const;
    Blob member(std::uint32_t slot, const char* path) const;
    // Large texture atlases are read in small horizontal bands. Never lift
    // the whole-member allocation limit for ordinary asset requests.
    Blob slice(std::uint32_t slot, const char* path, unsigned exact,
               unsigned first, unsigned bytes) const;
};

}  // namespace spira::icons
