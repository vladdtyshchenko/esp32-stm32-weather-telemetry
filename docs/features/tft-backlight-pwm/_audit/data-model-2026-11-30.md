# Data model audit — tft-backlight-pwm

## Scope and migration

[Spec §5](../spec.md#5-acceptance-criteria), [SAD §§5–6](../sad.md#5-building-block-view), and [ADR 0003](../adr/0003-persist-brightness-in-alternating-slots.md) establish the SD logger's ownership and recovery rules. The feature adds a versioned settings file on first save. Cards with existing CSV logs can boot at 100% before a settings file exists.

The [architecture map](../../../architecture-map.md#conventions-cited--the-rules-a-new-feature-must-match) documents file-based persistence. There are zero staged SQL migrations, zero promotion candidates, zero breaking-change phases, and zero seed records.

## Structural self-check

| Check | Result | Evidence |
|---|---|---|
| Naming | Pass | `BKLIGHT.BIN` fits the logger's 8.3 filename convention. |
| Down reversibility | N/A | The change adds a separate settings file and preserves the existing CSV format. |
| Foreign-key indexes | N/A | Fixed-offset records have zero foreign keys. |
| Convention adherence | Pass | FatFs access stays inside the SD logger. Slot size matches `_MIN_SS` and `_MAX_SS` in `ffconf.h`. |

## Drift and open items

The current logger implements the CSV path. The brightness codec and storage path are new firmware work, so there is no existing brightness record or relational schema to reconcile. No drift migrations or unresolved placeholders were found.

The [model](../data-model.md) selects the filename, wire encoding, checksum and generation tie-break. The target-card power-cut qualification required by ADR 0003 remains an implementation acceptance check. This audit used the documentation and current source.

## Handoff

The quick route skips API because the change adds only an internal storage format and task handoffs. Proceed to `/sdd:tasks tft-backlight-pwm`.
