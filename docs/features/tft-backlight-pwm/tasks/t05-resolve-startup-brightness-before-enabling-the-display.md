---
id: "T5"
title: "Resolve startup brightness before enabling the display"
layer: "wiring"
deps: ["T1", "T3", "T4"]
blocks: ["T6"]
acs: ["AC-03", "AC-04", "AC-05"]
files_hint: ["firmware/stm32-hub/Core/Src/main.c", "firmware/stm32-hub/Core/Src/freertos.c", "firmware/stm32-hub/app/app.cpp", "firmware/stm32-hub/app/display_task.cpp", "firmware/stm32-hub/app/display_task.h", "firmware/stm32-hub/st7735/st7735_display.cpp", "firmware/stm32-hub/app/sd_logger_task.cpp", "firmware/stm32-hub/app/startup_brightness.cpp", "firmware/stm32-hub/app/startup_brightness.h", "firmware/stm32-hub/CMakeLists.txt", "test/startup_brightness_test.cpp", "test/CMakeLists.txt"]
owner: "TBD lead"
estimate: "7h"
context_budget: "M"
status: "done"
step: "COMMIT"
---

# T5 — Resolve startup brightness before enabling the display

## Place in the sequence

- **Blocked by** T1 — Transfer PA8 control to TIM1 PWM, T3 — Implement restore and alternating-slot writes, T4 — Decouple scheduled snapshots from card writes
- **Blocks** T6 — Qualify USER releases and publish brightness changes
- **Wave 3** Starts when the listed prerequisites are available.
- **Lane** Own lane in this wave.

## Why (user story)

> **As an** Operator  
> **I want** my saved brightness level restored when I restart the hub with the same card  
> **So that** I can resume using the display at the selected level.
>
> — `spec.md §4, US-02, verbatim` · [Source](../spec.md)

This task chooses the first visible brightness independently of card latency.

## Inlined context

> At the beginning of hub initialization, record the startup time on the HAL monotonic timebase. Start the radio, display preparation, and the SD logger without waiting for the card. Keep the PWM output low. The logger makes one startup restore attempt and publishes a validated candidate or a read failure with its completion time. The controller accepts a valid result timestamped within the one-second window. It selects 100% on failure, invalid data, or expiry. Once selected, the level is final for startup. Later replies cannot change it. Serialize result publication and expiry through one shared decision state. At expiry, consume any valid result published by the deadline before selecting fallback. If the controller wakes after the deadline, the publication timestamp still determines whether a result qualifies. Enable the backlight, dashboard rendering, and button controls once selection and display preparation are ready.
>
> — `sad.md §6, Startup restore and fallback, abridged` · [Source](../sad.md)

> **Timing.** The backlight controller enforces the startup deadline independently of the storage task. Timestamp restore publication on the same monotonic timebase used for the deadline. Publish the timestamp and result together when arbitrating with expiry. The button sampling path and snapshot producer can run while the SD logger waits on media I/O.
>
> — `sad.md §8, Timing, abridged` · [Source](../sad.md)

> Move blocking panel preparation out of the pre-scheduler critical path. Verify PA8 remains low through initialization and measure the startup deadline on hardware.
>
> — `sad.md §11, Existing panel initialization runs before the scheduler and enables the backlight., abridged` · [Source](../sad.md)

If a slice is insufficient, ambiguous, or conflicts with the code, consult its linked source and follow the full text.

## Data delta

> If neither validates or the file size is wrong, publish no saved preset. An on-time valid result supplies the startup level. Failure, rejection, or expiry selects 100%, and startup ignores late results.
>
> — `data-model.md §Entities, Brightness setting restore outcome, abridged` · [Source](../data-model.md)

## API contract

Internal — no API surface.

## Acceptance criteria

### AC-03 (US-02) — happy path

> **Given** the hub has successfully saved a selected brightness level  
> **When** the Operator restarts the hub with the same readable card  
> **Then** if the saved level is read within one second of hub startup, the display starts at that level. The display stays off until the startup brightness is determined.
>
> — `spec.md §5, AC-03, verbatim` · [Source](../spec.md)

### AC-04 (US-03) — error

> **Given** no valid saved setting is available within one second of hub startup because the card is absent, slow, or unreadable, or the setting is missing, unreadable, or malformed\
> **When** the Operator starts the hub  
> **Then** the display starts at 100% when the read fails, the setting is rejected, or the one-second deadline expires. A result arriving after the deadline is ignored. Live reception can start during the wait. Button control and rendering are available once the display starts.
>
> — `spec.md §5, AC-04, verbatim` · [Source](../spec.md)

### AC-05 (US-03) — domain invariant

> **Given** the card contains a brightness value outside the three presets  
> **When** the Operator starts the hub  
> **Then** the hub ignores that value and starts the display at 100%.
>
> — `spec.md §5, AC-05, verbatim` · [Source](../spec.md)

## Checklist

- [ ] Capture the HAL monotonic startup epoch in `Core/Src/main.c` and wire the startup arbitration state under `app/startup_brightness.*`.
- [ ] Move panel preparation to scheduled execution via `app/app.cpp`, `app/display_task.*`, `st7735/st7735_display.cpp` and `Core/Src/freertos.c`. Use scheduler-friendly waits while preserving required panel delays. Apply the chosen level through the PWM adapter after the first frame is ready.
- [ ] Make the SD logger publish a single timestamped restore result through the shared decision state. Do not block radio or the decision on card I/O.
- [ ] Add deadline arbitration cases in `test/startup_brightness_test.cpp` and register them in host CMake.

## Edge cases

| Case | Behaviour |
|---|---|
| On-time publication followed by a late controller wake | Use the on-time candidate |
| Publication after deadline | Ignore it and retain the default |
| Card absent, file invalid or read fails | Choose 100% on rejection, failure or expiry with radio independent |

## Definition of Done

- [ ] Startup arbitration tests pass for on-time, exact-deadline, late, failed and invalid results, including an on-time publication followed by a delayed wake.
- [ ] The inlined constraints still hold.
- [ ] The host suite and STM32 hub build pass. Run the repository lint and static-analysis gates where configured.
