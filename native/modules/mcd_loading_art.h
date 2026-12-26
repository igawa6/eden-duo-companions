// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minecraft Dungeons companion, loading screen art (DRAFT, drop-in for module-draft/).
//
// A torch-lit dungeon corridor, a small treasure chest on two little feet trotting in place while the floor and the wall
// torches scroll past; every few seconds it hops, its lid pops open and an emerald bounces out and drops back in.
//
// Everything is drawn here from character grids, small formulas and one palette. No game file is read, no game texture is
// copied. The scene is a plain RGBA8 picture of kSceneW x kSceneH "art pixels"; the page draws it at kScale page pixels per
// art pixel (a whole number, nearest neighbour, which the host's DrawImageRegion does with row reuse for an opaque picture).
//
// The loop is kFrames frames at kFps. Every moving thing is periodic in kFrames (floor 2 px a frame = 144 px = 6 tiles of 24,
// wall 1 px a frame = 72 px = 6 bricks of 12 and one torch spacing, step cycle 4, flame cycle 12), so frame kFrames - 1 is
// followed by frame 0 without a jump.
//
// No dependency on the host or on the rest of the module: plain C++17, a header and one .cpp. The module serves
//   module:mcd:load:scene:<k>   k in [0, kFrames)   the picture of frame k, kSceneW x kSceneH, opaque
// by calling McdLoad::RenderScene(k, rgba) from its load_image callback (asset worker thread; the function keeps no state).
#pragma once

#include <cstdint>
#include <string_view>

namespace McdLoad {

constexpr int kSceneW = 192;      // art pixels
constexpr int kSceneH = 92;
constexpr int kScale = 6;         // page pixels per art pixel: the scene is drawn 1152 x 552
constexpr int kFrames = 72;       // one loop
constexpr int kFps = 12;          // 6 s a loop
constexpr int kDotPhases = 4;     // 0, 1, 2, 3 dots after the title, one step every kDotMs
constexpr int kDotMs = 500;

// The key the module serves frame k under, and the frame of a time (ms since the loading screen was shown).
inline int FrameAt(std::uint64_t ms) { return static_cast<int>((ms * kFps / 1000) % kFrames); }
inline int DotsAt(std::uint64_t ms) { return static_cast<int>((ms / kDotMs) % kDotPhases); }

// The game logo above the scene. It is the game's own art and is NOT in this source or in the package: the module reads it from the player's files at run time as a crop of
// UI/Materials/Menu/logo_mainscreen (the picture is 1024 x 256 with opaque black padding right and below; the art is the top left 961 x 241) box-resampled to kLogoW x kLogoH (480 x 120).
constexpr const char* kLogoKey = "module:mcd:crop:UI/Materials/Menu/logo_mainscreen:0:0:961:241:480:120";
constexpr int kLogoW = 480;
constexpr int kLogoH = 120;
constexpr int kLogoSteps = 8;       // the page fades the logo in through 8 opacity steps (a palette on the image, mcd.load.logo_a 0..7)
constexpr int kLogoFadeMs = 400;    // from the moment the screen is shown or the logo is ready, whichever is later

// Renders frame `frame` (taken modulo kFrames) into rgba[kSceneW * kSceneH * 4], straight alpha, every pixel opaque.
void RenderScene(int frame, std::uint8_t* rgba);

// The title "LOADING" in MinecraftTen, as module:mcd:title:3 (mcd_art.cpp kTitleSpecs gets this fourth row): atlas_px 6 (6 page
// pixels per design pixel, caps 60 px high), canvas kTitleW x kTitleH, capitals' top 4 px below the canvas top.
constexpr const char* kTitleText = "LOADING";
constexpr int kTitleAtlasPx = 6;
constexpr int kTitleW = 320;
constexpr int kTitleH = 72;

// Colours the manifest side uses (the page's own palette, see gen_manifest.py): kept here so the preview and the generator agree.
constexpr std::uint32_t kPlateArgb = 0xFF0B0C10;  // the page background (BG): the overlay plate
constexpr std::uint32_t kGoldArgb = 0xFFF7C531;   // the title and the dots (GOLD)
constexpr std::uint32_t kShadowArgb = 0xD0000000; // SHADOW

} // namespace McdLoad
