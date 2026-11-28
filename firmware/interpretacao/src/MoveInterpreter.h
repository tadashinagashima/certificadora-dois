#pragma once

#include "MoveTracker.h"
#include "ChessAdapter.h"

namespace chessboard {

enum class InterpretationStatus {
  Identified,
  NoMove,
  NoLegalMatch,
  Ambiguous,
  Incomplete,
  PromotionRequired,
  UnreliableInput,
  PositionMismatch
};

struct InterpretationResult {
  InterpretationStatus status = InterpretationStatus::NoMove;
  // PromotionRequired carries the identified path.
  Move move{};
  Occupancy captureTargets = 0;
};

Occupancy moveOccupancy(const ChessAdapter& position, Occupancy initial, const Move& move);

InterpretationResult interpretMove(const AttemptSnapshot& attempt,
                                   const ChessAdapter& position,
                                   Promotion selection = Promotion::None,
                                   std::size_t evidenceFrom = 0, const Move* expected = nullptr);

}  // namespace chessboard
