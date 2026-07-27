#pragma once

#include <cstdint>

namespace st7735::cmd {

constexpr uint8_t kSwreset = 0x01;
constexpr uint8_t kSlpout  = 0x11;
constexpr uint8_t kNoron   = 0x13;
constexpr uint8_t kDispon  = 0x29;
constexpr uint8_t kCaset   = 0x2A;
constexpr uint8_t kRaset   = 0x2B;
constexpr uint8_t kRamwr   = 0x2C;
constexpr uint8_t kMadctl  = 0x36;
constexpr uint8_t kColmod  = 0x3A;

// MADCTL parameter (datasheet 10.1.28). Bits: MY(D7) mirrors rows, MX(D6)
// mirrors columns, MV(D5) exchanges the axes, RGB(D3) selects BGR wiring.
// Only the portrait value is used; the rest is the vocabulary for changing it:
//   0x00  portrait 128x160, top-left origin, RGB order   <- this panel
//   0xC0  portrait, rotated 180 degrees                  (MY|MX)
//   0x60  landscape 160x128                              (MV|MX)
//   0xA0  landscape, rotated 180 degrees                 (MV|MY)
//   | 0x08 on any of the above for a BGR-wired panel
// Rotating also swaps the panel dimensions and the GRAM offsets, which are
// physical and therefore do not follow the axis exchange.
constexpr uint8_t kMadctlPortraitRgb = 0x00;

// COLMOD parameter: 16 bits/pixel, RGB565. The controller also offers 0x03
// (RGB444, 1.5 bytes/pixel) and 0x06 (RGB666, 3 bytes/pixel).
constexpr uint8_t kColmodRgb565 = 0x05;

}  // namespace st7735::cmd
