# Project Status

Курсор поточного стану проєкту. Перезаписується щосесії/мілстоуна — на відміну від git log НЕ append-only.

## Поточний стан

- Стадія: мілстоун 3 (ESP32 skeleton) завершено на гілці `milestone-3-esp32-skeleton`, готовий до PR і мержу в `main`.
- Що зроблено: PlatformIO-проєкт у `firmware/esp32-sensor-node/` (ESP32 DevKit V1, `esp32doit-devkit-v1`, Arduino framework), створений власником через VS Code/PlatformIO extension. BMP280 підключений по I2C (`SDA`=GPIO21, `SCL`=GPIO22, явний `Wire.begin(sda, scl)`, адреса `0x76`, бібліотека `adafruit/Adafruit BMP280 Library`); `main.cpp` кожні `SENSOR_INTERVAL` (2s) читає температуру й тиск і друкує в serial — перевірено на реальному сенсорі, значення адекватні й реагують на тепло пальця (temp зростає з ~26.5°C до ~28.5°C). `build-esp32` job доданий у CI (`pip install platformio` + `pio run`); сам job у GitHub Actions ще не запускався — підтвердиться при відкритті PR.
- Відоме відхилення від spec.md §9 ("three green CI jobs") закрито: всі три job тепер реальні (`host-tests`, `build-stm32`, `build-esp32`).
- Свідомо поза межами цього мілстоуна: фіксовано-крапкове представлення (`temp_c_x100`, `pressure_pa` як `uint32`) і сам пакет — приходять на мілстоуні 4 (`common/telemetry`), тут значення друкуються як float "для очей".
- Наступний крок: мілстоун 4 — `common/telemetry` (пакет + CRC8 + GoogleTest в CI), нова feature-гілка.

## Примітка

Детальна історія рішень і прогресу — git log і опис PR кожного мілстоуна, не тут.
