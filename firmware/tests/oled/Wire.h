#pragma once
#include <cstdint>
#include <cstdlib>
struct DisplayWire {
  bool ack = false, boardAck = false;
  uint8_t address = 0;
  unsigned count = 0;
  unsigned hz = 0, sda = 0, scl = 0, timeout = 0;
  bool failWrite = false;
  bool begin(unsigned data, unsigned clock, unsigned speed) {
    sda = data;
    scl = clock;
    hz = speed;
    return true;
  }
  bool setClock(unsigned speed) {
    hz = speed;
    return true;
  }
  void setTimeOut(unsigned ms) { timeout = ms; }
  void beginTransmission(uint8_t a) {
    if (a != 0x3C && a != 0x3D) std::abort();
    address = a;
    ++count;
  }
  uint8_t endTransmission() {
    return (address == 0x3C ? ack : boardAck) ? 0 : 2;
  }
  uint8_t write(uint8_t*, uint8_t n) { return failWrite ? 0 : n; }
};
inline DisplayWire Wire1;
inline uint32_t mockMillis = 0;
inline uint32_t millis() { return mockMillis; }
inline uint32_t micros() {
  static uint32_t overhead = 0;
  return mockMillis * 1000 + (overhead += 150);
}
