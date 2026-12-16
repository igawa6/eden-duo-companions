// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Missions section's pictures in the game's Missions page look (UI/RequestList, sampled from its screen): the list's
// frame with its All / Started / Cleared tabs and the mission rows.
#pragma once

#include "mlb_art.h"

namespace MlbMissionArt {

using MlbArt::Image;
using MlbArt::Rgba;

// the list's frame, w x h: the game's list frame (white rim, outline dark red going teal at the bottom right, an orange
// band going yellow to the right) round the cream page, its `tabs` tabs side by side across its whole top (TabMargin
// from its ends, TabGap apart): tab `picked` one shape with the frame in the band's orange, the others khaki behind it,
// IdleTabTop lower. The page starts Frame px in from the body, which starts BodyY down.
constexpr float TabMargin = 18, TabGap = 12, BodyY = 76, Frame = 19, IdleTabTop = 12;
// the list's frame on the page (over the lower bar)
constexpr std::uint32_t ListW = 1204, ListH = 682;
float TabWidth(std::uint32_t w, int tabs);
float TabLeft(std::uint32_t w, int tabs, int k);
Image ListFrame(std::uint32_t w, std::uint32_t h, int tabs, int picked);

// a mission row, w x h (RowShadow of it under the row): the game's list button, a pill in cream with an edge dark at its
// left going violet at its right end, a brown shadow under it; picked: the game's yellow inside a light rim, with its
// halftone dots (`mask`: UiTX_Request_ListBtn_Mask, the dots in the green of its lower half) toward the right end
enum class Look { Normal, Picked };
constexpr std::uint32_t RowShadow = 4;
Image Row(std::uint32_t w, std::uint32_t h, Look look, const Image& mask);
// a row's picture: the row RowTop px down (room for the "new" mark over its top edge), RowW x RowH
constexpr std::uint32_t RowW = 536, RowH = 92, RowTop = 18, RowPicH = RowH + RowTop;
// the empty list's word, centred in EmptyW x EmptyH; the picked mission's info on the bar, InfoW x InfoH
constexpr std::uint32_t EmptyW = 1100, EmptyH = 80, InfoW = 1192, InfoH = 260;

} // namespace MlbMissionArt
