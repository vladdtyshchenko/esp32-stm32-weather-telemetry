# Specification — Wireless Weather Telemetry (ESP32 + STM32)

Source of truth for architecture and contracts. Derived from `docs/vision.md` through a
grilling session (2026-07-23). Milestones are derived from the map at the end of this
document; implementation details (pins, registers, exact library versions) are decided
per milestone, not here.

## 1. Overview

A two-MCU wireless telemetry system, modeled on a realistic embedded pattern:
remote sensor node → base station with local display and logging.

- **ESP32 (sensor node)** — reads temperature and pressure from a BMP280, transmits
  packets over an NRF24L01 radio link.
- **STM32 (hub)** — receives packets over NRF24L01, shows live values and link status
  on a TFT (ST7735S 128x160), periodically logs snapshots to a microSD card.

Hardware: ESP32 DevKit V1, NUCLEO-F401RE, 2× NRF24L01 (2.4 GHz), BMP280,
ST7735S 1.8" TFT (SPI), microSD SPI module.

## 2. System architecture

### 2.1 Sensor node (ESP32)

- PlatformIO, Arduino framework, ecosystem libraries (RF24 for the radio, an
  ecosystem driver for BMP280). The node is intentionally the "thin" side.
- Loop: every `SENSOR_INTERVAL` read BMP280 → build packet → `radio.write()` with
  hardware auto-ack (Enhanced ShockBurst).
- On failed delivery (no ACK after hardware retries): increment a local failure
  counter and wait for the next scheduled cycle. No software retries, no buffering
  in MVP (buffering is the post-MVP store-and-forward feature).

### 2.2 Hub (STM32)

- NUCLEO-F401RE, FreeRTOS (CMSIS_V2), CubeMX (.ioc, peripheral config only) +
  CMake + arm-none-eabi-gcc. Continues the established convention: own C++ classes
  on top of HAL, thin orchestrator.
- Task decomposition, as built:

  | Task | Priority | Stack | Trigger | Role |
  |---|---|---|---|---|
  | `radioRxTask` | AboveNormal | 2 KB | EXTI semaphore | Drain the radio FIFO, validate, publish the latest sample + link statistics |
  | `displayTask` | Normal | 2 KB | 1 s | Refresh the TFT from the latest published state |
  | `heartbeatTask` | Normal | 512 B | 5 s | Liveness beat on UART |
  | `loggerTask` | Low | 1 KB | queue | Serialize UART debug output off the producing tasks |
  | `sdLoggerTask` | Low | 2 KB | `LOG_INTERVAL` | Write one log row; owns all FatFS calls so SD latency never blocks reception or rendering |

- Inter-task communication, as built: a **mutex-guarded snapshot** of the latest
  state (`telemetryStateMutex`), a **queue** for UART log messages (`logQueue`),
  and a **binary semaphore** posted from the radio's EXTI handler
  (`radioIrqSem`). One deliberate exception: the SD status the service line
  renders is a single value with one writer and one reader, published without a
  mutex. The snapshot needs one because it is several fields that must agree with
  each other — a fresh packet beside a stale tick would misstate the age — while a
  lone aligned value has nothing to be inconsistent with.
- Three SPI devices (NRF24, TFT, SD), resolved as **three separate SPI
  peripherals** rather than a shared bus with CS arbitration: SPI1 for the radio,
  SPI2 for the display, SPI3 for the card. The spec's requirement was only that
  arbitration must never let SD latency stall radio reception, which the task
  decomposition already guarantees; giving the card its own peripheral buys
  something further, namely that it can drop to 328 kHz for bring-up and rise to
  5.25 MHz for transfers without negotiating with anyone.
- UART (ST-Link VCP) is the debug/observability channel throughout, reusing the
  queue-based logger pattern from `rtos_stabilizer`.

### 2.3 Driver scope (what is hand-written vs taken)

| Component | Approach |
|---|---|
| NRF24L01 on STM32 | **Own C++ driver, register-level** — the centerpiece of the hub side |
| ST7735S on STM32 | **Own C++ driver, MVP scope**: init sequence, fill/rect, bitmap-font text with RGB565 foreground/background colors |
| SD/FAT on STM32 | **FatFS as CubeMX middleware** + own SD card driver over SPI (register-level, like the radio) + own thin `diskio` glue between them + own logger task owning all FatFS calls |
| NRF24L01 on ESP32 | Ecosystem RF24 library (deliberate asymmetry: node uses the ecosystem, hub is written from registers up) |
| BMP280 on ESP32 | Ecosystem driver library |

