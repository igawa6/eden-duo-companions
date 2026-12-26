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

public:
    Archive(const EdenDsmodHostApi& h, const char* path);
    Blob member(std::uint32_t slot, const char* path) const;
};

}  // namespace spira::icons
