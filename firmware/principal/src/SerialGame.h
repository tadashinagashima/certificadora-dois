#pragma once

#include "BoardApp.h"
#include <array>
#include <string>

namespace principal {

constexpr char protocolVersion[] = "6";

// Console adapter; simulated inputs are explicitly disabled on the physical board.
class SerialGame {
 public:
#ifdef ARDUINO
  SerialGame(std::uint64_t bootId, std::uint64_t startMs)
      : now_(startMs), sessionStartedAt_(startMs), bootId_(bootId) {}
#else
  SerialGame(bool simulation, std::uint64_t bootId) : simulated_(simulation), bootId_(bootId) {}
#endif
  std::string command(const std::string& line, std::uint64_t now);
  BoardApp& app() { return app_; }

 private:
  std::string dispatch(const std::string& line, const std::string& startDate = {});
  std::string sessionId() const;
  std::string start(const std::string& scenario, const Tutorial* lesson, const std::string& startDate);
  std::string confirm();
  std::string end(bool resignation, chessboard::Color player);
  std::string status() const;
  std::string fault(chessboard::RecordStatus error);
  struct SimulatedInput {
    std::uint64_t sampledAt = 0;
    chessboard::Occupancy raw = 0;
    bool available = false;
  };
  void advance(SimulatedInput& input, std::uint32_t duration);
  BoardApp app_;
#ifdef ARDUINO
  static constexpr SimulatedInput* simulation() { return nullptr; }
#else
  const bool simulated_;
  SimulatedInput input_;
  SimulatedInput* simulation() { return simulated_ ? &input_ : nullptr; }
#endif
  // BoardApp uses wrap-safe 32-bit sensor timestamps. Session age spans wraps.
  std::uint32_t boardMillis() const { return static_cast<std::uint32_t>(now_); }
  std::uint64_t now_ = 0, sessionStartedAt_ = 0;
  std::uint64_t bootId_;
  std::uint32_t session_ = 1;
};

// A bad/oversize line is discarded through LF; never execute a valid suffix.
class LineReceiver {
 public:
  static constexpr std::size_t capacity = 96;
  enum class Result { Pending, Line, Invalid };
  Result push(char ch);
  const char* line() const { return data_.data(); }
  bool pending() const { return size_ != 0 || invalid_ || cr_; }
  void discard() { size_ = 0; invalid_ = true; }

 private:
  std::array<char, capacity + 1> data_{};
  std::size_t size_ = 0;
  bool invalid_ = false;
  bool cr_ = false;
};

}  // namespace principal