## 3. Contracts

### 3.1 Shared library `firmware/common/telemetry/`

Single source of truth for everything both firmwares must agree on. Pure portable
C++ (no HAL/Arduino includes, no dynamic allocation). Three consumers:

1. ESP32 firmware (via PlatformIO `lib_extra_dirs`)
2. STM32 firmware (via CMake `add_subdirectory`)
3. Host-side unit tests (native build in CI)

Contents: telemetry packet (layout + serialize/deserialize/validate + CRC8) and
radio configuration constants.

### 3.2 Telemetry packet

Fixed-size binary layout, little-endian, 11 bytes total (NRF24 payload
limit is 32):

| Field | Type | Bytes | Purpose |
|---|---|---|---|
| `magic` | `uint8` | 1 | reject garbage / foreign packets on the air |
| `version` | `uint8` | 1 | protocol evolution without breaking changes |
| `seq` | `uint16` | 2 | TX counter → hub derives loss and node restarts |
| `temp_c_x100` | `int16` | 2 | temperature in 1/100 °C (fixed-point, no floats in the contract) |
| `pressure_pa` | `uint32` | 4 | pressure in Pa, as produced by BMP280 |
| `crc8` | `uint8` | 1 | application-level integrity |

Design notes:

- Fixed-point instead of float: contract independent of float ABI/representation,
  trivially unit-testable on host.
- Application CRC8 on top of the radio's hardware CRC16 is deliberate: it catches
  *logical* mismatches (version skew, foreign transmitter on the same
  channel/address) and is exactly the hardware-independent logic CI exercises.
- No `node_id`: multi-node is not planned even post-MVP; `version` provides the
  extension path (YAGNI).
- The in-memory `TelemetryPacket` struct is intentionally **not** `packed`;
  the wire layout is defined explicitly by `serialize()`/`deserialize()`,
  not by struct layout. Use `kPacketSize` (not `sizeof(TelemetryPacket)`)
  for buffer/payload sizing.
- `seq` also serves duplicate detection, not just loss: NRF24's hardware
  auto-retry can redeliver the *same* packet if the node received the
  packet fine but the ACK was lost on the way back (discovered during
  milestone 5 hardware testing — the hub saw each `seq` arrive twice in
  a row). The hub must treat a repeated `seq` as a duplicate, not a new
  reading, when counting/displaying/logging (milestone 9). "Logging" here
  means the SD/CSV logger (milestone 10, §3.6) — the UART debug stream
  (§2.2) is deliberately left undeduplicated, for diagnostic visibility
  into raw radio behavior.

### 3.3 Radio configuration (part of the contract)

Both sides must match exactly, so these live in
`firmware/common/telemetry/radio_config.h` — mismatch is impossible by
construction. Every value below shipped unchanged from its nominal figure —
tuning them would not have changed the contract, and none needed it:

- Channel: **108** (2.508 GHz, above the Wi-Fi band)
- Data rate: **1 Mbps** (compatible with non-plus NRF24L01 modules; switching to
  250 kbps for sensitivity is a documented experiment once the link works)
- Payload: **fixed size, `kPacketSize` (11 bytes)** — no dynamic payload
- Auto-ack: **on**; hardware retries: 15, retry delay **1250 µs** (Enhanced ShockBurst)
- Pipe address: 5-byte constant in the same header

### 3.4 Timing constants

Named constants. All three shipped at their nominal values:

| Constant | Value | Meaning |
|---|---|---|
| `SENSOR_INTERVAL` | 2 s | node: measure + transmit period |
| `STALE_THRESHOLD` | 6 s | hub: link considered stale after this silence — the hub's own value, independent of `SENSOR_INTERVAL` in code; chosen to tolerate two missed transmit cycles at the nominal 2 s interval |
| `LOG_INTERVAL` | 10 s | hub: SD log row period |

### 3.5 Time source

MVP: **hub uptime** (seconds since hub boot) is the only timebase; there is no
real clock in the system. Log timestamps and `age` values are uptime-relative.
Post-MVP option: NTP over Wi-Fi on the ESP32 with an epoch field added to the
packet (via `version` bump) — the only source of real time in this system.

### 3.6 SD log format

