#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <set>
#include <vector>

#include "ArcadeDisplay.h"
#include "GameAudio.h"
#include "SamplePlayer.h"
#include "SerialGame.h"

using board::Cue;
using principal::SerialGame;
#define CHECK(expr)                                                    \
  do {                                                                 \
    if (!(expr)) {                                                     \
      std::cerr << __LINE__ << ": " << #expr << std::endl;              \
      std::exit(1);                                                    \
    }                                                                  \
  } while (false)

void bankAndReplacement() {
  board::SamplePlayer player;
  std::set<std::vector<uint8_t>> recordings;
  for (unsigned i = 0; i < static_cast<unsigned>(Cue::None); ++i) {
    const auto cue = static_cast<Cue>(i);
    const auto sample = board::recording(cue);
    CHECK(sample.length > 48 && sample.duty[0] == 0 &&
          sample.duty[sample.length - 1] == 0);
    std::vector<uint8_t> expected(sample.duty, sample.duty + sample.length);
    CHECK(recordings.insert(expected).second);
    const auto peak = std::max_element(expected.begin(), expected.end());
    CHECK(*peak > 0 && *peak < 255);
    for (size_t step : {1, 47, 48, 137}) {
      player.play(cue);
      std::vector<uint8_t> out(sample.length + 100);
      for (size_t at = 0; at < out.size(); at += step)
        player.render(out.data() + at, std::min(step, out.size() - at));
      CHECK(!player.active() &&
            std::equal(expected.begin(), expected.end(), out.begin()));
      CHECK(std::all_of(out.begin() + sample.length, out.end(),
                        [](uint8_t d) { return d == 0; }));
    }

    player.play(cue);
    std::vector<uint8_t> prefix(1 + (peak - expected.begin()));
    player.render(prefix.data(), prefix.size());
    player.play(Cue::Capture);
    uint8_t out[96];
    player.render(out, 12);
    CHECK(out[0] == *peak);
    const auto last = out[11];
    player.play(Cue::Check);
    player.render(out, 96);
    CHECK(out[0] == last && std::equal(out + 48, out + 96,
                                       board::recording(Cue::Check).duty + 48));
    player = {};
  }
}

void latePromotion() {
  using namespace principal::arcade;
  SerialGame sim(true, 1);
  for (auto cmd : {"new promotion_capture_w", "sync", "lift b8", "lift a7",
                   "place b8", "t", "wait 550"})
    CHECK(sim.command(cmd, 0).find("ERROR") == std::string::npos);
  auto& app = sim.app();
  CHECK(app.record().lastSan() == "axb8=R+" && app.replayActive());
  principal::GameAudio audio;
  const auto start = app.lastMoveAt();
  CHECK(audio.update(app, start) == Cue::Move);
  const unsigned late = start + replayMs(true) + 100;
  CHECK(audio.update(app, late) == Cue::Promote);
  CHECK(audio.update(app, late + 1) == Cue::None);
  unsigned t = late;
  for (auto cue : {Cue::Capture, Cue::Check}) {
    Cue received = Cue::None;
    while (received == Cue::None && t < late + 1500)
      received = audio.update(app, ++t);
    CHECK(received == cue);
  }
  CHECK(audio.update(app, t + 1500) == Cue::None);
  CHECK(app.finish() && !app.replayActive());
  CHECK(audio.update(app, t + 1501) == Cue::Finish);
  CHECK(audio.update(app, t + 1502) == Cue::None);
  CHECK(app.start() && app.lastVictim() == chessboard::Piece::Empty);
}

void nominalPromotion() {
  SerialGame sim(true, 3);
  for (auto cmd : {"new promotion_capture_w", "sync", "lift b8", "lift a7",
                   "place b8", "t", "wait 550"})
    sim.command(cmd, 0);
  auto& app = sim.app();
  principal::GameAudio audio;
  const auto start = app.lastMoveAt();
  using namespace principal::arcade;
  const std::vector<std::pair<unsigned, Cue>> expected = {
      {0, Cue::Move},
      {portalMs, Cue::Promote},
      {promotionHitMs, Cue::Capture},
      {replayMs(true), Cue::Check}};
  std::vector<std::pair<unsigned, Cue>> actual;
  for (unsigned t = 0; t < 2500; ++t) {
    const auto cue = audio.update(app, start + t);
    if (cue != Cue::None) actual.emplace_back(t, cue);
  }
  CHECK(actual == expected);
}

void cancelReplay() {
  SerialGame sim(true, 2);
  for (auto cmd : {"new promotion_capture_w", "sync", "lift b8", "lift a7",
                   "place b8", "t", "wait 550"})
    sim.command(cmd, 0);
  auto& app = sim.app();
  principal::GameAudio audio;
  const auto at = app.lastMoveAt();
  CHECK(audio.update(app, at) == Cue::Move);
  sim.command("lift h8", 0);
  sim.command("place h8", 0);
  CHECK(!app.replayActive());
  CHECK(audio.update(app, at + 1300) == Cue::None);
}

