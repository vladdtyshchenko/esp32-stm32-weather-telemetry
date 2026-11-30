---
status: Accepted
owner: "Unassigned"
reviewers: []
updated_at: "2026-11-30"
feature_size: "S"
---

# 0003 — Persist brightness in alternating slots

**Status** Accepted

## Context and decision drivers

AC-06 requires preserving the prior saved brightness level during a failed or interrupted replacement on an otherwise readable card. The same FatFs volume contains the telemetry log.

## Considered options

- Alternate between two preallocated data sectors in a fixed-size FatFs file.
- Write a complete replacement to a temporary file and promote it through a filesystem rename sequence with startup recovery.

## Decision outcome

Use two separately validated fixed-size slots located in distinct logical sectors. Include format identification, generation, brightness level and an integrity check. Write the inactive slot and verify the complete result. A complete record that is durable and recoverable on the card marks save completion. Sync and readback provide firmware confirmation. If confirmation is interrupted or returns an ambiguous result, recovery uses the durable media state. Readers select the newest valid generation and can fall back to the other slot if the newer record is incomplete or malformed. Keep the file at the preallocated size during updates. Treat an incomplete initial allocation as unavailable.

## Consequences

The alternating slots preserve the prior payload during a torn update to the inactive data sector. FatFs can still update directory metadata during sync, and the card may buffer or remap physical writes. Readback checks the result visible to firmware. Power-cut qualification on the target card must verify AC-06, including failures before a durable replacement and after it becomes durable but before confirmation. Failure to retain the prior setting in those tests reopens the storage design.
