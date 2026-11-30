#include <cstdio>
#include <cstdlib>

#include "BoardApp.h"
#include "SerialGame.h"

using namespace principal;
using namespace chessboard;
#define CHECK(x)                                           \
  do {                                                     \
    if (!(x)) {                                            \
      std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); \
      std::exit(1);                                        \
    }                                                      \
  } while (false)

struct Rig {
  BoardApp app;
  std::uint32_t now = 0;
  Occupancy raw = app.game().position().occupancy();
  bool online = true;
  void wait(unsigned ms) {
    for (unsigned i = 0; i < ms; i += 5) {
      now += 5;
      if (online && now % 25 == 0) app.sample(raw, now);
    }
  }
  void move(unsigned from, unsigned to) {
    raw &= ~(Occupancy{1} << from);
    wait(75);
    raw |= Occupancy{1} << to;
    wait(550);
  }
};

int main() {
  {  // Startup requires stable input; sensor bounce must not fabricate
     // transitions.
    Rig r;
    CHECK(r.app.confirm(0) == ConfirmationStatus::UnreliableInput);
    r.wait(550);
    CHECK(r.app.game().state() == GameState::Tracking);
    const auto initial = r.raw;
    r.raw ^= Occupancy{1} << 12;
    r.wait(25);
    CHECK(!r.app.settled(r.now));
    CHECK(r.app.confirm(r.now) == ConfirmationStatus::Settling);
    r.raw = initial;
    r.wait(50);
    CHECK(r.app.game().attempt().frameCount == 0);
    r.move(12, 28);  // e2-e4
    CHECK(r.app.record().plyCount() == 0);
    r.app.confirm(r.now);
    CHECK(r.app.record().plyCount() == 1);
    r.app.confirm(r.now);
    CHECK(r.app.record().plyCount() == 1);
    CHECK(r.app.record().pgn().find("1. e4 *") != std::string::npos);
  }
  {  // A qualified drag restarts the stability window at the new landing.
    Rig r;
    r.wait(550);
    r.raw &= ~(Occupancy{1} << 12);
    r.wait(550);
    r.raw |= Occupancy{1} << 20;
    r.wait(150);  // e3 while sliding
    r.raw &= ~(Occupancy{1} << 20);
    r.raw |= Occupancy{1} << 28;
    r.wait(50);  // final transition is now debounced
    r.wait(475);
    CHECK(r.app.confirm(r.now) == ConfirmationStatus::Settling);
    CHECK(r.app.record().plyCount() == 0);
    r.wait(25);
    CHECK(r.app.settled(r.now));
    CHECK(r.app.issue() == ConfirmationStatus::Accepted ||
          r.app.record().plyCount() == 1);
    CHECK(r.app.record().lastSan() == "e4");
  }
  {  // A single raw vacancy at the only legal capture target is insufficient.
    Rig r;
    ChessAdapter pos;
    CHECK(pos.loadFen("k7/8/8/3p4/4P3/8/8/4K3 w - - 0 1"));
    CHECK(r.app.start(pos));
    r.raw = pos.occupancy();
    r.wait(550);
    r.raw &= ~(Occupancy{1} << 28);
    r.wait(100);
    r.raw &= ~(Occupancy{1} << 35);
    r.wait(25);
    r.raw |= Occupancy{1} << 35;
    r.wait(550);
    CHECK(r.app.confirm(r.now) == ConfirmationStatus::VerifyCapture);
    CHECK(r.app.record().plyCount() == 0);
    r.raw |= Occupancy{1} << 36;
    r.wait(550);
    CHECK(r.app.issue() == ConfirmationStatus::Accepted ||
          r.app.record().plyCount() == 1);
    CHECK(r.app.record().lastSan() == "e5");
  }
  {  // Independent debounce: noise on b1 cannot starve a stable e2 transition.
    Rig r;
    r.wait(550);
    r.raw &= ~(Occupancy{1} << 12);
    for (unsigned i = 0; i < 6; ++i) {
      r.raw ^= Occupancy{1} << 1;
      r.wait(25);
    }
    CHECK((r.app.game().attempt().currentOccupancy & (Occupancy{1} << 12)) ==
          0);
    const auto attempt = r.app.game().attempt();
    Occupancy removed = 0, added = 0, brief = 0;
    for (unsigned i = 0; i < attempt.frameCount; ++i) {
      removed |= attempt.frames[i].removed;
      added |= attempt.frames[i].added;
      brief |= attempt.frames[i].brief;
    }
    CHECK(removed == (Occupancy{1} << 12) && !added &&
          brief == (Occupancy{1} << 1));
  }
  {  // A scheduling gap requires fresh stable input; a real outage locks the
     // board.
    Rig r;
    r.wait(550);
    r.raw &= ~(Occupancy{1} << 12);
    r.wait(75);
    r.online = false;
    r.wait(105);
    CHECK(!r.app.settled(r.now));
    r.raw |= Occupancy{1} << 28;
    r.online = true;
    r.wait(550);
    CHECK(r.app.confirm(r.now) == ConfirmationStatus::Accepted);
    r.raw &= ~(Occupancy{1} << 52);
    r.wait(75);
    r.app.inputLost();
    r.raw |= Occupancy{1} << 36;
    r.wait(100);
    CHECK(r.app.game().state() == GameState::AwaitingPosition);
    CHECK(r.app.record().plyCount() == 1);
    r.raw = r.app.game().position().occupancy();
    r.wait(550);
    CHECK(r.app.game().state() == GameState::Tracking);
  }
  {  // An isolated scan failure on the stationary starting board requalifies it.
    Rig r;
    r.wait(550);
    CHECK(r.app.indicators(r.now).green);
    r.app.restartSampling();
    CHECK(r.app.indicators(r.now).yellow);
    r.wait(520);  // First fresh sample at +25 ms, stable 500 ms later.
    CHECK(r.app.indicators(r.now).yellow);
    r.wait(5);
    CHECK(r.app.indicators(r.now).green && r.app.record().plyCount() == 0);
  }
  {  // A recovered scan discontinuity cannot supply a capture landing.
    Rig r;
    ChessAdapter pos;
    CHECK(pos.loadFen("k7/8/8/3p4/4P3/8/8/4K3 w - - 0 1"));
    CHECK(r.app.start(pos));
    r.raw = pos.occupancy();
    r.wait(550);
    r.raw &= ~(Occupancy{1} << 28);
    r.wait(75);
    r.raw &= ~(Occupancy{1} << 35);
    r.wait(75);
    r.app.restartSampling();
    CHECK(!r.app.readingAvailable() && !r.app.settled(r.now));
    r.raw |= Occupancy{1} << 35;
    r.wait(550);
    CHECK(r.app.confirm(r.now) == ConfirmationStatus::VerifyCapture);
    r.raw &= ~(Occupancy{1} << 35);
    r.wait(75);
    r.raw |= Occupancy{1} << 35;
    r.wait(550);
    CHECK(r.app.issue() == ConfirmationStatus::Accepted ||
          r.app.record().plyCount() == 1);
  }
  {  // Rejection signals both outputs, without a blocking pulse.
    Rig r;
    r.wait(550);
    r.move(12, 36);
    r.app.confirm(r.now);
    auto lights = r.app.indicators(r.now);
    CHECK(lights.red && !lights.yellow && !lights.green);
    CHECK(r.app.record().plyCount() == 0);
    r.wait(500);
    CHECK(r.app.indicators(r.now).red);
    r.raw = r.app.game().position().occupancy();
    r.wait(550);
    CHECK(r.app.indicators(r.now).green);
  }
  {  // The piece choice completes a stable promotion.
    Rig r;
    ChessAdapter initial;
    CHECK(initial.loadFen("7k/P7/8/8/8/8/8/4K3 w - - 0 1"));
    CHECK(r.app.start(initial));
    r.raw = initial.occupancy();
    r.wait(550);
    r.move(48, 56);
    CHECK(r.app.game().state() == GameState::AwaitingPromotion);
    CHECK(r.app.promote(Promotion::Queen, r.now));
    CHECK(r.app.game().position().pieceAt(56) == Piece::WhiteQueen);
    CHECK(r.app.record().plyCount() == 1);
  }
  {
    Rig r;
    r.wait(550);
    CHECK(r.app.finish(true, Color::White));
    CHECK(r.app.game().ending().reason == EndReason::Resignation);
    CHECK(r.app.game().ending().result == GameResult::BlackWin);
    CHECK(!r.app.saved());
    r.app.acknowledgeSave();
    CHECK(r.app.saved());
  }
  {  // Unsigned time arithmetic survives the 32-bit millis rollover.
    BoardApp app;
    const auto raw = app.game().position().occupancy();
    const std::uint32_t start = 0xffffff00U;
    for (unsigned t = 0; t <= 475; t += 25) app.sample(raw, start + t);
    CHECK(!app.settled(start + 475));
    app.sample(raw, start + 500);
    CHECK(app.settled(start + 500));
    CHECK(!app.settled(start + 601));
    CHECK(app.game().state() == GameState::Tracking);
  }
  for (int failure = 0; failure < 3; ++failure) {
    Rig r;
    r.wait(550);
    r.raw &= ~(Occupancy{1} << 12);
    r.wait(550);
    CHECK(r.app.confirm(r.now) == ConfirmationStatus::Incomplete &&
          r.app.confirming());
    if (failure == 0) r.app.restartSampling();
    if (failure == 1) {
      r.online = false;
      r.wait(125);
      r.online = true;
    }
    if (failure == 2) r.app.inputLost();
    r.raw |= Occupancy{1} << 28;
    r.wait(600);
    CHECK(!r.app.confirming() && r.app.record().plyCount() == 0);
    if (failure < 2)
      CHECK(r.app.confirm(r.now) == ConfirmationStatus::Accepted);
    else
      CHECK(r.app.game().state() == GameState::AwaitingPosition);
  }
  {  // Confirm on the first raw source frame; a different qualified source
     // cannot inherit it.
    Rig r;
    r.wait(550);
    const auto base = r.raw;
    r.raw &= ~(Occupancy{1} << 12);
    r.wait(25);
    CHECK(r.app.confirm(r.now) == ConfirmationStatus::Settling);
    r.raw = base ^ (Occupancy{1} << 11);
    r.wait(75);
    r.raw |= Occupancy{1} << 27;
    r.wait(550);
    CHECK(!r.app.confirming() && r.app.record().plyCount() == 0);
  }
  {  // Selection is accepted on the first qualified landing, the sole clock
     // commits exactly at 500 ms.
    BoardApp app;
    ChessAdapter initial;
    CHECK(initial.loadFen("7k/P7/8/8/8/8/8/4K3 w - - 0 1"));
    CHECK(app.start(initial));
    auto raw = initial.occupancy();
    for (unsigned t = 0; t <= 500; t += 25) app.sample(raw, t);
    raw ^= Occupancy{1} << 48;
    app.sample(raw, 525);
    app.sample(raw, 550);
    raw |= Occupancy{1} << 56;
    app.sample(raw, 575);
    CHECK(app.game().state() == GameState::Tracking);
    app.sample(raw, 600);
    CHECK(app.game().state() == GameState::AwaitingPromotion);
    CHECK(app.promote(Promotion::Rook, 601));
    for (unsigned t = 625; t <= 1075; t += 25) app.sample(raw, t);
    app.sample(raw, 1099);
    CHECK(app.record().plyCount() == 0 && !app.settled(1099));
    app.sample(raw, 1100);
    CHECK(app.record().lastSan() == "a8=R+");
  }
  {  // Black has only Kxg7. Its suggested destination alone cannot prove a capture.
    Rig r;
    ChessAdapter initial;
    CHECK(initial.loadFen("7k/6Q1/8/8/8/8/8/K7 b - - 0 1") && r.app.start(initial));
    r.raw = initial.occupancy();
    r.wait(75);
    r.app.toggleComputerMode();
    CHECK(r.app.game().state() == GameState::AwaitingPosition);
    r.wait(500);
    CHECK(r.app.suggestedCoordinates() == "h8>g7");
    r.raw &= ~(Occupancy{1} << 63);
    r.wait(800);
    CHECK(r.app.record().plyCount() == 0 && r.app.game().state() == GameState::Tracking);
    const Occupancy victim = Occupancy{1} << 54;
    r.raw &= ~victim;
    r.wait(25);
    r.raw |= victim;
    r.wait(550);
    CHECK(r.app.record().plyCount() == 0 && !r.app.needsCorrection());
    r.raw &= ~victim;
    r.wait(75);
    r.raw |= victim;
    r.wait(500);
    CHECK(r.app.record().plyCount() == 0);
    r.wait(50);
    CHECK(r.app.record().plyCount() == 1 && r.app.record().lastSan() == "Kxg7");
  }
  {  // Two witnessed victims need fresh evidence, even when THC has named one.
    Rig r;
    ChessAdapter initial;
    CHECK(initial.loadFen("rN2k3/8/8/8/8/8/8/R6K b - - 0 1") && r.app.start(initial));
    r.app.toggleComputerMode();
    r.raw = initial.occupancy();
    r.wait(550);
    const auto move = r.app.suggestedMove();
    CHECK(move.from == 56 && (move.to == 0 || move.to == 57));
    r.raw &= ~(Occupancy{1} << move.from);
    r.wait(600);
    CHECK(r.app.game().state() == GameState::Tracking && !r.app.needsCorrection());
    for (Square dest : {Square(0), Square(57)}) {
      const auto bit = Occupancy{1} << dest;
      r.raw &= ~bit;
      r.wait(75);
      r.raw |= bit;
      r.wait(75);
    }
    r.wait(550);
    CHECK(r.app.game().state() == GameState::AwaitingCapture && r.app.record().plyCount() == 0);
    const auto target = Occupancy{1} << move.to;
    r.raw &= ~target;
    r.wait(75);
    r.raw |= target;
    r.wait(550);
    CHECK(r.app.record().plyCount() == 1 && r.app.lastMove().to == move.to);
  }
  {  // Physical console never injects occupancy or accepts fixture positions.
    SerialGame physical(false, 1);
    for (auto command :
         {"sync", "observe ffff00000000ffff", "lift e2", "raw 0000000000000000",
          "wait 10", "new mate", "interrupt"})
      CHECK(physical.command(command, 0) == "ERROR SimulationOnly\n");
    CHECK(physical.app().game().state() == GameState::AwaitingPosition);
    const std::uint64_t wrap = std::uint64_t{1} << 32;
    CHECK(physical.command("new", wrap - 500) == "OK new start\n");
    CHECK(physical.command("hello", wrap + 500).find("DATE_AGE_MS 1000\n") != std::string::npos);
    CHECK(physical.command("hello", 2 * wrap).find("DATE_AGE_MS 4294967796\n") != std::string::npos);
  }
  std::puts(
      "Aquisicao, debounce, lacunas, sinais, promocao, abandono, wrap, "
      "isolamento OK");
}
