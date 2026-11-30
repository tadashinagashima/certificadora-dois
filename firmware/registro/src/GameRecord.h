#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include "GameController.h"

namespace chessboard {

constexpr std::size_t kMovetextCapacity = 8192;
constexpr std::size_t kMetadataValueCapacity = 128;

enum class RecordStatus {
  Ok, Ignored, NotStarted, AlreadyFinished, InvalidMetadata,
  InvalidContext, InvalidMove, CapacityExceeded, InvalidResult
};

struct GameMetadata {
  std::string event = "Partida local";
  std::string site = "UTFPR-CP";
  std::string date = "????.??.??";
  std::string round = "?";
  std::string white = "?";
  std::string black = "?";
};

bool validStartDate(const std::string& date);

class GameRecord {
 public:
  RecordStatus begin(const ChessAdapter& initial,
                     const GameMetadata& metadata = GameMetadata{});
  RecordStatus record(const ChessAdapter& before, const ConfirmationResult& confirmation,
                      const ChessAdapter& after, GameEnd ending = {});
  RecordStatus finish(const ChessAdapter& official, GameEnd ending);

  bool started() const;
  bool finished() const;
  std::size_t plyCount() const;
  const std::string& lastSan() const { return lastSan_; }
  const std::string& playerName(Color side) const { return side == Color::White ? metadata_.white : metadata_.black; }
  bool setPlayerName(Color side, const std::string& name);
  bool needsStartDate() const { return !finished() && metadata_.date == "????.??.??"; }
  bool setStartDate(const std::string& date);
  void setComputerOpponent(bool enabled) { if (!finished()) computerOpponent_ = enabled; }
  std::string pgn() const;

 private:
  GameMetadata metadata_{};
  std::string initialFen_;
  std::string expectedFen_;
  std::string movetext_;
  std::string lastSan_;
  std::size_t plyCount_ = 0;
  GameEnd ending_{};
  bool customStart_ = false;
  bool computerOpponent_ = false;
  bool humanPlayedBlack_ = false, computerPlayedBlack_ = false;
};

}  // namespace chessboard
