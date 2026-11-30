---
status: Accepted
owner: "Unassigned"
reviewers: []
updated_at: "2026-11-30"
feature_size: "S"
---

# 0002 — Isolate snapshot scheduling from card I/O

**Status** Accepted

## Context and decision drivers

The existing SD logger captures snapshots and writes CSV on the same task. Synchronous card I/O can span a snapshot deadline. AC-04, AC-06 and AC-07 require independent startup fallback, responsive controls and unchanged snapshot cadence.

## Considered options

- Separate scheduled capture from I/O and retain a single FatFs owner.
- Keep capture and I/O together and admit brightness writes only when the deadline has sufficient slack.

## Decision outcome

Produce immutable rows on the existing ten-second schedule independently of the SD logger. Queue them in order for the logger. Wake the logger for scheduled rows and brightness requests. Give due rows priority when selecting its next operation. Pass brightness requests through a single overwriteable pending slot. Once a save starts, it owns an immutable value. On failure, abandon that request and wait for the next USER button click to request another save. If the bounded row queue fills during a card outage, drop incoming rows and report the loss without blocking the producer or changing the remount cadence.

## Consequences

Card latency may delay CSV completion without shifting snapshot timestamps. The design needs bounded card operations and a row queue sized for the qualified healthy-card stall bound, with capacity checked on hardware. The admission-only option depends on predicting synchronous card latency before starting a save.
