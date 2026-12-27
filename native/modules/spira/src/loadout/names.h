#pragma once

#include "icons/archive.h"
#include "labels.h"

namespace spira::loadout {

// One cache per view on the image worker. Text is resolved only for rows
// already reported by the reader. A missing table has an offline fallback.
class Names {
public:
    std::string name(const EdenDsmodHostApi*, Game, const Gear&);
    std::string detail(const EdenDsmodHostApi*, Game, const Item&);
    std::string detail(const EdenDsmodHostApi*, Game, const Gear&);
    void clear() { *this = Names{}; }

private:
    enum Table { Equipment, Items, SequelItems, Accessories, Count };
    struct Cache {
        icons::Blob data;
        bool tried = false;
    } tables[Count];
    std::string read(const EdenDsmodHostApi*, Table, unsigned row, unsigned field);
};
} // namespace spira::loadout