- CSV with a header row; the logger writes a periodic *snapshot of the latest
  received state* every `LOG_INTERVAL` (not one row per packet):

  ```
  uptime_s,temp_c,pressure_pa,seq,age_s
  127,23.45,99612,412,1
  ```

- `temp_c` is decimal (converted from fixed-point on the hub) — the log is for
  humans/analysis.
- `seq` — last received packet number: loss and node restarts are visible from
  the log alone.
- `age_s` — seconds since the last received packet: a row honestly says whether
  data is fresh or the node is silent, instead of silently repeating stale values.
- File naming: **one file per successful mount**, `LOG_NNNN.CSV` (incremented by
  scanning the card) — normally one file per hub boot, but a failed row closes
  the file and the next mount takes the next number, so a card swapped or
  briefly failing mid-run splits that run across files. Either way uptime stays
  monotonic within a file, which is what the naming is for.
- A row logged before the first packet ever arrives carries the uptime and empty
  fields (`127,,,,`) rather than being skipped: a gap in the file would read as
  "the hub was off", while an empty row says it was running and hearing nothing.
- Flush policy: `f_sync()` after every row — at this rate it is cheap, and a
  power cut loses at most one row.

## 4. Display (MVP UI)

128x160 color TFT, three zones, no graphs:

1. **Values** — temperature and pressure, large font.
2. **Link status** — `OK` / `STALE (Ns)` derived from `STALE_THRESHOLD`; the
   screen never presents stale data as fresh. Color-coded: green OK, red STALE.
3. **Service line** — received-packet counter, loss % (derived from `seq` gaps),
   SD status. Three states rather than the two this spec originally fixed: the
   first `LOG_INTERVAL` after boot is neither `SD:OK` nor `SD:ERR`, because
   nothing has been attempted yet, so it reads `SD:INIT` in white before earning
   green or red.

RGB565 colored text (foreground/background) is part of the ST7735 driver scope
from the start; the UI uses color semantically, not decoratively.

## 5. Failure handling

| Failure | Behavior |
|---|---|
| Node: `radio.write()` returns false (no ACK) | Count it, wait for the next `SENSOR_INTERVAL` cycle. No extra retries (hardware already did 15), no buffering in MVP |
| Hub: no valid packet for `STALE_THRESHOLD` | UI shows `STALE (Ns)` in red; log rows carry growing `age_s` |
| Hub: garbage/foreign packet | Rejected by `magic`/`version`/CRC8 validation. **The counter is not implemented** — see the note below |
| Hub: SD absent / mount fails / write error | **Graceful degradation**: radio and display unaffected (independent tasks), service line shows `SD:ERR`, logger retries mount once per `LOG_INTERVAL` — reinserted card recovers automatically |

Telemetry-first philosophy: live data on screen matters more than the archive;
no SD failure may stall reception or rendering.

**Rejected-packet counting is deferred, deliberately.** The row above asked for
it and the MVP does not deliver it, so the reason belongs here rather than in a
reader's discovery. `Nrf24Receiver::receive()` returns the same `false` for an
empty FIFO, an SPI fault, and a payload that was popped from the hardware FIFO
but failed `deserialize()` — so there is no point in the code where a rejection
is distinguishable from nothing having arrived, and nowhere to put the
increment. Adding the counter therefore means changing that return type, which
is a driver contract change and a second consequence: a garbage packet mid-queue
currently ends the `while (radio.receive(packet))` drain early, so the two are
one fix. That is a code milestone, not the documentation pass this MVP closed
with — it is recorded as post-MVP in §6.

## 6. MVP / post-MVP boundary

**MVP:** everything above, with the one exception §5 names — the rejected-packet
counter, which moved to the list below.

**Post-MVP (documented, does not block MVP):**

- **Widen `Nrf24Receiver::receive()`'s return type**, and with it the
  rejected-packet counter §5 asks for. The two are one change: today a single
  `false` covers an empty FIFO, an SPI fault, and a validation failure, which
  both hides the rejection from any counter and truncates the drain loop when a
  garbage packet sits mid-queue. The natural first item of any next iteration.
- Store-and-forward: on failed delivery, buffer readings on a node-side SD module
  instead of dropping them.
- Power management: ESP32 deep sleep between measurements.
- NTP time: Wi-Fi + epoch in the packet (`version` bump), real timestamps in logs.
- 250 kbps radio experiment (sensitivity vs the 1 Mbps compatibility default).
- TFT backlight brightness control via PWM. The backlight pin is driven as a plain
  GPIO in MVP (on after init, off before); it is wired to a timer-capable pin at the
  ST7735 milestone so enabling PWM later needs no rewiring.
