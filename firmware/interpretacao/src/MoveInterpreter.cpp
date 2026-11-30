#include "MoveInterpreter.h"

namespace chessboard {
namespace {

bool readHistory(const AttemptSnapshot& attempt, std::size_t evidenceFrom, Occupancy& landed, Occupancy& brief) {
  if (!attempt.reliable() || attempt.frameCount > attempt.frames.size()) return false;
  Occupancy occupied = attempt.initialOccupancy;
  const Occupancy origins = occupied & ~attempt.currentOccupancy;
  for (std::size_t i = 0; i < attempt.frameCount; ++i) {
    const auto& frame = attempt.frames[i];
    if ((frame.removed & frame.added) || (frame.removed & ~occupied) ||
        (frame.added & occupied) || (frame.brief & ~(occupied & attempt.initialOccupancy)) || !(frame.removed | frame.added | frame.brief)) return false;
    occupied = (occupied & ~frame.removed) | frame.added;
    if (i < evidenceFrom) continue;
    // Lifting the mover again or leaving a temporary square starts a new path.
    if (frame.removed & (origins | ~attempt.initialOccupancy)) landed = brief = 0;
    if (!(occupied & origins)) {
      landed |= frame.added;
      brief |= frame.brief;
    }
  }
  return occupied == attempt.currentOccupancy;
}

}  // namespace

// Each newly covered square needs its own mover already lifted. A capture
// victim (including en passant) or either castling piece can be lifted first.
bool compatibleGesture(const Move& move, Occupancy initial,
             Occupancy current, Occupancy final) {
  const Occupancy source = Occupancy{1} << move.from, dest = Occupancy{1} << move.to;
  const Occupancy removed = initial & ~current, added = current & ~initial;
  const Occupancy removable = (initial & ~final) | (dest & initial);
  if (!removed || (removed & ~removable) || (added & ~final) ||
      ((added & dest) && !(removed & source))) return false;
  const Occupancy otherLanding = added & ~dest;
  if (otherLanding) {
    const Occupancy rook = initial & ~final & ~source;
    if (!(removed & rook)) return false;
  }
  return true;
}

bool isCastling(Piece moved, const Move& move) {
  const int offset = int(move.to) - int(move.from);
  return (moved == Piece::WhiteKing || moved == Piece::BlackKing) && (offset == 2 || offset == -2);
}

// THC has already checked legality. Only the physical footprint is needed here.
Occupancy moveOccupancy(const ChessAdapter& position, Occupancy initial, const Move& move) {
  const Occupancy dest = Occupancy{1} << move.to;
  Occupancy result = (initial & ~(Occupancy{1} << move.from)) | dest;
  const auto piece = position.pieceAt(move.from);
  if (isCastling(piece, move)) {
    const int rank = move.from & 56;
    const bool shortSide = move.to > move.from;
    result &= ~(Occupancy{1} << (rank + (shortSide ? 7 : 0)));
    result |= Occupancy{1} << (rank + (shortSide ? 5 : 3));
  } else if ((piece == Piece::WhitePawn || piece == Piece::BlackPawn) &&
             (move.from % 8 != move.to % 8) && !(initial & dest)) {
    result &= ~(Occupancy{1} << ((move.from & 56) | (move.to & 7)));
  }
  return result;
}

InterpretationResult interpretMove(const AttemptSnapshot& attempt,
                                   const ChessAdapter& position,
                                   Promotion selection, std::size_t evidenceFrom, const Move* expected) {
  Occupancy landed = 0, briefLandings = 0;
  if (!readHistory(attempt, evidenceFrom, landed, briefLandings)) return {InterpretationStatus::UnreliableInput, {}};
  if (attempt.initialOccupancy != position.occupancy()) {
    return {InterpretationStatus::PositionMismatch, {}};
  }
  if (attempt.currentOccupancy == attempt.initialOccupancy) {
    return {InterpretationStatus::NoMove, {}};
  }

  auto legal = position.legalMoves();
  const Occupancy changed = attempt.initialOccupancy ^ attempt.currentOccupancy;
  const Occupancy missing = changed & attempt.initialOccupancy;
  Occupancy targets = 0;
  std::size_t matches = 0;
  bool incomplete = false, guidedPartial = false;
  for (std::size_t i = 0; i < legal.count; ++i) {
    const Move move = legal.moves[i];
    const Occupancy source = Occupancy{1} << move.from;
    const Occupancy dest = Occupancy{1} << move.to;
    const Occupancy final = moveOccupancy(position, attempt.initialOccupancy, move);
    if (final != attempt.currentOccupancy) {
      if (compatibleGesture(move, attempt.initialOccupancy, attempt.currentOccupancy, final)) {
        incomplete = true;
        if (expected && move.from == expected->from && move.to == expected->to)
          guidedPartial = true;
      }
      continue;
    }
    if (!(source & missing)) continue;
    legal.moves[matches++] = move;
    targets |= dest;
  }
  if (guidedPartial && !(targets & landed & attempt.initialOccupancy))
    return {InterpretationStatus::Incomplete, {}};
  if (!matches)
    return {(!expected && incomplete) ? InterpretationStatus::Incomplete : InterpretationStatus::NoLegalMatch, {}};

  if (targets & attempt.initialOccupancy) {
    // The final occupancy of a normal capture only identifies the origin.
    // Require a debounced landing on exactly one legal occupied target.
    const Occupancy witnessed = targets & landed;
    const Occupancy plausible = targets & (landed | briefLandings);
    if (!witnessed || (plausible & (plausible - 1)))
      return {InterpretationStatus::Ambiguous, {}, targets, legal.moves[0].promotion != Promotion::None, plausible != 0};
    targets = witnessed;
  }

  Move path, chosen;
  for (std::size_t i = 0; i < matches; ++i) {
    const Move move = legal.moves[i];
    if (!(targets & (Occupancy{1} << move.to))) continue;
    if (path.from != kInvalidSquare && (path.from != move.from || path.to != move.to))
      return {InterpretationStatus::Ambiguous, {}};
    path = move;
    if (move.promotion == selection) chosen = move;
  }
  if (path.promotion != Promotion::None && selection == Promotion::None)
    return {InterpretationStatus::PromotionRequired, path};
  if (chosen.from == kInvalidSquare) return {InterpretationStatus::NoLegalMatch, {}};
  return {InterpretationStatus::Identified, chosen};
}

}  // namespace chessboard
