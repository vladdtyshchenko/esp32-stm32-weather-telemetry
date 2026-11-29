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
