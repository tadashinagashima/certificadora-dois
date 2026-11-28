#pragma once

#include <Arduino.h>
#include "board_config.h"

namespace board {

enum class Cue { Move, Capture, Castle, EnPassant, Promote, Check, Finish, Correct, Prompt };

class ArcadeSound {
 public:
  void begin() {
    pinMode(SPEAKER_PIN, OUTPUT);
    digitalWrite(SPEAKER_PIN, LOW);
    ready_ = ledcAttach(SPEAKER_PIN, 880, 10);
    if (ready_) ledcWrite(SPEAKER_PIN, 0);
  }

  void play(Cue cue, uint32_t now) {
    static constexpr Note move[] = {{659, 65}, {988, 90}, {}};
    static constexpr Note capture[] = {{1047, 55}, {784, 55}, {523, 65}, {1047, 100}, {}};
    static constexpr Note castle[] = {{392,65},{0,30},{523,65},{784,110},{}};
    static constexpr Note pass[] = {{988,45},{740,45},{0,55},{1175,90},{}};
    static constexpr Note promote[] = {{523,55},{659,55},{784,60},{1047,105},{}};
    static constexpr Note check[] = {{784, 100}, {0, 55}, {1175, 160}, {}};
    static constexpr Note finish[] = {{523, 90}, {659, 90}, {784, 90}, {1047, 210}, {}};
    static constexpr Note correct[] = {{494, 110}, {370, 150}, {}};
    static constexpr Note prompt[] = {{659, 85}, {0, 65}, {659, 85}, {}};
    switch (cue) {
      case Cue::Move: next_ = move; break;
      case Cue::Capture: next_ = capture; break;
      case Cue::Castle: next_ = castle; break;
      case Cue::EnPassant: next_ = pass; break;
      case Cue::Promote: next_ = promote; break;
      case Cue::Check: next_ = check; break;
      case Cue::Finish: next_ = finish; break;
      case Cue::Correct: next_ = correct; break;
      case Cue::Prompt: next_ = prompt; break;
    }
    deadline_ = now;
    update(now);
  }

  void update(uint32_t now) {
    if (!ready_ || !next_ || int32_t(now - deadline_) < 0) return;
    const Note note = *next_++;
    if (!note.hz || !ledcWriteTone(SPEAKER_PIN, note.hz))
      ledcWrite(SPEAKER_PIN, 0);
    if (note.ms) deadline_ = now + note.ms;
    else next_ = nullptr;
  }

  bool ready() const { return ready_; }

 private:
  struct Note { uint16_t hz, ms; };
  const Note* next_ = nullptr;
  uint32_t deadline_ = 0;
  bool ready_ = false;
};

} // namespace board
