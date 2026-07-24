# Project Status

Курсор поточного стану проєкту. Перезаписується щосесії/мілстоуна — на відміну від git log НЕ append-only.

## Поточний стан

- Стадія: мілстоун 4 (`common/telemetry`) завершено на гілці `milestone-4-common-telemetry`, PR #4 відкрито, усі три CI job зелені (`host-tests`, `build-stm32`, `build-esp32`).
- Що зроблено: `firmware/common/telemetry/telemetry_packet.{h,cpp}` — `TelemetryPacket` (11 байт, spec.md §3.2), ручне побайтне serialize/deserialize (без packed struct/memcpy — незалежно від compiler padding між ESP32/STM32 тулчейнами), бітовий CRC8 (CRC-8/SMBUS). 14 GoogleTest тестів (`test/telemetry_packet_test.cpp`) — round-trip, CRC8-вектор, truncated/foreign/corrupted/version-mismatch rejection. Підключено в усі три споживачі: host-тести (CMake), STM32 hub (CMake `add_subdirectory`, вперше увімкнено C++ у цьому проєкті), ESP32 node (PlatformIO `lib_extra_dirs`, поки лише wiring без реального використання пакета).
- Наступний крок: мілстоун 5 — Radio link (RF24 на ESP32 → власний NRF24-драйвер на STM32), включно з `radio_config.h` (свідомо відкладений з мілстоуна 4) — нова feature-гілка.

## Примітка

Детальна історія рішень і прогресу — git log і опис PR кожного мілстоуна, не тут.
