// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Ocean Map's ship afloat: its picture sunk to the waterline, the water around it (foam ring, wake, speed lines) and a
// warp's shadow and splash, drawn from the island atlas cell by heading.
#pragma once

#include "mlb_art.h"

namespace MlbShipArt {

using MlbArt::Image;

// where the ship sits on its current: the waterline as a fraction of its picture's height (the marker's anchor)
constexpr float Waterline = 0.80f;
// the water pictures span this many ship sizes, centred on the waterline point
constexpr float WaterSpan = 3.0f;
constexpr int WakeFrames = 4, SplashFrames = 4;
enum class Sail { Still, Normal, Fast };

// the ship's picture (`cell`, heading 0 up..3 left) afloat: below the waterline it sinks into the water, with the near
// half of a foam ring; `sx`, `sy` squash or stretch it about its waterline point (a jump, a speed burst)
Image Afloat(const Image& cell, float sx = 1, float sy = 1);
// the ship out of the water (a warp's jump): whole, squashed or stretched the same way
Image Aloft(const Image& cell, float sx = 1, float sy = 1);
// the water under a ship sailing `heading` (`cell` gives its hull's width at the waterline): the far half of the foam
// ring, and while it sails the wake behind it (crests moving back over WakeFrames), longer and with speed lines when fast
Image Water(const Image& cell, int heading, Sail sail, int frame, std::uint32_t side);
// a warp: the ship's shadow on the water, and the splash of its landing (frame 0..SplashFrames-1)
Image Shadow(const Image& cell, std::uint32_t side);
Image Splash(const Image& cell, int frame, std::uint32_t side);

} // namespace MlbShipArt
