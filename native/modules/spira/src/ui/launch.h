#pragma once
#include "canvas.h"

namespace spira::ui {
// Both guides can be opened before the host has mounted either game.
void launch_scene(Canvas&);
void launch_options(Canvas&,bool reduced);
} // namespace spira::ui
