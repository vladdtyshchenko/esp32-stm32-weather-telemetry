# Project Status

Курсор поточного стану проєкту. Перезаписується щосесії/мілстоуна — на відміну від git log НЕ append-only.

## Поточний стан

- Стадія: мілстоун 3 (ESP32 skeleton) змержено в `main` (PR #3). Починається мілстоун 4.
- Мілстоун 4 — `common/telemetry` (пакет + CRC8 + GoogleTest в CI), ще не почато: `firmware/common/telemetry/` містить лише `.gitkeep`, `test/` — лише scaffold-тест (`smoke_test.cpp`) з мілстоуна 1.
- Наступний крок: спроєктувати `TelemetryPacket` (layout, serialize/deserialize, CRC8) за spec.md §3.2 і узгодити з власником перед записом коду, потім host-тести (GoogleTest) і підключення бібліотеки в обидва firmware-проєкти (PlatformIO `lib_extra_dirs`, CMake `add_subdirectory`) — нова feature-гілка `milestone-4-common-telemetry`.

## Примітка

Детальна історія рішень і прогресу — git log і опис PR кожного мілстоуна, не тут.
