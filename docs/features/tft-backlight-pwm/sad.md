---
status: Draft
owner: "Unassigned"
reviewers: []
updated_at: "2026-11-30"
feature_size: "S"
target_surfaces: [embedded-firmware]
---

# Software Architecture Document — tft-backlight-pwm

## 1. Introduction and goals

The Operator can use the hub's physical USER button to cycle the TFT backlight through three brightness levels. The hub restores the saved brightness level at startup when it can read a valid setting within one second.

Three qualities drive the design.

1. Apply exactly one brightness change per debounced USER button release.
2. Keep live reception and rendering available through storage failures.
3. Preserve the telemetry log cadence and the previous saved brightness level across interrupted saves.

| Stakeholder | Interest |
|---|---|
| Operator | Read live telemetry at a usable brightness and inspect the telemetry log after use. |

## 2. Constraints

The NUCLEO-F401RE hub uses C11 and C++17, STM32Cube FW_F4 V1.28.3, FreeRTOS 10.3.1 through CMSIS-RTOS v2, and FatFs R0.12c. CubeMX owns peripheral configuration. The existing TFT backlight is active-high on PA8. The removable microSD shares one FatFs volume between the telemetry log and the brightness setting, and the SD logger task currently owns all FatFs operations. [Architecture map](../../architecture-map.md)

The feature is size S and follows the quick route. The agreed scope preserves the existing telemetry packet, CSV layout, ten-second snapshot schedule and dashboard layout. Brightness settings contain zero personal data fields. [Feature specification](spec.md)

## 3. Context and scope

Wireless Weather Telemetry displays live measurements on the STM32 hub and archives scheduled snapshots on a removable microSD. The Operator changes the TFT backlight with the hub's USER button. The card supplies an untrusted setting at startup, which the hub validates before applying.

```mermaid
C4Context
    title TFT backlight PWM in Wireless Weather Telemetry
    Person(operator, "Operator", "Reads live telemetry and operates the physical USER button")
    System(telemetry, "Wireless Weather Telemetry", "Receives, displays and archives weather measurements")
    Rel(operator, telemetry, "Reads the TFT, changes brightness with the USER button and inspects the telemetry log")
```

The existing ESP32 sensor node, STM32 hub and removable microSD are within the system boundary. The firmware diff from the architecture map's recorded commit to current HEAD is empty. [Architecture map](../../architecture-map.md)

## 4. Solution strategy

The existing STM32 hub firmware is the sole deployment target (`embedded-firmware`). The physical USER button and the TFT backlight form the Operator interface. The dashboard keeps its existing renderer and layout.

