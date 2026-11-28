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
  haveRaw_ = haveStable_ = saved_ = false;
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

void BoardApp::inputLost() {
  if (game_.state() != GameState::AwaitingPosition && game_.state() != GameState::Finished)
    issue_ = ConfirmationStatus::UnreliableInput;
  game_.markInputInterrupted();
  haveRaw_ = haveStable_ = requalifying_ = false;
}

void BoardApp::sample(Occupancy raw, std::uint32_t now) {
  if (haveRaw_ && now - lastSample_ > board::MAX_SAMPLE_GAP_MS) {
    haveRaw_ = haveStable_ = false;
    requalifying_ = true;
  }
  lastSample_ = now;
  if (!haveRaw_) {
    raw_ = filtered_ = raw;
    changed_.fill(now);
    filteredSince_.fill(now);
    positionSince_ = now;
    haveRaw_ = true;
    return;
  }
  const auto officialMask = game_.position().occupancy();
  const auto previous = filtered_;
  bool originsReady = true;
  allDebounced_ = true;
  for (Square i = 0; i < 64; ++i) {
    const Occupancy bit = Occupancy{1} << i;
    if ((raw ^ raw_) & bit) changed_[i] = now;
    if (now - changed_[i] >= board::REED_DEBOUNCE_MS)
      filtered_ = (filtered_ & ~bit) | (raw & bit);
    else allDebounced_ = false;
    if ((filtered_ ^ previous) & bit) filteredSince_[i] = now;
    if ((officialMask & ~filtered_ & bit) && now - filteredSince_[i] < board::ORIGIN_VACANT_MS) {
      const bool white = game_.position().pieceAt(i) <= Piece::WhiteKing;
      if (white == (game_.position().sideToMove() == Color::White)) originsReady = false;
    }
  }
  if (filtered_ != previous) {
    positionSince_ = now;
    if (game_.state() != GameState::AwaitingPosition) issue_ = ConfirmationStatus::NoMove;
  }
  // Qualify in parallel on every scan, including before the player presses Enter.
  gestureReady_ = originsReady && now - positionSince_ >= board::POSITION_STABLE_MS;
  raw_ = raw;
  if (!haveStable_ && !allDebounced_) return;
  haveStable_ = true;
  const bool official = filtered_ == officialMask;
  // A partially debounced frame cannot release the restoration gate.
  if (game_.state() == GameState::AwaitingPosition && official && !settled(now)) return;
  if (requalifying_) {
    game_.resumeObservation(filtered_, now);
    requalifying_ = false;
  } else game_.observe(filtered_, now);
  if (official && game_.state() == GameState::Tracking && settled(now)) {
    game_.clearAttempt();
    issue_ = ConfirmationStatus::NoMove;
  }
}

bool BoardApp::settled(std::uint32_t now) const {
  return haveStable_ && allDebounced_ && gestureReady_ && now - lastSample_ <= board::MAX_SAMPLE_GAP_MS;
}

ConfirmationStatus BoardApp::confirm(std::uint32_t now) {
  if (fault_ != RecordStatus::Ok) return ConfirmationStatus::ApplyFailed;
  if (game_.state() == GameState::Finished) return ConfirmationStatus::GameFinished;
  if (!settled(now))
    return haveRaw_ ? ConfirmationStatus::Settling : ConfirmationStatus::UnreliableInput;
  // Publish only after both position and PGN accept; preserve repetition history.
  GameController next = game_;
  const auto* expected = suggestion_.from == kInvalidSquare ? nullptr : &suggestion_;
  const auto confirmation = next.confirm(expected, computerMode_);
  const auto result = confirmation.status;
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
  return fault_ == RecordStatus::Ok && game_.selectPromotion(piece);
}

bool BoardApp::finish(bool resignation, Color player) {
  if (fault_ != RecordStatus::Ok) return false;
  GameController next = game_;
  if (!(resignation ? next.resign(player) : next.finish())) return false;
  const auto result = record_.finish(next.position(), next.ending());
  if (result != RecordStatus::Ok) { fault_ = result; return false; }
  game_ = std::move(next);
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
    out.green = saved_;
    out.blue = !saved_;
  } else if (state == GameState::AwaitingPromotion || state == GameState::AwaitingCapture ||
             incomplete() || !settled(now)) out.blue = true;
  else out.green = true;
  return out;
}

} // namespace principal
