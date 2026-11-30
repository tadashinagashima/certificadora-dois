#include <U8x8lib.h>
#include <Wire.h>

#include <cstdio>
#include <cstdlib>

#include "Display.h"
#include "SerialGame.h"
#define CHECK(x)                                            \
  do {                                                      \
    if (!(x)) {                                             \
      std::fprintf(stderr, "line %d: %s\\n", __LINE__, #x); \
      std::exit(1);                                         \
    }                                                       \
  } while (false)
using namespace principal;
int main() {
  SerialGame sim(true, 42);
  auto run = [&](unsigned ms) {
    glyphs.clear();
    for (unsigned i = 0; i < ms; i += 4) {
      mockMillis += 4;
      display::update(sim.app(), mockMillis);
    }
  };
  auto cmd = [&](const char* c) { return sim.command(c, 0); };
  display::begin();
  CHECK(board::I2C_HZ == 100000 && display::busFrequency() == 400000);
  CHECK(Wire1.hz == 400000 && Wire1.sda == 32 && Wire1.scl == 33 &&
        Wire1.timeout == 12);
  CHECK(display::setFrequency(100000) && Wire1.hz == 100000);
  run(500);
  CHECK(!display::rightOnline() && !display::leftOnline() && Wire1.count == 2);
  Wire1.ack = Wire1.boardAck = true;
  run(3300);
  CHECK(display::rightOnline() && display::leftOnline() && lit[0] && lit[1]);
  CHECK(writes[0] >= 16 && writes[1] >= 16 && tiles != rightTiles);
  cmd("observe 0000000000000000");
  run(600);
  CHECK(glyphs.find("COLOQUE") != glyphs.npos &&
        glyphs.find("0/32") != glyphs.npos);
  cmd("sync");
  cmd("white_name Aurora");
  run(600);
  CHECK(glyphs.find("Aurora") != glyphs.npos);
  cmd("lift e2");
  cmd("wait 600");
  run(600);
  CHECK(glyphs.find("COMPLETE O LANCE") != glyphs.npos &&
        glyphs.find("CONFIRA") == glyphs.npos && glyphs.find("AJUSTE") == glyphs.npos);
  cmd("place e2");
  cmd("wait 600");
  run(600);
  CHECK(!sim.app().needsCorrection());
  cmd("lift e2");
  cmd("place e4");
  run(600);
  CHECK(glyphs.find("E2>E4") != glyphs.npos &&
        glyphs.find("Enter confirma") != glyphs.npos);
  cmd("lift e4");
  cmd("place e5");
  cmd("confirm");
  run(2000);
  CHECK(glyphs.find("AJUSTE A PECA") != glyphs.npos &&
        glyphs.find("CASAS ALTERADAS") != glyphs.npos);
  cmd("sync");
  cmd("lift e2");
  cmd("place e4");
  cmd("confirm");
  Wire1.boardAck = false;
  run(3300);
  CHECK(display::rightOnline() && !display::leftOnline() &&
        display::leftError() == 2);
  CHECK(sim.app().record().lastSan() == "e4");
  const auto pairs = display::completedFrames();
  const auto rightWrites = writes[1];
  cmd("lift e7");
  run(500);
  cmd("place e7");
  run(400);
  CHECK(display::completedFrames() == pairs && writes[1] > rightWrites);
  auto oldWrites = writes[0];
  for (auto& tile : tiles) tile.fill(255);  // Simulate lost display RAM.
  Wire1.boardAck = true;
  run(3300);
  CHECK(display::leftOnline() && writes[0] >= oldWrites + 16 &&
        display::completedFrames() > pairs);
  CHECK(display::setFrequency(400000) && Wire1.hz == 400000 &&
        !display::setFrequency(200000));
  cmd("lift d7");  // Force a changed tile on the right at the new clock.
  Wire1.failWrite = true;
  run(700);
  CHECK(!display::rightOnline() && display::rightError() == 1);
  Wire1.failWrite = false;
  run(3300);
  CHECK(display::rightOnline());
  cmd("place d7");
  cmd("wait 550");
  cmd("4");
  run(600);
  CHECK(glyphs.find("Jogue na mesa") != glyphs.npos && glyphs.find("Enter confirma") == glyphs.npos);
  cmd("4");
  run(600);
  CHECK(glyphs.find("Enter confirma") != glyphs.npos);
  cmd("finish");
  run(500);
  CHECK(glyphs.find("PGN PENDENTE") != glyphs.npos);
  sim.app().acknowledgeSave();
  run(500);
  CHECK(glyphs.find("PGN SALVO") != glyphs.npos);
}
