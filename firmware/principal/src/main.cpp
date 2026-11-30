#include <Arduino.h>
#include <atomic>
#include <algorithm>
#include "SerialGame.h"
#include "../../BoardHardware.h"
#include "Display.h"
#include "GameAudio.h"
#include "../../ArcadeSound.h"
#include <esp_random.h>
#include <esp_timer.h>

SET_LOOP_TASK_STACK_SIZE(32 * 1024);

namespace {
principal::SerialGame* game = nullptr;
principal::LineReceiver receiver;
board::Hardware hardware;
principal::GameAudio audio;
board::ArcadeSound sound;
uint32_t scans = 0, failedScans = 0, maxGap = 0, windowGap = 0, rawChanges = 0;
chessboard::Occupancy lastRaw = 0;
std::uint32_t lastScan = 0, lastRetry = 0, lastGood = 0;
bool retryScan = false;
std::atomic<bool> uartError{false};
std::uint32_t lastByteMs = 0;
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
    if (scans) {
      const uint32_t gap = completed - lastGood;
      maxGap = std::max(maxGap, gap);
      windowGap = std::max(windowGap, gap);
    }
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
      retryScan = false;
      lastRetry = now;
      game->app().inputLost();
    }
  }
}

void respond(const std::string& line) {
  char info[384];
  if (line == "metrics") {
    std::snprintf(info, sizeof(info), "METRICS heap_bytes=%u heap_min_bytes=%u stack_free_bytes=%u scans=%u raw_changes=%u failed_scans=%u max_gap_ms=%u window_gap_ms=%u oled_frames=%u audio=%u audio_faults=%u audio_recoveries=%u audio_error=%d render_max_us=%u\n",
        unsigned(ESP.getFreeHeap()), unsigned(ESP.getMinFreeHeap()),
        unsigned(uxTaskGetStackHighWaterMark(nullptr)), unsigned(scans), unsigned(rawChanges),
        unsigned(failedScans), unsigned(maxGap), unsigned(windowGap), unsigned(principal::display::completedFrames()),
        unsigned(sound.ready()), sound.faults(), sound.recoveries(), sound.lastError(), sound.maxRenderUs());
    windowGap = 0;
    reply = info;
    const auto& failure = hardware.lastFailure();
    if (failure.operation) {
      std::snprintf(info, sizeof(info), "MCP_LAST ago_ms=%u col=%c wire=%d rx=%d op=%s\n",
                    unsigned(millis() - failure.at), failure.file, failure.wire, failure.received, failure.operation);
      reply += info;
    }
  } else if (line == "som") {
    const char* cue = sound.audition();
    reply = cue ? std::string("SOM ") + cue + "\n" : "ERROR Audio\n";
  } else if (line == "oled 100" || line == "oled 400") {
    const bool ready = principal::display::setFrequency(line == "oled 100" ? 100000 : 400000);
    reply = ready ? "OK oled\n" : "ERROR OledBus\n";
  } else {
    reply = game->command(line, esp_timer_get_time() / 1000);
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
    if (scanned) {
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
  Serial.printf("BOOT firmware=principal protocol=%s mode=physical\n", principal::protocolVersion);
  const auto bootId = (std::uint64_t{esp_random()} << 32) | esp_random();
  static principal::SerialGame instance(bootId, esp_timer_get_time() / 1000);
  game = &instance;
  hardware.setup();
  sound.begin();
  principal::display::begin();
  Serial.printf("READY protocol=%s\n", principal::protocolVersion);
}

void loop() {
  const auto now = millis();
  const bool scanned = now - lastScan >= board::SCAN_INTERVAL_MS;
  if (scanned) acquire();
  serviceConsole(scanned);
  sound.play(audio.update(game->app(), millis()));
  hardware.indicate(game->app().indicators(millis()));
  principal::display::update(game->app(), millis());
  delay(1);
}
