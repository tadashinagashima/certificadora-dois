#pragma once

#include "MoveInterpreter.h"

namespace chessboard {

enum class GameState { AwaitingPosition, Tracking, AwaitingCapture, AwaitingPromotion, Finished };
enum class GameResult { Ongoing, WhiteWin, BlackWin, Draw, Unfinished };
enum class EndReason { None, Checkmate, Stalemate, InsufficientMaterial, Resignation, Manual };

struct GameEnd {
  EndReason reason = EndReason::None;
  GameResult result = GameResult::Ongoing;
};

enum class ConfirmationStatus {
  Ready, Accepted, NoMove, NoLegalMatch, Ambiguous, PromotionRequired,
  UnreliableInput, PositionMismatch, ApplyFailed, GameFinished, UnexpectedMove, Settling, Incomplete, VerifyCapture, UnexpectedPromotion
};

struct ConfirmationResult {
  ConfirmationStatus status = ConfirmationStatus::UnreliableInput;
  // Ready carries a legal candidate. Accepted carries the move applied.
  Move move{};
};

class GameController {
 public:
  GameController() = default;
  explicit GameController(const ChessAdapter& initial);

  void reset();
  void observe(Occupancy occupancy, std::uint32_t timestampMs, Occupancy briefLandings = 0);
  void markInputInterrupted();
  void resumeObservation(Occupancy occupancy, std::uint32_t now);
  Occupancy captureTargets() const { return captureTargets_; }
  void clearAttempt();
  ConfirmationResult review(const Move* expected, bool requested, bool machinePromotion = false);
  ConfirmationResult accept(const Move& candidate);
  ConfirmationResult confirm(const Move* expected = nullptr);
  bool selectPromotion(Promotion selection);
  bool resign(Color player);
  bool finish();

  GameState state() const;
  Promotion selectedPromotion() const;
  GameEnd ending() const;
  const ChessAdapter& position() const;
  AttemptSnapshot attempt() const;
  const PositionStatus& positionStatus() const { return positionStatus_; }

 private:
  void leaveInteraction(GameState state, std::size_t evidenceFrom);
  void checkAutomaticEnd();
  void end(EndReason reason, GameResult result);

  ChessAdapter position_;
  PositionStatus positionStatus_{};
  MoveTracker tracker_;
  GameState state_ = GameState::AwaitingPosition;
  Promotion selection_ = Promotion::None;
  GameEnd ending_{};
  std::size_t evidenceFrom_ = 0;
  Occupancy captureTargets_ = 0;
  Square promotionSquare_ = kInvalidSquare;
};

}  // namespace chessboard
