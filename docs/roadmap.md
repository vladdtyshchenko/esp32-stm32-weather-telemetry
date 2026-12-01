---
status: living
updated_at: "2026-12-01"
---

# Roadmap — TFT improvements

The execution waves describe implementation order. Feature specifications can be prepared independently.

## Destination

The hub operator can adjust TFT brightness with the USER button and recover the setting from microSD after restart, while the ST7735 driver clips partially visible glyphs and supports opt-in word wrapping.

## Steps

| # | Step | Source | Size | Status |
|---|---|---|:---:|---|
| 1 | [PWM backlight](features/tft-backlight-pwm/spec.md) | [Idea brief §7. Recommendation](idea-brief.md#7-recommendation) | S | shipped |
| 2 | Text clipping and wrapping (`tft-text-layout`) | [Idea brief §7. Recommendation](idea-brief.md#7-recommendation) | S | idea |

The PWM backlight is size S and spans existing hub input, display and storage code. The text feature size remains provisional pending edge-case verification.

## Not yet specified

No areas require discovery before they can be specified.

## Out of scope

- Restoring a previously selected brightness without microSD. The agreed cardless startup level is 100%. [Idea brief §7](idea-brief.md#7-recommendation)
- Automatic word wrapping in existing draw calls. The agreed behavior requires callers to opt in. [Idea brief §7](idea-brief.md#7-recommendation)

## Open decisions

| # | Question | Type | Owner | Blocks |
|---|---|:---:|:---:|:---:|
| D1 | What should the hub do when it cannot save a selected brightness to microSD? | grilling | human | 1 acceptance criteria |
| D2 | How should wrapping handle a word longer than the available line? | grilling | human | 2 acceptance criteria |

Verify storage access against the existing SD logger's FatFs ownership when specifying step 1. [Architecture map](architecture-map.md#conventions-cited--the-rules-a-new-feature-must-match)

## Decisions so far

- Brightness cycles through three levels with the USER button and is restored from microSD. [Idea brief §7](idea-brief.md#7-recommendation)
- Text clips at the panel boundaries and wraps only when requested. [Idea brief §7](idea-brief.md#7-recommendation)

## Dependency graph

```mermaid
flowchart LR
  s1["1 · PWM backlight"]
  s2["2 · Text clipping and wrapping"]
  s1 -->|Sequence implementation in the shared ST7735 driver| s2
```

The edge records the agreed implementation order for overlapping source files. Each feature can be specified independently.

## Execution path

| Wave | Steps | Zone per step (why parallel-safe) | Unlocks |
|:---:|---|---|---|
| 1 | 1 | `firmware/stm32-hub/st7735/`, `firmware/stm32-hub/app/`, `firmware/stm32-hub/stm32-hub.ioc` | 2 implementation |
| 2 | 2 | `firmware/stm32-hub/st7735/` | — |

## Shipped

| Step | Shipped | Link |
|---|---|---|
| 1 · PWM backlight | 2026-12-01 | [Changelog](features/tft-backlight-pwm/changelog.md) · [PR #14](https://github.com/vladdtyshchenko/esp32-stm32-weather-telemetry/pull/14) |
