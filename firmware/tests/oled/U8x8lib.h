#pragma once
#include <array>
#include <cstdint>
#include <string>
constexpr int U8X8_MSG_BYTE_START_TRANSFER = 1, U8X8_MSG_BYTE_SEND = 2,
              U8X8_MSG_BYTE_END_TRANSFER = 3, U8X8_PIN_NONE = 255;
using byte_cb = uint8_t (*)(struct u8x8_t*, uint8_t, uint8_t, void*);
struct u8x8_t {
  byte_cb tx;
  int address;
};
inline int u8x8_d_ssd1315_128x64_noname, u8x8_cad_ssd13xx_fast_i2c,
    u8x8_font_chroma48medium8_r;
inline uint8_t u8x8_gpio_and_delay_arduino(u8x8_t*, uint8_t, uint8_t, void*) {
  return 1;
}
inline std::array<std::array<uint8_t, 8>, 128> tiles, rightTiles;
inline std::array<bool, 2> lit{};
inline std::array<unsigned, 2> writes{};

inline std::string glyphs;
inline void u8x8_get_glyph_data(u8x8_t*, uint8_t c, uint8_t* bytes, uint8_t) {
  glyphs += char(c);
  // Distinguishable tiles for transport tests. Also record the text requested
  // by the renderer.
  for (unsigned col = 0; col < 8; col++) bytes[col] = c == ' ' ? 0 : c;
}
inline void u8x8_Setup(u8x8_t* u, int, int, byte_cb tx, byte_cb) { u->tx = tx; }
inline void u8x8_SetPin_HW_I2C(u8x8_t*, int, int, int) {}
inline void u8x8_SetI2CAddress(u8x8_t* u, int address) { u->address = address; }
inline void u8x8_InitDisplay(u8x8_t*) {}
inline void u8x8_SetPowerSave(u8x8_t* u, int off) {
  lit[u->address == 0x78] = !off;
}
inline void u8x8_SetFont(u8x8_t*, int) {}
inline void u8x8_DrawTile(u8x8_t* u, unsigned x, unsigned y, unsigned n,
                          uint8_t* data) {
  u->tx(u, U8X8_MSG_BYTE_START_TRANSFER, 0, nullptr);
  if (!u->tx(u, U8X8_MSG_BYTE_SEND, uint8_t(8 * n), data)) return;
  if (u->tx(u, U8X8_MSG_BYTE_END_TRANSFER, 0, nullptr)) {
    auto& pixels = u->address == 0x7A ? tiles : rightTiles;
    ++writes[u->address == 0x78];
    for (unsigned t = 0; t < n; t++)
      for (unsigned i = 0; i < 8; i++)
        pixels.at(16 * y + x + t)[i] = data[8 * t + i];
  }
}