void interactionCues() {
  using namespace chessboard;
  SerialGame sim(true, 4);
  principal::GameAudio audio;
  auto& app = sim.app();
  auto command = [&](const char* text) { return sim.command(text, 0); };
  auto cue = [&] { return audio.update(app, 0); };
  command("sync");
  CHECK(cue() == Cue::None);
  command("lift a1");  // Even an initially blocked rook can be picked up and returned.
  command("wait 600");
  CHECK(cue() == Cue::None && !app.needsCorrection());
  command("place a1");
  CHECK(cue() == Cue::None);
  command("lift e2");
  command("wait 600");
  CHECK(cue() == Cue::None);
  CHECK(command("confirm") == "CONFIRM Incomplete\n");
  CHECK(cue() == Cue::None);
  command("place e2");
  CHECK(cue() == Cue::None);
  command("lift e2");
  command("place e5");
  command("wait 600");
  CHECK(cue() == Cue::None);
  CHECK(command("confirm") == "CONFIRM NoLegalMatch\n");
  CHECK(cue() == Cue::Correct && cue() == Cue::None);
  command("sync");
  CHECK(cue() == Cue::None);
  CHECK(command("new promotion_capture_w").find("OK") == 0);
  command("sync");
  command("lift a7");
  command("wait 600");
  CHECK(app.game().state() == GameState::Tracking && cue() == Cue::None);
  command("lift b8");
  command("place b8");
  CHECK(app.game().state() == GameState::AwaitingPromotion && cue() == Cue::Prompt);
  command("sync");
  CHECK(cue() == Cue::None);
  CHECK(command("new ambiguous").find("OK") == 0);
  command("sync");
  command("lift a1");
  command("wait 600");
  CHECK(app.game().state() == GameState::Tracking);
  CHECK(cue() == Cue::None);
  const auto status = command("status");
  CHECK(status.find("REVIEW Incomplete") != status.npos && status.find("red=0") != status.npos);
  CHECK(command("confirm") == "CONFIRM VerifyCapture\n");
  CHECK(cue() == Cue::Prompt && cue() == Cue::None);
  command("lift b1");
  CHECK(cue() == Cue::None);
  command("place b1");
  CHECK(cue() == Cue::None);
  command("wait 550");
  CHECK(app.record().lastSan() == "Rxb1" && audio.update(app, app.lastMoveAt()) == Cue::Move);
  app.restartSampling();
  CHECK(cue() == Cue::None);
  app.inputLost();
  CHECK(cue() == Cue::Correct && cue() == Cue::None);
}

void finishingReplay(bool lesson) {
  using namespace chessboard;
  SerialGame sim(true, 5);
  auto& app = sim.app();
  principal::GameAudio audio;
  if (lesson) {
    for (auto cmd : {"tutorial promocao", "sync", "lift a7", "place a8"})
      CHECK(sim.command(cmd, 0).find("OK") == 0);
    CHECK(app.game().state() == GameState::AwaitingPromotion);
    CHECK(audio.update(app, 0) == Cue::Prompt);
    CHECK(sim.command("d", 0) == "ERROR Promotion\n");
    CHECK(audio.update(app, 1) == Cue::Correct);
    sim.command("lift a8", 0);
    CHECK(audio.update(app, 0) == Cue::None);
    sim.command("t", 0);
    sim.command("place a8", 0);
    sim.command("wait 550", 0);
    CHECK(app.lessonComplete() && app.record().lastSan() == "a8=R+");
  } else {
    for (auto cmd : {"sync", "lift f2", "place f3", "confirm", "lift e7", "place e5", "confirm",
                     "lift g2", "place g4", "confirm", "lift d8", "place h4", "confirm"})
      CHECK(sim.command(cmd, 0).find("ERROR") == std::string::npos);
    CHECK(app.game().ending().reason == EndReason::Checkmate);
  }
  const auto at = app.lastMoveAt();
  const auto official = app.game().position().occupancy();
  const auto raw = official & (official - 1);
  CHECK(audio.update(app, at) == Cue::Move);
  std::vector<Cue> heard;
  for (unsigned dt = 25; dt <= 4500; dt += 25) {
    if (dt == 250) app.restartSampling();
    if (dt == 350) app.inputLost();
    app.sample(raw, at + dt);
    CHECK(app.replayActive());
    const auto effect = audio.update(app, at + dt);
    if (effect != Cue::None) heard.push_back(effect);
  }
  CHECK(app.sensorOccupancy() == raw && app.record().finished());
  const std::vector<Cue> expected = lesson ? std::vector<Cue>{Cue::Promote, Cue::Check, Cue::Lesson}
                                           : std::vector<Cue>{Cue::Check, Cue::Mate};
  CHECK(heard == expected);
  CHECK(app.start() && !app.replayActive());
  CHECK(audio.update(app, at + 5000) == Cue::None);
}

int main() {
  interactionCues();
  finishingReplay(false);
  finishingReplay(true);
  bankAndReplacement();
  nominalPromotion();
  latePromotion();
  cancelReplay();
}
