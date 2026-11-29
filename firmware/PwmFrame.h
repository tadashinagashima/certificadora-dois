#pragma once

#include <cstdint>

namespace board {
namespace pwm {
// Four 64-bit PWM periods per audio sample, serialized MSB first. Distribute
// the fractional ticks so all 256 duty codes have an exact high-time sum.
constexpr unsigned periods = 4;
constexpr unsigned wordsPerSample = periods * 2;

inline uint32_t highBits(unsigned count) {
  return count == 0 ? 0 : UINT32_MAX << (32 - count);
}
inline void encode(uint8_t duty, uint32_t* words) {
  constexpr unsigned offsets[] = {0, 2, 1, 3};
  for (unsigned offset : offsets) {
    const unsigned width = (duty + offset) / periods;
    *words++ = highBits(width < 32 ? width : 32);
    *words++ = highBits(width > 32 ? width - 32 : 0);
  }
}
} // namespace pwm
} // namespace board
