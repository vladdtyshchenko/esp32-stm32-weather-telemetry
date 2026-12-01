---
id: "T6"
title: "Qualify USER releases and publish brightness changes"
layer: "app"
deps: ["T5"]
blocks: ["T7"]
acs: ["AC-01", "AC-02", "AC-06"]
files_hint: ["firmware/stm32-hub/stm32-hub.ioc", "firmware/stm32-hub/Core/Src/gpio.c", "firmware/stm32-hub/Core/Src/freertos.c", "firmware/stm32-hub/app/backlight_controller.cpp", "firmware/stm32-hub/app/backlight_controller.h", "firmware/stm32-hub/app/display_task.cpp", "firmware/stm32-hub/CMakeLists.txt", "test/backlight_controller_test.cpp", "test/CMakeLists.txt"]
owner: "TBD lead"
estimate: "5h"
context_budget: "M"
status: "done"
step: "COMMIT"
---

# T6 — Qualify USER releases and publish brightness changes

## Place in the sequence

- **Blocked by** T5 — Resolve startup brightness before enabling the display
- **Blocks** T7 — Arbitrate queued rows and pending brightness saves
- **Wave 4** Starts when the listed prerequisites are available.
- **Lane** Own lane in this wave.

## Why (user story)

> **As an** Operator  
> **I want** to cycle brightness by pressing and releasing the USER button\
> **So that** I can dim the display while reading telemetry.
>
> — `spec.md §4, US-01, verbatim` · [Source](../spec.md)

This task changes brightness on the qualified release and submits it for saving.

## Inlined context

> - Sample PC13 every 5 ms and require 20 ms of stability on each edge. Arm only after a stable release once controls are enabled. A button held at that point must be released and pressed again. A qualifying release advances 100% → 50% → 20% → 100%. [ST board manual](https://www.st.com/resource/en/user_manual/dm00105823-stm32-nucleo64-boards-mb1136-stmicroelectronics.pdf)
>
> — `sad.md §4, USER button sampling, abridged` · [Source](../sad.md)

> The backlight controller owns the selected level in RAM and the PWM output. The SD logger owns the FatFs objects and slot selection. The display task renders once startup selection resolves. Radio reception remains on its existing independent task. The snapshot producer captures the telemetry and its scheduled time together and hands an immutable row to the logger.
>
> — `sad.md §5, Building block ownership, abridged` · [Source](../sad.md)

> Every qualified click applies the new duty cycle before publishing a save request. The logger takes the latest pending request only when ready to begin. Any newer click can replace a pending request while a save runs. After a failure, the logger drops the failed in-flight request. A request from a subsequent click can still be processed. Durable media state defines completion under AC-06 and AC-07. If a complete replacement reaches the card before an acknowledgment is lost, startup restores that replacement.
>
> — `sad.md §6, Button cycling and save publication, abridged` · [Source](../sad.md)

> - Unexpected stored values fall back to 100%. Incoming telemetry and diagnostic input have no brightness-control capability.
>
> — `spec.md §6.1, Physical control, abridged` · [Source](../spec.md)

If a slice is insufficient, ambiguous, or conflicts with the code, consult its linked source and follow the full text.

## Data delta

No DB changes.

## API contract

Internal — no API surface.

## Acceptance criteria

### AC-01 (US-01) — happy path

> **Given** the hub is running at 100% brightness  
> **When** the Operator makes three consecutive USER button clicks\
> **Then** the backlight moves to 50%, then 20%, then 100%, with exactly one transition per debounced release. Holding the button leaves brightness unchanged until release, which advances the cycle by one step regardless of how long the button was held.
>
> — `spec.md §5, AC-01, verbatim` · [Source](../spec.md)

### AC-02 (US-01) — authorization

> **Given** the hub is running  
> **When** telemetry arrives or the dashboard refreshes without a USER button click\
> **Then** the current brightness stays at the selected level. During operation, the physical USER button is the control for changing brightness.
>
> — `spec.md §5, AC-02, verbatim` · [Source](../spec.md)

### AC-06 (US-04) — error

> **Given** the hub is running and cannot save a new brightness level  
> **When** the Operator makes a USER button click\
> **Then** the backlight advances one step and live reception and rendering continue. If a save fails or is interrupted by reset or power loss before completion, the prior saved level remains available on an otherwise readable card. On a subsequent boot, the startup rules in AC-03 through AC-05 apply to that prior level.
>
> — `spec.md §5, AC-06, verbatim` · [Source](../spec.md)

## Checklist

- [ ] Configure PC13 in the `.ioc` and wire periodic sampling in `Core/Src/freertos.c`.
- [ ] Implement the debounce and cycle in `app/backlight_controller.*`. Hand the startup preset and control-ready signal from `app/display_task.cpp` to the controller. Apply duty first and offer the selected preset through the pending mailbox.
- [ ] Register host controller tests for sampling, holds, startup arming and the absence of input during refresh.

## Edge cases

| Case | Behaviour |
|---|---|
| Held at enable | First stable release arms the controller |
| Bounce or long hold | No transition until a qualified release |
| Telemetry arrives without a click | Retain current brightness |

## Definition of Done

- [ ] Controller tests pass for bouncing edges, startup hold, sustained press, the full preset cycle, and applying duty before publishing a save request.
- [ ] The inlined constraints still hold.
- [ ] The host suite and STM32 hub build pass. Run the repository lint and static-analysis gates where configured.
