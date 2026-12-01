---
id: "T2"
title: "Encode and validate brightness slots"
layer: "domain"
deps: []
blocks: ["T3"]
acs: ["AC-05"]
files_hint: ["firmware/stm32-hub/app/brightness_slot.cpp", "firmware/stm32-hub/app/brightness_slot.h", "test/brightness_slot_test.cpp", "test/CMakeLists.txt"]
owner: "TBD lead"
estimate: "4h"
context_budget: "M"
status: "done"
step: "COMMIT"
---

# T2 — Encode and validate brightness slots

## Place in the sequence

- **Blocked by** None
- **Blocks** T3 — Implement restore and alternating-slot writes
- **Wave 1** Starts independently of upstream implementation.
- **Lane** host CMake with T4 are shared build inputs. Serialize these tasks.

## Why (user story)

> **As an** Operator  
> **I want** a predictable brightness level when the saved setting is unavailable  
> **So that** I can still read the display after boot.
>
> — `spec.md §4, US-03, verbatim` · [Source](../spec.md)

This task rejects corrupt or unsupported values before startup can use them.

## Inlined context

> Include format identification, generation, brightness level and an integrity check. […] Readers select the newest valid generation and can fall back to the other slot if the newer record is incomplete or malformed.
>
> — `0003-persist-brightness-in-alternating-slots.md §Decision outcome, ADR 0003, abridged` · [Source](../adr/0003-persist-brightness-in-alternating-slots.md)

If a slice is insufficient, ambiguous, or conflicts with the code, consult its linked source and follow the full text.

## Data delta

> The SD logger owns `/BKLIGHT.BIN` on the FatFs volume. The name fits the existing 8.3 configuration. The file is exactly 1,024 bytes with a 512-byte slot at each of offsets 0 and 512, matching the configured logical sector size. Serialize integers in little-endian order using explicit byte offsets.
>
> | 0 | 4 | `magic` | ASCII `BKLT` |
> | 4 | 1 | `version` | `1` |
> | 5 | 1 | `level_percent` | `20`, `50`, or `100` |
> | 6 | 2 | `reserved` | Zero |
> | 8 | 4 | `generation` | Unsigned 32-bit counter, wrapping modulo 2³² |
> | 12 | 4 | `crc32` | CRC-32/ISO-HDLC over bytes 0–11 |
> | 16 | 496 | `padding` | Write zeros and exclude from validation |
>
> — `data-model.md §Entities, Brightness setting record layout, abridged` · [Source](../data-model.md)

> Start at generation 0 in slot 0 when neither slot is valid. Compare two valid generations using unsigned subtraction. A nonzero forward difference below 2³¹ identifies the newer generation. Equal generations or a difference of exactly 2³¹ select slot 0 deterministically. Normal alternating writes leave consecutive generations. If only one slot validates, use it. If neither validates or the file size is wrong, publish no saved preset. An on-time valid result supplies the startup level. Failure, rejection, or expiry selects 100%, and startup ignores late results.
>
> — `data-model.md §Entities, Brightness setting generation ordering, abridged` · [Source](../data-model.md)

## API contract

Internal — no API surface.

## Acceptance criteria

### AC-05 (US-03) — domain invariant

> **Given** the card contains a brightness value outside the three presets  
> **When** the Operator starts the hub  
> **Then** the hub ignores that value and starts the display at 100%.
>
> — `spec.md §5, AC-05, verbatim` · [Source](../spec.md)

## Checklist

- [ ] Implement the byte codec and generation comparison in `app/brightness_slot.*`. Compile it in the host suite.
- [ ] Add synthetic-buffer fixtures in `test/brightness_slot_test.cpp` and register them in host CMake.

## Edge cases

| Case | Behaviour |
|---|---|
| Unsupported duty with a correct CRC | Reject the slot |
| Generation wraps | Choose the newer entry by unsigned distance |
| Equal or half-range generations | Choose slot 0 |

## Definition of Done

- [ ] Host codec tests pass for valid presets, malformed and unsupported records, one valid slot, wraparound, and deterministic ties.
- [ ] The inlined constraints still hold.
- [ ] The host suite and STM32 hub build pass. Run the repository lint and static-analysis gates where configured.
