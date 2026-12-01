---
id: "T7"
title: "Arbitrate queued rows and pending brightness saves"
layer: "app"
deps: ["T6"]
blocks: ["T8"]
acs: ["AC-06", "AC-07"]
files_hint: ["firmware/stm32-hub/app/sd_logger_task.cpp", "firmware/stm32-hub/app/sd_logger_task.h", "firmware/stm32-hub/app/backlight_controller.cpp", "firmware/stm32-hub/app/backlight_controller.h", "test/sd_logger_arbitration_test.cpp", "test/CMakeLists.txt"]
owner: "TBD lead"
estimate: "5h"
context_budget: "M"
status: "done"
step: "COMMIT"
---

# T7 — Arbitrate queued rows and pending brightness saves

## Place in the sequence

- **Blocked by** T6 — Qualify USER releases and publish brightness changes
- **Blocks** T8 — Qualify the feature on the NUCLEO and target card
- **Wave 5** Starts when the listed prerequisites are available.
- **Lane** Own lane in this wave.

## Why (user story)

> **As an** Operator  
> **I want** telemetry logging to continue when I adjust brightness  
> **So that** I can inspect the archive afterward.
>
> — `spec.md §4, US-05, verbatim` · [Source](../spec.md)

This task keeps due telemetry rows first while serializing brightness saves.

## Inlined context

> Produce immutable rows on the existing ten-second schedule independently of the SD logger. Queue them in order for the logger. Wake the logger for scheduled rows and brightness requests. Give due rows priority when selecting its next operation. Pass brightness requests through a single overwriteable pending slot. Once a save starts, it owns an immutable value. On failure, abandon that request and wait for the next USER button click to request another save. If the bounded row queue fills during a card outage, drop incoming rows and report the loss without blocking the producer or changing the remount cadence.
>
> — `0002-isolate-snapshot-scheduling-from-card-io.md §Decision outcome, ADR 0002, verbatim` · [Source](../adr/0002-isolate-snapshot-scheduling-from-card-io.md)

> Every qualified click applies the new duty cycle before publishing a save request. The logger takes the latest pending request only when ready to begin. Any newer click can replace a pending request while a save runs. After a failure, the logger drops the failed in-flight request. A request from a subsequent click can still be processed. Durable media state defines completion under AC-06 and AC-07. If a complete replacement reaches the card before an acknowledgment is lost, startup restores that replacement.
>
> — `sad.md §6, Brightness save failure and restart recovery, abridged` · [Source](../sad.md)

> Snapshot capture remains on the existing ten-second grid even while the logger is busy. The producer records the scheduled time and telemetry fields together. The logger drains rows in FIFO order and gives due rows priority when starting a new operation. Each healthy-card row is appended once in the existing CSV format and synced before the logger releases it. Preserve the existing logger remount and retry cadence on card failure. During an outage, the producer continues on the ten-second grid. If the bounded FIFO fills, drop incoming rows without blocking the producer and report dropped rows through UART.
>
> — `sad.md §6, Telemetry snapshots and pending brightness saves, abridged` · [Source](../sad.md)

If a slice is insufficient, ambiguous, or conflicts with the code, consult its linked source and follow the full text.

## Data delta

> The controller keeps the applied preset in RAM. The latest-value mailbox holds at most one pending preset besides any in-flight save. Following a failed save, another qualified USER click is required to submit a new request.
>
> — `data-model.md §Entities, Brightness setting pending and in-flight values, abridged` · [Source](../data-model.md)

> The logger continues to append snapshots to the existing numbered `LOG_NNNN.CSV` files using the existing header and row format. The producer captures an immutable scheduled row every ten seconds and puts it in the volatile FIFO. The logger gives queued rows priority when choosing the next operation and releases a healthy-card row after sync.
>
> — `data-model.md §Entities, Telemetry archive, abridged` · [Source](../data-model.md)

## API contract

Internal — no API surface.

## Acceptance criteria

### AC-06 (US-04) — error

> **Given** the hub is running and cannot save a new brightness level  
> **When** the Operator makes a USER button click\
> **Then** the backlight advances one step and live reception and rendering continue. If a save fails or is interrupted by reset or power loss before completion, the prior saved level remains available on an otherwise readable card. On a subsequent boot, the startup rules in AC-03 through AC-05 apply to that prior level.
>
> — `spec.md §5, AC-06, verbatim` · [Source](../spec.md)

### AC-07 (US-05) — cross-context

> **Given** telemetry is being logged to a healthy card  
> **When** the Operator cycles the backlight while telemetry rows are due  
> **Then** each click advances the displayed brightness immediately. The latest pending selection may supersede earlier selections whose writes have not started. After restart, the hub restores the latest completed save subject to AC-03 through AC-05. Telemetry snapshots keep their existing ten-second schedule. CSV appends may finish later, with the original layout and each scheduled row written exactly once.
>
> — `spec.md §5, AC-07, verbatim` · [Source](../spec.md)

## Checklist

- [ ] Connect the mailbox and FIFO notifications to the SD logger in `app/sd_logger_task.*` and `app/backlight_controller.*`. When ready, choose a due row first or take the latest pending preset for an immutable save.
- [ ] Call the alternating-slot helper under the same FatFs owner. Drop a failed request, preserve any distinct request from a subsequent click, and leave mount/retry on the existing grid.
- [ ] Add arbitration fixtures in `test/sd_logger_arbitration_test.cpp` and register them in host CMake.

## Edge cases

| Case | Behaviour |
|---|---|
| Row and save are both ready | Start the row first |
| More clicks while saving | Only pending selection is replaced |
| Write failure without further click | Do not re-enqueue the failed value |

## Definition of Done

- [ ] Logger arbitration tests pass for row priority, pending replacement, immutable in-flight values, failure without retry, and saving a newer click.
- [ ] The inlined constraints still hold.
- [ ] The host suite and STM32 hub build pass. Run the repository lint and static-analysis gates where configured.
