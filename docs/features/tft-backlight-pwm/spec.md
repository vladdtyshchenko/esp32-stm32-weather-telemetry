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
**I want** to cycle brightness with a short press  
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
**When** the Operator makes three consecutive short presses  
**Then** the backlight moves to 50%, then 20%, then 100%, with exactly one transition per press.

### AC-02 (US-01) — authorization

**Given** the hub is running  
**When** telemetry arrives or the dashboard refreshes without a short press  
**Then** the current brightness stays at the selected level. During operation, the physical USER button is the control for changing brightness.

### AC-03 (US-02) — happy path

**Given** the hub has successfully saved a selected brightness level  
**When** the Operator restarts the hub with the same readable card  
**Then** after initialization the backlight runs at the saved brightness level without another press.

### AC-04 (US-03) — error

**Given** no card is present, the card is unreadable, or the saved setting is missing, unreadable, or malformed  
**When** the Operator starts the hub  
**Then** the backlight defaults to 100% after display initialization. The USER button, live reception, and rendering remain available.

### AC-05 (US-03) — domain invariant

**Given** the card contains a brightness value outside the three presets  
**When** the Operator starts the hub  
**Then** the hub ignores that value and uses 100% after initialization.

### AC-06 (US-04) — error

**Given** the hub is running and cannot save a new brightness level  
**When** the Operator makes a short press  
**Then** the backlight advances one step and live reception and rendering continue. A failed setting write leaves the prior saved level available on an otherwise readable card. On a subsequent boot, the hub restores the prior level if available and otherwise uses 100%.

### AC-07 (US-05) — cross-context

**Given** telemetry is being logged to a healthy card  
**When** the Operator cycles the backlight while telemetry rows are due  
**Then** the brightness changes and can be restored after restart. The CSV layout and existing ten-second logging cadence are preserved, with zero rows lost or duplicated because of a brightness change.

## 6. Non-functional requirements

| Aspect | Target | Measurement |
|---|---|---|
| Control accuracy | One transition per short press | Observe the backlight or measure PWM during consecutive button presses on the board. |
| PWM presets | Nominal duty cycles of 100%, 50%, and 20% | Measure the backlight control signal at each preset. |
| Logging continuity | Zero brightness-induced missing or duplicate rows on a healthy card | Inspect the CSV archive across several ten-second logging intervals while changing brightness. |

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

- [ ] How long may startup wait for the initial brightness read if the card is slow? Default for design review is to bound the wait and preserve live telemetry. Owner is the firmware maintainer. Due before architecture design is finalized.

- [ ] How should a press-and-hold affect brightness? Default for design review is zero transitions for a hold. Owner is the firmware maintainer. Due before button behavior is finalized in design.

- [ ] How soon after a short press must a restart restore the new level? Default for design review is to initiate a save for each selection and restore the last completed save. Owner is the firmware maintainer. Due before persistence behavior is finalized in design.

### Confirmed decisions

- The feature is size S and follows the quick route. The specification used medium-depth review.
- A short press changes brightness immediately even if saving fails. On restart, restore the last successfully saved level or use 100% if that level is unavailable.
- Missing, unreadable, and unsupported saved values share the 100% fallback.
- The acceptance criteria were confirmed using the idea brief, architecture map, and hub specification.
