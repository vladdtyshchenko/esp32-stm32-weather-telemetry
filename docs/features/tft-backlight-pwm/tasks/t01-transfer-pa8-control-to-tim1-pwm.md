---
id: "T1"
title: "Transfer PA8 control to TIM1 PWM"
layer: "infra"
deps: []
blocks: ["T5"]
acs: ["AC-01", "AC-02"]
files_hint: ["firmware/stm32-hub/stm32-hub.ioc", "firmware/stm32-hub/Core/Inc", "firmware/stm32-hub/Core/Src/gpio.c", "firmware/stm32-hub/Core/Src/main.c", "firmware/stm32-hub/Core/Src/tim.c", "firmware/stm32-hub/cmake/stm32cubemx/CMakeLists.txt", "firmware/stm32-hub/app/backlight_pwm.cpp", "firmware/stm32-hub/app/backlight_pwm.h", "firmware/stm32-hub/app/display_task.cpp", "firmware/stm32-hub/st7735/st7735_display.cpp", "firmware/stm32-hub/st7735/st7735_display.h", "firmware/stm32-hub/CMakeLists.txt"]
owner: "TBD lead"
estimate: "5h"
context_budget: "M"
status: "done"
step: "COMMIT"
---

# T1 — Transfer PA8 control to TIM1 PWM

## Place in the sequence

- **Blocked by** None
- **Blocks** T5 — Resolve startup brightness before enabling the display
- **Wave 1** Starts independently of upstream implementation.
- **Lane** hub CMake with T4 are shared build inputs. Serialize these tasks.

## Why (user story)

> **As an** Operator  
> **I want** to cycle brightness by pressing and releasing the USER button\
> **So that** I can dim the display while reading telemetry.
>
> — `spec.md §4, US-01, verbatim` · [Source](../spec.md)

This task supplies the PWM output used for the three presets.

## Inlined context

> Use CubeMX to configure TIM1_CH1 on PA8 (AF1). Give the backlight controller exclusive ownership of the duty cycle and keep the output low until startup selection and display preparation complete. Remove the GPIO enable from the ST7735 initialization path.
>
> — `0001-drive-pa8-with-tim1-pwm.md §Decision outcome, ADR 0001, abridged` · [Source](../adr/0001-drive-pa8-with-tim1-pwm.md)

> | PWM presets | Nominal duty cycles of 100%, 50%, and 20% | Measure the backlight control signal at each preset. |
>
> — `spec.md §6, PWM presets, abridged` · [Source](../spec.md)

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

## Checklist

- [ ] Configure TIM1_CH1 on PA8 in the `.ioc` and regenerate the peripheral initializer and CMake inputs.
- [ ] Add the PWM output adapter under `app/backlight_pwm.*` and register it in hub CMake. Initialize dark and provide the three nominal duties.
- [ ] Remove direct GPIO writes and the backlight pin from the ST7735 driver. In `app/display_task.cpp`, temporarily apply the fixed 100% startup default through the adapter after panel preparation so this change remains usable before restore wiring.

## Edge cases

| Case | Behaviour |
|---|---|
| Power-up or timer initialization | PA8 stays low |
| 100% preset | PA8 stays continuously high |

## Definition of Done

- [ ] A PA8 scope test confirms dark initialization, nominal 20%, 50% and 100% duties, and continuous high at 100%.
- [ ] The inlined constraints still hold.
- [ ] The host suite and STM32 hub build pass. Run the repository lint and static-analysis gates where configured.

## Qualification result

The operator confirmed completion of the remaining checks. See the [board acceptance record](../board-acceptance.md#operator-qualification-attestation).
