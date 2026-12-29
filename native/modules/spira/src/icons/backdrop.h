#pragma once

#include "dsmod_module_abi.h"
#include <cstdint>

namespace spira::icons {

// Paint the player's menu background once per game switch, before tinting.
// On a miss the tightly packed, top-down RGBA8 canvas is unchanged.
bool backdrop(const EdenDsmodHostApi* host, bool x2, std::uint32_t* rgba, int width, int height);

// Compose the dial and globe into the same cached canvas. Each can fall
// back independently. No decoded background sheet survives this call.
struct Scenery { bool dial = false, globe = false; };
Scenery scenery(const EdenDsmodHostApi* host, std::uint32_t* rgba, int width, int height);

}  // namespace spira::icons
