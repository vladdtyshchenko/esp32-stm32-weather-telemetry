# Wireless Weather Telemetry — ESP32 → STM32

[![CI](https://github.com/vladdtyshchenko/esp32-stm32-weather-telemetry/actions/workflows/ci.yml/badge.svg)](https://github.com/vladdtyshchenko/esp32-stm32-weather-telemetry/actions/workflows/ci.yml)

A two-microcontroller telemetry system. A remote **ESP32 sensor node** reads temperature
and pressure from a BMP280 and transmits them over a 2.4 GHz NRF24L01 link. An
**STM32 hub** (NUCLEO-F401RE, FreeRTOS) receives the packets, renders live values and
link health on a TFT, and archives a periodic snapshot to a microSD card as CSV.

The split is deliberate: the node leans on the Arduino ecosystem, while everything on the
hub — the radio, the display, and the SD card — is driven by hand-written register-level
C++ drivers on top of the ST HAL.

![The hub: NUCLEO-F401RE, ST7735S TFT, microSD module and NRF24L01](docs/media/hub.jpg)

## Demo

https://github.com/user-attachments/assets/559bd512-023e-4580-a729-beacaeec6d6e

One minute, every failure path in the spec, in order:

| Time | What happens | What the screen does |
|---|---|---|
| Cold start | Hub powered, sensor node off | Temperature and pressure show dashes — the hub has never received a packet and refuses to invent one |
| Node on | ESP32 powered up | Values go live, `OK` in green, the `RX:` counter climbs |
| Node off | ESP32 powered down | Link status turns red and counts the silence: `STALE (12s)`. The last values stay on screen, but they are no longer labeled fresh |
| Card out | microSD pulled mid-run | Service line turns `SD:ERR` — radio and display never stall waiting for it |
| Card back in | microSD reinserted | Back to `SD:OK` within one log interval, and the run continues in a **new** `LOG_NNNN.CSV` |

The clip above is a compressed copy sized for GitHub's inline player; the full-quality
original is committed at [`docs/media/demo.mp4`](docs/media/demo.mp4).

## What it does

- **Radio link** — fixed 11-byte binary packets, hardware auto-ack (Enhanced ShockBurst),
  application-level CRC8 on top of the radio's own CRC16.
- **Loss and duplicate accounting** — the hub derives loss % from `seq` gaps and rejects a
  repeated `seq` as a duplicate rather than counting it as a new reading.
- **Staleness is explicit** — after `STALE_THRESHOLD` of silence the UI says so, in red,
  with the elapsed seconds. Stale data is never presented as fresh.
- **CSV archive on microSD** — one file per successful mount, one snapshot row per
  `LOG_INTERVAL`, `f_sync()` after every row.
- **Graceful degradation** — a missing, swapped, or failing card costs exactly one log row
  and one mount attempt per interval. Reception and rendering are unaffected.

## Architecture

```mermaid
flowchart LR
    subgraph node["ESP32 sensor node — PlatformIO / Arduino"]
        BMP["BMP280<br/>I²C"] --> LOOP["loop()<br/>every 2 s"]
        LOOP --> RF24["RF24 library<br/>SPI"]
    end

    RF24 -. "NRF24L01 · ch 108 · 1 Mbps<br/>auto-ack, 15 retries" .-> NRF["Own NRF24 driver<br/>SPI1 + EXTI"]

    subgraph hub["STM32 hub — NUCLEO-F401RE / FreeRTOS"]
        NRF --> RX["radioRxTask"]
        RX -->|"mutex-guarded<br/>snapshot"| STATE[("latest state<br/>+ link stats")]
        STATE --> DISP["displayTask"]
        STATE --> SDT["sdLoggerTask"]
        DISP --> TFT["Own ST7735S driver<br/>SPI2"]
        SDT --> SD["Own SD driver + diskio<br/>FatFs · SPI3"]
        RX -.->|"queue"| UART["loggerTask → USART2"]
    end
```

Five FreeRTOS tasks (CMSIS-RTOS v2). The decomposition exists so that SD latency can never
stall reception or rendering — that guarantee is structural, not a matter of tuning:

| Task | Priority | Stack | Period | Role |
|---|---|---|---|---|
| `radioRxTask` | AboveNormal | 2 KB | event-driven (EXTI) | Drain the radio FIFO, validate, publish the snapshot |
| `displayTask` | Normal | 2 KB | 1 s | Redraw the three UI zones from the snapshot |
| `heartbeatTask` | Normal | 512 B | 5 s | Liveness beat on UART |
| `loggerTask` | Low | 1 KB | queue-driven | Serialize UART debug output |
| `sdLoggerTask` | Low | 2 KB | 10 s | Owns **all** FatFs calls; mount, append, `f_sync` |

`_FS_REENTRANT` is 0 — FatFs does no locking internally, which is exactly why every `f_*`
call is confined to `sdLoggerTask`.

## Hand-written vs. taken

The point of the project is the hub side. The asymmetry is intentional.

| Component | Approach |
|---|---|
| NRF24L01 on STM32 | **Own C++ driver, register-level** — the centerpiece |
| ST7735S on STM32 | **Own C++ driver** — init sequence, fill/rect, 5×7 bitmap font with RGB565 foreground/background and integer scaling |
| SD card on STM32 | **Own block driver** implementing the SPI mode of the SD Physical Layer spec (CMD0 → CMD8 → ACMD41 → CMD58 → CMD16), plus **own `diskio` glue** and a logger task owning FatFs |
| FatFs | CubeMX middleware (user-defined mode) |
| NRF24L01 on ESP32 | Ecosystem RF24 library |
| BMP280 on ESP32 | Ecosystem Adafruit driver |

## Contracts

Everything both firmwares must agree on lives in `firmware/common/telemetry/` — pure
portable C++, no HAL or Arduino includes, consumed three ways: by the ESP32 build
(PlatformIO `lib_extra_dirs`), by the STM32 build (CMake `add_subdirectory`), and by the
host-side GoogleTest suite in CI.

**Telemetry packet** — 11 bytes, little-endian, fixed size:

| Field | Type | Bytes | Purpose |
|---|---|---|---|
| `magic` | `uint8` | 1 | Reject garbage and foreign traffic on the air |
| `version` | `uint8` | 1 | Protocol evolution |
| `seq` | `uint16` | 2 | Loss %, duplicate detection, node-restart detection |
| `temp_c_x100` | `int16` | 2 | Temperature in 1/100 °C |
| `pressure_pa` | `uint32` | 4 | Pressure in Pa, as the BMP280 produces it |
| `crc8` | `uint8` | 1 | Application-level integrity |

Fixed-point, not float: the contract stays independent of float ABI and is trivially
testable on the host. The wire layout is defined by `serialize()`/`deserialize()`, not by
struct layout — the struct is deliberately not `packed`.

**CSV log** — `LOG_NNNN.CSV`, 8.3 names, one file per successful mount:

```
uptime_s,temp_c,pressure_pa,seq,age_s
127,23.45,99612,412,1
137,,,,
```

`age_s` is seconds since the last received packet, so a row states plainly whether the
data is fresh. The second row above is what the logger writes when nothing has been heard:
empty fields rather than a skipped row, because a gap in the file would read as "the hub
was off", while an empty row proves it was running and hearing nothing.

**Timing** — `SENSOR_INTERVAL` 2 s, `STALE_THRESHOLD` 6 s, `LOG_INTERVAL` 10 s. There is no
real-time clock in the system: hub uptime is the only timebase, and all timestamps are
relative to it.

## Hardware

ESP32 DevKit V1 · NUCLEO-F401RE · 2× NRF24L01 · BMP280 · ST7735S 1.8" 128×160 TFT ·
standalone microSD SPI module.

![The sensor node: ESP32 DevKit V1, BMP280 and NRF24L01](docs/media/sensor-node.jpg)

**NRF24L01 → ESP32 DevKit V1** (VSPI):

| NRF24 | ESP32 |
|---|---|
| VCC | 3V3 — **not 5V** |
| GND | GND |
| CE | GPIO4 |
| CSN | GPIO5 |
| SCK | GPIO18 |
| MOSI | GPIO23 |
| MISO | GPIO19 |
| IRQ | not connected (the node is a bare polling loop) |

BMP280 shares the board's I²C: `SDA` = GPIO21, `SCL` = GPIO22, address `0x76`.

**NRF24L01 → NUCLEO-F401RE** (SPI1, 5.25 MHz, mode 0, software NSS):

| NRF24 | STM32 | Arduino header |
|---|---|---|
| VCC | 3.3V — **not 5V** | — |
| GND | GND | — |
| CE | PB4 | D5 |
| CSN | PB6 | D10 |
| MOSI | PA7 | D11 |
| MISO | PA6 | D12 |
| SCK | PA5 | D13 |
| IRQ | PC7 | D9 |

**ST7735S TFT → NUCLEO-F401RE** (SPI2, 10.5 MHz, write-only — MISO unused):

| TFT | STM32 |
|---|---|
| SCK | PB13 |
| SDA (MOSI) | PB15 |
| CS | PB12 |
| DC (A0) | PB14 |
| RST | PB1 |
| BL | PA8 |

**microSD module → NUCLEO-F401RE** (SPI3, 328 kHz for bring-up → 5.25 MHz for transfers):

| microSD | STM32 |
|---|---|
| SCK | PC10 |
| MISO | PC11 |
| MOSI | PC12 |
| CS | PD2 |

PB13–PB15, PB1, PC10–PC12 and PD2 are on the ST Morpho headers (CN7/CN10), not the Arduino
connectors. `PA13`/`PA14` are reserved for SWD and must never be reused.

**Decoupling is not optional.** Each NRF24 module needs a 10–100 µF electrolytic capacitor
across *its own* VCC/GND pins, physically as close to the module as possible — not merely
somewhere on the shared rail. TX current bursts reach ~115 mA, which browns out cheap
breakout boards. Both capacitors are visible in the photos.

Debug output is UART over the ST-Link VCP: USART2, 115200 8N1.

![Both nodes running](docs/media/bench.jpg)

## Hardware findings

Two problems that cost real bench time and are documented nowhere in the datasheets.

**1. The SD socket on the MSP1804 TFT module is unusable.** Card bring-up through it
succeeded every single time, but any block read killed the card: it accepted CMD17 with an
R1 of `0x00`, then held DO low and only recovered after the board's power was cycled — a
reset does not help, because the card's own supply never drops. Clock rate is not the
cause: reads failed identically at 328 kHz, a speed at which bring-up never once faltered.
The board leaves R5 (the MISO pull-up shown on its own schematic) unpopulated, and its
AMS1117 output carries 100 nF where the regulator's datasheet asks for 22 µF — on a rail
shared with the TFT. The same card and the same firmware give 20/20 reads through a
standalone microSD module. **Use a separate module.**

**2. CubeMX latches `disk_initialize`.** In ST's FatFs wrapper — not ChaN's original — the
user driver is called only while `disk.is_initialized[pdrv] == 0`, and the first success
sets that flag permanently; only `FATFS_LinkDriver()` clears it. A card swapped at runtime
therefore never comes up again: FatFs answers "already initialized", reads a card still in
native SD mode, returns `FR_DISK_ERR`, and stays that way until the MCU is reset. No
configuration option exists, because the latch lives in a layer that upstream FatFs does
not have. The fix is in the logger's `mount()` — bring the card up ourselves when it is not
up. `USER_initialize` was correspondingly reduced to *reporting* readiness rather than
establishing it.

## Build

**ESP32 node** — [PlatformIO](https://platformio.org/):

```bash
cd firmware/esp32-sensor-node
pio run              # build
pio run -t upload    # flash
pio device monitor   # 115200 baud
```

**STM32 hub** — CMake + `arm-none-eabi-gcc` (ARM GNU Toolchain 14.2.Rel1) + Ninja. CubeMX is
used for peripheral configuration only (`stm32-hub.ioc`); the build is headless so CI can
run it:

```bash
cd firmware/stm32-hub
cmake --preset Debug
cmake --build --preset Debug
```

The ELF lands in `build/Debug/`. Flash with STM32CubeProgrammer, `st-flash`, or the
Cortex-Debug VSCode launch configuration.

**RTOS-aware debugging.** The firmware carries the two pieces OpenOCD needs to enumerate
FreeRTOS tasks (`uxTopUsedPriority`) and to report worst-case stack use
(`configRECORD_STACK_HIGH_ADDRESS`), plus run-time stats clocked from TIM5 — so **TIM5 is
not available for application use**. None of that shows up until the debug configuration
asks for it, and `.vscode/launch.json` is gitignored because it holds machine-specific
absolute paths. Add to the Cortex-Debug configuration:

```json
"rtos": "FreeRTOS"
```

The task list, per-task states, stack peaks and CPU share then appear in the xRTOS panel
(`mcu-debug.rtos-views` extension, a separate install from Cortex-Debug).

**Host-side unit tests** — GoogleTest via CMake `FetchContent`, covering the shared
contract: serialize/deserialize round-trips, CRC8 vectors, and rejection of corrupted,
truncated and foreign packets:

```bash
cd test
cmake -S . -B build
cmake --build build
cd build && ctest --output-on-failure
```

All three run as independent jobs in GitHub Actions on every push and PR to `main`. There is
no hardware in CI; on-target verification is manual and recorded per milestone.

**Card requirements:** FAT16 or FAT32, already formatted. `_USE_MKFS` is 0, so the firmware
cannot format a card, and `_FS_EXFAT` is 0 — SDXC cards of 64 GB and up ship as exFAT out of
the box and must be reformatted to FAT32 first.

## Repository layout

```
embedded-porfolio/
├── README.md
├── docs/
│   ├── vision.md           — historical context (superseded by the spec)
│   ├── spec.md             — architecture and contracts, the source of truth
│   ├── status.md           — current-state cursor
│   └── media/              — photos and demo video
├── firmware/
│   ├── common/telemetry/   — shared contract library (pure C++)
│   ├── esp32-sensor-node/  — PlatformIO project
│   └── stm32-hub/          — CubeMX .ioc + CMake project
├── test/                   — host-side unit tests for common/
└── .github/workflows/ci.yml
```

The project was built as eleven milestones, one concept each, every one a feature branch →
PR → self-review → merge. `docs/spec.md` fixes the architecture and contracts;
implementation decisions (pins, registers, bus topology) were made per milestone and are
recorded in the PR descriptions.

## Scope

**Deliberately out of scope**, with the reasoning recorded in `docs/spec.md` §6: history
graphs on the TFT (pure rendering, no new concept) and multi-node support. Documented as
post-MVP: node-side store-and-forward buffering, ESP32 deep sleep, NTP time over Wi-Fi
(the only possible source of real timestamps here), a 250 kbps radio experiment, and PWM
backlight control — the backlight is already wired to a timer-capable pin so enabling it
needs no rewiring.

**Known limitations**, stated plainly rather than discovered by the next reader:

- Rejected packets (bad `magic`/`version`/CRC8) are dropped but not counted, though the
  spec calls for a counter.
- `Nrf24Receiver::receive()` returns the same `false` for an empty FIFO, an SPI fault, and a
  packet that was popped from the hardware FIFO but failed validation — so a garbage packet
  mid-queue ends the drain loop early. Fixing this and the counter above is one change:
  the return type.
- Log file numbering stops at `LOG_9999.CSV`; the logger then refuses rather than
  overwriting the oldest file.
- The received-packet counter on screen saturates at `99999+`, roughly 55 hours of
  continuous reception.
- Recovery from an interrupted block write cannot be exercised on the bench — the window is
  one millisecond of writing against ten seconds between rows, so a reset lands inside it
  about once in ten thousand tries. The handling is reasoned, not measured.
- `drawText()` issues one SPI transaction per glyph row: 287 where 17 would do. At one
  redraw per second it costs 9.4 ms and bothers nobody.
```
