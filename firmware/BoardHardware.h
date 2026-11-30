#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "board_config.h"

namespace board {

// Common electrical interface for the game and the standalone diagnostic.
class Hardware {
 public:
  struct Failure {
    const char* operation = nullptr;
    uint32_t at = 0;
    char file = '-';
    int wire = -1, received = -1;
  };

  void setup() {
    digitalWrite(MCP_RESET_PIN, LOW);
    pinMode(MCP_RESET_PIN, OUTPUT_OPEN_DRAIN);
    for (auto pin : {LED_GREEN, LED_YELLOW, LED_RED}) {
      digitalWrite(pin, LOW);
      pinMode(pin, OUTPUT);
    }
    initialiseMatrix();
  }

  bool initialiseMatrix() {
    if (!wireReady_) {
      wireReady_ = Wire.begin(SDA_PIN, SCL_PIN, I2C_HZ);
      if (!wireReady_) return fail("controlador I2C indisponivel");
      Wire.setTimeOut(25);
    }
    digitalWrite(MCP_RESET_PIN, LOW);
    delay(2);
    digitalWrite(MCP_RESET_PIN, HIGH); // Release to the external 10k pull-up.
    delay(2);

    // Bias released columns HIGH while the output drivers are off. Their bits
    // are clocked out with the rows when reading GPIOA/B, even on a still board.
    constexpr uint16_t columnPullups = static_cast<uint16_t>(~ROW_MASK);
    if (!write16(IODIR, 0xFFFF, "config") || !write16(OLAT, 0, "config") ||
        !write16(IPOL, 0, "config") || !write16(GPINTEN, 0, "config") ||
        !write16(GPPU, columnPullups, "config")) return false;
    uint16_t directions, latches;
    if (!read16(IODIR, directions) || !read16(OLAT, latches)) return false;
    if (directions != 0xFFFF || latches != 0)
      return fail("verificacao de IODIR/OLAT falhou");
    ready_ = true;
    return true;
  }

  // Also used by the diagnostic to hold column a LOW for a voltmeter.
  bool selectColumn(uint8_t file) {
    if (!ready()) return false;
    if (file >= 8) return fail("coluna invalida");
    return write16(IODIR, 0xFFFF, "high-Z", 'a' + file) &&
           write16(IODIR, columnDirection(file), "selecao", 'a' + file);
  }

  bool scan(uint64_t& occupancy) {
    uint64_t next = 0;
    for (uint8_t file = 0; file < 8; ++file) {
      if (!selectColumn(file)) return false;
      delayMicroseconds(COLUMN_SETTLE_US);
      uint16_t levels;
      if (!read16(GPIO, levels, 'a' + file)) return false;
      for (uint8_t rank = 0; rank < 8; ++rank) {
        if (!(levels & (uint16_t{1} << ROW_BITS[rank])))
          next |= uint64_t{1} << squareIndex(file, rank);
      }
    }
    if (!write16(IODIR, 0xFFFF, "liberacao")) return false;
    occupancy = next; // Publish only a complete scan.
    return true;
  }

  void indicate(Indicators lights) const {
    digitalWrite(LED_GREEN, lights.green ? HIGH : LOW);
    digitalWrite(LED_RED, lights.red ? HIGH : LOW);
    digitalWrite(LED_YELLOW, lights.yellow ? HIGH : LOW);
  }

  bool ready() const { return ready_; }
  const Failure& lastFailure() const { return lastFailure_; }

 private:
  enum Register : uint8_t { IODIR = 0x00, IPOL = 0x02, GPINTEN = 0x04,
                            GPPU = 0x0C, GPIO = 0x12, OLAT = 0x14 };

  bool write16(Register reg, uint16_t value, const char* operation, char file = '-') {
    Wire.beginTransmission(MCP_ADDRESS);
    Wire.write(static_cast<uint8_t>(reg));
    Wire.write(static_cast<uint8_t>(value));
    Wire.write(static_cast<uint8_t>(value >> 8));
    const int rc = Wire.endTransmission();
    return rc == 0 || fail(operation, file, rc);
  }

  bool read16(Register reg, uint16_t& value, char file = '-') {
    Wire.beginTransmission(MCP_ADDRESS);
    Wire.write(static_cast<uint8_t>(reg));
    const int rc = Wire.endTransmission(false);
    if (rc != 0) return fail("endereco de leitura", file, rc);
    const int received = Wire.requestFrom(MCP_ADDRESS, static_cast<uint8_t>(2));
    if (received != 2) {
      while (Wire.available()) Wire.read();
      return fail("leitura", file, -1, received);
    }
    const uint8_t a = Wire.read(), b = Wire.read();
    value = a | (static_cast<uint16_t>(b) << 8);
    return true;
  }

  bool fail(const char* operation, char file = '-', int wire = -1, int received = -1) {
    digitalWrite(MCP_RESET_PIN, LOW); // Disable column drivers even if I2C is down.
    ready_ = false;
    lastFailure_ = {operation, static_cast<uint32_t>(millis()), file, wire, received};
    return false;
  }

  bool wireReady_ = false;
  bool ready_ = false;
  Failure lastFailure_{};
};

} // namespace board
