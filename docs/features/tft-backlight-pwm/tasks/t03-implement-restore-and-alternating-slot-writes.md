---
id: "T3"
title: "Implement restore and alternating-slot writes"
layer: "infra"
deps: ["T2"]
blocks: ["T5"]
acs: ["AC-03", "AC-05", "AC-06"]
files_hint: ["firmware/stm32-hub/app/brightness_store.cpp", "firmware/stm32-hub/app/brightness_store.h", "firmware/stm32-hub/CMakeLists.txt", "test/brightness_store_test.cpp", "test/CMakeLists.txt"]
owner: "TBD lead"
estimate: "7h"
context_budget: "M"
status: "in_progress"
step: "GATE"
---

# T3 — Implement restore and alternating-slot writes

## Place in the sequence

- **Blocked by** T2 — Encode and validate brightness slots
- **Blocks** T5 — Resolve startup brightness before enabling the display
- **Wave 2** Starts when the listed prerequisites are available.
- **Lane** Own lane in this wave.

## Why (user story)

> **As an** Operator  
> **I want** my saved brightness level restored when I restart the hub with the same card  
> **So that** I can resume using the display at the selected level.
>
> — `spec.md §4, US-02, verbatim` · [Source](../spec.md)

This task makes saved presets readable and protects the last durable value during replacement.

## Inlined context

> Use two separately validated fixed-size slots located in distinct logical sectors. Include format identification, generation, brightness level and an integrity check. Write the inactive slot and verify the complete result. A complete record that is durable and recoverable on the card marks save completion. Sync and readback provide firmware confirmation. If confirmation is interrupted or returns an ambiguous result, recovery uses the durable media state. Readers select the newest valid generation and can fall back to the other slot if the newer record is incomplete or malformed. Keep the file at the preallocated size during updates. Treat an incomplete initial allocation as unavailable.
>
> — `0003-persist-brightness-in-alternating-slots.md §Decision outcome, ADR 0003, verbatim` · [Source](../adr/0003-persist-brightness-in-alternating-slots.md)

> Run reset and power-cut qualification on the target media. Reopen ADR 0003 if the prior record cannot be recovered on an otherwise readable card.
>
> — `sad.md §11, FatFs directory updates or microSD internal writes can affect recovery even when the two data sectors are isolated logically., abridged` · [Source](../sad.md)

> **Ownership.** Keep the backlight logic and task handoffs under `firmware/stm32-hub/app/`. CubeMX configuration and generated initializers own the board peripheral wiring. The ST7735 driver owns panel preparation and drawing. The SD logger is the only task that calls FatFs or the SD disk glue.
>
> — `sad.md §8, Ownership, abridged` · [Source](../sad.md)

If a slice is insufficient, ambiguous, or conflicts with the code, consult its linked source and follow the full text.

## Data delta

> The SD logger owns `/BKLIGHT.BIN` on the FatFs volume. The name fits the existing 8.3 configuration. The file is exactly 1,024 bytes with a 512-byte slot at each of offsets 0 and 512, matching the configured logical sector size. Serialize integers in little-endian order using explicit byte offsets.
>
> Start at generation 0 in slot 0 when neither slot is valid. Compare two valid generations using unsigned subtraction. A nonzero forward difference below 2³¹ identifies the newer generation. Equal generations or a difference of exactly 2³¹ select slot 0 deterministically. Normal alternating writes leave consecutive generations. If only one slot validates, use it. If neither validates or the file size is wrong, publish no saved preset. An on-time valid result supplies the startup level. Failure, rejection, or expiry selects 100%, and startup ignores late results.
>
> — `data-model.md §Entities, Brightness setting selection and fixed offsets, abridged` · [Source](../data-model.md)

> On the first save, finish and sync the fixed-size allocation with invalid slots before writing a valid record. An incomplete allocation is unavailable for restore and can be reinitialized on a later save. For each save, determine the latest valid slot from the readable media, write the next generation to the other slot, check the full byte count, sync, and verify the intended record by readback. If the file cannot be read reliably, fail the save. After an ambiguous outcome, re-read both slots before choosing the next write target so the logger protects the newest valid record. The durable record governs recovery. Sync and readback confirm the result visible to firmware. Target-card power-cut tests must qualify retention of the prior preset.
>
> — `data-model.md §Entities, Brightness setting allocation and update, abridged` · [Source](../data-model.md)

## API contract

Internal — no API surface.

## Acceptance criteria

### AC-03 (US-02) — happy path

> **Given** the hub has successfully saved a selected brightness level  
> **When** the Operator restarts the hub with the same readable card  
> **Then** if the saved level is read within one second of hub startup, the display starts at that level. The display stays off until the startup brightness is determined.
>
> — `spec.md §5, AC-03, verbatim` · [Source](../spec.md)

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

## Checklist

- [ ] Implement a logger-owned storage helper in `app/brightness_store.*` and register it and the slot codec with hub CMake. Read both slots, allocate and sync invalid slots before first use, and write, sync and verify the inactive slot.
- [ ] Add fault-injected storage fixtures in `test/brightness_store_test.cpp` and register them in host CMake. Leave boot and mailbox call sites to the integration tasks.

## Edge cases

| Case | Behaviour |
|---|---|
| Read error or short write | Fail the operation and leave the prior slot available where the card remains readable |
| Incomplete allocation | No preset is available for restore |
| Ambiguous confirmation | Re-read both slots before selecting the next target |

## Definition of Done

- [ ] Fault-injected storage tests verify healthy restore, rejection of incomplete allocation, retention after a torn write, and target re-selection after ambiguous confirmation.
- [ ] The inlined constraints still hold.
- [ ] The host suite and STM32 hub build pass. Run the repository lint and static-analysis gates where configured.
