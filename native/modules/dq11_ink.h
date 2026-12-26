// DRAGON QUEST XI S: takes the parchment out of an area map picture, leaving the drawn map on true black.
// Every area picture is painted on the same sheet of parchment. MakePaper works the bare sheet out from a few pages (per
// point, the median of the pages that show parchment there); CutPaper keeps what is bluer, greener or clearly lighter than
// the sheet at that point, the shade around it, and what it encloses, and blackens the rest. Nothing of the sheet is shipped.
#pragma once

#include <array>
#include <span>
#include <vector>

#include "dq11_tex.h"

namespace dq11 {

inline constexpr u32 kPaperSide = 256;
struct Paper {
    std::vector<u8> rgb; ///< kPaperSide x kPaperSide; empty: not known, CutPaper goes by colour alone
};

/// Indexes into kPictures: nine small pages whose drawings leave (between them) nearly the whole sheet bare.
inline constexpr std::array<int, 9> kPaperPages{24, 65, 61, 145, 40, 149, 28, 166, 97};

/// `img` averaged down to kPaperSide x kPaperSide RGB (each side at least kPaperSide), or empty.
std::vector<u8> PaperTile(const Image& img);
Paper MakePaper(std::span<const std::vector<u8>> tiles);
void CutPaper(Image& img, const Paper& paper);

} // namespace dq11
