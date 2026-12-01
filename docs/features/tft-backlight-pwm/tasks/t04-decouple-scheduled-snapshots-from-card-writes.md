---
id: "T4"
title: "Decouple scheduled snapshots from card writes"
layer: "app"
deps: []
blocks: ["T5"]
acs: ["AC-07"]
files_hint: ["firmware/stm32-hub/Core/Src/freertos.c", "firmware/stm32-hub/app/sd_logger_task.cpp", "firmware/stm32-hub/app/sd_logger_task.h", "firmware/stm32-hub/app/telemetry_snapshot.cpp", "firmware/stm32-hub/app/telemetry_snapshot.h", "firmware/stm32-hub/CMakeLists.txt", "test/telemetry_snapshot_test.cpp", "test/CMakeLists.txt"]
owner: "TBD lead"
estimate: "7h"
context_budget: "M"
status: "done"
step: "COMMIT"
---

# T4 — Decouple scheduled snapshots from card writes

## Place in the sequence

- **Blocked by** None
- **Blocks** T5 — Resolve startup brightness before enabling the display
- **Wave 1** Starts independently of upstream implementation.
- **Lane** hub CMake with T1, host CMake with T2 are shared build inputs. Serialize these tasks.

## Why (user story)

> **As an** Operator  
> **I want** telemetry logging to continue when I adjust brightness  
> **So that** I can inspect the archive afterward.
>
> — `spec.md §4, US-05, verbatim` · [Source](../spec.md)

This task keeps capture on schedule while the logger waits for the card.

## Inlined context

> Produce immutable rows on the existing ten-second schedule independently of the SD logger. Queue them in order for the logger. Wake the logger for scheduled rows and brightness requests. Give due rows priority when selecting its next operation. Pass brightness requests through a single overwriteable pending slot. Once a save starts, it owns an immutable value. On failure, abandon that request and wait for the next USER button click to request another save. If the bounded row queue fills during a card outage, drop incoming rows and report the loss without blocking the producer or changing the remount cadence.
>
> — `0002-isolate-snapshot-scheduling-from-card-io.md §Decision outcome, ADR 0002, verbatim` · [Source](../adr/0002-isolate-snapshot-scheduling-from-card-io.md)

> Snapshot capture remains on the existing ten-second grid even while the logger is busy. The producer records the scheduled time and telemetry fields together. The logger drains rows in FIFO order and gives due rows priority when starting a new operation. Each healthy-card row is appended once in the existing CSV format and synced before the logger releases it. Preserve the existing logger remount and retry cadence on card failure. During an outage, the producer continues on the ten-second grid. If the bounded FIFO fills, drop incoming rows without blocking the producer and report dropped rows through UART.
>
> — `sad.md §6, Telemetry snapshots and pending brightness saves, abridged` · [Source](../sad.md)

> Establish an I/O bound for qualified healthy cards, size the queue from that bound and test stalls across snapshot deadlines. A healthy-card queue overrun blocks release. Exercise queue saturation separately with an unavailable card and verify that capture timing and remount timing continue.
>
> — `sad.md §11, Synchronous card operations could outlast the row queue capacity., abridged` · [Source](../sad.md)

If a slice is insufficient, ambiguous, or conflicts with the code, consult its linked source and follow the full text.

## Data delta

> The logger continues to append snapshots to the existing numbered `LOG_NNNN.CSV` files using the existing header and row format. The producer captures an immutable scheduled row every ten seconds and puts it in the volatile FIFO. The logger gives queued rows priority when choosing the next operation and releases a healthy-card row after sync.
>
> — `data-model.md §Entities, Telemetry archive, abridged` · [Source](../data-model.md)

## API contract

Internal — no API surface.

## Acceptance criteria

### AC-07 (US-05) — cross-context

> **Given** telemetry is being logged to a healthy card  
> **When** the Operator cycles the backlight while telemetry rows are due  
> **Then** each click advances the displayed brightness immediately. The latest pending selection may supersede earlier selections whose writes have not started. After restart, the hub restores the latest completed save subject to AC-03 through AC-05. Telemetry snapshots keep their existing ten-second schedule. CSV appends may finish later, with the original layout and each scheduled row written exactly once.
>
> — `spec.md §5, AC-07, verbatim` · [Source](../spec.md)

## Checklist

- [ ] Move capture and the scheduled timestamp to a separate producer in `app/telemetry_snapshot.*`. Wire it into `Core/Src/freertos.c` and hub CMake.
- [ ] Replace in-logger snapshot acquisition in `app/sd_logger_task.*` with FIFO drain and retain the existing retry grid, CSV layout and status policy.
- [ ] Register fake-clock and delayed-logger fixtures in `test/CMakeLists.txt`.

## Edge cases

| Case | Behaviour |
|---|---|
| Healthy write spans a capture deadline | Capture still occurs on the ten-second grid and queued rows append in FIFO order |
| FIFO fills during outage | Report dropped incoming rows over UART and keep capture and remount timing |

## Definition of Done

- [ ] A fake-clock and delayed-logger test demonstrates ten-second captures, FIFO sync-before-release, and nonblocking overflow with the existing remount cadence.
- [ ] The inlined constraints still hold.
- [ ] The host suite and STM32 hub build pass. Run the repository lint and static-analysis gates where configured.
