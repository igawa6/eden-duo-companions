#pragma once

#include "live.h"
#include <string>

namespace spira::loadout {
std::string name(Game, const Item&);
std::string name(Game, const Gear&);
std::string detail(Game, const Item&);
std::string detail(Game, const Gear&);
std::string ability(Game, uint16_t id);
} // namespace spira::loadout
