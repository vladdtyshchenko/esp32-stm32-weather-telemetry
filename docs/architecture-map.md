---
status: current
mode: current
updated_at: "2026-11-28"
reflects_commit: "74b66af"
language: "C++17 and C11 on STM32, Arduino C++ on ESP32"
build_cmd: "(cd firmware/esp32-sensor-node && pio run) && (cd firmware/stm32-hub && cmake --preset Debug && cmake --build --preset Debug)"
test_cmd: "cmake -S test -B test/build && cmake --build test/build && ctest --test-dir test/build --output-on-failure"
lint_cmd: ""
migration_tool: ""
frontend: "ST7735S TFT with a handwritten C++ renderer"
---

# Architecture map — Embedded Portfolio

Current-state survey of Wireless Weather Telemetry. The map describes the firmware at the revision in `reflects_commit`.

## Stack

- **ESP32 node.** ESP32 DOIT DevKit V1 runs Arduino under PlatformIO. The platform and framework have no explicit version pins. Library constraints are Adafruit BMP280 ^2.6.8 and RF24 ^1.6.1. [PlatformIO configuration](../firmware/esp32-sensor-node/platformio.ini#L11)
- **STM32 hub.** NUCLEO-F401RE firmware uses C11 and C++17, CMake 3.22+, Ninja, STM32Cube FW_F4 V1.28.3, FreeRTOS 10.3.1 through CMSIS-RTOS v2, and FatFs R0.12c. CI uses Arm GNU 14.2.Rel1. [CMake](../firmware/stm32-hub/CMakeLists.txt#L1), [CubeMX configuration](../firmware/stm32-hub/stm32-hub.ioc#L172), [RTOS version](../firmware/stm32-hub/Middlewares/Third_Party/FreeRTOS/Source/include/task.h#L46), [FatFs version](../firmware/stm32-hub/Middlewares/Third_Party/FatFs/src/ff.h#L2), [CI](../.github/workflows/ci.yml#L24)
- **Host tests.** Native CMake and CTest use GoogleTest 1.15.2 via FetchContent. CI has separate node-build, hub-build and host-test jobs. On-target testing is manual. [Host test configuration](../test/CMakeLists.txt#L7), [CI](../.github/workflows/ci.yml#L9), [test scope](spec.md#L266)

## C4 — system as it is

```mermaid
C4Context
    title Wireless Weather Telemetry system context
    Person(operator, "Operator", "Reads live measurements and inspects logs")
    System(telemetry, "Wireless Weather Telemetry", "Measures temperature and pressure and reports link health")
    Rel(operator, telemetry, "Reads the TFT and inspects CSV logs")
```

```mermaid
C4Container
    title Wireless Weather Telemetry containers
    Person(operator, "Operator", "Reads live and logged telemetry")
    System_Boundary(telemetry, "Wireless Weather Telemetry") {
        Container(node, "ESP32 sensor node", "Arduino and PlatformIO", "Reads the BMP280 and sends telemetry")
        Container(hub, "STM32 hub", "STM32 HAL and FreeRTOS", "Validates samples, updates the TFT and writes logs")
        ContainerDb(card, "Removable microSD", "FAT via FatFs", "Stores numbered CSV logs")
    }
    Rel(node, hub, "Sends the shared telemetry packet", "NRF24L01 Enhanced ShockBurst")
    Rel(hub, card, "Writes snapshots", "SPI3")
    Rel(operator, hub, "Reads live data on the TFT and diagnostics over UART")
    Rel(operator, card, "Reads CSV logs from the card")
```

The BMP280 is on the sensor node. Hub SPI1 serves the NRF24L01, SPI2 the ST7735S, and SPI3 the separate microSD module. The portable telemetry library is linked into firmware and exercised by native tests. [Hardware wiring](../README.md#L134), [shared contract](spec.md#L78)

## Module inventory

| Module | Path | Layers | Wired at | Responsibility |
|---|---|---|---|---|
| Shared telemetry | `firmware/common/telemetry/` | Portable contract and codec | [Node PlatformIO](../firmware/esp32-sensor-node/platformio.ini#L16), [hub CMake](../firmware/stm32-hub/CMakeLists.txt#L44) | Packet fields, byte layout, CRC8 and radio configuration |
| ESP32 node | `firmware/esp32-sensor-node/` | Arduino entry point and library adapters | [Node setup and loop](../firmware/esp32-sensor-node/src/main.cpp#L23) | Sample BMP280, serialize and transmit |
| STM32 hub | `firmware/stm32-hub/` | Generated Core/HAL and middleware, handwritten app tasks and peripheral drivers | [Task creation](../firmware/stm32-hub/Core/Src/freertos.c#L210), [application initialization](../firmware/stm32-hub/app/app.cpp#L8), [build sources](../firmware/stm32-hub/CMakeLists.txt#L52) | Receive and publish telemetry, draw the dashboard, log over UART and microSD |
| Native tests | `test/` | GoogleTest harness and packet tests | [Test build](../test/CMakeLists.txt#L19) | Verify the portable contract and malformed input handling |

## Conventions (cited — the rules a new feature must match)

- **Module wiring / registration.** Hub C++ application functions sit behind CubeMX-generated task entry points. The application initializes the display and radio, and task-specific code lives under `app/`. [RTOS wrappers](../firmware/stm32-hub/Core/Src/freertos.c#L234), [initialization](../firmware/stm32-hub/app/app.cpp#L8)
- **Error handling.** A failed FatFs operation reports a UART diagnostic and lets the dedicated logger handle retries. The display and radio continue on their own tasks. [Logger failure reporting](../firmware/stm32-hub/app/sd_logger_task.cpp#L132), [degraded behavior](spec.md#L201)
- **IDs.** The wire packet uses a 16-bit sequence number for loss tracking, and validates magic, version and CRC8. [Packet contract](../firmware/common/telemetry/telemetry_packet.h#L8), [receiver gap handling](../firmware/stm32-hub/app/radio_rx_task.cpp#L54)
- **Persistence / DB access.** The SD logger task owns FatFs calls. The card driver and disk glue sit underneath it, and FatFs reentrancy is disabled. [Logger mount](../firmware/stm32-hub/app/sd_logger_task.cpp#L245), [FatFs configuration](../firmware/stm32-hub/FATFS/Target/ffconf.h#L240)
- **Migrations.** The documented persistent format is a numbered CSV log with a fixed header and no database migration workflow. [Log contract](spec.md#L158)
- **Tests.** Host tests cover codec and CRC cases with GoogleTest and run via CTest. Firmware verification on the boards is manual. [Test cases](../test/telemetry_packet_test.cpp#L24), [testing contract](spec.md#L266)
- **Inter-module communication.** Hub tasks share the latest telemetry through a mutex-protected snapshot, queue UART messages and wake the receiver through a binary semaphore from EXTI. [Snapshot](../firmware/stm32-hub/app/telemetry_state.cpp#L16), [RTOS objects](../firmware/stm32-hub/Core/Src/freertos.c#L182), [radio EXTI handoff](../firmware/stm32-hub/app/radio_rx_task.cpp#L120)
- **UI / styling.** The display task lays out an RGB565 screen with compile-time positions, color and font-scale constants. [Display constants](../firmware/stm32-hub/app/display_task.cpp#L27)

## Datastores

| Store | Engine | Accessed via | Notes |
|---|---|---|---|
| Removable telemetry archive | FAT via FatFs | SD logger on SPI3, with its own SD card driver and disk glue | Numbered `LOG_NNNN.CSV` files, one synced row per log interval. Time is hub uptime. [Log format](spec.md#L151), [row sync](../firmware/stm32-hub/app/sd_logger_task.cpp#L334) |
| Latest telemetry | Volatile RAM | `app_telemetry_publish` and `app_telemetry_snapshot` | Latest sample, age and counters are exchanged as a consistent snapshot. [State](../firmware/stm32-hub/app/telemetry_state.cpp#L16) |

## Frontend / UI foundation

- **Renderer and primitives.** `St7735Display` owns 128×160 panel drawing with fill, rectangle and text primitives. Text uses the fixed 5×7 bitmap font and integer scaling. [Driver API](../firmware/stm32-hub/st7735/st7735_display.h#L29), [font](../firmware/stm32-hub/st7735/font5x7.h)
- **Design values and layout.** The dashboard has values, link status and service information. It uses local RGB565 colors, coordinates and font scales, with compile-time checks for fixed-width fields. [UI contract](spec.md#L185), [layout and fit checks](../firmware/stm32-hub/app/display_task.cpp#L27)
- **State and update.** The display task redraws at one-second intervals using the telemetry snapshot and the logger's published SD state. [Display refresh](../firmware/stm32-hub/app/display_task.cpp#L245), [task contract](spec.md#L38)
- **Closest UI precedent.** The service line uses a fixed-width field, a semantic status color and the shared text primitive. [Service renderer](../firmware/stm32-hub/app/display_task.cpp#L234)

## Where things live / closest precedents

- Hub peripheral and task work follows the pairing of the NRF24 driver with the radio receive task. [Driver receive](../firmware/stm32-hub/nrf24/nrf24_receiver.cpp#L143), [task entry](../firmware/stm32-hub/app/radio_rx_task.cpp#L107)
- TFT drawing behavior lives in the ST7735 driver. Dashboard presentation follows the display task's frame and value renderers. [Text primitive](../firmware/stm32-hub/st7735/st7735_display.cpp#L155), [dashboard drawing](../firmware/stm32-hub/app/display_task.cpp#L149)
- Card recovery and persistent writes follow the logger's mount and sync paths. [Mount](../firmware/stm32-hub/app/sd_logger_task.cpp#L245), [sync](../firmware/stm32-hub/app/sd_logger_task.cpp#L334)

## Constraints & known tech-debt

- The project expects headless hub builds and keeps CubeMX for peripheral configuration. A milestone follows feature branch, pull request, review and merge. [Project conventions](../CLAUDE.md#L15)
- The TFT backlight uses active-high GPIO on PA8 and turns on after initialization. `drawText()` skips glyphs that do not fit, and the MVP defers PWM, partial-glyph clipping and word wrapping. [Backlight pin](../firmware/stm32-hub/stm32-hub.ioc#L96), [initialization](../firmware/stm32-hub/st7735/st7735_display.cpp#L72), [deferred TFT work](spec.md#L242)
- SD failures must leave live reception and rendering available. The separate SPI microSD module is required for the documented hardware setup. [Failure contract](spec.md#L201), [hardware findings](../README.md#L201)
- The radio receive result conflates empty FIFO, SPI errors and packet rejection, which limits rejection counting and can stop a FIFO drain early. [Known status](status.md#L14)

## Reconciliation with the authored architecture doc

The module layout and toolchain match [CLAUDE.md](../CLAUDE.md#L3). The architecture, wire and logging contracts, and the documented receive limitation match [the project specification](spec.md#L21) and [project status](status.md#L5). Those documents remain the authored sources for their respective contracts.
