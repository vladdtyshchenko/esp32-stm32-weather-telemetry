#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Configures and verifies the radio before its task enables the IRQ.
bool app_radio_rx_init(void);

// Task body for radioRxTask (called from freertos.c's StartRadioRxTask).
void app_radio_rx_task(void);

// Radio-specific share of HAL_GPIO_EXTI_Callback (dispatched from app.cpp,
// the single place that function is allowed to exist).
void app_radio_rx_handle_exti(uint16_t GPIO_Pin);

// CubeMX enables EXTI9_5 inside MX_GPIO_Init(), i.e. at the top of main(),
// and offers no switch to generate the vector without the enable. This pair
// restores the policy by hand: disable from app_init(), enable from
// StartRadioRxTask() once radioIrqSemHandle exists.
void app_radio_rx_disable_irq(void);
void app_radio_rx_enable_irq(void);

#ifdef __cplusplus
}
#endif
