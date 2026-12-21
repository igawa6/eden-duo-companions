// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dkctf_save_format.h"
#include "dkctf_theme.h"
#include "dkctf_romfs_assets.h"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace dktf::ui {

struct Canvas {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
    bool clip_enabled = false;
    int clip_x0 = 0;
    int clip_y0 = 0;
    int clip_x1 = 0;
    int clip_y1 = 0;

    void resize(int w, int h) {
        width = w;
        height = h;
        clip_enabled = false;
        rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 0);
    }

    void set_clip(int x, int y, int w, int h) {
        clip_enabled = true;
        clip_x0 = std::max(0, x);
        clip_y0 = std::max(0, y);
        clip_x1 = std::min(width, x + w);
        clip_y1 = std::min(height, y + h);
    }

    void clear_clip() {
        clip_enabled = false;
    }

    void clear(theme::Rgba c);
};

enum class KongTileState : uint8_t {
    Uncollected = 0,
    LiveRunEmerald = 1,
    BankedNormalGold = 2,
};

enum class PuzzleSlotState : uint8_t {
    Missing = 0,
    LiveRunEmerald = 1,
    BankedGold = 2,
};

// Full 1240x1080 dual-screen canvas renderer (used by Windows Visual QA host & Eden Duo).
void render_full_screen(Canvas& canvas, const DktfLiveState& state, const DktfUiState& ui,
                        const RomfsAssetBank* assets = nullptr);

// Individual module:dktf:ui/... procedural RGBA8 icon/asset renderer for Eden Duo manifest.
bool render_module_image(std::string_view key, Canvas& out);

// Procedural motif helpers (exposed for reuse / unit testing)
void draw_kong_tile(Canvas& c, int cx, int cy, int size, char letter, float angle_deg, KongTileState st);
void draw_puzzle_piece(Canvas& c, int cx, int cy, int size, int index_1based, PuzzleSlotState st, bool show_number);
void draw_heart_pip(Canvas& c, int cx, int cy, int size, bool filled, bool is_buddy_heart, BuddyKong buddy);
void draw_barrel_hoop_divider(Canvas& c, int x, int y, int w, bool frost_mode);

} // namespace dktf::ui
