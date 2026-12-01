# Tracker — tft-backlight-pwm

The implementation stage updates Status and Step as tasks progress.

- **Status** `todo` · `in_progress` · `blocked` · `review` · `done`
- **Step** `SELECT` · `RED` · `GREEN` · `REFACTOR` · `GATE` · `REVIEW` · `COMMIT`. A blocked row records the reason in this column.

| # | Task | Layer | Owner | Estimate | Blocked by | Status | Step |
|---|---|---|---|---|---|---|---|
| T1 | [Transfer PA8 control to TIM1 PWM](./t01-transfer-pa8-control-to-tim1-pwm.md) | infra | TBD lead | 5h | — | blocked | PA8 scope check requires connected hardware |
| T2 | [Encode and validate brightness slots](./t02-encode-and-validate-brightness-slots.md) | domain | TBD lead | 4h | — | done | COMMIT |
| T3 | [Implement restore and alternating-slot writes](./t03-implement-restore-and-alternating-slot-writes.md) | infra | TBD lead | 7h | T2 | done | COMMIT |
| T4 | [Decouple scheduled snapshots from card writes](./t04-decouple-scheduled-snapshots-from-card-writes.md) | app | TBD lead | 7h | — | done | COMMIT |
| T5 | [Resolve startup brightness before enabling the display](./t05-resolve-startup-brightness-before-enabling-the-display.md) | wiring | TBD lead | 7h | T1, T3, T4 | done | COMMIT |
| T6 | [Qualify USER releases and publish brightness changes](./t06-qualify-user-releases-and-publish-brightness-changes.md) | app | TBD lead | 5h | T5 | done | COMMIT |
| T7 | [Arbitrate queued rows and pending brightness saves](./t07-arbitrate-queued-rows-and-pending-brightness-saves.md) | app | TBD lead | 5h | T6 | done | COMMIT |
| T8 | [Qualify the feature on the NUCLEO and target card](./t08-qualify-the-feature-on-the-nucleo-and-target-card.md) | tests | TBD lead | 8h | T7 | blocked | ST-LINK, target card and scope required |
| T9 | [Make the startup deadline inclusive](./t9-make-the-startup-deadline-inclusive.md) | wiring | TBD lead | — | T5 | done | COMMIT |
| T10 | [Recover the readable brightness slot](./t10-recover-the-readable-brightness-slot.md) | infra | TBD lead | — | T3 | done | COMMIT |
| T11 | [Keep telemetry logging after a settings-only failure](./t11-keep-telemetry-logging-after-a-settings-only-failure.md) | app | TBD lead | — | T7, T10 | done | COMMIT |
| T12 | [Resolve brightness on the deadline tick](./t12-resolve-brightness-on-the-deadline-tick.md) | wiring | TBD lead | — | T9 | done | COMMIT |

**Total** 12 tasks. The original eight were estimated at 48 hours.
