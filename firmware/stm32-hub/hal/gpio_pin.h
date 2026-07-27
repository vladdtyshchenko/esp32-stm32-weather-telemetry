#pragma once

#include "main.h"

// A port/pin pair — the unit the register-level drivers here actually think in.
// Both of them previously took these as loose pairs of constructor arguments
// (four pairs for the display, two for the radio), which is easy to transpose
// and impossible for the compiler to check. Passing one type per line makes a
// swapped CS and DC a syntax error rather than a blank screen.
struct GpioPin {
    GPIO_TypeDef* port;
    uint16_t pin;

    void write(bool high) const {
        HAL_GPIO_WritePin(port, pin, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
};
