#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <vector>

#include "ArcadeDisplay.h"
#include "GameAudio.h"
#include "SamplePlayer.h"
#include "SerialGame.h"

using board::Cue;
using principal::SerialGame;
#define CHECK(expr)                               \
  do {                                            \
    if (!(expr)) throw std::runtime_error(#expr); \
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

int main() {
  bankAndReplacement();
  nominalPromotion();
  latePromotion();
  cancelReplay();
}
