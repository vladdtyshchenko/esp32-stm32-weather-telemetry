---
status: Reviewed
owner: "Unassigned"
reviewers: []
updated_at: "2026-11-29"
feature_size: "S"
---

# Spec — tft-backlight-pwm

[Glossary](CONTEXT.md) · [Idea brief](../../idea-brief.md#7-recommendation) · [Architecture map](../../architecture-map.md) · [Hub specification](../../spec.md)

## 1. Context

The Operator reads live telemetry on the TFT. The current hub turns on the backlight after display initialization at a fixed level. The Operator wants to dim it while the hub is running.

The work takes up the backlight item previously deferred from the TFT milestone. The feature will use the existing USER button to control three PWM brightness presets and microSD to retain the selected preset across restarts.

The hub uses the same microSD card for its periodic telemetry archive. Live reception and display rendering must remain available during card failures.

## 2. Goals

- Adjust the TFT backlight using the hub's physical USER button while live telemetry remains visible.
- Restore the saved brightness level after a restart and provide a predictable default when the setting is unavailable.
- Preserve the existing telemetry logging contract while saving the brightness level.

## 3. Non-goals

- Partial glyph clipping and word wrapping belong to the separate TFT text feature.
- Additional brightness controls and presets are outside the agreed three-level cycle.
- Telemetry CSV format and scheduling changes are outside the backlight feature.

## 4. User stories

### US-01: Change brightness during operation

**As an** Operator  
**I want** to cycle brightness by pressing and releasing the USER button\
**So that** I can dim the display while reading telemetry.

### US-02: Keep brightness across restarts

**As an** Operator  
**I want** my saved brightness level restored when I restart the hub with the same card  
**So that** I can resume using the display at the selected level.

### US-03: Start with usable brightness

**As an** Operator  
**I want** a predictable brightness level when the saved setting is unavailable  
**So that** I can still read the display after boot.

### US-04: Adjust brightness during storage failure

**As an** Operator  
**I want** the button to respond when the card cannot save the setting  
**So that** I can still adjust brightness for the current run.

### US-05: Keep the telemetry archive intact

**As an** Operator  
**I want** telemetry logging to continue when I adjust brightness  
**So that** I can inspect the archive afterward.

## 5. Acceptance criteria

### AC-01 (US-01) — happy path

**Given** the hub is running at 100% brightness  
**When** the Operator makes three consecutive USER button clicks\
**Then** the backlight moves to 50%, then 20%, then 100%, with exactly one transition per debounced release. Holding the button leaves brightness unchanged until release, which advances the cycle by one step regardless of how long the button was held.

### AC-02 (US-01) — authorization

**Given** the hub is running  
**When** telemetry arrives or the dashboard refreshes without a USER button click\
**Then** the current brightness stays at the selected level. During operation, the physical USER button is the control for changing brightness.

### AC-03 (US-02) — happy path

**Given** the hub has successfully saved a selected brightness level  
**When** the Operator restarts the hub with the same readable card  
**Then** if the saved level is read within one second of hub startup, the display starts at that level. The display stays off until the startup brightness is determined.

### AC-04 (US-03) — error

**Given** no valid saved setting is available within one second of hub startup because the card is absent, slow, or unreadable, or the setting is missing, unreadable, or malformed\
**When** the Operator starts the hub  
**Then** the display starts at 100% when the read fails, the setting is rejected, or the one-second deadline expires. A result arriving after the deadline is ignored. Live reception can start during the wait. Button control and rendering are available once the display starts.

### AC-05 (US-03) — domain invariant

**Given** the card contains a brightness value outside the three presets  
**When** the Operator starts the hub  
**Then** the hub ignores that value and starts the display at 100%.

### AC-06 (US-04) — error

**Given** the hub is running and cannot save a new brightness level  
**When** the Operator makes a USER button click\
**Then** the backlight advances one step and live reception and rendering continue. If a save fails or is interrupted by reset or power loss before completion, the prior saved level remains available on an otherwise readable card. On a subsequent boot, the startup rules in AC-03 through AC-05 apply to that prior level.

### AC-07 (US-05) — cross-context

**Given** telemetry is being logged to a healthy card  
**When** the Operator cycles the backlight while telemetry rows are due  
**Then** each click advances the displayed brightness immediately. The latest pending selection may supersede earlier selections whose writes have not started. After restart, the hub restores the latest completed save subject to AC-03 through AC-05. Telemetry snapshots keep their existing ten-second schedule. CSV appends may finish later, with the original layout and each scheduled row written exactly once.

## 6. Non-functional requirements

| Aspect | Target | Measurement |
|---|---|---|
| Control accuracy | One transition per debounced release and zero transitions while held | Observe the backlight or measure PWM during a mix of brief presses and long holds on the board. |
| Startup read budget | At most one second from hub startup to select the saved level or fall back to 100% | With a slow card, measure the time from hub startup to the brightness decision and verify the display starts only after that decision. |
| PWM presets | Nominal duty cycles of 100%, 50%, and 20% | Measure the backlight control signal at each preset. |
| Logging continuity | Existing ten-second snapshot schedule and zero brightness-induced missing or duplicate rows on a healthy card | Check snapshot timestamps against the existing schedule and inspect the CSV across several intervals while changing brightness. |

## 6.1 Security / privacy

- The brightness level is public configuration and contains zero personal data fields.
- Runtime brightness control requires physical access to the USER button.
- Unexpected stored values fall back to 100%. Incoming telemetry and diagnostic input have no brightness-control capability.
- Security review is N/A for the local setting and existing physical control.

## 7. Metrics / KPIs

- **Selectable presets** — one fixed illuminated level today → three selectable illuminated presets in the board acceptance run.
- **Restart recovery** — zero selectable levels restored today → all three presets restored when each is saved and tested across a restart in the board acceptance run.
- **Telemetry continuity** — one snapshot every ten seconds on a healthy card → same cadence and zero brightness-induced lost or duplicated rows in the board acceptance run.

## 8. Open questions

- [ ] What debounce interval should qualify a USER button click, and how should a button already held when controls become available be handled? Default now: debounce both edges and require a press observed after controls become available. — owner: firmware maintainer, due: before button behavior is finalized in design.

- [ ] Should card recovery retry a failed or abandoned brightness save automatically? Default now: wait for the next USER button click before requesting another save. — owner: firmware maintainer, due: before persistence behavior is finalized in design.

### Confirmed decisions

- The feature is size S and follows the quick route. The specification and clarification used medium-depth review.
- A USER button click changes brightness immediately even if saving fails. On restart, restore the last successfully saved level or use 100% if that level is unavailable.
- Missing, unreadable, and unsupported saved values share the 100% fallback.
- The acceptance criteria were confirmed using the idea brief, architecture map, and hub specification.

## Test plan

### AC coverage

| AC | Test name | Level | Expected outcome |
|---|---|---|---|
| AC-01 | Only a fresh debounced release advances the cycle | unit | Bouncing edges, a sustained hold, and release of a button already held when controls started leave the preset unchanged. Each fresh qualified click advances it once. |
| AC-01 | Three physical clicks cycle all presets | e2e | From 100%, brief clicks and a long hold followed by release produce 50%, 20%, and 100% in order. The measured duty cycle remains steady until each release. |
| AC-02 | Non-button input leaves brightness unchanged | e2e | Live telemetry, dashboard refreshes, and diagnostic input leave the selected duty cycle unchanged while the USER button is idle. |
| AC-03 | Restart restores each saved preset | e2e | With the same readable card, each of the three persisted presets is restored within the startup read budget. The backlight stays off until selection. |
| AC-04 | Startup applies the publication deadline | unit | A valid result published just before or exactly at one second wins even if the controller wakes later. A result published just after expiry cannot override the fallback. |
| AC-04 | Missing, unreadable, and malformed settings fall back | e2e | An absent or unreadable card, a missing or unreadable setting, and a malformed file each select 100% on failure, rejection, or deadline expiry. The backlight stays off until selection, reception can run during the wait, and rendering and button control work once the display starts. |
| AC-04 | Slow card cannot override the startup fallback | e2e | The startup decision is 100% by one second, and an observably late valid result leaves the selection unchanged. |
| AC-05 | Unsupported preset fails validation | unit | A record with valid integrity fields and a value outside the three presets is rejected. |
| AC-05 | Unsupported stored value boots at full brightness | integration | A real card with a valid checksum and no supported record yields 100%. |
| AC-06 | Failed save leaves the prior durable preset readable | integration | A short write or interrupted replacement before durability leaves the previous valid slot recoverable. A valid replacement already durable at loss of confirmation is restored on an on-time read. |
| AC-06 | Click and live telemetry continue during save failure | e2e | The duty cycle advances before the card operation finishes. Reception and rendering continue through the failure. The next boot restores the prior preset under the startup rules. |
| AC-06 | Reset and power loss preserve the durable preset | e2e | Reset or power loss before the replacement becomes durable preserves the prior preset on an otherwise readable card. Interruption after durability restores the replacement, subject to the startup rules. |
| AC-07 | Latest pending click supersedes earlier queued clicks | unit | A newer selection replaces a waiting request while the in-flight save keeps its value. |
| AC-07 | Concurrent clicks preserve scheduled rows and restart recovery | e2e | Each click updates PWM before the save. While storage is busy across a snapshot boundary, capture stays on the ten-second grid. The healthy-card CSV retains its layout and contains every scheduled row exactly once after draining. Restart restores the latest durable preset under the startup rules. |

### Test data and cleanup

Use synthetic records for valid presets, unsupported values with valid checksums, damaged checksums, short files, generation wrap, and one intact slot alongside an interrupted replacement. For integration and e2e, seed a disposable image on a real microSD card with those cases and an existing telemetry CSV without a settings file. Use the target board and card for read and write failures, reset, and power cuts. Restore the starting image and power-cycle between cases to clear card and firmware state. Keep observed PWM timing and CSV evidence outside the fixture.

### NFR validation (load)

| Aspect | Rate and duration | Pass threshold |
|---|---|---|
| Control accuracy | Make three brief clicks at one per second, then hold for five seconds and release. | Exactly one transition per debounced release and zero while held. |
| Startup read budget | Run separate boots with one read attempt per boot and hold the valid response until two seconds after startup. Observe each boot through publication of the late result. | Select fallback within one second of startup, keep PWM off until selection, and retain fallback after the late result. |
| PWM presets | Cycle at one click per second through all three levels and measure for one second at each preset. | Nominal duty cycles of 100%, 50%, and 20%. |
| Logging continuity | During six consecutive ten-second snapshot intervals, click once per second and overlap a save with a snapshot boundary. Allow queued rows to drain afterward. | Six captures on the existing ten-second grid. The original CSV layout is retained and each capture appears once, with zero missing or duplicate rows. |

### CI placement

Run unit tests on every PR. Run integration, e2e, and numeric checks on a scheduled hardware run or before release.
