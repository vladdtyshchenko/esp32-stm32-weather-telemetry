#include <Arduino.h>
#include <Wire.h>
#include <RF24.h>
#include <Adafruit_BMP280.h>
#include "telemetry_packet.h"
#include "radio_config.h"

namespace {
  constexpr uint32_t kSensorIntervalMs = 2000;  // spec.md §3.4 SENSOR_INTERVAL
  constexpr uint32_t kHaltLoopDelayMs = 1000;  // sensor init failed, block forever
  constexpr uint8_t kBmp280Address = 0x76;
  constexpr uint8_t kSdaPin = 21;
  constexpr uint8_t kSclPin = 22;
  constexpr uint8_t kCePin = 4;
  constexpr uint8_t kCsnPin = 5;

  Adafruit_BMP280 bmp;
  RF24 radio(kCePin, kCsnPin);
  uint16_t seq = 0;
  uint16_t failCount = 0;
}  // namespace

void setup() {
  Serial.begin(115200);
  Wire.begin(kSdaPin, kSclPin);

  if (!bmp.begin(kBmp280Address)) {
    Serial.println("BMP280 not found");
    while (true) {
      delay(kHaltLoopDelayMs);
    }
  }

  if (!radio.begin()) {
    Serial.println("RF24 not found");
    while (true) {
      delay(kHaltLoopDelayMs);
    }
  }
  radio.setChannel(telemetry::kRadioChannel);
  radio.setDataRate(RF24_1MBPS);
  radio.setCRCLength(RF24_CRC_16);
  radio.setAutoAck(telemetry::kAutoAckEnabled);
  radio.setRetries(telemetry::kAutoRetransmitDelay, telemetry::kAutoRetransmitCount);
  radio.setPayloadSize(telemetry::kPacketSize);
  radio.openWritingPipe(telemetry::kPipeAddress);
  radio.stopListening();
  radio.printPrettyDetails();
}

void loop() {
  float temp_c = bmp.readTemperature();
  float pressure_pa = bmp.readPressure();

  Serial.print("temp_c=");
  Serial.print(temp_c, 2);
  Serial.print(" pressure_pa=");
  Serial.println(pressure_pa, 0);

  telemetry::TelemetryPacket packet;
  packet.temp_c_x100 = static_cast<int16_t>(lroundf(temp_c * 100.0f));
  packet.pressure_pa = static_cast<uint32_t>(lroundf(pressure_pa));
  packet.seq = seq++;  // uint16_t, wraps naturally — fine, hub derives loss from the delta
  uint8_t buf[telemetry::kPacketSize];
  telemetry::serialize(packet, buf);
  bool writeOk = radio.write(buf, telemetry::kPacketSize);
  if (!writeOk) {
    ++failCount;
  }
  Serial.print("seq=");
  Serial.print(packet.seq);
  Serial.print(" write_ok=");
  Serial.print(writeOk);
  Serial.print(" failCount=");
  Serial.println(failCount);

  delay(kSensorIntervalMs);
}
