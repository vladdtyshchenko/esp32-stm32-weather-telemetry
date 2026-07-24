#include "telemetry_packet.h"

#include <gtest/gtest.h>

#include <cstdint>

using telemetry::kMagic;
using telemetry::kPacketSize;
using telemetry::kProtocolVersion;
using telemetry::TelemetryPacket;

namespace {

TelemetryPacket MakeSamplePacket() {
    TelemetryPacket packet;
    packet.seq = 4242;
    packet.temp_c_x100 = 2345;  // 23.45 C
    packet.pressure_pa = 99612;
    return packet;
}

}  // namespace

TEST(Crc8, KnownCheckVector) {
    // Standard CRC-8/SMBUS (poly 0x07, init 0x00) check value for the
    // catalog test string "123456789".
    const uint8_t check[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    EXPECT_EQ(telemetry::crc8(check, sizeof(check)), 0xF4);
}

TEST(Crc8, EmptyInputIsInitValue) {
    EXPECT_EQ(telemetry::crc8(nullptr, 0), 0x00);
}

TEST(Serialize, ProducesDocumentedByteLayout) {
    const TelemetryPacket packet = MakeSamplePacket();
    uint8_t buf[kPacketSize] = {};
    ASSERT_EQ(telemetry::serialize(packet, buf), kPacketSize);

    EXPECT_EQ(buf[0], kMagic);
    EXPECT_EQ(buf[1], kProtocolVersion);
    EXPECT_EQ(buf[2], 0x92);  // seq 4242, low byte
    EXPECT_EQ(buf[3], 0x10);  // seq 4242, high byte
    EXPECT_EQ(buf[4], 0x29);  // temp 2345, low byte
    EXPECT_EQ(buf[5], 0x09);  // temp 2345, high byte
    EXPECT_EQ(buf[6], 0x1C);  // pressure 99612, byte 0
    EXPECT_EQ(buf[7], 0x85);  // pressure 99612, byte 1
    EXPECT_EQ(buf[8], 0x01);  // pressure 99612, byte 2
    EXPECT_EQ(buf[9], 0x00);  // pressure 99612, byte 3
    EXPECT_EQ(buf[10], 0x13);  // crc8 over bytes 0..9
}

TEST(RoundTrip, PositiveValues) {
    const TelemetryPacket original = MakeSamplePacket();
    uint8_t buf[kPacketSize];
    telemetry::serialize(original, buf);

    TelemetryPacket parsed;
    ASSERT_TRUE(telemetry::deserialize(buf, kPacketSize, parsed));
    EXPECT_EQ(parsed.magic, original.magic);
    EXPECT_EQ(parsed.version, original.version);
    EXPECT_EQ(parsed.seq, original.seq);
    EXPECT_EQ(parsed.temp_c_x100, original.temp_c_x100);
    EXPECT_EQ(parsed.pressure_pa, original.pressure_pa);
}

TEST(RoundTrip, NegativeTemperature) {
    TelemetryPacket original = MakeSamplePacket();
    original.temp_c_x100 = -540;  // -5.40 C

    uint8_t buf[kPacketSize];
    telemetry::serialize(original, buf);

    TelemetryPacket parsed;
    ASSERT_TRUE(telemetry::deserialize(buf, kPacketSize, parsed));
    EXPECT_EQ(parsed.temp_c_x100, -540);
}

TEST(RoundTrip, MaxSeqAndPressureBoundary) {
    TelemetryPacket original = MakeSamplePacket();
    original.seq = 0xFFFF;
    original.pressure_pa = 0xFFFFFFFF;

    uint8_t buf[kPacketSize];
    telemetry::serialize(original, buf);

    TelemetryPacket parsed;
    ASSERT_TRUE(telemetry::deserialize(buf, kPacketSize, parsed));
    EXPECT_EQ(parsed.seq, 0xFFFF);
    EXPECT_EQ(parsed.pressure_pa, 0xFFFFFFFFu);
}

TEST(Deserialize, RejectsTruncatedBuffer) {
    const TelemetryPacket original = MakeSamplePacket();
    uint8_t buf[kPacketSize];
    telemetry::serialize(original, buf);

    TelemetryPacket parsed;
    EXPECT_FALSE(telemetry::deserialize(buf, kPacketSize - 1, parsed));
}

TEST(Deserialize, RejectsNullBuffer) {
    TelemetryPacket parsed;
    EXPECT_FALSE(telemetry::deserialize(nullptr, kPacketSize, parsed));
}

TEST(Deserialize, RejectsWrongMagic) {
    const TelemetryPacket original = MakeSamplePacket();
    uint8_t buf[kPacketSize];
    telemetry::serialize(original, buf);
    buf[0] = 0x00;  // foreign transmitter / garbage

    TelemetryPacket parsed;
    EXPECT_FALSE(telemetry::deserialize(buf, kPacketSize, parsed));
}

TEST(Deserialize, RejectsWrongVersion) {
    const TelemetryPacket original = MakeSamplePacket();
    uint8_t buf[kPacketSize];
    telemetry::serialize(original, buf);
    buf[1] = kProtocolVersion + 1;

    TelemetryPacket parsed;
    EXPECT_FALSE(telemetry::deserialize(buf, kPacketSize, parsed));
}

TEST(Deserialize, RejectsCorruptedPayload) {
    const TelemetryPacket original = MakeSamplePacket();
    uint8_t buf[kPacketSize];
    telemetry::serialize(original, buf);
    buf[5] ^= 0xFF;  // flip bits in temp_c_x100's high byte, crc8 now stale

    TelemetryPacket parsed;
    EXPECT_FALSE(telemetry::deserialize(buf, kPacketSize, parsed));
}

TEST(Validate, RejectsUnknownMagic) {
    TelemetryPacket packet = MakeSamplePacket();
    packet.magic = 0x00;
    EXPECT_FALSE(telemetry::validate(packet));
}

TEST(Validate, RejectsUnknownVersion) {
    TelemetryPacket packet = MakeSamplePacket();
    packet.version = kProtocolVersion + 1;
    EXPECT_FALSE(telemetry::validate(packet));
}

TEST(Validate, RejectsCrcMismatch) {
    TelemetryPacket packet = MakeSamplePacket();
    packet.crc8 = 0x00;  // wrong for this payload
    EXPECT_FALSE(telemetry::validate(packet));
}
