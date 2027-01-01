// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqmdp_maps.h"

namespace dqmdp {
#include "dqmdp_maps.inc"

const Pin* const kPinTable = kPins;
const Part* const kPartTable = kParts;
const Point* const kPointTable = kPoints;
const char* const* const kNameTable = kNames;

const Map* FindMap(int id) {
    for (const Map& m : kMaps)
        if (m.id == id)
            return &m;
    return nullptr;
}
} // namespace dqmdp
