---
status: Draft
owner: "Unassigned"
reviewers: []
updated_at: "2026-11-30"
feature_size: "S"
---

# Data model — tft-backlight-pwm

## ER diagram

```mermaid
erDiagram
    BRIGHTNESS_FILE ||--|{ BRIGHTNESS_SLOT : contains
    BRIGHTNESS_SLOT {
        bytes4 magic
        uint8 version
        uint8 level_percent
        uint16 reserved
        uint32 generation
        uint32 crc32
        bytes496 padding
    }
```

The settings file owns exactly two physical slots. Both are present after allocation. Either slot can be invalid. The existing telemetry CSV archive is independent.

## Entities

### Brightness setting

The SD logger owns `/BKLIGHT.BIN` on the FatFs volume. The name fits the existing 8.3 configuration. The file is exactly 1,024 bytes with a 512-byte slot at each of offsets 0 and 512, matching the configured logical sector size. Serialize integers in little-endian order using explicit byte offsets.

| Offset | Bytes | Field | Validation |
|---:|---:|---|---|
| 0 | 4 | `magic` | ASCII `BKLT` |
| 4 | 1 | `version` | `1` |
| 5 | 1 | `level_percent` | `20`, `50`, or `100` |
| 6 | 2 | `reserved` | Zero |
| 8 | 4 | `generation` | Unsigned 32-bit counter, wrapping modulo 2³² |
| 12 | 4 | `crc32` | CRC-32/ISO-HDLC over bytes 0–11 |
| 16 | 496 | `padding` | Write zeros and exclude from validation |

Start at generation 0 in slot 0 when neither slot is valid. Compare two valid generations using unsigned subtraction. A nonzero forward difference below 2³¹ identifies the newer generation. Equal generations or a difference of exactly 2³¹ select slot 0 deterministically. Normal alternating writes leave consecutive generations. If only one slot validates, use it. If neither validates or the file size is wrong, publish no saved preset. An on-time valid result supplies the startup level. Failure, rejection, or expiry selects 100%, and startup ignores late results.

On the first save, finish and sync the fixed-size allocation with invalid slots before writing a valid record. An incomplete allocation is unavailable for restore and can be reinitialized on a later save. For each save, determine the latest valid slot from the readable media, write the next generation to the other slot, check the full byte count, sync, and verify the intended record by readback. If the file cannot be read reliably, fail the save. After an ambiguous outcome, re-read both slots before choosing the next write target so the logger protects the newest valid record. The durable record governs recovery. Sync and readback confirm the result visible to firmware. Target-card power-cut tests must qualify retention of the prior preset.

The controller keeps the applied preset in RAM. The latest-value mailbox holds at most one pending preset besides any in-flight save. Following a failed save, another qualified USER click is required to submit a new request.

### Telemetry archive

The logger continues to append snapshots to the existing numbered `LOG_NNNN.CSV` files using the existing header and row format. The producer captures an immutable scheduled row every ten seconds and puts it in the volatile FIFO. The logger gives queued rows priority when choosing the next operation and releases a healthy-card row after sync.

## Indexes

Restore and save-target selection inspect two fixed offsets. Telemetry uses sequential CSV appends. These access patterns require zero indexes.

## Test fixtures

Use synthetic byte buffers for valid presets, unsupported presets with valid CRCs, corrupted records, short files, generation wrap, and an interrupted replacement with an intact prior slot. Use a card containing an existing CSV and no settings file to exercise first boot and the first save. Exercise power cuts before and after a replacement becomes durable on the target card.