- Drive PA8 with TIM1_CH1 hardware PWM. Hold the active-high backlight low from firmware initialization until the startup brightness is selected and the first frame is ready. The display initialization path must relinquish its current GPIO enable. [ADR 0001](adr/0001-drive-pa8-with-tim1-pwm.md)
- Sample PC13 every 5 ms and require 20 ms of stability on each edge. Arm only after a stable release once controls are enabled. A button held at that point must be released and pressed again. A qualifying release advances 100% → 50% → 20% → 100%. [ST board manual](https://www.st.com/resource/en/user_manual/dm00105823-stm32-nucleo64-boards-mb1136-stmicroelectronics.pdf)
- Keep all card operations in the SD logger. Capture telemetry snapshots independently on the existing ten-second grid. Queue each scheduled row, and pass brightness saves through a separate latest-value mailbox. A failed save is retried only after another USER button click. [ADR 0002](adr/0002-isolate-snapshot-scheduling-from-card-io.md)
- Use two preallocated slots in separate data sectors of a fixed-size FatFs file. Validate the record and generation before choosing a saved level. Qualify retention of the prior record with power-cut tests on the target microSD. [ADR 0003](adr/0003-persist-brightness-in-alternating-slots.md)

## 5. Building block view

```mermaid
C4Container
    title Wireless Weather Telemetry with TFT backlight PWM
    Person(operator, "Operator", "Reads live telemetry and operates the USER button")
    System_Boundary(telemetry, "Wireless Weather Telemetry") {
        Container(node, "ESP32 sensor node", "Arduino and NRF24L01", "Sends weather measurements")
        Container(hub, "STM32 hub firmware", "C++17, STM32 HAL and FreeRTOS", "Receives telemetry, renders the TFT, controls brightness and owns all card I/O")
        ContainerDb(card, "Removable microSD", "FatFs over SPI3", "Stores the telemetry log and brightness slots")
    }
    Rel(operator, hub, "Reads the TFT and cycles brightness with the physical USER button")
    Rel(node, hub, "Sends telemetry over NRF24L01")
    Rel(hub, card, "Appends CSV snapshots and reads and saves brightness")
    Rel(operator, card, "Inspects the telemetry log")
```

The backlight controller owns the selected level in RAM and the PWM output. The SD logger owns the FatFs objects and slot selection. The display task renders once startup selection resolves. Radio reception remains on its existing independent task. The snapshot producer captures the telemetry and its scheduled time together and hands an immutable row to the logger.

## 6. Runtime view

At the beginning of hub initialization, record the startup time on the HAL monotonic timebase. Start the radio, display preparation, and the SD logger without waiting for the card. Keep the PWM output low. The logger makes one startup restore attempt and publishes a validated candidate or a read failure with its completion time. The controller accepts a valid result timestamped within the one-second window. It selects 100% on failure, invalid data, or expiry. Once selected, the level is final for startup. Later replies cannot change it. Serialize result publication and expiry through one shared decision state. At expiry, consume any valid result published by the deadline before selecting fallback. If the controller wakes after the deadline, the publication timestamp still determines whether a result qualifies. Enable the backlight, dashboard rendering, and button controls once selection and display preparation are ready.

```mermaid
sequenceDiagram
    actor Operator
    participant Hub as STM32 hub firmware
    participant Card as Removable microSD
    Note over Hub: Capture startup time, keep PWM off, start radio and prepare display
    Hub-)Card: Read brightness slots via SD logger
    alt Valid result by one-second deadline
        Card-->>Hub: Return saved brightness level
        Note over Hub: Select saved level
    else Read fails, setting is invalid, or deadline expires
        Note over Hub: Select 100% and ignore any late result
    end
    Hub-->>Operator: Enable display and button controls when ready
    Operator->>Hub: Debounced press and release
    Hub-->>Operator: Apply next PWM preset
    Hub-)Card: Save latest pending brightness via SD logger
    alt Slot save completes
        Card-->>Hub: New slot is durable and valid
    else Save fails or is interrupted
        Note over Hub,Card: Prior saved level remains recoverable until a valid replacement becomes durable
    end
```

Every qualified click applies the new duty cycle before publishing a save request. The logger takes the latest pending request only when ready to begin. Any newer click can replace a pending request while a save runs. After a failure, the logger drops the failed in-flight request. A request from a subsequent click can still be processed. Durable media state defines completion under AC-06 and AC-07. If a complete replacement reaches the card before an acknowledgment is lost, startup restores that replacement.

Snapshot capture remains on the existing ten-second grid even while the logger is busy. The producer records the scheduled time and telemetry fields together. The logger drains rows in FIFO order and gives due rows priority when starting a new operation. Each healthy-card row is appended once in the existing CSV format and synced before the logger releases it. Preserve the existing logger remount and retry cadence on card failure. During an outage, the producer continues on the ten-second grid. If the bounded FIFO fills, drop incoming rows without blocking the producer and report dropped rows through UART.

### Button cycling during operation

```mermaid
sequenceDiagram
    actor C as client
    participant S as service
    participant X as external-system
    Note over C,S: Controls are enabled and the TFT shows live telemetry
    opt Button is held when controls become available
        C->>S: Release the button
        S->>S: Arm after a stable release and keep the current preset
    end
    loop Sample the button every 5 ms
        alt Fresh press and release are stable for 20 ms each
            C->>S: Complete the button click
            S->>S: Advance the duty cycle once and publish the selected preset for saving
            S-->>C: Show the new brightness immediately
        else Button remains held or an edge is unstable
            S->>S: Keep the current duty cycle
        end
    end
    X->>S: Deliver telemetry
    S->>S: Refresh the dashboard at the current duty cycle
    Note over C,S: Starting at 100%, three clicks select 50%, then 20%, then 100%
```

### Startup restore and fallback

```mermaid
sequenceDiagram
    actor C as client
    participant S as service
    participant D as data-store
    C->>S: Start the hub
    Note over S: Capture monotonic startup time and hold the backlight off
    S->>S: Start live reception and display preparation
    S-)D: Read the saved slots through the logger
    opt Logger completes the read
        D-->>S: Return slots or report a read failure
        S->>S: Publish the validated outcome and its timestamp in the shared decision state
    end
    alt Valid preset published by the one-second deadline
        S->>S: Select the newest valid saved preset even if the controller wakes late
    else Read fails or no valid slot contains a supported preset
        S->>S: Select 100% on failure or rejection
    else Deadline expires without an on-time outcome
        S->>S: Select 100% and ignore any later result
    end
    Note over S: Serialize expiry with publication and lock the startup selection
    S-->>C: Enable backlight, dashboard rendering, and button controls when the display is ready
```

### Brightness save failure and restart recovery

```mermaid
sequenceDiagram
    actor C as client
    participant S as service
    participant D as data-store
    Note over S,D: A prior saved preset exists on an otherwise readable card
    C->>S: Complete a qualified button click
    S->>S: Apply the next preset and publish it for saving
    S-->>C: Show the new brightness immediately
    Note over S: Keep live reception and rendering independent of card I/O
    S->>D: Write the selected preset to the inactive slot through the logger
    Note over S,D: Persist the preset with its generation and integrity check
    alt Replacement is durable and verification succeeds
        D-->>S: Confirm the save
    else Save fails while the hub is running
        S->>S: Drop the failed request and take a new request only from a subsequent click
    else Reset or power loss interrupts the save
        Note over S,D: Recovery depends on what reached durable storage
    end
    C->>S: Restart with the same card
    S->>D: Read and validate both slots under the startup deadline
    alt A valid replacement reached durable storage before interruption or loss of confirmation
        S->>S: Select the replacement if published on time
    else The replacement did not become durable
        S->>S: Select the prior preset if published on time
    end
    Note over S: Apply the startup fallback if no valid preset is available by the deadline
```

### Telemetry snapshots and pending brightness saves

```mermaid
sequenceDiagram
    actor C as client
    participant S as service
    participant Q as message-bus
    participant D as data-store
    Note over S,D: Telemetry logging is active and the logger owns card I/O
    par Scheduled snapshot capture
        loop Every ten seconds on the existing schedule
            S->>S: Capture the scheduled timestamp and telemetry fields together
            alt Row queue has room
                S->>Q: Enqueue the immutable row in FIFO order
            else Row queue is full during a card outage
                S->>S: Drop the incoming row and report the loss without blocking capture
            end
        end
    and Brightness changes
        loop Each qualified click
            C->>S: Complete a button click
            S->>S: Apply the next preset immediately
            S->>Q: Replace the pending brightness request and leave any in-flight save intact
        end
    and Card operations
        loop Select the next operation when the logger is available
            alt A due row is queued
                Q-->>S: Provide the oldest row and retain it until sync
                S->>D: Append the row in the existing CSV layout and sync
                Note over S,D: Persist each scheduled row once on a healthy card even if the append finishes late
                alt Row is synced
                    S->>Q: Release the synced row
                else Card operation fails
                    S->>S: Follow the existing remount and retry cadence
                end
            else A brightness request is pending
                Q-->>S: Take the latest pending preset as the in-flight value
                S->>D: Save the preset through the inactive-slot flow
                Note over S,D: Persist the preset with its generation and integrity check
                Note over S,D: On restart, restore the latest durable save under the startup rules
            end
        end
    end
```

### Runtime coverage

| Story | Criteria | Flow and branches |
|---|---|---|
| US-01 | AC-01, AC-02 | Button cycling during operation covers the preset cycle, unstable edges, holds, and telemetry refreshes at the current duty cycle. |
| US-02 | AC-03 | Startup restore and fallback selects an on-time saved preset before enabling the backlight. |
| US-03 | AC-04, AC-05 | Startup restore and fallback selects 100% after read failure, invalid or unsupported data, or deadline expiry. Late results cannot change the selection. |
| US-04 | AC-06 | Brightness save failure and restart recovery keeps live operation independent of card I/O and restores the prior preset if the replacement never became durable. |
| US-05 | AC-07 | Telemetry snapshots and pending brightness saves covers ten-second capture, one CSV append per healthy-card row, and replacement of pending brightness requests. Restart uses the latest durable save under the startup rules. |

The scheduling flow's `message-bus` participant represents the internal FIFO and latest-value mailbox described in ADR 0002. It is not a separate deployment component.

## 7. Deployment view

Build the existing STM32 hub target with CubeMX configuration checked in alongside the generated initialization and application code. Flash the NUCLEO-F401RE using the existing ST-LINK workflow. Use the current TFT connection to PA8, the on-board USER button on PC13, and the existing SPI3 microSD connection. The ESP32 node keeps its existing firmware and telemetry packet. The hub can boot with a card that has CSV logs and no brightness file. It uses 100% in that case and creates the settings file when the first save is possible.

## 8. Crosscutting concepts

**Ownership.** Keep the backlight logic and task handoffs under `firmware/stm32-hub/app/`. CubeMX configuration and generated initializers own the board peripheral wiring. The ST7735 driver owns panel preparation and drawing. The SD logger is the only task that calls FatFs or the SD disk glue.

**Validation and diagnostics.** Treat card data as untrusted. Validate the settings format, integrity and brightness preset before accepting any record. Report storage errors through the existing UART diagnostics. Radio packets, UART diagnostics and dashboard refreshes have no path to change brightness. The setting contains zero personal data fields.

**Timing.** The backlight controller enforces the startup deadline independently of the storage task. Timestamp restore publication on the same monotonic timebase used for the deadline. Publish the timestamp and result together when arbitrating with expiry. The button sampling path and snapshot producer can run while the SD logger waits on media I/O.

## 9. Architecture decisions

| ADR | Decision | Status |
|---|---|---|
| [0001](adr/0001-drive-pa8-with-tim1-pwm.md) | Drive PA8 with TIM1 PWM | Accepted |
| [0002](adr/0002-isolate-snapshot-scheduling-from-card-io.md) | Isolate snapshot scheduling from card I/O | Accepted |
| [0003](adr/0003-persist-brightness-in-alternating-slots.md) | Persist brightness in alternating slots | Accepted |

## 10. Quality requirements

Targets and measurements derive from [spec §6](spec.md#6-non-functional-requirements).

| When | Then | How to verify |
|---|---|---|
| The Operator makes brief clicks and long holds | One transition per debounced release and zero transitions while held | Exercise both input edges and a button held across startup. Observe PWM through a complete cycle. |
| The hub starts with a valid, missing, malformed, unsupported, unreadable or slow setting | At most one second from hub startup to select the saved level or fall back to 100% | Timestamp hub initialization and the decision. Monitor the backlight and inject results just before and after the deadline, including an on-time publication followed by a delayed controller wake. |
| The Operator cycles through the presets | Nominal duty cycles of 100%, 50%, and 20% | Measure PA8 at each preset and confirm 100% is continuously high. |
| The Operator cycles brightness during healthy-card writes | Existing ten-second snapshot schedule and zero brightness-induced missing or duplicate rows on a healthy card | Compare scheduled timestamps and the CSV contents while injecting healthy-card stalls that span a row deadline. Check queue capacity and record cadence. |
| Saving fails or power is cut during a replacement | The prior saved level remains available on an otherwise readable card until a valid replacement is durable | Save each preset, cut power before and after durable replacement, including before verification, then restart and check that media state determines recovery. Exercise the next click after a failed save and ensure live reception and rendering continue. |

## 11. Risks and technical debt

| Risk | Severity | Mitigation | Owner | Due |
|---|---|---|---|---|
| FatFs directory updates or microSD internal writes can affect recovery even when the two data sectors are isolated logically. | High | Run reset and power-cut qualification on the target media. Reopen ADR 0003 if the prior record cannot be recovered on an otherwise readable card. | Firmware maintainer | Before release |
| Synchronous card operations could outlast the row queue capacity. | High | Establish an I/O bound for qualified healthy cards, size the queue from that bound and test stalls across snapshot deadlines. A healthy-card queue overrun blocks release. Exercise queue saturation separately with an unavailable card and verify that capture timing and remount timing continue. | Firmware maintainer | Before release |
| Existing panel initialization runs before the scheduler and enables the backlight. | Medium | Move blocking panel preparation out of the pre-scheduler critical path. Verify PA8 remains low through initialization and measure the startup deadline on hardware. | Firmware maintainer | Before board acceptance |

The two design questions in spec §8 are resolved by the 20 ms debounce and fresh-press policy, and by requiring another USER button click after a save failure.

## 12. Glossary

The [feature glossary](CONTEXT.md) defines Operator, Brightness level, Saved brightness level, USER button click, and Telemetry log.
