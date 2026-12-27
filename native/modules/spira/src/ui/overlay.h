#pragma once

#include "icons/menu.h"

namespace spira::ui {

// X's battle help label, its separate slate strip, and the active party row.
// The label is independent so a translated or custom heading can replace it.
enum class Overlay { Help, Strip, Stat };

bool overlay(icons::Menu& menu, const EdenDsmodHostApi* host, std::uint32_t* rgba,
             int width, int height, icons::MenuRect dst, Overlay kind, int opacity = 255);

}  // namespace spira::ui
