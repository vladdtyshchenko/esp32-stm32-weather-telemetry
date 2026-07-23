# Project Status

Курсор поточного стану проєкту. Перезаписується щосесії/мілстоуна — на відміну від git log НЕ append-only.

## Поточний стан

- Стадія: мілстоун 2 (STM32 toolchain) завершено на гілці `milestone-2-stm32-toolchain`, готовий до PR і мержу в `main`.
- Що зроблено: CubeMX → CMake проєкт у `firmware/stm32-hub/` (NUCLEO-F401RE, Toolchain/IDE: CMake, не CubeIDE); GPIO-логіка (LD2/PA5 перемикається по кнопці B1/PC13) перевірена на реальній платі двома шляхами — дебаг-сесія (Cortex-Debug, F5, брейкпоінт спрацював) і окрема заливка без дебагера (VS Code task "Flash only" через `openocd ... program ... reset exit`, шорткат F6). `build-stm32` job доданий у CI (CMake + ARM's official toolchain release 14.2.Rel1 + Ninja); локально еквівалентні команди (`cmake --preset Debug && cmake --build --preset Debug`) пройшли, сам job у GitHub Actions ще не запускався — підтвердиться при відкритті PR.
- Відоме відхилення від spec.md §9 ("three green CI jobs") звужується: тепер 2/3 реальні (`host-tests`, `build-stm32`), `build-esp32` з'явиться на мілстоуні 3.
- Локальний тулінг розробника: `cmake`, `gh`, `arm-none-eabi-gcc` (Arm GNU Toolchain 14.2.Rel1, офіційна ARM-збірка), `OpenOCD`, розширення VS Code Cortex-Debug + CMake Tools — все встановлено й перевірено. `platformio` — ще ні, ставиться на мілстоуні 3.
- Наступний крок: мілстоун 3 — ESP32 skeleton (PlatformIO проєкт, BMP280-покази в serial), нова feature-гілка. Сам PlatformIO-проєкт створює власник через IDE (див. spec.md розділ 9, п.3).

## Примітка

Детальна історія рішень і прогресу — git log і опис PR кожного мілстоуна, не тут.
