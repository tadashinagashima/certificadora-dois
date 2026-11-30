#include "BoardApp.h"
#include "PromotionText.h"
#include <utility>

namespace principal {
using namespace chessboard;

namespace {
bool rejectedMove(ConfirmationStatus status) {
  using C = ConfirmationStatus;
  return status == C::NoLegalMatch || status == C::UnexpectedMove || status == C::Ambiguous;
}
} // namespace

BoardApp::BoardApp() { start(); }

bool BoardApp::needsCorrection() const {
  return rejectedMove(issue_);
}

void BoardApp::cancelOpenReplay() {
  if (!record_.finished()) replay_ = false;
}

bool BoardApp::start(const ChessAdapter& initial, const Tutorial* lesson, const std::string& startDate) {
  GameController next(initial);
  GameRecord nextRecord;
  GameMetadata metadata;
  if (!startDate.empty()) metadata.date = startDate;
  if (lesson) metadata.event = std::string("Tutorial - ") + lesson->title;
  auto result = nextRecord.begin(next.position(), metadata);
  nextRecord.setComputerOpponent(!lesson && computerMode_);
  if (result == RecordStatus::Ok && next.state() == GameState::Finished)
    result = nextRecord.finish(next.position(), next.ending());
  if (result != RecordStatus::Ok) { fault_ = result; return false; }
  game_ = std::move(next);
  record_ = std::move(nextRecord);
  fault_ = RecordStatus::Ok;
  intent_ = 0;
  changed_ = haveRaw_ = haveStable_ = saved_ = false;
  lesson_ = lesson;
  if (lesson_) computerMode_ = false;
  issue_ = ConfirmationStatus::NoMove;
  lastEnPassant_ = requalifying_ = false;
  replay_ = false;
  rejections_ = 0;
  lastMoveAt_ = 0;
  lastMove_ = {};
  lastVictim_ = Piece::Empty;
  updateSuggestion();
  return true;
}

void BoardApp::toggleComputerMode() {
  computerMode_ = !computerMode_;
  record_.setComputerOpponent(computerMode_);
  intent_ = 0;
  rejections_ = 0;
  changed_ = true;
  if (haveStable_ && game_.state() != GameState::AwaitingPosition) game_.resumeObservation(filtered_);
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
    text += promotionLabel(suggestion_.promotion).key;
  }
  return text;
}

void BoardApp::restartSampling() {
  cancelOpenReplay();
  haveRaw_ = haveStable_ = false;
  changed_ = requalifying_ = true;
  intent_ = 0;
}

void BoardApp::inputLost() {
  cancelOpenReplay();
  if (game_.state() != GameState::AwaitingPosition && game_.state() != GameState::Finished)
    issue_ = ConfirmationStatus::UnreliableInput;
  intent_ = 0;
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
  const bool transition = filtered_ != previous;
  if (transition) {
    positionSince_ = now;
    cancelOpenReplay();
  }
  if (!haveStable_ && raw != filtered_) return;
  haveStable_ = true;
  const bool official = filtered_ == officialMask;
  const bool stable = settled(now);
  if (game_.state() == GameState::AwaitingPosition && official && !stable) return;

  const auto oldState = game_.state();
  const bool recovered = requalifying_;
  if (recovered) {
    game_.resumeObservation(filtered_);
    requalifying_ = false;
  } else game_.observe(filtered_, brief);
  if (game_.state() == GameState::Finished || game_.state() == GameState::AwaitingPosition) return;
  if (official) {
    rejections_ = 0;
    if (transition || recovered) game_.clearAttempt();
    if (raw == filtered_ || transition) intent_ = 0;
    issue_ = ConfirmationStatus::NoMove;
    changed_ = false;
    return;
  }
  // A returned friendly piece ends its gesture, even when another source
  // opens in the same qualified scan. A capture victim can return on landing.
  if (confirming() && transition) {
    const auto restored = officialMask & filtered_ & (~previous | intent_);
    const bool white = game_.position().sideToMove() == Color::White;
    for (Square sq = 0; restored && sq < 64; ++sq) {
      if ((restored & (Occupancy{1} << sq)) &&
          (game_.position().pieceAt(sq) <= Piece::WhiteKing) == white) {
        intent_ = 0;
        break;
      }
    }
    if (oldState == GameState::AwaitingPromotion && game_.state() != oldState) intent_ = 0;
  }
  if (transition || brief || recovered || (changed_ && stable)) {
    changed_ = !stable;
    evaluate(now);
  }
}

bool BoardApp::settled(std::uint32_t now) const {
  return haveStable_ && raw_ == filtered_ && now - positionSince_ >= board::POSITION_STABLE_MS &&
         now - lastSample_ <= board::MAX_SAMPLE_GAP_MS;
}

