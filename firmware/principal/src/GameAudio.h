#pragma once

#include "BoardApp.h"
#include "../../ArcadeSound.h"

namespace principal {

// Converts game transitions and the replay clock into one monophonic voice.
class GameAudio {
 public:
  void begin() { speaker_.begin(); }
  bool ready() const { return speaker_.ready(); }
  void update(const BoardApp& app, std::uint32_t now);

 private:
  enum class Beat { Impact, PromotionHit, Threat, Ending, Done };
  board::ArcadeSound speaker_;
  Beat beat_ = Beat::Done;
  std::uint32_t moveAt_ = 0;
  chessboard::ConfirmationStatus previous_ = chessboard::ConfirmationStatus::NoMove;
  bool finished_ = false;
};

} // namespace principal
