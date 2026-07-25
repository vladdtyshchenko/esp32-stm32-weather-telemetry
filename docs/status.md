# Project Status

Курсор поточного стану проєкту. Перезаписується щосесії/мілстоуна — на відміну від git log НЕ append-only.

## Поточний стан

- Стадія: мілстоун 5 (Radio link) завершено на гілці `milestone-5-radio-link`, PR готується до відкриття.
- Що зроблено: `firmware/common/telemetry/radio_config.h` — контракт радіо-конфігу (channel, data rate, auto-ack/retries, pipe address), спільний для обох прошивок. ESP32 (`firmware/esp32-sensor-node`): RF24 (ecosystem lib), TX-роль, будує `TelemetryPacket` з BMP280-показів щоцикл, `radio.write()` з лічильником відмов (без софтверних ретраїв). STM32 (`firmware/stm32-hub`): власний register-level NRF24-драйвер (`nrf24/nrf24_receiver.{h,cpp}`) поверх SPI1/HAL — ручні SPI-команди (`R_REGISTER`/`W_REGISTER`/`R_RX_PAYLOAD`), presence-check чіпа при ініціалізації, `FIFO_STATUS`-based drain при кількох пакетах у черзі. `app/app.{h,cpp}` — тонкий C++-шар, що конструює драйвер і друкує прийняті пакети в UART (VCP); `main.c` лишається тонким оркестратором (`app_init()`/`app_loop()`). Перевірено наживо на залізі: пакети з ESP32 видно в UART-логу хаба з коректними `seq`/`temp_c`/`pressure_pa`.
- Відоме на майбутнє: NRF24 hardware auto-retry (втрачений ACK) може продублювати `seq` на прийомі — дедуплікація свідомо відкладена до мілстоуна 9 (задокументовано в `docs/spec.md` §3.2/§9).
- Наступний крок: мілстоун 6 — FreeRTOS skeleton на хабі (tasks/queues/priorities), прийом радіо переноситься в task — нова feature-гілка.

## Примітка

Детальна історія рішень і прогресу — git log і опис PR кожного мілстоуна, не тут.
