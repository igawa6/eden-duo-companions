// Linux replay instrumentation. Counts C++ allocations (including copies) and calls from the module into GameState::Hash.
#include <new>
struct Counters {
    size_t allocations = 0, bytes = 0, hashes = 0;
};
static Counters profile;
void* operator new(std::size_t n) {
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    ++profile.allocations;
    profile.bytes += n;
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

extern "C" uint64_t __real__ZNK3ffr9GameState4HashEv(const ffr::GameState*);
extern "C" uint64_t __wrap__ZNK3ffr9GameState4HashEv(const ffr::GameState* state) {
    ++profile.hashes;
    return __real__ZNK3ffr9GameState4HashEv(state);
}
