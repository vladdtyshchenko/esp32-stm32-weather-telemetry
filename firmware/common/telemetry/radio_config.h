#pragma once

#include <cstdint>

namespace telemetry {

// Above the 2.4 GHz Wi-Fi band (2.400-2.4835 GHz) to avoid interference.
constexpr uint8_t kRadioChannel = 108;

// Data rate: 1 Mbps — RF24_1MBPS on ESP32, RF_DR_LOW=0/RF_DR_HIGH=0 in
// RF_SETUP on STM32. Not a shared constant: RF24's rate enum and the raw
// register bits have no common primitive representation, and pulling RF24's
// enum in here would need an Arduino include in otherwise vendor-neutral
// code (spec.md §3.1). Each side translates this nominal value itself.

// CRC length: 16 bits — RF24_CRC_16 on ESP32, CONFIG's CRCO bit on STM32.
// Same reasoning as data rate above: not a shared constant, each side sets
// its own enum/register bit to this nominal value.

// Enhanced ShockBurst auto-ack, both ends.
constexpr bool kAutoAckEnabled = true;

// Raw register units (0-15): actual delay = (kAutoRetransmitDelay + 1) * 250us.
// 4 -> 1250us (spec.md §3.3) - raised from an initial 1 (500us) during
// milestone 9 hardware testing: that window left too little margin for the
// hub's auto-ACK turnaround, so every packet needed one hardware retry (see
// docs/status.md milestone 9). Same numeric value feeds RF24's setRetries()
// and the STM32 driver's SETUP_RETR register directly, unchanged.
constexpr uint8_t kAutoRetransmitDelay = 4;
constexpr uint8_t kAutoRetransmitCount = 15;

// "WXTL1" — Weather Telemetry Link 1, as bytes.
constexpr uint8_t kPipeAddress[5] = {0x57, 0x58, 0x54, 0x4C, 0x31};

static_assert(kRadioChannel <= 125, "NRF24 channel out of range (0-125)");
static_assert(kAutoRetransmitDelay <= 15, "Auto Retransmit Delay (ARD) out of range (0-15)");
static_assert(kAutoRetransmitCount <= 15, "Auto Retransmit Count (ARC) out of range (0-15)");

} // namespace telemetry
