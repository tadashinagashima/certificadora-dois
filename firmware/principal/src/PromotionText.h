#pragma once

#include <ChessAdapter.h>

namespace principal {

// Interface only. THC and the game record use international chess notation.
struct PromotionText {
  const char* key;
  const char* name;
};

constexpr PromotionText promotionText[] = {
  {"None", ""}, {"D", "DAMA"}, {"T", "TORRE"}, {"B", "BISPO"}, {"C", "CAVALO"}
};

inline const PromotionText& promotionLabel(chessboard::Promotion piece) {
  return promotionText[static_cast<unsigned>(piece)];
}

} // namespace principal
