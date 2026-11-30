#pragma once

#include <GameRecord.h>
#include "Tutorial.h"
#include "../../board_config.h"

namespace principal {

using board::Indicators;

// Shared by ESP32 and the simulator. One owner, no calls from interrupts.
class BoardApp {
 public:
  BoardApp();
  bool start(const chessboard::ChessAdapter& initial = chessboard::ChessAdapter{},
             const Tutorial* lesson = nullptr, const std::string& startDate = {});
  void sample(chessboard::Occupancy raw, std::uint32_t now);
  void restartSampling();
  void inputLost();
  chessboard::ConfirmationStatus confirm(std::uint32_t now);
  bool promote(chessboard::Promotion piece, std::uint32_t now);
  bool finish(bool resignation = false, chessboard::Color player = chessboard::Color::White);
  void toggleComputerMode();
  bool computerMode() const { return computerMode_; }
  bool machineTurn() const { return computerMode_ && suggestion_.from != chessboard::kInvalidSquare; }
  bool setStartDate(const std::string& date) { return record_.setStartDate(date); }
  bool setPlayerName(chessboard::Color side, const std::string& name) {
    return record_.setPlayerName(side, name);
  }
  const chessboard::Move& suggestedMove() const { return suggestion_; }
  std::string suggestedCoordinates() const;
  bool confirming() const { return intent_ != 0; }
  bool savePending() const { return !lesson_ && record_.finished() && !saved_; }
  bool saved() const { return saved_; }
  void acknowledgeSave() { saved_ = record_.finished(); }
  chessboard::ConfirmationStatus issue() const { return issue_; }
  const Tutorial* tutorial() const { return lesson_; }
  const LessonStep* step() const;
  std::uint32_t lastMoveAt() const { return lastMoveAt_; }
  bool replayActive() const { return replay_; }
  bool needsCorrection() const;
  unsigned rejections() const { return rejections_; }
  chessboard::Piece lastVictim() const { return lastVictim_; }
  const chessboard::Move& lastMove() const { return lastMove_; }
  bool lastEnPassant() const { return lastEnPassant_; }
  bool lessonComplete() const { return lesson_ && record_.plyCount() == lesson_->count; }
  bool readingAvailable() const { return haveStable_; }
  chessboard::Occupancy sensorOccupancy() const { return filtered_; }
  Indicators indicators(std::uint32_t now) const;
  bool settled(std::uint32_t now) const;

  const chessboard::GameController& game() const { return game_; }
  const chessboard::GameRecord& record() const { return record_; }
  chessboard::RecordStatus fault() const { return fault_; }

 private:
  chessboard::ConfirmationStatus evaluate(std::uint32_t now);
  void updateSuggestion();
  void cancelOpenReplay();
  bool computerMode_ = false;
  chessboard::Move suggestion_{};
  chessboard::GameController game_;
  chessboard::GameRecord record_;
  chessboard::RecordStatus fault_ = chessboard::RecordStatus::Ok;
  chessboard::Occupancy raw_ = 0, filtered_ = 0;
  bool haveRaw_ = false, haveStable_ = false;
  std::uint32_t lastSample_ = 0, positionSince_ = 0, lastMoveAt_ = 0;
  chessboard::Move lastMove_{};
  chessboard::Piece lastVictim_ = chessboard::Piece::Empty;
  // Squares differing from the official board when this gesture was confirmed.
  chessboard::Occupancy intent_ = 0;
  bool changed_ = false, requalifying_ = false;
  const Tutorial* lesson_ = nullptr;
  chessboard::ConfirmationStatus issue_ = chessboard::ConfirmationStatus::NoMove;
  unsigned rejections_ = 0;  // Rejected confirmations in the current gesture.
  bool replay_ = false;
  bool lastEnPassant_ = false;
  bool saved_ = false;
};

} // namespace principal
