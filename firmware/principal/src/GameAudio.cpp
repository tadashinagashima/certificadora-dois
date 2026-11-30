#include "GameAudio.h"
#include "ArcadeDisplay.h"
#include "../../SamplePlayer.h"

namespace principal {

board::Cue GameAudio::update(const BoardApp& app, std::uint32_t now) {
  using namespace chessboard;
  using namespace arcade;
  using board::Cue;
  const auto state = app.game().state();
  const bool entered = state != previousState_;
  previousState_ = state;
  const bool rejected = app.rejections() && app.rejections() != previousRejections_;
  previousRejections_ = app.rejections();
  const bool unreliable = app.issue() == ConfirmationStatus::UnreliableInput;
  const bool lostInput = unreliable && !unreliable_;
  unreliable_ = unreliable;
  const bool finished = app.record().finished();
  const bool justFinished = finished && !finished_;
  finished_ = finished;

  if (!app.replayActive()) {
    durationMs_ = 0;
    beat_ = Beat::Done;
    if (justFinished) return Cue::Finish;
    if (rejected || lostInput) return Cue::Correct;
    if (entered && (state == GameState::AwaitingCapture ||
                    (state == GameState::AwaitingPromotion && app.game().selectedPromotion() == Promotion::None)))
      return Cue::Prompt;
    return Cue::None;
  }

  Cue cue = Cue::None;
  if (!durationMs_ || moveAt_ != app.lastMoveAt()) {
    moveAt_ = app.lastMoveAt();
    beat_ = Beat::Impact;
    cue = Cue::Move;
  } else if (now - soundedAt_ >= durationMs_ && beat_ != Beat::Done) {
    const auto age = now - moveAt_;
    const auto& move = app.lastMove();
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
    if (cue == Cue::None && beat_ == Beat::PromotionHit && age >= promotionHitMs) {
      cue = Cue::Capture;
      beat_ = Beat::Threat;
    }
    if (cue == Cue::None && beat_ == Beat::Threat && age >= replayMs(check)) {
      if (check) cue = Cue::Check;
      beat_ = finished ? Beat::Ending : Beat::Done;
    }
    if (cue == Cue::None && beat_ == Beat::Ending) {
      const bool mate = app.game().ending().reason == EndReason::Checkmate;
      const auto delay = mate ? crownMs : check ? threatMs(false) : 0;
      if (age >= replayMs(check) + delay) {
        cue = mate ? Cue::Mate : app.lessonComplete() ? Cue::Lesson : Cue::Finish;
        beat_ = Beat::Done;
      }
    }
  }
  if (cue != Cue::None) {
    soundedAt_ = now;
    constexpr unsigned samplesPerMs = board::SamplePlayer::sampleRate / 1000;
    durationMs_ = (board::recording(cue).length + samplesPerMs - 1) / samplesPerMs;
  }
  return cue;
}

} // namespace principal