- Text layout in the ST7735 driver: MVP `drawText()` skips whole glyphs that do not
  fit the panel. Partial-glyph clipping and word wrapping are deliberately out of
  scope — every MVP string is short and positioned by hand, so the simpler rule is
  sufficient and its failure mode (a missing character) is obvious rather than
  corrupting the address window.

- Replace hand-written loops with STL algorithms where they express intent better.
  Candidates: `std::accumulate` for the CRC8 byte fold in `telemetry_packet.cpp`,
  `std::copy` / `std::equal` for field and buffer comparison in the host tests,
  `std::find_if` for node/record lookup on the hub, `std::all_of` for sensor range
  validation, `std::nth_element` for a median filter over a sample window (note it
  reorders its input, so it must run on a copy of the samples). None of these
  allocate: algorithms operate on a caller-owned range, so a `std::array` on the
  stack stays on the stack. Exceptions to avoid on the MCU are `std::stable_sort`,
  `std::stable_partition` and `std::inplace_merge` (may allocate a temporary
  buffer) and `std::function` predicates (allocates — pass a lambda instead). The
  real cost here is flash: one instantiation per element type.

Explicitly out of scope: history graphs on the TFT (pure rendering, no new
concept), multi-node support.

## 7. Testing & CI

- **Host-side unit tests**: GoogleTest (via CMake `FetchContent` + CTest) over
  `firmware/common/telemetry/` — serialize/deserialize round-trip, CRC8 vectors,
  rejection of corrupted/truncated/foreign packets, version handling.
- **CI (GitHub Actions)**: one workflow, three independent jobs, triggered on
  push and PRs to main:
  1. `build-esp32` — `pio run` in `firmware/esp32-sensor-node`
  2. `build-stm32` — CMake + arm-none-eabi-gcc (ARM's official release) in `firmware/stm32-hub`
  3. `host-tests` — native CMake/CTest/GoogleTest run over `firmware/common/`
- No flashing/HIL in CI (no hardware attached); on-target verification is manual,
  per milestone, as in the course convention.

## 8. Repository layout

```
embedded-porfolio/
├── README.md               — portfolio facade
├── docs/
│   ├── vision.md           — historical context (superseded by this spec)
│   ├── spec.md             — this document
│   ├── status.md           — current-state cursor, read first every session
│   └── media/              — photos and demo video for the README
├── firmware/
│   ├── common/telemetry/   — shared contract library (pure C++)
│   ├── esp32-sensor-node/  — PlatformIO project
│   └── stm32-hub/          — CubeMX .ioc + CMake project
├── test/                   — host-side unit tests for common/
└── .github/workflows/ci.yml
```

## 9. Milestone map

One milestone = one new concept, verified in isolation (convention proven in
`servo_pid` / `rtos_stabilizer`). Each milestone is a feature branch → PR →
self-review → merge. Order follows contract dependencies; detailed planning
(pins, steps) happens at the start of each milestone.

**All eleven are complete** — the list below is the record of what was built, not
a plan. Where an implementation decision differed from what this spec anticipated,
the spec has been corrected above rather than annotated here; the reasoning behind
each decision lives in its milestone's PR description.

1. **Repo scaffold + CI skeleton** — empty projects, three green CI jobs
2. **STM32 toolchain** — CubeMX→CMake, blink, Cortex-Debug proven (new convention de-risked)
3. **ESP32 skeleton** — PlatformIO project, BMP280 readings in serial
4. **`common/telemetry`** — packet + CRC8 + GoogleTest in CI (contract exists and is tested before any radio)
5. **Radio link** — RF24 on ESP32 → own NRF24 driver on STM32, received packets in UART log
6. **FreeRTOS skeleton on hub** — tasks/queues/priorities, radio reception moves into a task
7. **ST7735 driver** — init, fill/rect, colored text; verified with a test screen, no telemetry yet
8. **radioRx + display integration** — live telemetry on the TFT
9. **STALE logic + link statistics** — age, counters, loss %, color-coded
   status (also dedupe repeated `seq` from lost-ACK hardware retries — see §3.2)
10. **SD logger** — own SD card driver over SPI, FatFS/diskio, logger task,
    file-per-boot, graceful degradation
11. **Polish** — README with photos/demo, final docs pass
