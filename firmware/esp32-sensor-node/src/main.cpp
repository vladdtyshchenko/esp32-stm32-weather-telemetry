#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BMP280.h>
// No usage yet — forces PlatformIO's Library Dependency Finder to build
// common/telemetry now; real usage arrives with the Radio-link milestone.
#include "telemetry_packet.h"

namespace {
  constexpr uint32_t kSensorIntervalMs = 2000;  // spec.md §3.4 SENSOR_INTERVAL
  constexpr uint32_t kHaltLoopDelayMs = 1000;  // sensor init failed, block forever
  constexpr uint8_t kBmp280Address = 0x76;
  constexpr int kSdaPin = 21;
  constexpr int kSclPin = 22;

  Adafruit_BMP280 bmp;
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
}

void loop() {
  float temp_c = bmp.readTemperature();
  float pressure_pa = bmp.readPressure();

  Serial.print("temp_c=");
  Serial.print(temp_c, 2);
  Serial.print(" pressure_pa=");
  Serial.println(pressure_pa, 0);

  delay(kSensorIntervalMs);
}
