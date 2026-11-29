#pragma once

#include <Arduino.h>
#include "board_config.h"

namespace board {

enum class Cue { Move, Capture, Castle, EnPassant, Promote, Check, Mate, Lesson, Finish, Correct, Prompt };

class ArcadeSound {
 public:
  void begin() {
    pinMode(SPEAKER_PIN, OUTPUT);
    digitalWrite(SPEAKER_PIN, LOW);
    ready_ = ledcAttach(SPEAKER_PIN, 880, 10);
    if (ready_) ledcWrite(SPEAKER_PIN, 0);
  }

  void play(Cue cue, uint32_t now) {
    // A short A–D answer recurs in the quiet move, the lesson and the mate.
    // A zero frequency articulates a rest; a zero duration ends the phrase.
    static constexpr Note move[] = {{880,28}, {0,18}, {1175,48}, {}};
    static constexpr Note capture[] = {
      {1397,16}, {1047,18}, {740,21}, {294,72}, {0,38}, {440,26}, {587,53}, {}
    };
    static constexpr Note castle[] = {
      {294,66}, {440,35}, {0,58}, {880,36}, {587,80}, {}
    };
    static constexpr Note pass[] = {
      {1047,24}, {988,24}, {784,36}, {0,69}, {440,24}, {880,58}, {}
    };
    static constexpr Note promote[] = {
      {587,31}, {698,27}, {659,24}, {880,32}, {1047,31}, {0,24}, {1175,98}, {}
    };
    static constexpr Note check[] = {
      {587,59}, {622,77}, {0,77}, {587,32}, {0,24}, {831,110}, {}
    };
    static constexpr Note mate[] = {
      {294,94}, {0,32}, {440,42}, {0,23}, {587,126}, {0,75},
      {698,54}, {784,49}, {880,84}, {0,46}, {1175,187}, {587,80}, {}
    };
    static constexpr Note lesson[] = {
      {880,42}, {1175,66}, {0,57}, {784,32}, {988,42}, {1175,110}, {}
    };
    static constexpr Note finish[] = {{880,54}, {0,27}, {659,82}, {587,134}, {}};
    static constexpr Note correct[] = {{494,51}, {466,38}, {0,33}, {330,90}, {}};
    static constexpr Note prompt[] = {{659,41}, {0,60}, {880,46}, {0,24}, {784,51}, {}};
    switch (cue) {
      case Cue::Move: next_ = move; break;
      case Cue::Capture: next_ = capture; break;
      case Cue::Castle: next_ = castle; break;
      case Cue::EnPassant: next_ = pass; break;
      case Cue::Promote: next_ = promote; break;
      case Cue::Check: next_ = check; break;
      case Cue::Mate: next_ = mate; break;
      case Cue::Lesson: next_ = lesson; break;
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
