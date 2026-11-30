#pragma once

#include "BoardApp.h"
#include "../../AudioCue.h"

namespace principal {

// Selects the cue at each game transition or animation beat.
class GameAudio {
 public:
  board::Cue update(const BoardApp& app, std::uint32_t now);

 private:
  enum class Beat { Impact, PromotionHit, Threat, Ending, Done };
  Beat beat_ = Beat::Done;
  std::uint32_t moveAt_ = 0, soundedAt_ = 0, durationMs_ = 0;
  chessboard::GameState previousState_ = chessboard::GameState::AwaitingPosition;
  unsigned previousRejections_ = 0;
  bool unreliable_ = false;
  bool finished_ = false;
};

} // namespace principal
