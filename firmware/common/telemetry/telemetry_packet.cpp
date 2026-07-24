#include "telemetry_packet.h"

namespace telemetry {

uint8_t crc8(const uint8_t* data, size_t len) {
    uint8_t crc = 0x00;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 0x80) {
                crc = static_cast<uint8_t>((crc << 1) ^ 0x07);
            } else {
                crc = static_cast<uint8_t>(crc << 1);
            }
        }
    }
    return crc;
}

size_t serialize(const TelemetryPacket& packet, uint8_t* out) {
    out[0] = packet.magic;
    out[1] = packet.version;
    out[2] = static_cast<uint8_t>(packet.seq & 0xFF);
    out[3] = static_cast<uint8_t>((packet.seq >> 8) & 0xFF);

    const uint16_t temp_bits = static_cast<uint16_t>(packet.temp_c_x100);
    out[4] = static_cast<uint8_t>(temp_bits & 0xFF);
    out[5] = static_cast<uint8_t>((temp_bits >> 8) & 0xFF);

    out[6] = static_cast<uint8_t>(packet.pressure_pa & 0xFF);
    out[7] = static_cast<uint8_t>((packet.pressure_pa >> 8) & 0xFF);
    out[8] = static_cast<uint8_t>((packet.pressure_pa >> 16) & 0xFF);
    out[9] = static_cast<uint8_t>((packet.pressure_pa >> 24) & 0xFF);

    out[10] = crc8(out, kPacketSize - 1);
    return kPacketSize;
}

bool validate(const TelemetryPacket& packet) {
    if (packet.magic != kMagic || packet.version != kProtocolVersion) {
        return false;
    }
    uint8_t raw[kPacketSize];
    serialize(packet, raw);
    return packet.crc8 == raw[kPacketSize - 1];
}

bool deserialize(const uint8_t* in, size_t len, TelemetryPacket& out) {
    if (in == nullptr || len < kPacketSize) {
        return false;
    }

    out.magic = in[0];
    out.version = in[1];
    out.seq = static_cast<uint16_t>(in[2] | (in[3] << 8));

    const uint16_t temp_bits = static_cast<uint16_t>(in[4] | (in[5] << 8));
    out.temp_c_x100 = static_cast<int16_t>(temp_bits);

    out.pressure_pa = static_cast<uint32_t>(in[6]) |
                       (static_cast<uint32_t>(in[7]) << 8) |
                       (static_cast<uint32_t>(in[8]) << 16) |
                       (static_cast<uint32_t>(in[9]) << 24);
    out.crc8 = in[10];

    return validate(out);
}

} // namespace telemetry
