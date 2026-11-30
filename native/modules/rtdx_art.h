// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;

void art_configure(const EdenDsmodHostExtensions* ext);
EdenDsmodBool art_load(const EdenDsmodHostApi* h, const char* key, void* recv, EdenDsmodImageSink sink);
int art_font_decode(const EdenDsmodHostApi* h, void* recv, EdenDsmodFontSink sink);
u32 art_spr_frames(const char* tex);
extern int g_art_ok, g_art_fail, g_art_last_err;
