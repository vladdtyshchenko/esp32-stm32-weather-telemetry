# Epic — tft-backlight-pwm

[Spec](../spec.md) · [Design](../sad.md) · [Data model](../data-model.md) · [API applicability](../contracts/api-sync-report.md) · [ADRs](../adr/)

## Goal

The Operator can cycle the TFT through three brightness presets with the hub’s USER button. The hub restores the saved preset within the startup budget or starts at 100%, while live telemetry and the existing logging schedule continue.

## Scope

- **In** STM32 timer and button wiring, the backlight controller, startup arbitration, logger-owned settings, independent snapshot capture, and board qualification.
- **Out** Glyph clipping, word wrapping, additional controls or presets, and changes to the telemetry CSV format or schedule.

## Task map

```mermaid
flowchart LR
    T1["T1 Transfer PA8 control to TIM1 PWM"]
    T2["T2 Encode and validate brightness slots"]
    T3["T3 Implement restore and alternating-slot writes"]
    T4["T4 Decouple scheduled snapshots from card writes"]
    T5["T5 Resolve startup brightness before enabling the display"]
    T6["T6 Qualify USER releases and publish brightness changes"]
    T7["T7 Arbitrate queued rows and pending brightness saves"]
    T8["T8 Qualify the feature on the NUCLEO and target card"]
    T2 --> T3
    T1 --> T5
    T3 --> T5
    T4 --> T5
    T5 --> T6
    T6 --> T7
    T7 --> T8
```

T1, T2, and T4 have no functional prerequisites. T1 and T2 have disjoint file sets. T4 shares the hub build input with T1 and the host test build input with T2.

## Tasks

See the [tracker](./tracker.md) and the [implementation manifest](../tasks.json).

| # | Task | Layer | Blocked by | DoD (short) |
|---|---|---|---|---|
| T1 | [Transfer PA8 control to TIM1 PWM](./t01-transfer-pa8-control-to-tim1-pwm.md) | infra | — | A PA8 scope test confirms dark initialization, nominal 20%, 50% and 100% duties, and continuous high at 100%. |
| T2 | [Encode and validate brightness slots](./t02-encode-and-validate-brightness-slots.md) | domain | — | Host codec tests pass for valid presets, malformed and unsupported records, one valid slot, wraparound, and deterministic ties. |
| T3 | [Implement restore and alternating-slot writes](./t03-implement-restore-and-alternating-slot-writes.md) | infra | T2 | Fault-injected storage tests verify healthy restore, rejection of incomplete allocation, retention after a torn write, and target re-selection after ambiguous confirmation. |
| T4 | [Decouple scheduled snapshots from card writes](./t04-decouple-scheduled-snapshots-from-card-writes.md) | app | — | A fake-clock and delayed-logger test demonstrates ten-second captures, FIFO sync-before-release, and nonblocking overflow with the existing remount cadence. |
| T5 | [Resolve startup brightness before enabling the display](./t05-resolve-startup-brightness-before-enabling-the-display.md) | wiring | T1, T3, T4 | Startup arbitration tests pass for on-time, exact-deadline, late, failed and invalid results, including an on-time publication followed by a delayed wake. |
| T6 | [Qualify USER releases and publish brightness changes](./t06-qualify-user-releases-and-publish-brightness-changes.md) | app | T5 | Controller tests pass for bouncing edges, startup hold, sustained press, the full preset cycle, and applying duty before publishing a save request. |
| T7 | [Arbitrate queued rows and pending brightness saves](./t07-arbitrate-queued-rows-and-pending-brightness-saves.md) | app | T6 | Logger arbitration tests pass for row priority, pending replacement, immutable in-flight values, failure without retry, and saving a newer click. |
| T8 | [Qualify the feature on the NUCLEO and target card](./t08-qualify-the-feature-on-the-nucleo-and-target-card.md) | tests | T7 | The board acceptance run records all seven AC results, including PA8 and startup timings, exactly-once healthy-card CSV rows, and target-card reset and power-cut recovery. |

## Risks / Hard rules

- The SD logger is the sole FatFs owner. Capture rows on the existing ten-second grid and give queued rows priority when the logger selects its next operation. Qualify the buffer against healthy-card stalls. [SAD §5, §6, §11](../sad.md)
- Use the independent monotonic startup deadline and hold PA8 low through panel preparation and first-frame readiness. Validate the full-brightness signal and startup timing on the board. [SAD §6, §10, §11](../sad.md)
- Qualify torn writes and ambiguous confirmation on the target microSD. Failed retention of the prior preset on an otherwise readable card reopens ADR 0003. [ADR 0003](../adr/0003-persist-brightness-in-alternating-slots.md)
