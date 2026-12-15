// SPDX-FileCopyrightText: Copyright 2026 bitesnake3
// SPDX-License-Identifier: GPL-3.0-or-later
//
// DRAGON BALL Sparking! ZERO companion (dsmod-sz): the stb implementations the module uses (public domain / MIT),
// built on their own with warnings off: stb_truetype (the game's fonts) and stb_image's zlib inflate (the drawing steps).

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "third_party/stb_image.h"
