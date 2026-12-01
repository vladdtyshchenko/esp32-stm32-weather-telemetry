---
status: Accepted
owner: "Unassigned"
reviewers: []
updated_at: "2026-11-30"
feature_size: "S"
---

# 0001 — Drive PA8 with TIM1 PWM

**Status** Accepted

## Context and decision drivers

The active-high backlight already uses PA8. AC-01 through AC-05 require three stable duty cycles and a dark screen until startup brightness resolves.

## Considered options

- Drive PA8 with TIM1_CH1 hardware PWM.
- Keep PA8 as GPIO and toggle it from a timer interrupt.

## Decision outcome

Use CubeMX to configure TIM1_CH1 on PA8 (AF1). Give the backlight controller exclusive ownership of the duty cycle and keep the output low until startup selection and display preparation complete. Remove the GPIO enable from the ST7735 initialization path. [STM32F401RE datasheet, alternate function mapping](https://www.st.com/resource/en/datasheet/stm32f401re.pdf)

## Consequences

Hardware generates the waveform independently of task scheduling. The hub allocates TIM1 and changes generated initialization plus the display bring-up path. Scope checks verify the dark startup and the 100%, 50%, and 20% outputs, including that 100% is continuously high.
