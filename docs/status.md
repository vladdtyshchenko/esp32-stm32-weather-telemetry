# Project Status

Курсор поточного стану проєкту. Перезаписується щосесії/мілстоуна — на відміну від git log НЕ append-only.

## Поточний стан

- Стадія: мілстоун 1 (repo scaffold + CI skeleton) змерджено в `main` (PR #1, 2026-07-23). Репозиторій на GitHub: `vladdtyshchenko/esp32-stm32-weather-telemetry` (приватний, зробити публічним при відправці резюме).
- Що зроблено: структура директорій за `spec.md` §8 (`firmware/common/telemetry`, `firmware/esp32-sensor-node`, `firmware/stm32-hub` — свідомо порожні заглушки, `.gitkeep`; реальні PlatformIO/CubeMX-проєкти приходять на мілстоунах 3/2, не автогенеруються заздалегідь); `test/` — робочий GoogleTest-скелет (CMake `FetchContent`, тег `v1.15.2`); `.github/workflows/ci.yml` з job `host-tests` (зелений і на PR, і на `main`).
- Відоме й прийняте відхилення від букви спеки: мілстоун 1 у `spec.md` §9 описаний як "three green CI jobs" — зараз реально зелений лише один (`host-tests`); `build-esp32`/`build-stm32` з'являться разом з мілстоунами 3/2, коли буде що збирати. Рішення свідоме, `spec.md` не редагували.
- Локальний тулінг розробника: `cmake` і `gh` (CLI) встановлені й авторизовані. `arm-none-eabi-gcc` і `platformio` — ще ні, ставляться саме на мілстоунах 2/3, де вперше реально знадобляться.
- Наступний крок: мілстоун 2 — STM32 toolchain (CubeMX→CMake, blink, Cortex-Debug proven), нова feature-гілка. `.ioc` + CMake-проєкт створює власник сам через CubeMX/IDE (див. `spec.md` розділ 9, п.2).

## Примітка

Детальна історія рішень і прогресу — git log і опис PR кожного мілстоуна, не тут.
