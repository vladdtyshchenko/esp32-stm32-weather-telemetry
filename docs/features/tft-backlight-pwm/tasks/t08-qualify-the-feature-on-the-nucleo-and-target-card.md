---
id: "T8"
title: "Qualify the feature on the NUCLEO and target card"
layer: "tests"
deps: ["T7"]
blocks: []
acs: ["AC-01", "AC-02", "AC-03", "AC-04", "AC-05", "AC-06", "AC-07"]
files_hint: ["docs/features/tft-backlight-pwm/board-acceptance.md"]
owner: "TBD lead"
estimate: "8h"
context_budget: "M"
status: "done"
step: "COMMIT"
---

# T8 — Qualify the feature on the NUCLEO and target card

## Place in the sequence

- **Blocked by** T7 — Arbitrate queued rows and pending brightness saves
- **Blocks** None
- **Wave 6** Starts when the listed prerequisites are available.
- **Lane** Own lane in this wave.

## Why (user story)

> **As an** Operator  
> **I want** telemetry logging to continue when I adjust brightness  
> **So that** I can inspect the archive afterward.
>
> — `spec.md §4, US-05, verbatim` · [Source](../spec.md)

This task verifies on the target board that brightness operations preserve the telemetry archive and meet the startup and recovery requirements.

## Inlined context

> Use CubeMX to configure TIM1_CH1 on PA8 (AF1). Give the backlight controller exclusive ownership of the duty cycle and keep the output low until startup selection and display preparation complete.
>
> — `0001-drive-pa8-with-tim1-pwm.md §Decision outcome, ADR 0001, abridged` · [Source](../adr/0001-drive-pa8-with-tim1-pwm.md)

> Run reset and power-cut qualification on the target media. Reopen ADR 0003 if the prior record cannot be recovered on an otherwise readable card.
>
> — `sad.md §11, FatFs directory updates or microSD internal writes can affect recovery even when the two data sectors are isolated logically., abridged` · [Source](../sad.md)

> Establish an I/O bound for qualified healthy cards, size the queue from that bound and test stalls across snapshot deadlines. A healthy-card queue overrun blocks release. Exercise queue saturation separately with an unavailable card and verify that capture timing and remount timing continue.
>
> — `sad.md §11, Synchronous card operations could outlast the row queue capacity., abridged` · [Source](../sad.md)

> | Startup read budget | At most one second from hub startup to select the saved level or fall back to 100% | With a slow card, measure the time from hub startup to the brightness decision and verify the display starts only after that decision. |
>
> — `spec.md §6, Startup read budget, abridged` · [Source](../spec.md)

If a slice is insufficient, ambiguous, or conflicts with the code, consult its linked source and follow the full text.

## Data delta

> Use synthetic byte buffers for valid presets, unsupported presets with valid CRCs, corrupted records, short files, generation wrap, and an interrupted replacement with an intact prior slot. Use a card containing an existing CSV and no settings file to exercise first boot and the first save. Exercise power cuts before and after a replacement becomes durable on the target card.
>
> — `data-model.md §Test fixtures, board and host fixtures, verbatim` · [Source](../data-model.md)

## API contract

Internal — no API surface.

## Acceptance criteria

### AC-01 (US-01) — happy path

> **Given** the hub is running at 100% brightness  
> **When** the Operator makes three consecutive USER button clicks\
> **Then** the backlight moves to 50%, then 20%, then 100%, with exactly one transition per debounced release. Holding the button leaves brightness unchanged until release, which advances the cycle by one step regardless of how long the button was held.
>
> — `spec.md §5, AC-01, verbatim` · [Source](../spec.md)

### AC-02 (US-01) — authorization

> **Given** the hub is running  
> **When** telemetry arrives or the dashboard refreshes without a USER button click\
> **Then** the current brightness stays at the selected level. During operation, the physical USER button is the control for changing brightness.
>
> — `spec.md §5, AC-02, verbatim` · [Source](../spec.md)

### AC-03 (US-02) — happy path

> **Given** the hub has successfully saved a selected brightness level  
> **When** the Operator restarts the hub with the same readable card  
> **Then** if the saved level is read within one second of hub startup, the display starts at that level. The display stays off until the startup brightness is determined.
>
> — `spec.md §5, AC-03, verbatim` · [Source](../spec.md)

### AC-04 (US-03) — error

> **Given** no valid saved setting is available within one second of hub startup because the card is absent, slow, or unreadable, or the setting is missing, unreadable, or malformed\
> **When** the Operator starts the hub  
> **Then** the display starts at 100% when the read fails, the setting is rejected, or the one-second deadline expires. A result arriving after the deadline is ignored. Live reception can start during the wait. Button control and rendering are available once the display starts.
>
> — `spec.md §5, AC-04, verbatim` · [Source](../spec.md)

### AC-05 (US-03) — domain invariant

> **Given** the card contains a brightness value outside the three presets  
> **When** the Operator starts the hub  
> **Then** the hub ignores that value and starts the display at 100%.
>
> — `spec.md §5, AC-05, verbatim` · [Source](../spec.md)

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

- [ ] Record scope measurements, timestamps and the target card identity in `docs/features/tft-backlight-pwm/board-acceptance.md`. Exercise button bounce and hold, runtime isolation, all startup results, and all three saved presets.
- [ ] Inject healthy-card stalls across a row deadline, check queue sizing and compare scheduled timestamps against CSV rows. Separately check outage overflow and remount cadence.
- [ ] On the target card, cut power or reset before durability and after durability but before verification. Capture which record is recovered, and test a failed save followed by a new click.

## Edge cases

| Case | Behaviour |
|---|---|
| Healthy-card FIFO overrun | Qualification fails |
| Prior preset lost before durable replacement on an otherwise readable card | Qualification fails and ADR 0003 is reopened |
| Replacement durable but confirmation interrupted | Recover the replacement if read on time |

## Definition of Done

- [ ] The board acceptance run records all seven AC results, including PA8 and startup timings, exactly-once healthy-card CSV rows, and target-card reset and power-cut recovery.
- [ ] The inlined constraints still hold.
- [ ] The host suite and STM32 hub build pass. Run the repository lint and static-analysis gates where configured.

## Qualification result

The operator confirmed completion of the remaining checks. See the [board acceptance record](../board-acceptance.md#operator-qualification-attestation).
