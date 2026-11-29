#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include "AudioCue.h"

namespace board {

struct Recording {
  const uint8_t* duty;
  size_t length;
};

inline Recording recording(Cue cue) {
  // One byte per sample, ready for the unipolar PWM encoder. Constant data
  // stays in flash in both ESP32 builds.
  #include "samples/SampleBank.inc"
  static constexpr Recording bank[] = {
    {move, sizeof(move)}, {capture, sizeof(capture)}, {castle, sizeof(castle)},
    {enPassant, sizeof(enPassant)}, {promote, sizeof(promote)}, {check, sizeof(check)},
    {mate, sizeof(mate)}, {lesson, sizeof(lesson)}, {finish, sizeof(finish)},
    {correct, sizeof(correct)}, {prompt, sizeof(prompt)}
  };
  constexpr size_t count = sizeof(bank) / sizeof(bank[0]);
  static_assert(count == static_cast<size_t>(Cue::None), "One recording per game cue");
  const auto index = static_cast<size_t>(cue);
  return index < count ? bank[index] : Recording{};
}

class SamplePlayer {
 public:
  static constexpr unsigned sampleRate = 24000;

  void play(Cue cue) {
    remaining_ = recording(cue);
    previous_ = last_;
    fade_ = previous_ ? transitionSamples : 0;
  }

  bool active() const { return remaining_.length || fade_; }

  void render(uint8_t* out, size_t size) {
    if (!size) return;
    const size_t n = size < remaining_.length ? size : remaining_.length;
    if (n) {
      std::memcpy(out, remaining_.duty, n);
      remaining_.duty += n;
      remaining_.length -= n;
    }
    if (n < size) std::memset(out + n, 0, size - n);
    // Start at the last generated duty, even if a third cue interrupts the
    // transition. A convex blend cannot exceed either endpoint.
    for (size_t i = 0; i < size && fade_; ++i, --fade_)
      out[i] = (previous_ * fade_ + out[i] * (transitionSamples - fade_)) / transitionSamples;
    last_ = out[size - 1];
  }

 private:
  static constexpr unsigned transitionSamples = sampleRate / 500; // 2 ms
  Recording remaining_{};
  uint8_t previous_ = 0, last_ = 0;
  unsigned fade_ = 0;
};

} // namespace board
