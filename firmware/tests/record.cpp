#include <stdexcept>

#include "GameRecord.h"

using namespace chessboard;
#define CHECK(expr)                               \
  do {                                            \
    if (!(expr)) throw std::runtime_error(#expr); \
  } while (false)

int main() {
  ChessAdapter initial, after, wrong;
  Move e4{12, 28}, d4{11, 27};
  CHECK(after.apply(e4) && wrong.apply(d4));
  GameRecord record;
  CHECK(record.begin(initial) == RecordStatus::Ok);
  const auto before = record.pgn();
  const ConfirmationResult accepted{ConfirmationStatus::Accepted, e4};
  CHECK(record.record(initial, accepted, wrong) ==
        RecordStatus::InvalidContext);
  CHECK(record.record(initial, accepted, after,
                      {EndReason::Checkmate, GameResult::WhiteWin}) ==
        RecordStatus::InvalidResult);
  CHECK(record.pgn() == before && record.plyCount() == 0 &&
        record.lastSan().empty());
  CHECK(record.record(initial, accepted, after) == RecordStatus::Ok);
  const auto one = record.pgn();
  CHECK(record.record(initial, accepted, after) ==
        RecordStatus::InvalidContext);
  CHECK(record.pgn() == one && record.plyCount() == 1 &&
        record.lastSan() == "e4");
  CHECK(record.finish(after, {EndReason::Manual, GameResult::Unfinished}) ==
        RecordStatus::Ok);
  CHECK(record.finished() && record.pgn().find("1. e4 *") != std::string::npos);
}
