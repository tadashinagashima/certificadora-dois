#include "BoardApp.h"
#include <utility>

namespace principal {
using namespace chessboard;

BoardApp::BoardApp() { start(); }

bool BoardApp::start(const ChessAdapter& initial, const Tutorial* lesson) {
  GameController next(initial);
  GameRecord nextRecord;
  GameMetadata metadata;
  if (lesson) metadata.event = std::string("Tutorial - ") + lesson->title;
  auto result = nextRecord.begin(next.position(), metadata);
  if (result == RecordStatus::Ok && next.state() == GameState::Finished)
    result = nextRecord.finish(next.position(), next.ending());
  if (result != RecordStatus::Ok) { fault_ = result; return false; }
  game_ = std::move(next);
  record_ = std::move(nextRecord);
  fault_ = RecordStatus::Ok;
  pending_ = changed_ = haveRaw_ = haveStable_ = saved_ = false;
  lesson_ = lesson;
  if (lesson_) computerMode_ = false;
  issue_ = ConfirmationStatus::NoMove;
  lastEnPassant_ = requalifying_ = false;
  lastMoveAt_ = 0;
  lastMove_ = {};
  updateSuggestion();
  return true;
}

void BoardApp::setComputerMode(bool enabled) {
  if (computerMode_ != enabled) {
    pending_ = false;
    changed_ = true;
  }
  computerMode_ = enabled;
  updateSuggestion();
}

const LessonStep* BoardApp::step() const {
  if (!lesson_ || record_.finished() || record_.plyCount() >= lesson_->count) return nullptr;
  return &lesson_->steps[record_.plyCount()];
}

void BoardApp::updateSuggestion() {
  if (const auto* instruction = step()) {
    suggestion_ = instruction->move;
    return;
  }
  suggestion_ = computerMode_ && !record_.finished() && game_.position().sideToMove() == Color::Black
      ? game_.position().computerMove() : Move{};
}

std::string BoardApp::suggestedCoordinates() const {
  if (suggestion_.from == kInvalidSquare) return {};
  std::string text{board::squareFile(suggestion_.from), board::squareRank(suggestion_.from), '>',
                   board::squareFile(suggestion_.to), board::squareRank(suggestion_.to)};
  if (suggestion_.promotion != Promotion::None) {
    text += '=';
    text += " QRBN"[static_cast<unsigned>(suggestion_.promotion)];
  }
  return text;
}

void BoardApp::restartSampling() {
  haveRaw_ = haveStable_ = false;
  changed_ = requalifying_ = true;
}

void BoardApp::inputLost() {
  if (game_.state() != GameState::AwaitingPosition && game_.state() != GameState::Finished)
    issue_ = ConfirmationStatus::UnreliableInput;
  pending_ = false;
  game_.markInputInterrupted();
  haveRaw_ = haveStable_ = requalifying_ = false;
}

void BoardApp::sample(Occupancy raw, std::uint32_t now) {
  if (haveRaw_ && now - lastSample_ > board::MAX_SAMPLE_GAP_MS) restartSampling();
  lastSample_ = now;
  if (!haveRaw_) {
    raw_ = raw;
    if (!requalifying_) filtered_ = raw;
    positionSince_ = now;
    haveRaw_ = true;
    return;
  }
  const auto officialMask = game_.position().occupancy();
  const auto previous = filtered_;
  // Bits seen identically on two consecutive complete scans qualify independently.
  filtered_ ^= (filtered_ ^ raw) & ~(raw_ ^ raw);
  const Occupancy brief = officialMask & previous & filtered_ & ~raw_ & raw;
  raw_ = raw;
  if (filtered_ != previous) {
    positionSince_ = now;
    changed_ = true;
    if (game_.state() != GameState::AwaitingPosition) issue_ = ConfirmationStatus::NoMove;
  }
  if (!haveStable_ && raw != filtered_) return;
  haveStable_ = true;
  const bool official = filtered_ == officialMask;
  // A partially debounced frame cannot release the restoration gate.
  if (game_.state() == GameState::AwaitingPosition && official && !settled(now)) return;
  const auto oldState = game_.state();
  const auto captureOrigin = officialMask & ~previous & ~game_.captureTargets();
  if (requalifying_) {
    // Keep Enter across a recovered scan, but do not carry an inferred
    // capture or a promotion choice across a gap in the evidence.
    if (pending_) {
      const auto restored = officialMask & ~game_.attempt().currentOccupancy & filtered_;
      const bool white = game_.position().sideToMove() == Color::White;
      for (Square sq = 0; restored && sq < 64; ++sq) {
        if ((restored & (Occupancy{1} << sq)) &&
            (game_.position().pieceAt(sq) <= Piece::WhiteKing) == white) {
          pending_ = false;
          break;
        }
      }
    }
    game_.resumeObservation(filtered_, now);
    requalifying_ = false;
  } else game_.observe(filtered_, now, brief);
  if ((oldState == GameState::AwaitingPromotion && game_.state() == GameState::Tracking) ||
      (oldState == GameState::AwaitingCapture && (captureOrigin & filtered_)))
    pending_ = false;
  if (official && previous != filtered_ && game_.state() == GameState::Tracking) {
    game_.clearAttempt();
    pending_ = false;
  }
  if (!settled(now) || game_.state() == GameState::Finished || game_.state() == GameState::AwaitingPosition) return;
  if (official) {
    game_.clearAttempt();
    pending_ = changed_ = false;
    issue_ = ConfirmationStatus::NoMove;
  } else if (changed_) {
    changed_ = false;
    if (pending_) evaluate(now);
    else if (game_.state() == GameState::Tracking) {
      // A pawn must have left the penultimate rank. All other moves wait for Enter.
      const bool white = game_.position().sideToMove() == Color::White;
      const Square rank = white ? 48 : 8;
      for (Square sq = rank; sq < rank + 8; ++sq) {
        if ((officialMask & ~filtered_ & (Occupancy{1} << sq)) &&
            game_.position().pieceAt(sq) == (white ? Piece::WhitePawn : Piece::BlackPawn)) {
          evaluate(now, true);
          break;
        }
      }
    }
  }
}

bool BoardApp::settled(std::uint32_t now) const {
  return haveStable_ && raw_ == filtered_ && now - positionSince_ >= board::POSITION_STABLE_MS &&
         now - lastSample_ <= board::MAX_SAMPLE_GAP_MS;
}

ConfirmationStatus BoardApp::confirm(std::uint32_t now) {
  if (fault_ != RecordStatus::Ok) return ConfirmationStatus::ApplyFailed;
  if (game_.state() == GameState::Finished) return ConfirmationStatus::GameFinished;
  if (!settled(now)) {
    pending_ = changed_ = haveRaw_ && game_.state() != GameState::AwaitingPosition;
    const auto status = haveRaw_ ? ConfirmationStatus::Settling : ConfirmationStatus::UnreliableInput;
    if (game_.state() == GameState::Tracking) issue_ = status;
    return status;
  }
  return evaluate(now);
}

ConfirmationStatus BoardApp::evaluate(std::uint32_t now, bool promotionOnly) {
  // Publish only after both position and PGN accept; preserve repetition history.
  GameController next = game_;
  const auto* expected = suggestion_.from == kInvalidSquare ? nullptr : &suggestion_;
  const auto confirmation = next.confirm(expected, promotionOnly);
  const auto result = confirmation.status;
  if (promotionOnly && result == ConfirmationStatus::NoMove) return result;
  pending_ = result == ConfirmationStatus::VerifyCapture || result == ConfirmationStatus::Incomplete;
  if (result == ConfirmationStatus::Accepted) {
    if (lesson_ && record_.plyCount() + 1 == lesson_->count && next.state() != GameState::Finished)
      next.finish();
    const auto recorded = record_.record(game_.position(), confirmation, next.position(), next.ending());
    if (recorded != RecordStatus::Ok) {
      fault_ = recorded;
      return ConfirmationStatus::ApplyFailed;
    }
    lastMove_ = confirmation.move;
    lastMoveAt_ = now;
    const Move& move = confirmation.move;
    const auto piece = game_.position().pieceAt(move.from);
    lastEnPassant_ = (piece == Piece::WhitePawn || piece == Piece::BlackPawn) &&
        move.from % 8 != move.to % 8 && game_.position().pieceAt(move.to) == Piece::Empty;
    lastVictim_ = lastEnPassant_ ? game_.position().pieceAt((move.from & 56) | (move.to & 7))
                                 : game_.position().pieceAt(move.to);
  }
  game_ = std::move(next);
  if (result == ConfirmationStatus::Accepted) updateSuggestion();
  if (game_.state() != GameState::AwaitingPosition || issue_ == ConfirmationStatus::NoMove)
    issue_ = result;
  return result;
}

bool BoardApp::promote(Promotion piece) {
  if (fault_ != RecordStatus::Ok) return false;
  if (game_.state() == GameState::AwaitingPromotion && suggestion_.promotion != Promotion::None &&
      suggestion_.promotion != piece) {
    issue_ = ConfirmationStatus::UnexpectedPromotion;
    return false;
  }
  if (!game_.selectPromotion(piece)) return false;
  changed_ = pending_ = true;
  return true;
}

bool BoardApp::finish(bool resignation, Color player) {
  if (fault_ != RecordStatus::Ok && fault_ != RecordStatus::CapacityExceeded) return false;
  GameController next = game_;
  if (!(resignation ? next.resign(player) : next.finish())) return false;
  const auto result = record_.finish(next.position(), next.ending());
  if (result != RecordStatus::Ok) { fault_ = result; return false; }
  game_ = std::move(next);
  fault_ = RecordStatus::Ok;
  pending_ = false;
  suggestion_ = {};
  issue_ = ConfirmationStatus::NoMove;
  return true;
}

Indicators BoardApp::indicators(std::uint32_t now) const {
  Indicators out;
  const auto state = game_.state();
  if (fault_ != RecordStatus::Ok || state == GameState::AwaitingPosition ||
      issue_ == ConfirmationStatus::NoLegalMatch || issue_ == ConfirmationStatus::UnexpectedMove)
    out.red = true;
  else if (state == GameState::Finished) {
    out.green = !savePending();
    out.yellow = savePending();
  } else if (state == GameState::AwaitingPromotion || state == GameState::AwaitingCapture ||
             incomplete() || !settled(now)) out.yellow = true;
  else out.green = true;
  return out;
}

} // namespace principal
