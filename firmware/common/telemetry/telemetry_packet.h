#pragma once

#include <cstddef>
#include <cstdint>

namespace telemetry {

constexpr uint8_t kMagic = 0xA5;
constexpr uint8_t kProtocolVersion = 1;
// Wire size of a serialized packet. NOT sizeof(TelemetryPacket) — the
// struct isn't packed (see serialize()/deserialize()); use this constant
// for buffer sizes and the radio payload length.
constexpr size_t kPacketSize = 11;

struct TelemetryPacket {
    uint8_t magic = kMagic;
    uint8_t version = kProtocolVersion;
    uint16_t seq = 0;
    int16_t temp_c_x100 = 0;
    uint32_t pressure_pa = 0;
    uint8_t crc8 = 0;
};

// CRC-8/SMBUS (poly 0x07, init 0x00) over `len` bytes starting at `data`.
uint8_t crc8(const uint8_t* data, size_t len);

// Packs `packet` into `out` as kPacketSize bytes, little-endian, and writes
// the computed CRC8 (over the first kPacketSize - 1 bytes) as the last byte.
// `out` must point to at least kPacketSize bytes. Returns kPacketSize.
size_t serialize(const TelemetryPacket& packet, uint8_t* out);

// Checks magic, version, and CRC8 against `packet`'s own fields.
bool validate(const TelemetryPacket& packet);

// Unpacks kPacketSize bytes from `in` into `out` and validates them.
// Returns false if `len < kPacketSize` (out left untouched) or if
// validate() rejects the parsed packet (out is still filled with the raw
// parsed fields in that case, for diagnostics).
bool deserialize(const uint8_t* in, size_t len, TelemetryPacket& out);

} // namespace telemetry