ConfirmationStatus BoardApp::confirm(std::uint32_t now) {
  if (fault_ != RecordStatus::Ok) return ConfirmationStatus::ApplyFailed;
  if (game_.state() == GameState::Finished) return ConfirmationStatus::GameFinished;
  if (requalifying_) return ConfirmationStatus::UnreliableInput;
  const auto official = game_.position().occupancy();
  if (haveRaw_ && game_.state() != GameState::AwaitingPosition && !intent_)
    intent_ = official ^ (filtered_ != official ? filtered_ : raw_);
  if (!settled(now)) {
    changed_ = true;
    return haveRaw_ ? ConfirmationStatus::Settling : ConfirmationStatus::UnreliableInput;
  }
  return evaluate(now);
}

ConfirmationStatus BoardApp::evaluate(std::uint32_t now) {
  using C = ConfirmationStatus;
  if (fault_ != RecordStatus::Ok) return C::ApplyFailed;
  GameController next = game_;
  const auto* expected = suggestion_.from == kInvalidSquare ? nullptr : &suggestion_;
  const auto official = game_.position().occupancy();
  const bool automatic = machineTurn();
  const bool stable = settled(now);
  // A lift alone can match the final occupancy of a capture. Keep collecting
  // evidence until review identifies the landing or the player asks for help.
  const bool submit = stable && (confirming() || (automatic && (filtered_ & ~official)));
  auto confirmation = next.review(expected, submit, automatic);
  if (confirming()) {
    // A victim can be replaced as the mover lifts in the very same frame.
    // Once their footprints are disjoint, only an identified move links them.
    const bool continuous = confirmation.status == C::Ready ?
        compatibleGesture(confirmation.move, official, official ^ intent_, filtered_) :
        ((filtered_ ^ official) & intent_) != 0;
    if (!continuous) intent_ = 0;
  }
  if (stable && (confirming() || automatic) && confirmation.status == C::Ready)
    confirmation = next.accept(confirmation.move);
  const auto result = confirmation.status;
  const bool wrongMachineMove = automatic && (submit || result == C::UnexpectedMove);
  if (stable && rejectedMove(result) && (confirming() || (wrongMachineMove && result != issue_)))
    ++rejections_;
  if (result == C::UnreliableInput || (submit && result != C::Incomplete && result != C::VerifyCapture))
    intent_ = 0;
  if (game_.state() != GameState::AwaitingCapture && next.state() == GameState::AwaitingCapture &&
      result == C::VerifyCapture && !intent_)
    intent_ = filtered_ ^ official;
  if (result == ConfirmationStatus::Accepted) {
    if (lesson_ && record_.plyCount() + 1 == lesson_->count && next.state() != GameState::Finished)
      next.finish();
    const auto recorded = record_.record(game_.position(), confirmation, next.position(), next.ending());
    if (recorded != RecordStatus::Ok) {
      fault_ = recorded;
      return ConfirmationStatus::ApplyFailed;
    }
    rejections_ = 0;
    replay_ = true;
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
    issue_ = !stable && game_.state() == GameState::Tracking ?
        (confirming() ? C::Settling : C::NoMove) : result;
  // A preview may be consistent with a capture while the mover is still in hand.
  if (game_.state() == GameState::Tracking &&
      (issue_ == C::VerifyCapture || (rejectedMove(issue_) && !rejections_)))
    issue_ = C::Incomplete;
  return result;
}

bool BoardApp::promote(Promotion piece, std::uint32_t now) {
  if (!haveStable_ || now - lastSample_ > board::MAX_SAMPLE_GAP_MS || fault_ != RecordStatus::Ok) return false;
  if (machineTurn()) return false;
  if (game_.state() == GameState::AwaitingPromotion && suggestion_.promotion != Promotion::None &&
      suggestion_.promotion != piece) {
    ++rejections_;
    issue_ = ConfirmationStatus::UnexpectedPromotion;
    return false;
  }
  if (!game_.selectPromotion(piece)) return false;
  // The replacement can be in the player's hand when the key arrives.
  intent_ = filtered_ ^ game_.position().occupancy();
  changed_ = true;
  if (settled(now)) evaluate(now);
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
  intent_ = 0;
  replay_ = false;
  suggestion_ = {};
  issue_ = ConfirmationStatus::NoMove;
  return true;
}

Indicators BoardApp::indicators(std::uint32_t now) const {
  Indicators out;
  const auto state = game_.state();
  if (fault_ != RecordStatus::Ok || state == GameState::AwaitingPosition ||
      issue_ == ConfirmationStatus::UnreliableInput || needsCorrection())
    out.red = true;
  else if (state == GameState::Finished) {
    out.green = !savePending();
    out.yellow = savePending();
  } else if (state == GameState::AwaitingPromotion || state == GameState::AwaitingCapture ||
             issue_ == ConfirmationStatus::Incomplete || !settled(now)) out.yellow = true;
  else out.green = true;
  return out;
}

} // namespace principal
