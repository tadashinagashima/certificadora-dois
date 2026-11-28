#include "GameController.h"

namespace chessboard {

GameController::GameController(const ChessAdapter& initial) : position_(initial) {
  checkAutomaticEnd();
}

void GameController::reset() {
  *this = GameController{};
}

void GameController::clearAttempt() {
  tracker_.discardAttempt();
  evidenceFrom_ = 0;
  captureTargets_ = 0;
  promotionPath_ = {};
  selection_ = Promotion::None;
  if (state_ == GameState::AwaitingCapture || state_ == GameState::AwaitingPromotion)
    state_ = GameState::Tracking;
}

void GameController::observe(Occupancy occupancy, std::uint32_t timestampMs, Occupancy briefLandings) {
  if (state_ == GameState::Finished) return;

  const Occupancy changed = tracker_.currentOccupancy() ^ occupancy;
  const Occupancy allowed = state_ == GameState::AwaitingCapture ? captureTargets_ :
      state_ == GameState::AwaitingPromotion ? Occupancy{1} << promotionPath_.to : 0;
  if (allowed && (changed & ~allowed)) {
    evidenceFrom_ = tracker_.snapshot().frameCount;
    state_ = GameState::Tracking;
    captureTargets_ = 0;
    promotionPath_ = {};
    selection_ = Promotion::None;
  }
  tracker_.observe(occupancy, timestampMs, briefLandings);

  if (state_ == GameState::AwaitingPosition &&
      occupancy == position_.occupancy()) {
    clearAttempt();
    state_ = GameState::Tracking;
  }
}

// Rebuild from the official board when intermediate observations are unavailable.
void GameController::resumeObservation(Occupancy occupancy, std::uint32_t now) {
  if (state_ != GameState::AwaitingPosition && state_ != GameState::Finished) {
    tracker_ = MoveTracker{};
    evidenceFrom_ = 0;
    promotionPath_ = {};
    tracker_.observe(position_.occupancy(), now);
    selection_ = Promotion::None;
    captureTargets_ = 0;
    state_ = GameState::Tracking;
  }
  observe(occupancy, now);
}

void GameController::markInputInterrupted() {
  if (state_ == GameState::Finished) return;
  tracker_.markInputInterrupted();
  captureTargets_ = 0;
  selection_ = Promotion::None;
  state_ = GameState::AwaitingPosition;
}

ConfirmationResult GameController::confirm(const Move* expected, bool promotionOnly) {
  if (state_ == GameState::Finished) return {ConfirmationStatus::GameFinished, {}};
  auto snapshot = tracker_.snapshot();
  if (state_ == GameState::AwaitingPosition)
    return {snapshot.reliable() ? ConfirmationStatus::PositionMismatch : ConfirmationStatus::UnreliableInput, {}};
  if (snapshot.historyOverflow && !snapshot.inputInterrupted && snapshot.readingAvailable) {
    resumeObservation(snapshot.currentOccupancy, 0);
    snapshot = tracker_.snapshot();
  }
  if (state_ == GameState::AwaitingPromotion &&
      !(snapshot.currentOccupancy & (Occupancy{1} << promotionPath_.to)))
    return {ConfirmationStatus::Incomplete, {}};
  const auto result = interpretMove(snapshot, position_, selection_, evidenceFrom_, expected);
  using I = InterpretationStatus;
  using C = ConfirmationStatus;
  if (promotionOnly) {
    const bool identified = result.status == I::PromotionRequired &&
        (!expected || (expected->from == result.move.from && expected->to == result.move.to));
    // An occupied back-rank destination can hide a promotion capture. The
    // prompt only requests a witness; the ordinary capture rules still apply.
    const bool capture = result.status == I::Ambiguous && result.captureTargets &&
        (!expected || (expected->promotion != Promotion::None &&
                       (result.captureTargets & (Occupancy{1} << expected->to))));
    if (!identified && !capture) return {C::NoMove, {}};
  }
  switch (result.status) {
    case I::NoMove:
      clearAttempt();
      return {C::NoMove, {}};
    case I::Incomplete: return {C::Incomplete, {}};
    case I::Ambiguous:
      if (result.captureTargets) {
        evidenceFrom_ = snapshot.frameCount;
        captureTargets_ = result.captureTargets;
        state_ = GameState::AwaitingCapture;
        return {C::VerifyCapture, {}};
      }
      break;
    case I::Identified:
    case I::PromotionRequired: {
      const auto move = result.move;
      if (expected && (expected->from != move.from || expected->to != move.to)) break;
      captureTargets_ = 0;
      if (result.status == I::PromotionRequired ||
          (expected && expected->promotion != move.promotion)) {
        promotionPath_ = move;
        selection_ = Promotion::None;
        state_ = GameState::AwaitingPromotion;
        return {result.status == I::PromotionRequired ? C::PromotionRequired : C::UnexpectedPromotion, {}};
      }
      if (!position_.apply(move)) { markInputInterrupted(); return {C::ApplyFailed, {}}; }
      clearAttempt();
      state_ = GameState::Tracking;
      checkAutomaticEnd();
      return {C::Accepted, move};
    }
    case I::NoLegalMatch: break;
    case I::PositionMismatch:
    case I::UnreliableInput:
      markInputInterrupted();
      return {result.status == I::PositionMismatch ? C::PositionMismatch : C::UnreliableInput, {}};
  }
  captureTargets_ = 0;
  selection_ = Promotion::None;
  promotionPath_ = {};
  evidenceFrom_ = snapshot.frameCount;
  state_ = GameState::Tracking;
  return {result.status == I::Identified || result.status == I::PromotionRequired ? C::UnexpectedMove :
          result.status == I::Ambiguous ? C::Ambiguous : C::NoLegalMatch, {}};
}

bool GameController::selectPromotion(Promotion selection) {
  if (state_ != GameState::AwaitingPromotion) return false;
  switch (selection) {
    case Promotion::Queen:
    case Promotion::Rook:
    case Promotion::Bishop:
    case Promotion::Knight:
      selection_ = selection;
      return true;
    default:
      return false;
  }
}

bool GameController::resign(Color player) {
  if (state_ == GameState::Finished) return false;
  if (player != Color::White && player != Color::Black) return false;
  end(EndReason::Resignation, player == Color::White ? GameResult::BlackWin
                                                   : GameResult::WhiteWin);
  return true;
}

bool GameController::finish() {
  if (state_ == GameState::Finished) return false;
  end(EndReason::Manual, GameResult::Unfinished);
  return true;
}

void GameController::checkAutomaticEnd() {
  positionStatus_ = position_.status();
  if (positionStatus_.terminal == TerminalState::Checkmate) {
    const auto winner = positionStatus_.sideToMove == Color::White ? GameResult::BlackWin : GameResult::WhiteWin;
    end(EndReason::Checkmate, winner);
  } else if (positionStatus_.terminal == TerminalState::Stalemate) {
    end(EndReason::Stalemate, GameResult::Draw);
  } else if (positionStatus_.insufficientMaterial) {
    end(EndReason::InsufficientMaterial, GameResult::Draw);
  }
}

void GameController::end(EndReason reason, GameResult result) {
  captureTargets_ = 0;
  state_ = GameState::Finished;
  ending_ = {reason, result};
  selection_ = Promotion::None;
}

GameState GameController::state() const { return state_; }
Promotion GameController::selectedPromotion() const { return selection_; }
GameEnd GameController::ending() const { return ending_; }
const ChessAdapter& GameController::position() const { return position_; }
AttemptSnapshot GameController::attempt() const { return tracker_.snapshot(); }

}  // namespace chessboard
