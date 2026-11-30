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
  bool promotionCapture = false;
  bool landingObserved = false;
};

bool isCastling(Piece moved, const Move& move);
Occupancy moveOccupancy(const ChessAdapter& position, Occupancy initial, const Move& move);

// The observed footprint may be a completed move or a legal intermediate gesture.
bool compatibleGesture(const Move& move, Occupancy initial, Occupancy observed, Occupancy final);

InterpretationResult interpretMove(const AttemptSnapshot& attempt,
                                   const ChessAdapter& position,
                                   Promotion selection = Promotion::None,
                                   std::size_t evidenceFrom = 0, const Move* expected = nullptr);

}  // namespace chessboard
