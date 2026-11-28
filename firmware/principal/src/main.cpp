#include <Arduino.h>
#include <atomic>
#include <algorithm>
#include "SerialGame.h"
#include "../../BoardHardware.h"
#include "Display.h"
#include "../../ArcadeSound.h"
#include <esp_random.h>

SET_LOOP_TASK_STACK_SIZE(32 * 1024);

namespace {
principal::SerialGame* game = nullptr;
principal::LineReceiver receiver;
board::Hardware hardware;
board::ArcadeSound sound;
uint32_t scans = 0, failedScans = 0, maxGap = 0, rawChanges = 0;
chessboard::Occupancy lastRaw = 0;
std::uint32_t lastScan = 0, lastRetry = 0, lastGood = 0;
bool retryScan = false;
std::atomic<bool> uartError{false};
std::uint32_t lastByteMs = 0, confirmAt = 0;
bool confirming = false;
std::string reply;
std::size_t sent = 0;

void acquire() {
  const auto now = millis();
  lastScan = now;
  if (!hardware.ready()) {
    if (!retryScan && now - lastRetry < 1000) return;
    lastRetry = now;
    hardware.initialiseMatrix();
  }
  chessboard::Occupancy raw;
  if (hardware.ready() && hardware.scan(raw)) {
    const auto completed = millis();
    if (scans) maxGap = std::max(maxGap, uint32_t(completed - lastGood));
    if (retryScan && completed - lastGood > board::MAX_SAMPLE_GAP_MS)
      game->app().inputLost();
    retryScan = false;
    lastGood = completed;
    if (scans && raw != lastRaw) ++rawChanges;
    ++scans;
    lastRaw = raw;
    game->app().sample(raw, completed);
  } else {
    ++failedScans;
    if (!retryScan && game->app().readingAvailable()) {
      retryScan = true;
      game->app().restartSampling(); // No confirmation until fresh complete scans qualify.
    } else {
      if (retryScan) sound.play(board::Cue::Correct, millis());
      retryScan = false;
      lastRetry = now;
      game->app().inputLost();
    }
  }
}

void confirmationSound(const principal::BoardApp& app) {
  using namespace chessboard;
  using board::Cue;
  Cue cue;
  switch (app.issue()) {
    case ConfirmationStatus::Accepted:
      if (app.record().finished()) cue = Cue::Finish;
      else if (app.game().positionStatus().inCheck) cue = Cue::Check;
      else cue = app.lastVictim() != Piece::Empty ? Cue::Capture : Cue::Move;
      break;
    case ConfirmationStatus::UnexpectedMove:
    case ConfirmationStatus::NoLegalMatch:
    case ConfirmationStatus::UnreliableInput: cue = Cue::Correct; break;
    case ConfirmationStatus::VerifyCapture:
    case ConfirmationStatus::Incomplete:
    case ConfirmationStatus::UnexpectedPromotion:
    case ConfirmationStatus::Settling:
    case ConfirmationStatus::PromotionRequired: cue = Cue::Prompt; break;
    default: return;
  }
  sound.play(cue, millis());
}

void respond(const std::string& line) {
  char info[256];
  if (line == "metrics") {
    std::snprintf(info, sizeof(info), "METRICS heap_bytes=%u heap_min_bytes=%u stack_free_bytes=%u scans=%u raw_changes=%u failed_scans=%u max_gap_ms=%u oled_frames=%u pwm=%u duty=%u\n",
        unsigned(ESP.getFreeHeap()), unsigned(ESP.getMinFreeHeap()),
        unsigned(uxTaskGetStackHighWaterMark(nullptr)), unsigned(scans), unsigned(rawChanges),
        unsigned(failedScans), unsigned(maxGap), unsigned(principal::display::completedFrames()),
        unsigned(sound.ready()), unsigned(sound.ready() ? ledcRead(board::SPEAKER_PIN) : 0));
    reply = info;
  } else if (line == "oled 100" || line == "oled 400") {
    const bool ready = principal::display::setFrequency(line == "oled 100" ? 100000 : 400000);
    reply = ready ? "OK oled\n" : "ERROR OledBus\n";
  } else {
    const bool finished = game->app().record().finished();
    reply = game->command(line, millis());
    if (line == "confirm" && !finished) confirmationSound(game->app());
    else if (!finished && game->app().record().finished()) sound.play(board::Cue::Finish, millis());
    if (line == "status") {
      using namespace principal::display;
      std::snprintf(info, sizeof(info), "OLED_HZ %u\nOLED 0x%02X %s\nOLED_TABULEIRO 0x%02X %s\n",
                    unsigned(busFrequency()), board::OLED_RIGHT_ADDRESS, rightOnline() ? "online" : "offline",
                    board::OLED_LEFT_ADDRESS, leftOnline() ? "online" : "offline");
      reply += info;
      if (!rightOnline() || !leftOnline()) {
        std::snprintf(info, sizeof(info), "I2C_OLED 0x3C=%u 0x3D=%u\n", rightError(), leftError());
        reply += info;
      }
    }
  }
  reply += "DONE\n";
}

void serviceConsole(bool scanned) {
  if (confirming) {
    // One Enter owns one reply. Allow the normal scan/debounce to finish
    // while continuing to service the board, screens and watchdog.
    if (scanned && (game->app().settled(millis()) || (!hardware.ready() && !retryScan) || millis() - confirmAt >= board::CONFIRM_WAIT_MS)) {
      confirming = false;
      respond("confirm");
    }
  } else if (reply.empty()) {
    if (receiver.pending() && millis() - lastByteMs > 2000) receiver.discard();
    for (unsigned budget = 0; budget < 64 && Serial.available(); ++budget) {
      if (uartError.exchange(false)) receiver.discard();
      lastByteMs = millis();
      const auto result = receiver.push(static_cast<char>(Serial.read()));
      if (result == principal::LineReceiver::Result::Pending) continue;
      if (result == principal::LineReceiver::Result::Invalid) reply = "ERROR Line\nDONE\n";
      else if (std::string(receiver.line()) == "confirm") {
        confirming = true;
        confirmAt = millis();
      } else respond(receiver.line());
      break;
    }
  }

  if (reply.empty()) return;
  const int room = Serial.availableForWrite();
  if (room <= 0) return;
  const auto count = std::min(reply.size() - sent, static_cast<std::size_t>(room));
  sent += Serial.write(reinterpret_cast<const uint8_t*>(reply.data() + sent), count);
  if (sent == reply.size()) { reply.clear(); sent = 0; }
}
}

void setup() {
  Serial.setRxBufferSize(1024);
  Serial.begin(115200);
  Serial.setDebugOutput(false); // UART0 carries framed replies, including PGN bytes.
  Serial.onReceiveError([](hardwareSerial_error_t) { uartError.store(true); });
  enableLoopWDT();
  Serial.println("BOOT firmware=principal protocol=3 mode=physical");
  const auto bootId = (std::uint64_t{esp_random()} << 32) | esp_random();
  static principal::SerialGame instance(false, bootId);
  game = &instance;
  hardware.setup();
  sound.begin();
  principal::display::begin();
  Serial.println("READY protocol=3");
}

void loop() {
  const auto now = millis();
  const bool scanned = now - lastScan >= board::SCAN_INTERVAL_MS;
  if (scanned) acquire();
  serviceConsole(scanned);
  sound.update(millis());
  hardware.indicate(game->app().indicators(millis()));
  principal::display::update(game->app(), millis());
  delay(1);
}
