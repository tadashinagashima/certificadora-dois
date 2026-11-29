#include "GameAudio.h"
#include "ArcadeDisplay.h"

namespace principal {

board::Cue GameAudio::update(const BoardApp& app, std::uint32_t now) {
  using namespace chessboard;
  using namespace arcade;
  using board::Cue;
  Cue cue = Cue::None;
  const auto& move = app.lastMove();
  const bool finished = app.record().finished();
  if (move.from != kInvalidSquare && moveAt_ != app.lastMoveAt()) {
    moveAt_ = app.lastMoveAt();
    beat_ = Beat::Impact;
    cue = Cue::Move;
  } else if (finished && !finished_) {
    cue = Cue::Finish;  // Manual ending, outside a move replay.
    beat_ = Beat::Done;
  }
  finished_ = finished;
  if (move.from == kInvalidSquare) {
    moveAt_ = 0;
    beat_ = Beat::Done;
  } else if (beat_ != Beat::Done && app.readingAvailable() &&
             app.sensorOccupancy() != app.game().position().occupancy()) {
    beat_ = Beat::Done;
  }

  const auto issue = app.issue();
  if (issue != previous_) {
    if (issue == ConfirmationStatus::NoLegalMatch || issue == ConfirmationStatus::UnexpectedMove ||
        issue == ConfirmationStatus::UnreliableInput)
      cue = Cue::Correct;
    if (issue == ConfirmationStatus::VerifyCapture || issue == ConfirmationStatus::PromotionRequired ||
        issue == ConfirmationStatus::UnexpectedPromotion || issue == ConfirmationStatus::Incomplete)
      cue = Cue::Prompt;
    previous_ = issue;
  }

  const auto age = now - moveAt_;
  const bool promotion = move.promotion != Promotion::None;
  const bool check = app.game().positionStatus().inCheck;
  if (beat_ == Beat::Impact) {
    const bool castle = isCastling(app.game().position().pieceAt(move.to), move);
    const auto impact = promotion ? portalMs : castle ? rookMs : app.lastEnPassant() ? passMs : impactMs;
    if (age >= impact) {
      if (promotion) cue = Cue::Promote;
      else if (castle) cue = Cue::Castle;
      else if (app.lastEnPassant()) cue = Cue::EnPassant;
      else if (app.lastVictim() != Piece::Empty) cue = Cue::Capture;
      beat_ = promotion && app.lastVictim() != Piece::Empty ? Beat::PromotionHit : Beat::Threat;
    }
  }
  if (beat_ == Beat::PromotionHit && age >= promotionHitMs) {
    cue = Cue::Capture;
    beat_ = Beat::Threat;
  }
  if (beat_ == Beat::Threat && age >= replayMs(check)) {
    if (check) cue = Cue::Check;
    beat_ = finished ? Beat::Ending : Beat::Done;
  }
  if (beat_ == Beat::Ending) {
    const bool mate = app.game().ending().reason == EndReason::Checkmate;
    const auto delay = mate ? crownMs : check ? threatMs(false) : 0;
    if (age >= replayMs(check) + delay) {
      cue = mate ? Cue::Mate : app.lessonComplete() ? Cue::Lesson : Cue::Finish;
      beat_ = Beat::Done;
    }
  }
  return cue;
}

} // namespace principal
