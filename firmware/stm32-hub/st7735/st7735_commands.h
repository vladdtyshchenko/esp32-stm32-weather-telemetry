#include <cstdint>

namespace st7735::cmd {

constexpr uint8_t kNop     = 0x00;
constexpr uint8_t kSwreset = 0x01;
constexpr uint8_t kSlpout  = 0x11;
constexpr uint8_t kNoron   = 0x13;
constexpr uint8_t kInvoff  = 0x20;
constexpr uint8_t kInvon   = 0x21;
constexpr uint8_t kDispon  = 0x29;
constexpr uint8_t kCaset   = 0x2A;
constexpr uint8_t kRaset   = 0x2B;
constexpr uint8_t kRamwr   = 0x2C;
constexpr uint8_t kMadctl  = 0x36;
constexpr uint8_t kColmod  = 0x3A;

// MADCTL bits (datasheet 10.1.28)
constexpr uint8_t kMadctlMy  = 0x80;  // row address order
constexpr uint8_t kMadctlMx  = 0x40;  // column address order
constexpr uint8_t kMadctlMv  = 0x20;  // row/column exchange
constexpr uint8_t kMadctlBgr = 0x08;  // set = BGR panel wiring

}  // namespace st7735::cmd