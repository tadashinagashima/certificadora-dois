#pragma once

#include "BoardApp.h"

namespace principal {
namespace arcade {

constexpr unsigned passMs = 500, crownMs = 900;
constexpr unsigned threatMs(bool mate) { return mate ? 2400 : 1800; }
constexpr unsigned portalMs = 590, rookMs = 670, impactMs = 800, promotionHitMs = 890;
constexpr unsigned replayMs(bool check) { return check ? 1150 : 1500; }

struct Frame {
  uint8_t pages[8][128]{};
  void dot(int x, int y);
  void text(const char* value, int x, int y, int scale = 1, bool marquee = false);
  void center(const char* value, int y, int scale = 1);
};

// Both views are composed from the same game state and animation clock.
void render(Frame& left, Frame& right, const BoardApp& app, std::uint32_t now);

} // namespace arcade
} // namespace principal
